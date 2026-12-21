#include "cli.h"
#include "v2/storage.h"
#include "v2/quality.h"
#include "utf8.h"
#include <algorithm>
#include <iostream>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

namespace cli {
using namespace inator;
namespace {
#ifdef _WIN32
std::string utf8Text(const std::wstring& s) {
    if (s.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s.data(), int(s.size()),
                                         nullptr, 0, nullptr, nullptr);
    require(size > 0, "Некорректные символы Windows.");
    std::string out(size, 0);
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s.data(), int(s.size()), out.data(), size, nullptr, nullptr);
    return out;
}
#endif
unsigned number(const std::string& s, unsigned limit) {
    require(!s.empty() && s.size() < 8 && s.find_first_not_of("0123456789") == std::string::npos,
            "Ожидалось положительное целое число.");
    auto n = std::stoul(s);
    require(n > 0 && n <= limit, "Значение вне диапазона.");
    return unsigned(n);
}
void usage(bool ok) {
    if (!ok) throw std::runtime_error("Неверные параметры. Запустите LSB-Inator-CLI --help.");
}
Bytes imageFile(const std::string& path) { return fileio::readFile(path, maxFile); }
Bytes smallFile(const std::string& path) { return fileio::readFile(path, 4096); }
Bytes password(const std::string& label = "Пароль") {
    auto s = input(label + ": ", true);
    auto p = bytes(s);
    eraseBytes(s.data(), s.size());
    checkPassword(p);
    return p;
}
std::string keyId(const Bytes& pub) { return crypto::fingerprint(pub); }
void report(const Carrier& result) {
    std::cout << "Сообщение встроено и проверено. Исходный размер " << result.originalSize
              << " байт, после упаковки " << result.storedSize << " байт.";
    if (result.grid) std::cout << " Сетка " << result.grid << ", повторов " << result.repeats << ".";
    std::cout << '\n';
}
void saveResult(const std::string& path, const Reading& reading) {
    if (path == "-") {
        const auto text = str(reading.data);
        (void)utf8::countCodePoints(text);
        for (unsigned char c : text)
            require(c == '\n' || c == '\r' || c == '\t' || (c >= 32 && c != 127),
                    "Есть управляющие символы. Сохраните сообщение в файл.");
        std::cout << text;
        return;
    }
    fileio::writeNew(path, reading.data);
    std::cout << "Извлечено " << reading.data.size() << " байт. ";
    if (reading.repeats) {
        std::cout << "Режим " << (reading.mode == Mode::Messenger ? "«Мессенджер»" : "«PNG без потерь»")
                  << ". Исправлено байтов RS " << reading.corrected << ". Целостность подтверждена.";
    } else std::cout << "Формат 1.1 без криптографической проверки целостности.";
    std::cout << '\n';
}
}

Args arguments(int argc, char** argv) {
    Args args;
#ifdef _WIN32
    (void)argc; (void)argv;
    int n = 0;
    auto w = CommandLineToArgvW(GetCommandLineW(), &n);
    require(w != nullptr, "Ошибка чтения аргументов.");
    for (int i = 1; i < n; ++i) args.push_back(utf8Text(w[i]));
    LocalFree(w);
#else
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
#endif
    return args;
}

std::string input(const std::string& prompt, bool secret, bool optional) {
    std::cerr << prompt << std::flush;
    std::string line;
#ifdef _WIN32
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(in, &mode)) {
        if (secret) require(SetConsoleMode(in, mode & ~ENABLE_ECHO_INPUT) != 0,
                            "Невозможно скрыть ввод пароля.");
        wchar_t buf[4097]{};
        DWORD got = 0;
        auto ok = ReadConsoleW(in, buf, 4096, &got, nullptr);
        if (secret) { SetConsoleMode(in, mode); std::cerr << '\n'; }
        require(ok && got > 0, "Ввод прерван.");
        require(got < 4096, "Введённая строка слишком длинная.");
        line = utf8Text(std::wstring(buf, got));
        eraseBytes(buf, sizeof buf);
    } else {
        require(bool(std::getline(std::cin, line)), "Ввод прерван.");
    }
#else
    termios original{};
    const bool tty = secret && isatty(STDIN_FILENO);
    if (tty) {
        require(tcgetattr(STDIN_FILENO, &original) == 0, "Невозможно прочитать параметры терминала.");
        auto hidden = original;
        hidden.c_lflag &= ~ECHO;
        require(tcsetattr(STDIN_FILENO, TCSANOW, &hidden) == 0, "Невозможно скрыть ввод пароля.");
    }
    auto ok = bool(std::getline(std::cin, line));
    if (tty) { tcsetattr(STDIN_FILENO, TCSANOW, &original); std::cerr << '\n'; }
    require(ok, "Ввод прерван.");
#endif
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
    require(optional || !line.empty(), "Пустой ввод.");
    return line;
}

