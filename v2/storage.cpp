#include "storage.h"
#include <cctype>
#include <system_error>
namespace inator {
namespace fs = std::filesystem;
std::string lowerExtension(const std::string& path) {
    std::string ext = fs::u8path(path).extension().u8string();
    for (auto& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
    return ext;
}
std::string suffix(const Bytes& file) {
    return formatOf(file) == Format::PNG ? ".png" : ".jpg";
}
void checkExt(const std::string& path, const std::string& ext) {
    require(lowerExtension(path) == ext, "Укажите расширение " + ext + ".");
}
void requireDifferent(const std::string& a, const std::string& b) {
    require(!fileio::sameFilePath(a, b), "Укажите разные пути для исходных и новых файлов.");
}
void saveImage(const std::string& dest, const Bytes& file) {
    require(formatOfPath(dest) == formatOf(file),
            "Расширение не совпадает с форматом изображения. Нужно " + suffix(file) + ".");
    fileio::writeNew(dest, file);
}
PairPaths pairPaths(std::string prefix) {
    require(!prefix.empty(), "Введите имя пары ключей.");
    if (lowerExtension(prefix) == ".lsk") prefix.resize(prefix.size() - 4);
    require(!prefix.empty(), "Введите имя пары ключей.");
    return {prefix + ".lsk", prefix + ".pub"};
}
void savePair(const std::string& lsk, const std::string& pub, const crypto::Pair& pair) {
    checkExt(lsk, ".lsk");
    checkExt(pub, ".pub");
    requireDifferent(lsk, pub);
    fileio::requireNew(lsk);
    fileio::requireNew(pub);
    fileio::writeNew(lsk, pair.secret);
    try { fileio::writeNew(pub, pair.pub); }
    catch (const std::exception& e) {
        throw std::runtime_error("Закрытый ключ уже сохранён в " + lsk +
            ". Повторно получите открытый ключ командой public. " + e.what());
    }
}
std::string saveBackupFiles(const std::string& dir, const Backup& b) {
    require(!dir.empty(), "Укажите новую папку для восстановления.");
    const auto path = fs::u8path(dir);
    fileio::requireNew(dir);
    std::error_code ec;
    auto temp = path;
    temp += ".part-" + hex(crypto::random(8));
    require(fs::create_directory(temp, ec), "Не удалось создать папку восстановления.");
    const auto orig = (temp / ("original" + suffix(b.original))).u8string();
    const auto marked = (temp / ("sent" + suffix(b.carrier))).u8string();
    const auto message = (temp / "message.txt").u8string();
    try {
        fileio::writeNew(orig, b.original);
        fileio::writeNew(marked, b.carrier);
        fileio::writeNew(message, b.text);
        fileio::requireNew(dir);
        fs::rename(temp, path, ec);
        require(!ec, "Не удалось завершить восстановление в новую папку.");
    } catch (...) {
        // Only the three known files in this operation's new temporary directory.
        for (const auto& p : {orig, marked, message}) fs::remove(fs::u8path(p), ec);
        fs::remove(temp, ec);
        throw;
    }
    return dir;
}
} // namespace inator
