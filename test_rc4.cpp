#include "rc4.h"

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
std::vector<unsigned char> bytes(const std::string& value)
{
    return std::vector<unsigned char>(value.begin(), value.end());
}
void vectorTest(const std::string& key, const std::string& plain,
                const std::vector<unsigned char>& expected, const std::string& name)
{
    try {
        check(rc4::crypt(bytes(plain), bytes(key)) == expected, name);
    } catch (const std::exception&) {
        check(false, name);
    }
}
}

int main()
{
    vectorTest("Key", "Plaintext",
               {0xBB, 0xF3, 0x16, 0xE8, 0xD9, 0x40, 0xAF, 0x0A, 0xD3},
               "RC4: Key / Plaintext");
    vectorTest("Wiki", "pedia", {0x10, 0x21, 0xBF, 0x04, 0x20},
               "RC4: Wiki / pedia");
    vectorTest("Secret", "Attack at dawn",
               {0x45, 0xA0, 0x1F, 0x64, 0x5F, 0xC3, 0x5B, 0x38, 0x35, 0x52, 0x54, 0x4B, 0x9B, 0xF5},
               "RC4: Secret / Attack at dawn");
    vectorTest(std::string("\x01\x02\x03\x04\x05", 5), std::string(16, '\0'),
               {0xB2, 0x39, 0x63, 0x05, 0xF0, 0x3D, 0xC0, 0x27,
                0xCC, 0xC3, 0x52, 0x4A, 0x0A, 0x11, 0x18, 0xA8},
               "RFC 6229: 40-bit key, offset 0");

    const auto encrypted = rc4::crypt(bytes("Plaintext"), bytes("Key"));
    check(rc4::crypt(encrypted, bytes("Key")) == bytes("Plaintext"),
          "шифрование и обратное преобразование");

    bool emptyKeyRejected = false;
    try { (void)rc4::crypt(bytes("data"), {}); }
    catch (const std::invalid_argument&) { emptyKeyRejected = true; }
    check(emptyKeyRejected, "пустой ключ отклоняется");

    check(rc4::generateKey(32).size() == 32, "генерация ключа заданной длины");
    bool zeroLengthRejected = false;
    try { (void)rc4::generateKey(0); }
    catch (const std::invalid_argument&) { zeroLengthRejected = true; }
    check(zeroLengthRejected, "генерация ключа нулевой длины отклоняется");

    std::cout << "Итого ошибок: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}
