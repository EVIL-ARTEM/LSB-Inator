#include "crypto.h"
#include "kuznyechik.h"
#include "nettle_abi.h"
#include <cerrno>
#include <cstring>
#include <limits>
#include <type_traits>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#else
#include <sys/random.h>
#endif

namespace inator::crypto {
namespace {
bool fillRandom(Byte* out, std::size_t n) noexcept {
#ifdef _WIN32
    return n <= ULONG_MAX &&
           BCryptGenRandom(nullptr, out, static_cast<ULONG>(n), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#else
    while (n) {
        const auto got = getrandom(out, n, 0);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) return false;
        out += got;
        n -= std::size_t(got);
    }
    return true;
#endif
}

void randomCallback(void*, std::size_t n, Byte* out) noexcept {
    // The Nettle callback cannot report failure. Never sign with a fallback nonce.
    if (!fillRandom(out, n)) std::terminate();
}

using HashInfo = std::remove_cv_t<decltype(nettle_streebog256)>;
Bytes digest(const HashInfo& f, const Byte* p, std::size_t n,
             const Byte* prefix = nullptr, std::size_t prefixSize = 0) {
    alignas(std::max_align_t) Byte context[512] = {};
    require(f.context_size <= sizeof context && f.digest_size == 32 && f.block_size == 64,
            "Неподдерживаемая версия Nettle.");
    Bytes result(32);
    f.init(context);
    if (prefixSize) f.update(context, prefixSize, prefix);
    if (n) f.update(context, n, p);
    f.digest(context, result.size(), result.data());
    eraseBytes(context, sizeof context);
    return result;
}

Bytes mac(const Bytes& key, const Byte* p, std::size_t n) {
    Bytes pad = key.size() > 64 ? streebog(key) : key;
    Wipe clean{pad};
    pad.resize(64);
    for (auto& x : pad) x ^= 0x36;
    auto inner = digest(nettle_streebog256, p, n, pad.data(), pad.size());
    Wipe innerClean{inner};
    for (auto& x : pad) x ^= 0x36 ^ 0x5c;
    return digest(nettle_streebog256, inner.data(), inner.size(), pad.data(), pad.size());
}

struct Keys {
    Bytes enc, auth;
    Keys(const Bytes& pass, const Byte* salt) {
        require(!pass.empty() && pass.size() <= MiB, "Введите пароль или загрузите ключ (до 1 МиБ).");
        Bytes root(32);
        Wipe wipe{root};
        nettle_pbkdf2_hmac_sha256(pass.size(), pass.data(), 600000, 16, salt,
                                  root.size(), root.data());
        enc = hmac(root, bytes("LSB-Inator/v2/enc"));
        auth = hmac(root, bytes("LSB-Inator/v2/mac"));
    }
    ~Keys() { eraseBytes(enc.data(), enc.size()); eraseBytes(auth.data(), auth.size()); }
};

struct Number {
    mpz_t x;
    Number() { mpz_init(x); }
    Number(const Byte* p, int order) : Number() { mpz_import(x, 32, order, 1, 0, 0, p); }
    ~Number() {
        const auto n = mpz_size(x);
        if (n) {
            auto p = mpz_limbs_modify(x, n);
            eraseBytes(p, n * sizeof(mp_limb_t));
            mpz_limbs_finish(x, 0);
        }
        mpz_clear(x);
    }
    Number(const Number&) = delete;
};

struct Scalar {
    ecc_scalar value{};
    Scalar() { nettle_ecc_scalar_init(&value, nettle_get_gost_gc256b()); }
    ~Scalar() {
        eraseBytes(value.p, 32);
        nettle_ecc_scalar_clear(&value);
    }
    bool set(const Bytes& key) {
        require(key.size() == 32, "Неверная длина закрытого ключа.");
        Number d(key.data(), 1);
        return nettle_ecc_scalar_set(&value, d.x) != 0;
    }
    Scalar(const Scalar&) = delete;
};

struct Point {
    ecc_point value{};
    Point() { nettle_ecc_point_init(&value, nettle_get_gost_gc256b()); }
    ~Point() { nettle_ecc_point_clear(&value); }
    Point(const Point&) = delete;
};

struct Signature {
    dsa_signature sig{};
    Signature() { nettle_dsa_signature_init(&sig); }
    ~Signature() { nettle_dsa_signature_clear(&sig); }
    Signature(const Signature&) = delete;
};

Bytes exportNumber(const mpz_t x, int order) {
    Bytes out(32, 0);
    const std::size_t len = (mpz_sizeinbase(x, 2) + 7) / 8;
    require(len <= 32, "Число не помещается в 256 бит.");
    mpz_export(out.data() + (order == 1 ? 32 - len : 0), nullptr, order, 1, 0, 0, x);
    return out;
}

// RFC 9215 §§ 4.1–4.3. id-tc26-gost3410-12-256, paramSetB, digestParamSet absent.
// DER SubjectPublicKeyInfo, BIT STRING containing OCTET STRING (xLE || yLE).
const Bytes& spkiHeader() {
    static const Bytes prefix = unhex("305e301706082a85030701010101300b06092a85030701020101020343000440");
    return prefix;
}
Bytes derivePublic(const Scalar& key) {
    Point point;
    nettle_ecc_point_mul_g(&point.value, &key.value);
    Number x, y;
    nettle_ecc_point_get(&point.value, x.x, y.x);
    Bytes encoded = spkiHeader();
    append(encoded, exportNumber(x.x, -1));
    append(encoded, exportNumber(y.x, -1));
    return encoded;
}

void readPublic(Point& point, const Bytes& encoded) {
    const auto& prefix = spkiHeader();
    require(encoded.size() == prefix.size() + 64 &&
            std::equal(prefix.begin(), prefix.end(), encoded.begin()),
            "Нужен открытый ключ ГОСТ Р 34.10-2012, 256 бит, набор B (.pub).");
    const Byte* p = encoded.data() + prefix.size();
    Number x(p, -1), y(p + 32, -1);
    require(nettle_ecc_point_set(&point.value, x.x, y.x) != 0,
            "Открытый ключ не принадлежит выбранной кривой ГОСТ.");
}

void loadPrivate(Scalar& scalar, const Bytes& key, const Bytes& pass) {
    auto d = open(Kind::Private, key, pass);
    Wipe w{d};
    require(scalar.set(d), "Закрытый ключ повреждён.");
}
}

Bytes random(std::size_t n) {
    Bytes out(n);
    require(fillRandom(out.data(), n), "Системный генератор случайных чисел недоступен.");
    return out;
}
Bytes placementKey(const Bytes& pass) {
    require(!pass.empty() && pass.size() <= MiB, "Нужен пароль для извлечения.");
    const auto context = bytes("LSB-Inator/v2/placement");
    Bytes key(32);
    nettle_pbkdf2_hmac_sha256(pass.size(), pass.data(), 600000, context.size(), context.data(),
                              key.size(), key.data());
    return key;
}
namespace {
Bytes accountHash(const std::string& login, const std::string& password, const Byte* salt) {
    auto context = bytes("LSB-Inator/v2/account/");
    append(context, bytes(login));
    context.insert(context.end(), salt, salt + 16);
    Bytes key(32);
    nettle_pbkdf2_hmac_sha256(password.size(), reinterpret_cast<const Byte*>(password.data()),
                              600000, context.size(), context.data(), key.size(), key.data());
    return key;
}
}
Bytes passwordRecord(const std::string& login, const std::string& password) {
    auto salt = random(16);
    append(salt, accountHash(login, password, salt.data()));
    return salt;
}
bool checkRecord(const std::string& login, const std::string& password, const Bytes& stored) {
    if (stored.size() != 48) return false;
    auto computed = accountHash(login, password, stored.data());
    Wipe clean{computed};
    return nettle_memeql_sec(stored.data() + 16, computed.data(), 32) != 0;
}
Bytes streebog(const Bytes& data) { return digest(nettle_streebog256, data.data(), data.size()); }
Bytes sha256(const Bytes& data) { return digest(nettle_sha256, data.data(), data.size()); }
Bytes hmac(const Bytes& key, const Bytes& data) { return mac(key, data.data(), data.size()); }

Bytes seal(Kind kind, const Bytes& plain, const Bytes& pass) {
    Bytes result = {'L', 'I', 2, Byte(kind)};
    result.reserve(overhead + plain.size());
    append(result, random(24)); // salt 16, IV 8
    Keys keys(pass, result.data() + 4);
    append(result, plain);
    Kuznyechik(keys.enc).ctr(result.data() + 28, plain.size(), result.data() + 20);
    append(result, hmac(keys.auth, result));
    return result;
}

Bytes open(Kind kind, const Bytes& box, const Bytes& pass) {
    require(box.size() >= overhead && box[0] == 'L' && box[1] == 'I' &&
            box[2] == 2 && box[3] == Byte(kind), "Неверный тип или версия зашифрованного файла.");
    Keys keys(pass, box.data() + 4);
    const auto tagPos = box.size() - 32;
    auto tag = mac(keys.auth, box.data(), tagPos);
    require(nettle_memeql_sec(tag.data(), box.data() + tagPos, tag.size()) != 0,
            "Неверный пароль или повреждённые данные. Проверка целостности не пройдена.");
    auto result = part(box, 28, tagPos - 28);
    Kuznyechik(keys.enc).ctr(result.data(), result.size(), box.data() + 20);
    return result;
}

Pair generate(const Bytes& pass) {
    Scalar scalar;
    Bytes d(32);
    Wipe w{d};
    do {
        require(fillRandom(d.data(), d.size()), "Системный генератор случайных чисел недоступен.");
    } while (!scalar.set(d));
    return {seal(Kind::Private, d, pass), derivePublic(scalar)};
}
Bytes publicKey(const Bytes& key, const Bytes& pass) {
    Scalar scalar;
    loadPrivate(scalar, key, pass);
    return derivePublic(scalar);
}
Bytes sign(const Bytes& data, const Bytes& key, const Bytes& pass) {
    Scalar scalar;
    loadPrivate(scalar, key, pass);
    Signature s;
    const auto hash = streebog(data);
    nettle_gostdsa_sign(&scalar.value, nullptr, randomCallback, hash.size(), hash.data(), &s.sig);
    Bytes result = exportNumber(s.sig.s, 1);
    append(result, exportNumber(s.sig.r, 1));
    require(verify(data, result, derivePublic(scalar)), "Самопроверка созданной подписи не прошла.");
    return result;
}
bool verify(const Bytes& data, const Bytes& sig, const Bytes& pub) {
    if (sig.size() != 64) return false;
    Point point;
    readPublic(point, pub);
    Signature s;
    mpz_import(s.sig.s, 32, 1, 1, 0, 0, sig.data());
    mpz_import(s.sig.r, 32, 1, 1, 0, 0, sig.data() + 32);
    const auto hash = streebog(data);
    return nettle_gostdsa_verify(&point.value, hash.size(), hash.data(), &s.sig) != 0;
}
std::string fingerprint(const Bytes& pub) {
    Point point;
    readPublic(point, pub);
    return hex(streebog(pub));
}

void selftest() {
    require(nettle_version_major() == 3 && nettle_version_minor() >= 7,
            "Для подписи ГОСТ нужна библиотека Nettle 3.7–3.x.");
    const auto k = unhex("8899aabbccddeeff0011223344556677fedcba98765432100123456789abcdef");
    auto b = unhex("1122334455667700ffeeddccbbaa9988");
    Block input{};
    std::copy(b.begin(), b.end(), input.begin());
    auto block = Kuznyechik(k).encrypt(input);
    require(hex(Bytes(block.begin(), block.end())) == "7f679d90bebc24305a468d42b9d4edcd",
            "Не пройден тест ГОСТ Р 34.12-2015 (RFC 7801).");
    auto iv = unhex("1234567890abcef0");
    Kuznyechik(k).ctr(b.data(), b.size(), iv.data());
    require(hex(b) == "f195d8bec10ed1dbd57b5fa240bda1b8", "Не пройден тест режима CTR.");
    auto hkey = unhex("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f");
    auto t = unhex("0126bdb87800af214341456563780100");
    require(hex(hmac(hkey, t)) == "a1aa5f7de402d7b3d323f2991c8d4534013137010a83754fd0af6d7cd4922ed9",
            "Не пройден тест HMAC-Стрибог-256 (RFC 7836).");
}
} // namespace inator::crypto
