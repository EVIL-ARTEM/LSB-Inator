#include "fileio.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <system_error>
#include <algorithm>
#include <cerrno>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace fileio
{
namespace
{
    // Преобразуем UTF-8 путь в формат, который понимает std::filesystem.
    std::filesystem::path makePath(const std::string &utf8Path)
    {
        return std::filesystem::u8path(utf8Path);
    }

    // Временный файл создаётся рядом с целевым, чтобы замена происходила в пределах одной файловой системы.
    std::filesystem::path temporaryPathFor(const std::filesystem::path &target)
    {
        static std::atomic<unsigned long long> counter{0};
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        auto temporary = target;
        temporary += ".tmp." + std::to_string(stamp) + "." +
                     std::to_string(counter.fetch_add(1, std::memory_order_relaxed));
        return temporary;
    }

    // Заменяем целевой файл временным только после успешного завершения записи.
    void replaceFile(const std::filesystem::path &temporary,
                     const std::filesystem::path &target,
                     const std::string &displayName)
    {
#ifdef _WIN32
        // В Windows используем MoveFileExW для замены существующего файла.
        if (!MoveFileExW(temporary.c_str(), target.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            const auto error = GetLastError();
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            throw std::runtime_error("Не удалось завершить сохранение файла " +
                                     displayName + " (код Windows " +
                                     std::to_string(error) + ")");
        }
#else
        // В Linux и других Unix-системах для замены используем rename.
        std::error_code error;
        std::filesystem::rename(temporary, target, error);
        if (error)
        {
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            throw std::runtime_error("Не удалось заменить файл " + displayName +
                                     ": " + error.message());
        }
#endif
    }
}

std::vector<unsigned char> readFile(const std::string &fileName, std::size_t limit)
{
    // Проверяем, что указанный путь ведёт к обычному файлу.
    const auto path = makePath(fileName);
    std::error_code statusError;
    const auto status = std::filesystem::status(path, statusError);
    if (statusError)
        throw std::runtime_error("Не удалось проверить тип файла " + fileName +
                                 ": " + statusError.message());
    if (!std::filesystem::is_regular_file(status))
        throw std::runtime_error("Указанный путь не является обычным файлом: " + fileName);

    // Открываем файл в бинарном режиме и определяем его размер.
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream.is_open())
        throw std::runtime_error("Не удалось открыть файл: " + fileName);

    const std::streampos end = stream.tellg();
    if (end < std::streampos(0))
        throw std::runtime_error("Не удалось определить размер файла: " + fileName);

    // Проверяем, что размер файла можно безопасно использовать для выделения памяти и чтения.
    const auto unsignedSize = static_cast<unsigned long long>(end);
    if (unsignedSize > limit)
        throw std::runtime_error("Размер файла превышает допустимый предел (" +
                                  std::to_string(limit) + " байт).");
    if (unsignedSize > static_cast<unsigned long long>(std::numeric_limits<std::size_t>::max()) ||
        unsignedSize > static_cast<unsigned long long>(std::numeric_limits<std::streamsize>::max()))
        throw std::runtime_error("Файл слишком велик для обработки: " + fileName);

    std::vector<unsigned char> bytes;
    if (unsignedSize > static_cast<unsigned long long>(bytes.max_size()))
        throw std::runtime_error("Файл превышает максимально допустимый размер: " + fileName);
    bytes.resize(static_cast<std::size_t>(unsignedSize));
    stream.seekg(0, std::ios::beg);
    if (!stream)
        throw std::runtime_error("Не удалось перейти к началу файла: " + fileName);

    if (!bytes.empty())
    {
        stream.read(reinterpret_cast<char *>(bytes.data()),
                    static_cast<std::streamsize>(bytes.size()));
        // Проверяем, что файл прочитан полностью.
        if (stream.gcount() != static_cast<std::streamsize>(bytes.size()) || !stream)
            throw std::runtime_error("Не удалось полностью прочитать файл: " + fileName);
    }
    return bytes;
}

void requireNew(const std::string& fileName)
{
    if (fileName.empty() || fileName.find('\0') != std::string::npos)
        throw std::runtime_error("Укажите имя нового файла.");
    const auto path = makePath(fileName);
    std::error_code ec;
    const auto s = std::filesystem::symlink_status(path, ec);
    if (ec && ec != std::errc::no_such_file_or_directory)
        throw std::runtime_error("Не удалось проверить путь " + fileName + ". " + ec.message());
    if (std::filesystem::exists(s))
        throw std::runtime_error("Файл уже существует. Выберите другое имя. " + fileName);
    if (path.has_parent_path() && !std::filesystem::is_directory(path.parent_path()))
        throw std::runtime_error("Нет папки для сохранения. " + fileName);
}

void writeNew(const std::string& fileName, const std::vector<unsigned char>& data)
{
    requireNew(fileName);
    auto target = makePath(fileName);
    auto tmp = temporaryPathFor(target);
    const auto fail = std::runtime_error("Не удалось записать новый файл. Проверьте путь, права и свободное место. " + fileName);
#ifdef _WIN32
    HANDLE fp = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
    if (fp == INVALID_HANDLE_VALUE) throw fail;
    bool ok = true;
    for (std::size_t i = 0; i < data.size();) {
        auto n = static_cast<DWORD>(std::min<std::size_t>(1u << 20, data.size() - i));
        DWORD count = 0;
        if (!WriteFile(fp, data.data() + i, n, &count, nullptr) || count != n) {
            ok = false;
            break;
        }
        i += count;
    }
    if (!FlushFileBuffers(fp)) ok = false;
    if (!CloseHandle(fp)) ok = false;
    if (!ok || !MoveFileExW(tmp.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        throw fail;
    }
#else
    const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) throw fail;
    bool ok = true;
    for (std::size_t i = 0; i < data.size();) {
        const auto n = ::write(fd, data.data() + i, data.size() - i);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { ok = false; break; }
        i += static_cast<std::size_t>(n);
    }
    if (fsync(fd) != 0) ok = false;
    if (close(fd) != 0) ok = false;
    if (ok && ::renameat2(AT_FDCWD, tmp.c_str(), AT_FDCWD, target.c_str(), RENAME_NOREPLACE) == 0)
        return;
    if (ok && (errno == ENOSYS || errno == EOPNOTSUPP || errno == EINVAL))
        ok = (::link(tmp.c_str(), target.c_str()) == 0);
    else ok = false;
    ::unlink(tmp.c_str());
    if (!ok) throw fail;
#endif
}

void writeFile(const std::string &fileName, const std::vector<unsigned char> &data)
{
    // Проверяем, что размер данных допустим для записи.
    if (data.size() > static_cast<std::size_t>(std::numeric_limits<std::streamsize>::max()))
        throw std::runtime_error("Данные слишком велики для записи: " + fileName);

    const auto target = makePath(fileName);
    std::error_code statusError;
    const auto targetStatus = std::filesystem::symlink_status(target, statusError);

    // Не разрешаем заменять каталоги и другие специальные объекты обычным файлом.
    if (!statusError && std::filesystem::exists(targetStatus) &&
        !std::filesystem::is_regular_file(targetStatus))
        throw std::runtime_error("Целевой путь не является обычным файлом: " + fileName);
    if (statusError != std::errc::no_such_file_or_directory && statusError)
        throw std::runtime_error("Не удалось проверить целевой файл " + fileName +
                                 ": " + statusError.message());

    // Сначала записываем данные во временный файл, не затрагивая исходный.
    const auto temporary = temporaryPathFor(target);
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        if (!stream.is_open())
            throw std::runtime_error("Не удалось создать временный файл для записи: " + fileName);

        if (!data.empty())
        {
            stream.write(reinterpret_cast<const char *>(data.data()),
                         static_cast<std::streamsize>(data.size()));
        }
        stream.flush();
        if (!stream)
        {
            stream.close();
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            throw std::runtime_error("Ошибка записи файла: " + fileName);
        }
        stream.close();
        if (!stream)
        {
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            throw std::runtime_error("Ошибка завершения записи файла: " + fileName);
        }
    }

    // После успешной записи заменяем целевой файл временным.
    replaceFile(temporary, target, fileName);
}

