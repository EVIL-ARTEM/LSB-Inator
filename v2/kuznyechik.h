#pragma once
#include "bytes.h"

namespace inator::crypto {
// ГОСТ Р 34.12-2015, блок 128 бит, ключ 256 бит.
class Kuznyechik {
    std::array<Block, 10> keys{};
public:
    explicit Kuznyechik(const Bytes& key);
    ~Kuznyechik() { eraseBytes(keys.data(), sizeof keys); }
    Kuznyechik(const Kuznyechik&) = delete;
    Kuznyechik& operator=(const Kuznyechik&) = delete;
    Block encrypt(Block state) const;
    void ctr(Byte* data, std::size_t n, const Byte* iv8) const;
};
}
