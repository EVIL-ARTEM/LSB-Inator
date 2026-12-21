#include "lsb.h"

#include <iostream>
#include <limits>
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
}

int main()
{
    std::vector<unsigned char> pixels(128 * 128 * 4, 0x80);
    const std::string keyText = "StegoKey-2026";
    const std::vector<unsigned char> key(keyText.begin(), keyText.end());
    const std::vector<unsigned char> message{0x00, 0x41, 0x42, 0xFF, 0x10, 0x00, 0x7F};

    try {
        auto encodedPixels = pixels;
        lsb::embed(encodedPixels, message, key);
        check(lsb::extract(encodedPixels, key) == message, "встраивание и извлечение двоичного сообщения");
        bool alphaUnchanged = true;
        for (std::size_t i = 3; i < pixels.size(); i += 4) {
            if (encodedPixels[i] != pixels[i]) {
                alphaUnchanged = false;
                break;
            }
        }
        check(alphaUnchanged, "альфа-канал PNG не изменяется при встраивании");
    } catch (const std::exception& e) {
        std::cerr << "[FAIL] round-trip: " << e.what() << '\n';
        ++failures;
    }

    bool blankRejected = false;
    try { (void)lsb::extract(pixels, key); } //игнорируем возвращаемый результат
    catch (const std::exception&) { blankRejected = true; }
    check(blankRejected, "извлечение из изображения без сообщения отклоняется");

    bool wrongKeyRejected = false;
    try {
        auto encodedPixels = pixels;
        lsb::embed(encodedPixels, message, key);
        const std::string wrongKeyText = "WrongKey-2026";
        const std::vector<unsigned char> wrongKey(wrongKeyText.begin(), wrongKeyText.end());
        (void)lsb::extract(encodedPixels, wrongKey);
    } catch (const std::exception&) {
        wrongKeyRejected = true;
    }
    check(wrongKeyRejected, "извлечение с тестовым неверным ключом отклоняется");

    bool emptyMessageRejected = false;
    try { auto copy = pixels; lsb::embed(copy, {}, key); }
    catch (const std::invalid_argument&) { emptyMessageRejected = true; }
    check(emptyMessageRejected, "пустое сообщение не встраивается");

    bool emptyKeyRejected = false;
    try { auto copy = pixels; lsb::embed(copy, message, {}); }
    catch (const std::invalid_argument&) { emptyKeyRejected = true; }
    check(emptyKeyRejected, "пустой стегоключ отклоняется");

    bool malformedPixelsRejected = false;
    try { (void)lsb::extract({1, 2, 3}, key); }
    catch (const std::invalid_argument&) { malformedPixelsRejected = true; }
    check(malformedPixelsRejected, "массив не кратный RGBA отклоняется");
    check(lsb::capacity(127) == 0, "ёмкость некорректного RGBA-массива равна нулю");
    check(lsb::capacity(24) == 0, "ёмкость изображения, в которое не помещается заголовок, равна нулю");
    check(lsb::capacity(72) == 0, "ёмкость изображения без места для полезного байта равна нулю");
    check(lsb::capacity(76) == 1, "на минимальной границе доступен ровно один байт сообщения");
    const std::size_t alignedMax = std::numeric_limits<std::size_t>::max() & ~std::size_t(3);
    check(lsb::capacity(alignedMax) == ((alignedMax / 4 * 3) / 8 - 6),
          "расчёт ёмкости не переполняется на максимально допустимом размере RGBA");

    bool tooSmallRejected = false;
    try { (void)lsb::extract(std::vector<unsigned char>(24, 0), key); }
    catch (const std::runtime_error&) { tooSmallRejected = true; }
    check(tooSmallRejected, "извлечение из изображения меньше заголовка отклоняется");

    bool invalidEmbedRejected = false;
    try { auto copy = std::vector<unsigned char>{1, 2, 3}; lsb::embed(copy, message, key); }
    catch (const std::invalid_argument&) { invalidEmbedRejected = true; }
    check(invalidEmbedRejected, "встраивание в массив, не соответствующий RGBA, отклоняется");

    bool corruptedPayloadRejected = false;
    try {
        auto encodedPixels = pixels;
        lsb::embed(encodedPixels, message, key);
        // Инвертируем младшие биты всех RGB-каналов: заголовок и данные
        // гарантированно перестают соответствовать исходному сообщению.
        for (std::size_t i = 0; i < encodedPixels.size(); i += 4) {
            encodedPixels[i] ^= 1;
            encodedPixels[i + 1] ^= 1;
            encodedPixels[i + 2] ^= 1;
        }
        (void)lsb::extract(encodedPixels, key);
    } catch (const std::exception&) {
        corruptedPayloadRejected = true;
    }
    check(corruptedPayloadRejected, "повреждение встроенных данных обнаруживается");

    bool tooLargeRejected = false;
    try { auto copy = pixels; lsb::embed(copy, std::vector<unsigned char>(lsb::capacity(copy.size()) + 1, 1), key); }
    catch (const std::runtime_error&) { tooLargeRejected = true; }
    check(tooLargeRejected, "сообщение больше ёмкости изображения отклоняется");

    std::cout << "Итого ошибок: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}