bool sameFilePath(const std::string &first, const std::string &second)
{
    if (first.empty() || second.empty())
        return false;

    // Нормализуем пути перед сравнением, чтобы учитывать относительные пути и переходы между каталогами.
    std::error_code firstError;
    std::error_code secondError;
    const auto p1 = std::filesystem::weakly_canonical(makePath(first), firstError);
    const auto p2 = std::filesystem::weakly_canonical(makePath(second), secondError);
    if (firstError || secondError)
        throw std::runtime_error("Не удалось нормализовать пути для безопасного сравнения");

    const bool firstExists = std::filesystem::exists(p1, firstError);
    const bool secondExists = std::filesystem::exists(p2, secondError);
    if (firstError || secondError)
        throw std::runtime_error("Не удалось проверить пути для безопасного сравнения");

    // Для существующих файлов проверяем, не указывают ли пути на один и тот же файл.
    if (firstExists && secondExists)
    {
        std::error_code compareError;
        const bool equivalent = std::filesystem::equivalent(p1, p2, compareError);
        if (compareError)
            throw std::runtime_error("Не удалось сравнить файлы: " + compareError.message());
        if (equivalent)
            return true;
    }

#ifdef _WIN32
    // В Windows сравниваем пути без учёта регистра символов.
    const auto a = p1.native();
    const auto b = p2.native();
    return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL;
#else
    return p1 == p2;
#endif
}
} // namespace fileio
