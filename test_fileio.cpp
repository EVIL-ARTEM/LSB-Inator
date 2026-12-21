#include "fileio.h"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
int failures = 0;
void check(bool condition, const std::string& name)
{
    std::cout << (condition ? "[OK] " : "[FAIL] ") << name << '\n';
    if (!condition) ++failures;
}

std::filesystem::path makeTempDir()
{
    const auto stamp = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    auto path = std::filesystem::temp_directory_path() / ("lsbinator_fileio_" + std::to_string(stamp));
    std::filesystem::create_directories(path);
    return path;
}
}

int main()
{
    const auto dir = makeTempDir();
    try {
        const auto file = dir / "binary.dat";
        const std::vector<unsigned char> sample{0x00, 0x01, 0x7F, 0x80, 0xFF, 0x00};
        fileio::writeFile(file.u8string(), sample);
        check(fileio::readFile(file.u8string()) == sample, "двоичная запись и чтение без потери байтов");
        check(fileio::sameFilePath(file.u8string(), (dir / "." / "binary.dat").u8string()),
              "эквивалентные относительные пути распознаются как один файл");
#ifndef _WIN32
        const auto symlink = dir / "binary-link.dat";
        std::filesystem::create_symlink(file, symlink);
        check(fileio::sameFilePath(file.u8string(), symlink.u8string()),
              "символьная ссылка распознаётся как тот же файл");
        const auto hardlink = dir / "binary-hardlink.dat";
        std::filesystem::create_hard_link(file, hardlink);
        check(fileio::sameFilePath(file.u8string(), hardlink.u8string()),
              "жёсткая ссылка распознаётся как тот же файл");
        const std::string excessivePath = dir.u8string() + "/" + std::string(5000, 'x');
        bool pathErrorVisible = false;
        try { (void)fileio::sameFilePath(excessivePath, file.u8string()); }
        catch (const std::exception&) { pathErrorVisible = true; }
        check(pathErrorVisible, "ошибка файловой системы при сравнении путей не скрывается");
#else
        check(fileio::sameFilePath(file.u8string(), (dir / "BINARY.DAT").u8string()),
              "различие регистра пути не обходит проверку на Windows");
#endif

        const auto unicodeFile = dir / std::filesystem::u8path(u8"тестовый файл — данные.dat");
        fileio::writeFile(unicodeFile.u8string(), sample);
        check(fileio::readFile(unicodeFile.u8string()) == sample,
              "чтение и атомарная запись файла с Unicode-именем");

        const auto emptyFile = dir / "empty.dat";
        fileio::writeFile(emptyFile.u8string(), {});
        check(fileio::readFile(emptyFile.u8string()).empty(), "пустой файл читается как пустой вектор");

        const auto atomicFile = dir / "users.dat";
        fileio::writeFile(atomicFile.u8string(), {1, 2, 3});
        fileio::writeFile(atomicFile.u8string(), {4, 5, 6, 7});
        check(fileio::readFile(atomicFile.u8string()) == std::vector<unsigned char>({4, 5, 6, 7}),
              "атомарная замена существующего файла");

        bool missingFailed = false;
        try { (void)fileio::readFile((dir / "missing.dat").u8string()); }
        catch (const std::exception&) { missingFailed = true; }
        check(missingFailed, "ошибка чтения отсутствующего файла не скрывается");

        bool writeFailed = false;
        try { fileio::writeFile((dir / "missing" / "out.dat").u8string(), sample); }
        catch (const std::exception&) { writeFailed = true; }
        check(writeFailed, "ошибка записи в несуществующий каталог обнаруживается");

        bool directoryFailed = false;
        try { (void)fileio::readFile(dir.u8string()); }
        catch (const std::exception&) { directoryFailed = true; }
        check(directoryFailed, "каталог не принимается за пустой файл");

        const auto protectedDirectory = dir / "protected-target";
        std::filesystem::create_directories(protectedDirectory);
        const auto sentinel = protectedDirectory / "keep.dat";
        fileio::writeFile(sentinel.u8string(), sample);
        bool directoryReplaceFailed = false;
        try {
            fileio::writeFile(protectedDirectory.u8string(), {9, 8, 7});
        } catch (const std::exception&) {
            directoryReplaceFailed = true;
        }
        check(directoryReplaceFailed, "атомарная запись не заменяет каталог обычным файлом");
        check(std::filesystem::is_directory(protectedDirectory), "каталог назначения остаётся на месте после ошибки");
        check(fileio::readFile(sentinel.u8string()) == sample,
              "содержимое каталога назначения сохраняется после неудачной атомарной записи");
        bool temporaryLeft = false;
        for (const auto& entry : std::filesystem::directory_iterator(dir)) {
            const std::string name = entry.path().filename().u8string();
            if (name.rfind("protected-target.tmp.", 0) == 0) {
                temporaryLeft = true;
                break;
            }
        }
        check(!temporaryLeft, "временный файл удаляется после неудачной замены");

#ifndef _WIN32
        if (std::filesystem::exists("/dev/full")) {
            bool deviceWriteFailed = false;
            try { fileio::writeFile("/dev/full", sample); }
            catch (const std::exception&) { deviceWriteFailed = true; }
            check(deviceWriteFailed, "ошибка фактической записи (например, /dev/full) обнаруживается");
        }
#endif
    } catch (const std::exception& e) {
        std::cerr << "Неожиданная ошибка теста: " << e.what() << '\n';
        ++failures;
    }

    std::error_code ignored;
    std::filesystem::remove_all(dir, ignored);
    std::cout << "Итого ошибок: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}
