#include "kuznyechik.h"
#include <cstring>

namespace inator::crypto {
namespace {
// Подстановка и коэффициенты L из ГОСТ Р 34.12-2015 (RFC 7801, §4.1).
constexpr Byte S[256] = {
  252,238,221,17,207,110,49,22,251,196,250,218,35,197,4,77,
  233,119,240,219,147,46,153,186,23,54,241,187,20,205,95,193,
  249,24,101,90,226,92,239,33,129,28,60,66,139,1,142,79,
  5,132,2,174,227,106,143,160,6,11,237,152,127,212,211,31,
  235,52,44,81,234,200,72,171,242,42,104,162,253,58,206,204,
  181,112,14,86,8,12,118,18,191,114,19,71,156,183,93,135,
  21,161,150,41,16,123,154,199,243,145,120,111,157,158,178,177,
  50,117,25,61,255,53,138,126,109,84,198,128,195,189,13,87,
  223,245,36,169,62,168,67,201,215,121,214,246,124,34,185,3,
  224,15,236,222,122,148,176,188,220,232,40,80,78,51,10,74,
  167,151,96,115,30,0,98,68,26,184,56,130,100,159,38,65,
  173,69,70,146,39,94,85,47,140,163,165,125,105,213,149,59,
  7,88,179,64,134,172,29,247,48,55,107,228,136,217,231,137,
  225,27,131,73,76,63,248,254,141,83,170,144,202,216,133,97,
  32,113,103,164,45,43,9,91,203,155,37,208,190,229,108,82,
  89,166,116,210,230,244,180,192,209,102,175,194,57,75,99,182
};
constexpr Block coefficients = {148,32,133,16,194,192,1,251,1,192,194,16,133,32,148,1};

Byte mul(Byte a, Byte b) {
    unsigned out = 0;
    for (; b; b >>= 1) {
        if (b & 1) out ^= a;
        a = Byte((a << 1) ^ ((a & 128) ? 0xc3 : 0));
    }
    return Byte(out);
}

Block linear(Block b) {
    for (unsigned i = 0; i < 16; ++i) {
        Byte x = 0;
        for (unsigned j = 0; j < 16; ++j) x ^= mul(b[j], coefficients[j]);
        std::memmove(b.data() + 1, b.data(), 15);
        b[0] = x;
    }
    return b;
}

void add(Block& a, const Block& b) {
    for (unsigned i = 0; i < 16; ++i) a[i] ^= b[i];
}

// Таблицы по линейности L. Реализация учебная, без защиты от атак по кешу.
struct Lookup {
    Block t[16][256]{};
    Lookup() {
        for (unsigned i = 0; i < 16; ++i)
            for (unsigned j = 0; j < 256; ++j) {
                Block v{};
                v[i] = S[j];
                t[i][j] = linear(v);
            }
    }
};
Block roundLS(const Block& a, const Block& key) {
    static const Lookup lut;
    Block out{};
    for (unsigned i = 0; i < 16; ++i) add(out, lut.t[i][a[i] ^ key[i]]);
    return out;
}
}

Kuznyechik::Kuznyechik(const Bytes& key) {
    require(key.size() == 32, "Ожидался ключ «Кузнечика» длиной 32 байта.");
    std::copy_n(key.begin(), 16, keys[0].begin());
    std::copy_n(key.begin() + 16, 16, keys[1].begin());
    Block a = keys[0], b = keys[1];
    for (unsigned i = 1; i <= 32; ++i) {
        Block constant{};
        constant.back() = Byte(i);
        auto c = roundLS(a, linear(constant));
        add(c, b);
        b = a;
        a = c;
        if (i % 8 == 0) {
            keys[i / 4] = a;
            keys[i / 4 + 1] = b;
        }
    }
    eraseBytes(a.data(), a.size());
    eraseBytes(b.data(), b.size());
}

Block Kuznyechik::encrypt(Block state) const {
    for (unsigned i = 0; i < 9; ++i) state = roundLS(state, keys[i]);
    add(state, keys[9]);
    return state;
}

void Kuznyechik::ctr(Byte* data, std::size_t n, const Byte* iv8) const {
    Block counter{};
    std::copy_n(iv8, 8, counter.begin());
    for (std::size_t off = 0; off < n; off += 16) {
        auto gamma = encrypt(counter);
        const auto count = std::min<std::size_t>(16, n - off);
        for (std::size_t j = 0; j < count; ++j) data[off + j] ^= gamma[j];
        for (int j = 15; j >= 8 && ++counter[j] == 0; --j) {}
        eraseBytes(gamma.data(), gamma.size());
    }
}
} // namespace inator::crypto
