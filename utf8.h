#pragma once

#include "unicode_letters.h"
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>
#include <cstdint>
#include <unordered_map>

namespace utf8 {

// Декодирует строгий UTF-8: запрещены overlong, surrogate, значения выше U+10FFFF,
// одиночные continuation-байты и незавершённые последовательности.
inline std::vector<std::uint32_t> decode(const std::string& value)
{
    std::vector<std::uint32_t> result;
    result.reserve(value.size());
    for (std::size_t i = 0; i < value.size();) {
        const auto first = static_cast<unsigned char>(value[i]);
        std::size_t length = 0;
        std::uint32_t codePoint = 0;

        if (first <= 0x7F) {
            length = 1;
            codePoint = first;
        } else if ((first & 0xE0) == 0xC0) {
            length = 2;
            codePoint = first & 0x1F;
        } else if ((first & 0xF0) == 0xE0) {
            length = 3;
            codePoint = first & 0x0F;
        } else if ((first & 0xF8) == 0xF0) {
            length = 4;
            codePoint = first & 0x07;
        } else {
            throw std::invalid_argument("Строка должна быть корректным текстом UTF-8");
        }

        if (length > 1 && (first == 0xC0 || first == 0xC1 || first > 0xF4)) {
            throw std::invalid_argument("Строка должна быть корректным текстом UTF-8");
        }
        if (i + length > value.size()) {
            throw std::invalid_argument("Строка должна быть корректным текстом UTF-8");
        }
        for (std::size_t j = 1; j < length; ++j) {
            const auto continuation = static_cast<unsigned char>(value[i + j]);
            if ((continuation & 0xC0) != 0x80) {
                throw std::invalid_argument("Строка должна быть корректным текстом UTF-8");
            }
            codePoint = (codePoint << 6) | (continuation & 0x3F);
        }

        const bool overlong = (length == 2 && codePoint < 0x80) ||
                              (length == 3 && codePoint < 0x800) ||
                              (length == 4 && codePoint < 0x10000);
        const bool invalidScalar = codePoint > 0x10FFFF ||
                                   (codePoint >= 0xD800 && codePoint <= 0xDFFF);
        if (overlong || invalidScalar) {
            throw std::invalid_argument("Строка должна быть корректным текстом UTF-8");
        }

        result.push_back(codePoint);
        i += length;
    }
    return result;
}

// Считает Unicode code points, а не байты и не графемные кластеры.
inline std::size_t countCodePoints(const std::string& value)
{
    return decode(value).size();
}

// Проверка состава текстового ключа
inline bool hasLetterAndDigit(const std::string &value)
{
    bool hasLetter = false;
    bool hasDigit = false;


    for (auto c : decode(value))
    {
        std::uint32_t cp = static_cast<std::uint32_t>(c);

        if (cp >= '0' && cp <= '9')
        {
            hasDigit = true;
            continue;
        }

        bool isLetter = false;

        for (const auto &range : unicode::kLetterRanges)
        {
            if (cp < range.first)
                break;

            if (cp <= range.last)
            {
                isLetter = true;
                break;
            }
        }

        if (!isLetter)
            continue;

        hasLetter = true;

    }

    return hasLetter && hasDigit;
}

} // namespace utf8
