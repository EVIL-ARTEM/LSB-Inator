#ifdef _WIN32
#include <windows.h>
#endif
#include "auth.h"
#include "menu.h"
#include "cli.h"
#include "v2/crypto.h"
#include <iostream>
#include <stdexcept>

int main(int argc, char** argv) {
#ifdef _WIN32
    struct ConsoleCP {
        UINT input = GetConsoleCP(), output = GetConsoleOutputCP();
        ConsoleCP() { SetConsoleOutputCP(CP_UTF8); SetConsoleCP(CP_UTF8); }
        ~ConsoleCP() {
            if (input) SetConsoleCP(input);
            if (output) SetConsoleOutputCP(output);
        }
    } cp;
#endif
    try {
        const auto args = cli::arguments(argc, argv);
        if (!args.empty()) return cli::run(args);
        std::cout << "LSB-Inator 2.0  •  PNG, JPEG, ГОСТ\n"
                     "Мерзликин А. Е., АБс-524  •  НГТУ, кафедра ЗИ, 2026\n"
                     "Список отдельных команд доступен по --help.\n";
        for (unsigned attempts = 0; attempts < 3;) {
            auto choice = cli::input("\n1 — вход, 2 — регистрация, 0 — выход: ");
            if (choice == "0") return 0;
            if (choice != "1" && choice != "2") continue;
            auto user = cli::input("Логин: ");
            auto pass = cli::input("Пароль учётной записи: ", true);
            bool success = false;
            try {
                if (choice == "2") {
                    auth::registerUser(user, pass);
                    std::cout << "Запись создана. Теперь войдите.\n";
                } else {
                    success = auth::login(user, pass);
                    if (!success) std::cerr << "Неверный логин или пароль. Осталось попыток " << 3 - ++attempts << ".\n";
                }
            } catch (const std::exception& e) { std::cerr << e.what() << '\n'; }
            inator::eraseBytes(pass.data(), pass.size());
            if (success) { menu::start(user); return 0; }
        }
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "Ошибка. " << e.what() << '\n';
        return 1;
    }
}
