#include "menu.h"
#include "cli.h"
#include <iostream>
#include <stdexcept>
#include <utility>

namespace menu {
namespace {
std::string ask(const std::string& label, bool optional = false) {
    auto s = cli::input(label + ": ", false, optional);
    if (s.size() > 1 && s.front() == '"' && s.back() == '"') s = s.substr(1, s.size() - 2);
    return s;
}
void action(const std::string& choice) {
    cli::Args a;
    if (choice == "1") {
        auto path = ask("Исходное изображение PNG или JPEG");
        auto text = ask("Текстовый файл или знак - для ручного ввода");
        auto output = ask("Новое фото (.png без потерь или .jpg для мессенджера)");
        auto extra = ask("Резерв .lsr или Enter без резерва", true);
        a = {"hide", path, text, output};
        if (!extra.empty()) { a.push_back("--backup"); a.push_back(extra); }
    } else if (choice == "2") {
        a = {"reveal", ask("Полученная картинка"), ask("Новый .txt или знак - для вывода на экран")};
    } else if (choice == "3") {
        a = {"simulate", ask("Фото со встроенным текстом")};
    } else if (choice == "4") {
        a = {"restore", ask("Резерв .lsr"), ask("Новая папка для исходника, отправленной копии и текста")};
    } else if (choice == "5") {
        a = {"keygen", ask("Имя пары ключей без расширения")};
    } else if (choice == "6") {
        a = {"sign", ask("Изображение"), ask("Закрытый ключ .lsk"), ask("Новая подпись .sig")};
    } else if (choice == "7") {
        a = {"verify", ask("Изображение"), ask("Открытый ключ .pub"), ask("Подпись .sig")};
    } else if (choice == "8") {
        a = {"seal", ask("Изображение"), ask("Новый контейнер .lsi")};
        auto key = ask("Закрытый ключ .lsk или Enter без подписи", true);
        if (!key.empty()) a.push_back(key);
    } else if (choice == "9") {
        a = {"open", ask("Контейнер .lsi"), ask("Новое имя фото с исходным расширением")};
        auto key = ask("Открытый ключ .pub или Enter, если подписи нет", true);
        if (!key.empty()) a.push_back(key);
    } else if (choice == "10") {
        a = {"enhance", ask("Фото"), ask("Новая визуальная копия .png")};
        if (ask("Увеличить вдвое? 1 — да, 0 — нет") == "1") a.push_back("--2x");
    } else if (choice == "11") {
        a = {"legacy-reveal", ask("PNG версии 1.1"), ask("Новое имя для сообщения")};
        if (ask("Ключи из файлов? 1 — да, 0 — ввести вручную") == "1") {
            a.push_back(ask("Файл RC4"));
            a.push_back(ask("Файл стегоключа"));
        }
    } else if (choice == "12") {
        a = {"info", ask("Фото")};
        auto text = ask("Файл с текстом или Enter", true);
        if (!text.empty()) a.push_back(text);
    } else if (choice == "13") {
        a = {"backup", ask("Исходник"), ask("Фото со встроенным текстом"), ask("Новый резерв .lsr")};
    } else if (choice == "14") {
        a = {"public", ask("Закрытый ключ .lsk"), ask("Новое имя для открытого ключа .pub")};
    } else { throw std::invalid_argument("Выберите пункт меню от 0 до 14."); }
    (void)cli::run(a);
    std::cout << '\n';
}
}
void start(const std::string& login) {
    std::cout << "Здравствуйте, " << login << "!\n";
    for (;;) {
        std::cout << "\n 1  Спрятать текст              2  Извлечь текст\n"
                     " 3  Проверить пересылку         4  Восстановить из резерва\n"
                     " 5  Создать ключи ГОСТ          6  Подписать изображение\n"
                     " 7  Проверить подпись           8  Зашифровать фото с подписью или без\n"
                     " 9  Расшифровать фото          10  Улучшить визуальную копию\n"
                     "11  Прочесть PNG версии 1.1    12  Проверить вместимость\n"
                     "13  Создать резерв             14  Восстановить открытый ключ\n"
                     " 0  Выход\n";
        auto option = cli::input("Действие: ");
        if (option == "0") return;
        try { action(option); }
        catch (const std::exception& e) {
            std::cerr << "Ошибка. " << e.what() << '\n';
            if (std::cin.eof()) return;
        }
    }
}
} // namespace menu
