#include "auth.h"
#include "fileio.h"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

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
    const auto stamp = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    const auto temp = std::filesystem::temp_directory_path() / ("lsbinator_auth_" + std::to_string(stamp));
    std::filesystem::create_directories(temp);
    const auto oldDirectory = std::filesystem::current_path();

    try {
        std::filesystem::current_path(temp);
        check(!auth::login("Artem123", "password1"), "отсутствующий users.dat означает отсутствие пользователей");

        auth::registerUser("Artem123", "password1");
        check(auth::login("Artem123", "password1"), "вход с правильным паролем");
        check(!auth::login("Artem123", "wrongpass1"), "неверный пароль отклоняется");
        check(!auth::login("Unknown1", "password1"), "неизвестный логин отклоняется");

        bool duplicateRejected = false;
        try { auth::registerUser("Artem123", "password2"); }
        catch (const std::runtime_error&) { duplicateRejected = true; }
        check(duplicateRejected, "повторная регистрация логина отклоняется");

        bool shortUnicodeRejected = false;
        try { auth::registerUser("Unicode1", "яяяя1"); }
        catch (const std::invalid_argument&) { shortUnicodeRejected = true; }
        check(shortUnicodeRejected, "длина пароля считается по Unicode-символам, а не по байтам UTF-8");

        bool invalidUtf8Rejected = false;
        try { auth::registerUser("Unicode3", std::string("\xC3", 1) + "1234567"); }
        catch (const std::invalid_argument&) { invalidUtf8Rejected = true; }
        check(invalidUtf8Rejected, "некорректная UTF-8-последовательность отклоняется");

        const std::vector<std::string> malformedUtf8{
            std::string("\xC0\xAF", 2),             // overlong encoding
            std::string("\xED\xA0\x80", 3),       // UTF-16 surrogate
            std::string("\xF4\x90\x80\x80", 4), // above U+10FFFF
            std::string("\x80", 1)                  // isolated continuation byte
        };
        bool malformedVariantsRejected = true;
        for (std::size_t i = 0; i < malformedUtf8.size(); ++i) {
            try {
                auth::registerUser("BadUtf8" + std::to_string(i), malformedUtf8[i] + "12345678");
                malformedVariantsRejected = false;
            } catch (const std::invalid_argument&) {
                // Expected: malformed UTF-8 must not pass password validation.
            }
        }
        check(malformedVariantsRejected, "отклоняются overlong, surrogate, out-of-range и одиночные continuation UTF-8-байты");

        const std::vector<std::string> truncatedUtf8{
            std::string("\xC2", 1),
            std::string("\xE2\x82", 2),
            std::string("\xF0\x9F\x92", 3)
        };
        bool truncatedVariantsRejected = true;
        for (std::size_t i = 0; i < truncatedUtf8.size(); ++i) {
            try {
                auth::registerUser("Truncated" + std::to_string(i), truncatedUtf8[i] + "12345678");
                truncatedVariantsRejected = false;
            } catch (const std::invalid_argument&) {
                // Expected: an incomplete final UTF-8 code point must be rejected.
            }
        }
        check(truncatedVariantsRejected, "отклоняются незавершённые UTF-8-последовательности в конце строки");

        auth::registerUser("Unicode2", "яяяяяяя1");
        check(auth::login("Unicode2", "яяяяяяя1"), "пароль из восьми Unicode-символов принимается");

        auth::registerUser("UnicodeCJK", "密码密码密码密码1");
        check(auth::login("UnicodeCJK", "密码密码密码密码1"),
              "буквы CJK распознаются по категории Unicode, а не по байтам");

        bool emojiOnlyRejected = false;
        try { auth::registerUser("EmojiOnly", "😀😀😀😀😀😀1"); }
        catch (const std::invalid_argument&) { emojiOnlyRejected = true; }
        check(emojiOnlyRejected, "emoji и цифра не заменяют обязательную букву в пароле");

        bool punctuationOnlyRejected = false;
        try { auth::registerUser("Punctuation", "!!!!!!!1"); }
        catch (const std::invalid_argument&) { punctuationOnlyRejected = true; }
        check(punctuationOnlyRejected, "знаки пунктуации и цифра не заменяют букву");

        const auto validRecords = fileio::readFile("users.dat");
        auto duplicateRecords = validRecords;
        duplicateRecords.insert(duplicateRecords.end(), validRecords.begin(), validRecords.end());
        fileio::writeFile("users.dat", duplicateRecords);
        bool duplicateRecordsRejected = false;
        try { (void)auth::login("Artem123", "password1"); }
        catch (const std::runtime_error&) { duplicateRecordsRejected = true; }
        check(duplicateRecordsRejected, "повторяющиеся записи в users.dat отклоняются");

        fileio::writeFile("users.dat", {});
        bool emptyFileRejected = false;
        try { (void)auth::login("Artem123", "password1"); }
        catch (const std::runtime_error&) { emptyFileRejected = true; }
        check(emptyFileRejected, "существующий пустой users.dat считается повреждённым");

        fileio::writeFile("users.dat", {1, static_cast<unsigned char>('x')});
        bool corruptRejected = false;
        try { (void)auth::login("Artem123", "password1"); }
        catch (const std::runtime_error&) { corruptRejected = true; }
        check(corruptRejected, "повреждённый users.dat не маскируется под пустую базу");

        fileio::writeFile("users.dat", {1, 0xFF, 0, 0, 0, 0, 0, 0, 0, 0});
        bool invalidLoginRejected = false;
        try { (void)auth::login("x", "password1"); }
        catch (const std::runtime_error&) { invalidLoginRejected = true; }
        check(invalidLoginRejected, "некорректный логин в users.dat отклоняется");

        fileio::writeFile("users.dat", {0, 0, 0, 0, 0, 0, 0, 0, 0});
        bool zeroLengthLoginRejected = false;
        try { (void)auth::login("x", "password1"); }
        catch (const std::runtime_error&) { zeroLengthLoginRejected = true; }
        check(zeroLengthLoginRejected, "запись users.dat с нулевой длиной логина отклоняется");
    } catch (const std::exception& e) {
        std::cerr << "Неожиданная ошибка теста: " << e.what() << '\n';
        ++failures;
    }

    std::filesystem::current_path(oldDirectory);
    std::error_code ignored;
    std::filesystem::remove_all(temp, ignored);
    std::cout << "Итого ошибок: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}
