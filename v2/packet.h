#pragma once
#include "bytes.h"
#include "crypto.h"
#include "rs.h"
#include <cmath>

namespace inator {
enum class Mode : Byte { Lossless = 1, Messenger = 2 };
struct Packed {
    Bytes payload;
    bool deflated;
    std::size_t cost() const { return payload.size() + crypto::overhead; }
};
struct Reading {
    Bytes data;
    Mode mode = Mode::Lossless;
    std::size_t corrected = 0;
    unsigned repeats = 0, grid = 0;
};
Packed pack(const Bytes& input);
Bytes unpack(const Bytes& plain);
struct Frame {
    Bytes header, body;
    Frame(Mode mode, const Bytes& box);
};
struct Layout {
    static constexpr std::size_t headerBytes = 8 + rs::headerParity;
    std::size_t bitSlots, prefix, available;
    unsigned headerCopies;
    Mode mode;
    Layout(Mode type, std::size_t slotCount);
    std::size_t capacity() const;
    unsigned copies(std::size_t codedSize) const;
    void check(const Frame& frame) const;

    template<typename Put>
    unsigned write(const Frame& frame, Put put) const {
        check(frame);
        auto putPart = [&](const Bytes& block, std::size_t start, unsigned repeat) {
            for (unsigned r = 0; r < repeat; ++r)
                for (std::size_t i = 0; i < block.size(); ++i)
                    for (unsigned b = 0; b < 8; ++b)
                        put(start + (r * block.size() + i) * 8 + b, (block[i] >> (7 - b)) & 1);
        };
        putPart(frame.header, 0, headerCopies);
        const auto n = copies(frame.body.size());
        putPart(frame.body, prefix, n);
        return n;
    }

    template<typename Get>
    Reading read(Get get) const {
        require(available > 0, "Контейнер слишком мал.");
        std::vector<float> reliability;
        auto getPart = [&](std::size_t size, std::size_t start, unsigned repeat) {
            Bytes block(size);
            if (mode == Mode::Messenger) reliability.assign(size, float(repeat));
            for (std::size_t i = 0; i < size; ++i) {
                unsigned value = 0;
                for (unsigned b = 0; b < 8; ++b) {
                    float score = 0;
                    for (unsigned r = 0; r < repeat; ++r)
                        score += get(start + (r * size + i) * 8 + b);
                    if (!reliability.empty())
                        reliability[i] = std::min(reliability[i], std::abs(score));
                    value = (value << 1) | unsigned(score > 0);
                }
                block[i] = Byte(value);
            }
            return block;
        };
        auto header = getPart(headerBytes, 0, headerCopies);
        Reading read;
        read.mode = mode;
        read.corrected = rs::decode(header, rs::headerParity, reliability);
        require(header[0] == 'L' && header[1] == 'I' && header[2] == 2 && header[3] == Byte(mode),
                "Заголовок сообщения не найден.");
        const std::size_t n = get32(header, 4);
        require(n > crypto::overhead + 5 && n <= rs::capacity(available) &&
                n <= maxText + 5 + crypto::overhead, "Повреждена длина сообщения.");
        const auto size = rs::encodedSize(n);
        read.repeats = copies(size);
        auto body = getPart(size, prefix, read.repeats);
        read.data = rs::restore(body, n, read.corrected, reliability);
        return read;
    }
};

// A permutation of [0,n) on demand. No vector of all RGB bit positions.
// Used only for dispersion; confidentiality and integrity come from the box.
class Scatter {
    std::uint32_t limit, mask;
    unsigned half = 0;
    std::array<std::uint32_t, 6> key{};
public:
    Scatter(std::size_t n, const Bytes& seed);
    std::size_t operator()(std::size_t i) const;
};
}
