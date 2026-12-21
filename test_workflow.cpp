#include "auth.h"
#include "fileio.h"
#include "image.h"
#include "lsb.h"
#include "rc4.h"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#ifndef LSB_TEST_SAMPLE
#define LSB_TEST_SAMPLE "original.png"
#endif

namespace {
int failures = 0;

void check(bool condition, const std::string& name)
{
    std::cout << (condition ? "[OK] " : "[FAIL] ") << name << '\n';
    if (!condition) {
        ++failures;
    }
}
}

int main()
{
    const auto stamp = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    const auto temp = std::filesystem::temp_directory_path() /
                      ("lsbinator_workflow_" + std::to_string(stamp));
    const auto oldDirectory = std::filesystem::current_path();

    try {
        const auto originalBytes = fileio::readFile(LSB_TEST_SAMPLE);
        std::filesystem::create_directories(temp);
        std::filesystem::current_path(temp);

        fileio::writeFile("original.png", originalBytes);
        const auto originalBefore = fileio::readFile("original.png");

        auth::registerUser("WorkflowUser1", "WorkflowPass1");
        check(auth::login("WorkflowUser1", "WorkflowPass1"),
              "сквозной сценарий: регистрация и авторизация");

        const std::vector<unsigned char> message{
            0x00, 0x41, 0x42, 0xFF, 0x10, 0x00, 0x7F, 0xC3, 0xA9
        };
        const std::vector<unsigned char> rc4Key{
            'R','C','4','-','W','o','r','k','f','l','o','w','-','2','6'
        };
        const std::vector<unsigned char> stegoKey{
            'S','t','e','g','o','-','W','o','r','k','f','l','o','w','-','2','6'
        };

        image::Picture source("original.png");
        const std::size_t rawCapacity = lsb::capacity(source.pixels().size());
        check(rawCapacity == 11994 && rawCapacity - 4 == 11990,
              "расчёт пользовательской ёмкости учитывает заголовок LSB и метку STG1");

        std::vector<unsigned char> marked{'S', 'T', 'G', '1'};
        marked.insert(marked.end(), message.begin(), message.end());
        const auto encrypted = rc4::crypt(marked, rc4Key);
        lsb::embed(source.pixels(), encrypted, stegoKey);

        check(fileio::sameFilePath("original.png", "./original.png"),
              "защита распознаёт эквивалентный путь к исходному PNG");
        source.save("stego.png");
        check(fileio::readFile("original.png") == originalBefore,
              "исходное PNG не изменено после создания стегокопии");

        image::Picture encoded("stego.png");
        const auto extracted = lsb::extract(encoded.pixels(), stegoKey);
        const auto decrypted = rc4::crypt(extracted, rc4Key);
        const bool markerOk = decrypted.size() >= 4 &&
                              decrypted[0] == 'S' && decrypted[1] == 'T' &&
                              decrypted[2] == 'G' && decrypted[3] == '1';
        check(markerOk, "после извлечения подтверждается служебная метка STG1");
        const std::vector<unsigned char> restored(
            decrypted.begin() + (markerOk ? 4 : 0), decrypted.end());
        check(markerOk && restored == message,
              "сквозной сценарий RC4 + LSB восстанавливает исходные байты сообщения");
    } catch (const std::exception& error) {
        std::cerr << "[FAIL] непредвиденная ошибка сквозного теста: " << error.what() << '\n';
        ++failures;
    }

    std::error_code ignored;
    std::filesystem::current_path(oldDirectory, ignored);
    std::filesystem::remove_all(temp, ignored);
    std::cout << "Итого ошибок: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}
