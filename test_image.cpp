#include "image.h"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

#ifndef LSB_TEST_SAMPLE
#define LSB_TEST_SAMPLE "original.png"
#endif

int main()
{
    int failures = 0;
    std::filesystem::path output;
    try {
        image::Picture original(LSB_TEST_SAMPLE);
        const bool dimensionsOk = original.width() > 0 && original.height() > 0 &&
                                  original.pixels().size() ==
                                      static_cast<std::size_t>(original.width()) * original.height() * 4;
        std::cout << (dimensionsOk ? "[OK] " : "[FAIL] ") << "размер RGBA соответствует размерам PNG" << '\n';
        if (!dimensionsOk) ++failures;

        const auto stamp = std::chrono::high_resolution_clock::now().time_since_epoch().count();
        output = std::filesystem::temp_directory_path() /
                 ("lsbinator_image_" + std::to_string(stamp) + ".png");
        original.save(output.u8string());
        image::Picture restored(output.u8string());
        const bool roundTrip = restored.width() == original.width() &&
                               restored.height() == original.height() &&
                               restored.pixels() == original.pixels();
        std::cout << (roundTrip ? "[OK] " : "[FAIL] ") << "PNG encode/decode сохраняет пиксели" << '\n';
        if (!roundTrip) ++failures;

    } catch (const std::exception& e) {
        std::cerr << "[FAIL] ошибка PNG: " << e.what() << '\n';
        ++failures;
    }

    if (!output.empty()) {
        std::error_code ignored;
        std::filesystem::remove(output, ignored);
    }
    std::cout << "Итого ошибок: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}
