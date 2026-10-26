// Test dell'implementazione AES-256 con i vettori ufficiali.
// Compilare: c++ -std=c++17 -I.. aes_test.cpp -o aes_test && ./aes_test
#include "../aes256.h"
#include <cstdio>
#include <string>

static std::string hex(const uint8_t *b, size_t n) {
    static const char *d = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; ++i) { s += d[b[i] >> 4]; s += d[b[i] & 15]; }
    return s;
}
static void unhex(const char *h, uint8_t *out) {
    for (size_t i = 0; h[2 * i]; ++i) {
        unsigned v;
        std::sscanf(h + 2 * i, "%2x", &v);
        out[i] = uint8_t(v);
    }
}

int main() {
    int fail = 0;
    // FIPS-197 appendice C.3
    uint8_t key[32], pt[16], ct[16];
    unhex("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f", key);
    unhex("00112233445566778899aabbccddeeff", pt);
    aes256::Cipher c(key);
    c.encryptBlock(pt, ct);
    const std::string got = hex(ct, 16);
    std::printf("FIPS-197 C.3: %s %s\n", got.c_str(), got == "8ea2b7ca516745bfeafc49904b496089" ? "OK" : "ERRORE");
    fail += got != "8ea2b7ca516745bfeafc49904b496089";

    // NIST SP 800-38A F.5.5 (CTR-AES256), 4 blocchi
    uint8_t k2[32], iv[16], p2[64], c2[64];
    unhex("603deb1015ca71be2b73aef0857d77811f352c073b6108d72d9810a30914dff4", k2);
    unhex("f0f1f2f3f4f5f6f7f8f9fafbfcfdfeff", iv);
    unhex("6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e5130c81c46a35ce411e5fbc1191a0a52eff69f2445df4f9b17ad2b417be66c3710", p2);
    aes256::Cipher c3(k2);
    c3.ctr(iv, p2, c2, 64);
    const std::string exp = "601ec313775789a5b7a7f504bbf3d228f443e3ca4d62b59aca84e990cacaf5c52b0930daa23de94ce87017ba2d84988ddfc9c58db67aada613c2dd08457941a6";
    const std::string got2 = hex(c2, 64);
    std::printf("SP800-38A CTR: %s\n", got2 == exp ? "OK" : "ERRORE");
    fail += got2 != exp;
    // Lunghezza non multipla di 16 + andata/ritorno
    uint8_t back[64];
    c3.ctr(iv, c2, back, 37);
    std::printf("Andata/ritorno parziale: %s\n", std::memcmp(back, p2, 37) == 0 ? "OK" : "ERRORE");
    fail += std::memcmp(back, p2, 37) != 0;
    return fail;
}
