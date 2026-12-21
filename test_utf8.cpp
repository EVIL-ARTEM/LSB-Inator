#include "utf8.h"

#include <iostream>
#include <string>
#include <vector>

namespace {
int failures = 0;
void check(bool condition, const std::string& name)
{
    std::cout << (condition ? "[OK] " : "[FAIL] ") << name << '\n';
    if (!condition) ++failures;
}
}

int main()
{
    try {
        check(utf8::countCodePoints("ASCII123") == 8, "ASCII: длина в code points");
        check(utf8::countCodePoints("яЯёЁ") == 4, "кириллица не считается отдельными байтами");
        check(utf8::countCodePoints("A😀Я") == 3, "смешанный текст и emoji: корректный UTF-8");
        check(utf8::decode(std::string("\0", 1)) == std::vector<std::uint32_t>{0},
              "NUL является корректным кодовым пунктом UTF-8");
    } catch (const std::exception& error) {
        std::cerr << "[FAIL] корректные последовательности: " << error.what() << '\n';
        ++failures;
    }

    const std::vector<std::string> invalid{
        std::string("\x80", 1),
        std::string("\xBF", 1),
        std::string("\xC0\xAF", 2),
        std::string("\xC1\xBF", 2),
        std::string("\xC2", 1),
        std::string("\xC2\x20", 2),
        std::string("\xE0\x80\xAF", 3),
        std::string("\xE2\x82", 2),
        std::string("\xED\xA0\x80", 3),
        std::string("\xF0\x80\x80\xAF", 4),
        std::string("\xF0\x9F\x92", 3),
        std::string("\xF4\x90\x80\x80", 4),
        std::string("\xF5\x80\x80\x80", 4),
        std::string("\xF8\x88\x80\x80\x80", 5),
        std::string("\xFE", 1),
        std::string("\xFF", 1)
    };
    for (std::size_t i = 0; i < invalid.size(); ++i) {
        bool rejected = false;
        try { (void)utf8::decode(invalid[i]); }
        catch (const std::invalid_argument&) { rejected = true; }
        check(rejected, "некорректная UTF-8 последовательность №" + std::to_string(i + 1));
    }

    std::cout << "Итого ошибок: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}
