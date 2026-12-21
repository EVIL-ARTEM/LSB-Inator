#pragma once
// MSYS2 MinGW can link directly against the Nettle 3.x DLLs. This minimal
// Windows import surface is used only on systems without the Nettle SDK.
// Normal builds use the installed upstream headers on both platforms.
#include <cstdint>
#include <cstddef>
#include <gmp.h>
#if defined(_WIN32) && defined(LSI_NETTLE_DLL)
extern "C" {
struct ecc_curve;
struct ecc_point { const ecc_curve* ecc; mp_limb_t* p; };
struct ecc_scalar { const ecc_curve* ecc; mp_limb_t* p; };
struct dsa_signature { mpz_t r; mpz_t s; };
using random_cb = void(void*, std::size_t, std::uint8_t*);
const ecc_curve* nettle_get_gost_gc256b();
void nettle_ecc_point_init(ecc_point*, const ecc_curve*);
void nettle_ecc_point_clear(ecc_point*);
void nettle_ecc_point_get(const ecc_point*, mpz_t, mpz_t);
int nettle_ecc_point_set(ecc_point*, const mpz_t, const mpz_t);
void nettle_ecc_point_mul_g(ecc_point*, const ecc_scalar*);
void nettle_ecc_scalar_init(ecc_scalar*, const ecc_curve*);
void nettle_ecc_scalar_clear(ecc_scalar*);
int nettle_ecc_scalar_set(ecc_scalar*, const mpz_t);
void nettle_dsa_signature_init(dsa_signature*);
void nettle_dsa_signature_clear(dsa_signature*);
void nettle_gostdsa_sign(const ecc_scalar*, void*, random_cb*, std::size_t, const std::uint8_t*, dsa_signature*);
int nettle_gostdsa_verify(const ecc_point*, std::size_t, const std::uint8_t*, const dsa_signature*);
void nettle_pbkdf2_hmac_sha256(std::size_t, const std::uint8_t*, unsigned, std::size_t, const std::uint8_t*, std::size_t, std::uint8_t*);
int nettle_memeql_sec(const void*, const void*, std::size_t);
int nettle_version_major();
int nettle_version_minor();
struct hash_info {
    const char* name;
    unsigned context_size, digest_size, block_size;
    void (*init)(void*);
    void (*update)(void*, std::size_t, const std::uint8_t*);
    void (*digest)(void*, std::size_t, std::uint8_t*);
};
__declspec(dllimport) extern const hash_info nettle_streebog256;
__declspec(dllimport) extern const hash_info nettle_sha256;
}
#else
#include <nettle/nettle-meta.h>
#include <nettle/ecc-curve.h>
#include <nettle/ecc.h>
#include <nettle/dsa.h>
#include <nettle/gostdsa.h>
#include <nettle/memops.h>
#include <nettle/pbkdf2.h>
#include <nettle/version.h>
#endif
