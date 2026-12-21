#pragma once
#include "bytes.h"

namespace inator::rs {
// Shortened systematic Reed–Solomon, GF(2^8), primitive polynomial 0x11d,
// roots α^0,...,α^(parity-1). Each block contains at most 255 symbols.
constexpr unsigned parity = 64;
constexpr unsigned data = 255 - parity;
constexpr unsigned headerParity = 32;
Bytes encode(const Bytes& payload, unsigned redundancy = parity);
// Optional per-symbol reliability, lowest values are most likely to be wrong.
std::size_t decode(Bytes& codeword, unsigned redundancy = parity,
                   const std::vector<float>& reliability = {});
std::size_t encodedSize(std::size_t n);
std::size_t capacity(std::size_t available);
Bytes protect(const Bytes& input);
Bytes restore(const Bytes& coded, std::size_t rawSize, std::size_t& corrected,
              const std::vector<float>& reliability = {});
}
