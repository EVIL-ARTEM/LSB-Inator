#pragma once
#include "bytes.h"

namespace inator::crypto {
enum class Kind : Byte { Message = 1, Image = 2, Private = 3, SignedImage = 4, Backup = 5 };
constexpr std::size_t overhead = 4 + 16 + 8 + 32;
struct Pair { Bytes secret, pub; }; // encrypted private key and DER SubjectPublicKeyInfo
Bytes random(std::size_t n);
Bytes placementKey(const Bytes& pass);
Bytes passwordRecord(const std::string& login, const std::string& password);
bool checkRecord(const std::string& login, const std::string& password, const Bytes& stored);
Bytes streebog(const Bytes& data);
Bytes sha256(const Bytes& data);
Bytes hmac(const Bytes& key, const Bytes& data);
Bytes seal(Kind kind, const Bytes& plain, const Bytes& pass);
Bytes open(Kind kind, const Bytes& box, const Bytes& pass);
Pair generate(const Bytes& pass);
Bytes publicKey(const Bytes& key, const Bytes& pass);
Bytes sign(const Bytes& data, const Bytes& key, const Bytes& pass);
bool verify(const Bytes& data, const Bytes& sig, const Bytes& pub);
std::string fingerprint(const Bytes& pub);
void selftest();
}