void help() {
    std::cout << R"(LSB-Inator 2.0.0 | Linux и Windows
Без аргументов открывается меню с входом в локальную учётную запись.
Каждую команду ниже можно выполнить отдельно. Пароли запрашиваются
через стандартный ввод и не передаются в аргументах процесса.

  info ФОТО [ТЕКСТ.txt]
  hide ФОТО ТЕКСТ.txt ВЫХОД.png|jpg [--messenger] [--backup РЕЗЕРВ.lsr]
  reveal ФОТО РЕЗУЛЬТАТ.txt
  simulate ФОТО [ДЛИННАЯ_СТОРОНА КАЧЕСТВО_JPEG]
  backup ОРИГИНАЛ ФОТО_С_ТЕКСТОМ РЕЗЕРВ.lsr
  restore РЕЗЕРВ.lsr НОВАЯ_ПАПКА
  enhance ФОТО КОПИЯ.png [--2x]
  keygen ИМЯ_ПАРЫ
  public ЗАКРЫТЫЙ.lsk НОВЫЙ.pub
  sign ФОТО ЗАКРЫТЫЙ.lsk ПОДПИСЬ.sig
  verify ФОТО ОТКРЫТЫЙ.pub ПОДПИСЬ.sig
  seal ФОТО КОНТЕЙНЕР.lsi [ЗАКРЫТЫЙ.lsk]
  open КОНТЕЙНЕР.lsi ФОТО [ОТКРЫТЫЙ.pub]
  legacy-reveal СТАРЫЙ.png РЕЗУЛЬТАТ.txt [RC4.key СТЕГО.key]
  selftest

JPEG на выходе включает режим «Мессенджер» автоматически.
Для PNG без потерь передавайте изображение документом. Параметр
--messenger разрешает устойчивое встраивание и в PNG.
Вместо ТЕКСТ.txt у hide можно указать - для ввода одной строки.
Для reveal знак - отправляет текст в stdout. У seal с подписью сначала
введите пароль контейнера, затем отдельный пароль закрытого ключа.
Команды 2.0 записывают только новые файлы.
)";
}

