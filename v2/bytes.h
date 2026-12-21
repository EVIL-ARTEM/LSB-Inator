#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <vector>

namespace inator {
using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;
using Block = std::array<Byte, 16>;

constexpr std::size_t MiB = 1024 * 1024;
constexpr std::size_t maxText = 64 * MiB;
constexpr std::size_t maxFile = 256 * MiB;
constexpr std::size_t maxPixels = 50'000'000;

inline Bytes bytes(const std::string& s) { return Bytes(s.begin(), s.end()); }
inline std::string str(const Bytes& b) { return std::string(b.begin(), b.end()); }

inline void require(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

inline void append(Bytes& dst, const Bytes& src) {
    dst.insert(dst.end(), src.begin(), src.end());
}

inline Bytes part(const Bytes& data, std::size_t pos, std::size_t n) {
    if (pos > data.size() || n > data.size() - pos)
        throw std::runtime_error("Повреждены границы блока данных.");
    return {data.begin() + pos, data.begin() + pos + n};
}

inline void put32(Bytes& b, std::size_t x) {
    require(x <= UINT32_MAX, "Данные слишком велики.");
    for (int i = 24; i >= 0; i -= 8) b.push_back(Byte(x >> i));
}

inline std::uint32_t get32(const Bytes& b, std::size_t pos) {
    std::uint32_t x = 0;
    for (int i = 0; i < 4; ++i) x = (x << 8) | b.at(pos + i);
    return x;
}

inline std::string hex(const Bytes& data) {
    const char* digits = "0123456789abcdef";
    std::string r;
    r.reserve(2 * data.size());
    for (Byte b : data) {
        r.push_back(digits[b >> 4]);
        r.push_back(digits[b & 15]);
    }
    return r;
}

inline Bytes unhex(const std::string& s) {
    auto nibble = [](char c) -> unsigned {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return 10 + c - 'a';
        if (c >= 'A' && c <= 'F') return 10 + c - 'A';
        throw std::runtime_error("Некорректная шестнадцатеричная запись.");
    };
    require(s.size() % 2 == 0, "Неполная шестнадцатеричная запись.");
    Bytes out(s.size() / 2);
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = Byte((nibble(s[2 * i]) << 4) | nibble(s[2 * i + 1]));
    return out;
}

inline void eraseBytes(void* p, std::size_t n) noexcept {
    auto* q = static_cast<volatile Byte*>(p);
    while (n--) *q++ = 0;
}

struct Wipe {
    Bytes& b;
    ~Wipe() { eraseBytes(b.data(), b.size()); }
};
} // namespace inator
