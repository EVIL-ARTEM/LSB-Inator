#pragma once
#include "messenger.h"
#include <utility>

namespace inator {
struct Carrier {
    Bytes file;
    std::size_t originalSize = 0, storedSize = 0;
    bool deflated = false;
    unsigned repeats = 0, grid = 0;
    std::size_t corrected = 0;
};
struct Simulation {
    unsigned w = 0, h = 0, quality = 0;
    std::size_t size = 0;
    bool success = false;
    std::size_t corrected = 0;
};
struct Backup {
    Bytes original;
    Bytes carrier;
    Bytes text;
};
std::size_t capacity(unsigned w, unsigned h, Mode mode);
Carrier hide(const Bytes& source, const Bytes& message, const Bytes& pass, Mode mode, Format out);
Reading reveal(const Bytes& file, const Bytes& pass);
Reading revealLegacy(const Bytes& file, const Bytes& rc4Key, const Bytes& stegoKey);
std::vector<Simulation> simulate(const Bytes& carrier, const Bytes& pass,
                                const std::vector<std::pair<unsigned, unsigned>>& profiles);
Bytes backup(const Bytes& source, const Bytes& marked, const Bytes& pass);
Backup restore(const Bytes& archive, const Bytes& pass);
Bytes encryptImage(const Bytes& source, const Bytes& pass,
                   const Bytes& privateKey = {}, const Bytes& signingPass = {});
Bytes decryptImage(const Bytes& archive, const Bytes& pass, const Bytes& publicKey = {});
bool signedImage(const Bytes& archive);
void checkPassword(const Bytes& pass);
} // namespace inator