int run(const Args& a) {
    usage(!a.empty());
    const auto& cmd = a.front();
    const auto n = a.size();
    if (cmd == "--help" || cmd == "-h" || cmd == "help") { help(); return 0; }
    if (cmd == "--version") { std::cout << "LSB-Inator 2.0.0\n"; return 0; }
    if (cmd == "selftest") {
        crypto::selftest();
        std::cout << "Кузнечик, CTR и HMAC-Стрибог-256. Контрольные примеры пройдены.\n";
        return 0;
    }
    if (cmd == "info") {
        usage(n == 2 || n == 3);
        auto source = imageFile(a[1]);
        auto img = Raster::read(source);
        const auto png = capacity(img.w, img.h, Mode::Lossless);
        const auto msg = capacity(img.w, img.h, Mode::Messenger);
        std::cout << img.w << " × " << img.h << ", " << (formatOf(source) == Format::PNG ? "PNG" : "JPEG")
                  << ". Вместимость после упаковки в байтах. PNG " << png << ", Мессенджер " << msg << ".\n";
        if (n == 3) {
            const auto text = fileio::readFile(a[2], maxText);
            const auto size = pack(text).payload.size() - 5;
            std::cout << "До упаковки " << text.size() << ", после " << size << ". PNG "
                      << (size <= png ? "подходит" : "мал") << ", Мессенджер "
                      << (size <= msg ? "подходит" : "мал") << ".\n";
        }
    } else if (cmd == "hide") {
        usage(n >= 4);
        auto format = formatOfPath(a[3]);
        bool robust = format == Format::JPEG;
        std::string reserve;
        for (std::size_t i = 4; i < n; ++i) {
            if (a[i] == "--messenger") robust = true;
            else if (a[i] == "--backup" && i + 1 < n && reserve.empty()) reserve = a[++i];
            else usage(false);
        }
        fileio::requireNew(a[3]);
        if (!reserve.empty()) {
            checkExt(reserve, ".lsr");
            requireDifferent(a[3], reserve);
            fileio::requireNew(reserve);
        }
        auto source = imageFile(a[1]);
        auto data = a[2] == "-" ? bytes(input("Текст: ")) : fileio::readFile(a[2], maxText);
        auto pass = password(); Wipe clear{pass};
        auto result = hide(source, data, pass, robust ? Mode::Messenger : Mode::Lossless, format);
        if (!reserve.empty()) fileio::writeNew(reserve, backup(source, result.file, pass));
        saveImage(a[3], result.file);
        report(result);
    } else if (cmd == "reveal" || cmd == "extract") {
        usage(n == 3);
        if (a[2] != "-") fileio::requireNew(a[2]);
        auto pass = password(); Wipe clear{pass};
        saveResult(a[2], reveal(imageFile(a[1]), pass));
    } else if (cmd == "legacy-reveal") {
        usage(n == 3 || n == 5);
        auto k1 = n == 5 ? fileio::readFile(a[3], MiB) : bytes(input("Ключ RC4: ", true));
        Wipe wipe1{k1};
        auto k2 = n == 5 ? fileio::readFile(a[4], MiB) : bytes(input("Стегоключ: ", true));
        Wipe wipe2{k2};
        saveResult(a[2], revealLegacy(imageFile(a[1]), k1, k2));
    } else if (cmd == "simulate") {
        usage(n == 2 || n == 4);
        std::vector<std::pair<unsigned, unsigned>> profiles{{1600,85}, {1280,75}, {960,65}, {640,60}};
        if (n == 4) profiles = {{number(a[2], 65535), number(a[3], 100)}};
        auto pass = password(); Wipe clear{pass};
        auto checks = simulate(imageFile(a[1]), pass, profiles);
        bool all = true;
        for (auto& c : checks) {
            std::cout << c.w << " × " << c.h << " JPEG Q" << c.quality << ", " << c.size << " байт. "
                      << (c.success ? "Текст совпал. Исправлено байтов RS " + std::to_string(c.corrected) :
                                     "Восстановить не удалось.") << '\n';
            all &= c.success;
        }
        return all ? 0 : 3;
    } else if (cmd == "backup") {
        usage(n == 4);
        checkExt(a[3], ".lsr");
        fileio::requireNew(a[3]);
        auto pass = password(); Wipe clear{pass};
        fileio::writeNew(a[3], backup(imageFile(a[1]), imageFile(a[2]), pass));
        std::cout << "Резерв сохранён. Перешлите его как документ или храните отдельно.\n";
    } else if (cmd == "restore") {
        usage(n == 3);
        fileio::requireNew(a[2]);
        auto pass = password(); Wipe clear{pass};
        auto result = restore(fileio::readFile(a[1], 2 * maxFile + 64), pass);
        saveBackupFiles(a[2], result);
        std::cout << "Восстановлены исходник, отправленная копия и сообщение в " << a[2] << ".\n";
    } else if (cmd == "enhance") {
        usage(n == 3 || (n == 4 && a[3] == "--2x"));
        checkExt(a[2], ".png");
        fileio::requireNew(a[2]);
        saveImage(a[2], improve(Raster::read(imageFile(a[1])), n == 4 ? 2 : 1).png());
        std::cout << "Визуальная копия создана. Извлекайте текст из необработанного фото.\n";
    } else if (cmd == "keygen" || cmd == "public") {
        usage(cmd == "keygen" ? n == 2 : n == 3);
        auto pass = password("Пароль закрытого ключа"); Wipe clear{pass};
        Bytes pub;
        if (cmd == "keygen") {
            auto paths = pairPaths(a[1]);
            auto keys = crypto::generate(pass);
            savePair(paths.secret, paths.pub, keys);
            pub = keys.pub;
            std::cout << "Созданы " << paths.secret << " и " << paths.pub << ". Не передавайте .lsk.\n";
        } else {
            checkExt(a[2], ".pub");
            pub = crypto::publicKey(smallFile(a[1]), pass);
            fileio::writeNew(a[2], pub);
        }
        std::cout << "Отпечаток открытого ключа " << keyId(pub) << '\n';
    } else if (cmd == "sign" || cmd == "verify") {
        usage(n == 4);
        auto data = imageFile(a[1]);
        (void)Raster::read(data);
        auto key = smallFile(a[2]);
        if (cmd == "sign") {
            checkExt(a[3], ".sig");
            fileio::requireNew(a[3]);
            auto pass = password("Пароль закрытого ключа"); Wipe clear{pass};
            auto sig = crypto::sign(data, key, pass);
            fileio::writeNew(a[3], sig);
            std::cout << "Подпись ГОСТ Р 34.10-2012 создана и проверена.\n";
        } else {
            require(crypto::verify(data, smallFile(a[3]), key),
                    "Подпись не подтверждена. Проверьте открытый ключ и точный файл.");
            std::cout << "Подпись верна. Отпечаток открытого ключа " << keyId(key) << '\n';
        }
    } else if (cmd == "seal" || cmd == "open") {
        usage(n == 3 || n == 4);
        fileio::requireNew(a[2]);
        auto key = n == 4 ? smallFile(a[3]) : Bytes{};
        if (n == 4) require(!key.empty(), "Файл ключа пуст.");
        auto pass = password("Пароль контейнера"); Wipe clear{pass};
        if (cmd == "seal") {
            checkExt(a[2], ".lsi");
            auto signPass = n == 4 ? password("Пароль закрытого ключа") : Bytes{};
            Wipe clearKey{signPass};
            auto box = encryptImage(imageFile(a[1]), pass, key, signPass);
            fileio::writeNew(a[2], box);
            std::cout << (n == 4 ? "Изображение подписано и зашифровано.\n" : "Изображение зашифровано.\n");
        } else {
            auto original = decryptImage(fileio::readFile(a[1], maxFile + 124), pass, key);
            saveImage(a[2], original);
            std::cout << "Исходник восстановлен. " << (n == 4 ? "Подпись верна.\n" : "Без подписи.\n");
        }
    } else usage(false);
    return 0;
}
} // namespace cli
