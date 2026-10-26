#ifndef AES256_H
#define AES256_H

// AES-256 (FIPS-197) in modalità CTR, senza dipendenze esterne.
// Usato solo per cifrare i file dati dell'archivio; l'integrità è garantita
// a parte con HMAC-SHA256 (vedi crypto.cpp).

#include <cstdint>
#include <cstring>

namespace aes256 {

namespace detail {

inline uint8_t xtime(uint8_t x) { return uint8_t((x << 1) ^ ((x >> 7) * 0x1b)); }

inline uint8_t gmul(uint8_t a, uint8_t b) {
    uint8_t p = 0;
    while (b) {
        if (b & 1) p ^= a;
        a = xtime(a);
        b >>= 1;
    }
    return p;
}

// S-box calcolata (inverso in GF(2^8) + trasformazione affine): niente tabelle da ricopiare a mano
struct SBox {
    uint8_t s[256];
    SBox() {
        for (int x = 0; x < 256; ++x) {
            uint8_t inv = 0;
            if (x) {
                for (int y = 1; y < 256; ++y)
                    if (gmul(uint8_t(x), uint8_t(y)) == 1) { inv = uint8_t(y); break; }
            }
            uint8_t r = inv;
            for (int k = 1; k <= 4; ++k) r ^= uint8_t((inv << k) | (inv >> (8 - k)));
            s[x] = uint8_t(r ^ 0x63);
        }
    }
};

inline const uint8_t *sbox() {
    static const SBox box;
    return box.s;
}

} // namespace detail

class Cipher {
public:
    explicit Cipher(const uint8_t key[32]) {
        const uint8_t *sb = detail::sbox();
        static const uint8_t rcon[8] = {0x00, 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40};
        std::memcpy(rk, key, 32);
        for (int i = 8; i < 60; ++i) {
            uint8_t t[4];
            std::memcpy(t, rk + (i - 1) * 4, 4);
            if (i % 8 == 0) {
                const uint8_t u = t[0];
                t[0] = uint8_t(sb[t[1]] ^ rcon[i / 8]);
                t[1] = sb[t[2]];
                t[2] = sb[t[3]];
                t[3] = sb[u];
            } else if (i % 8 == 4) {
                for (int k = 0; k < 4; ++k) t[k] = sb[t[k]];
            }
            for (int k = 0; k < 4; ++k) rk[i * 4 + k] = uint8_t(rk[(i - 8) * 4 + k] ^ t[k]);
        }
    }

    ~Cipher() { std::memset(rk, 0, sizeof rk); }

    void encryptBlock(const uint8_t in[16], uint8_t out[16]) const {
        const uint8_t *sb = detail::sbox();
        uint8_t s[16];
        for (int i = 0; i < 16; ++i) s[i] = uint8_t(in[i] ^ rk[i]);
        for (int round = 1; round <= 14; ++round) {
            // SubBytes + ShiftRows (stato per colonne: s[riga + 4*colonna])
            uint8_t t[16];
            for (int c = 0; c < 4; ++c)
                for (int r = 0; r < 4; ++r) t[r + 4 * c] = sb[s[r + 4 * ((c + r) % 4)]];
            // MixColumns (non nell'ultimo round)
            if (round != 14) {
                for (int c = 0; c < 4; ++c) {
                    uint8_t *a = t + 4 * c;
                    const uint8_t a0 = a[0], a1 = a[1], a2 = a[2], a3 = a[3];
                    const uint8_t all = uint8_t(a0 ^ a1 ^ a2 ^ a3);
                    a[0] = uint8_t(a0 ^ all ^ detail::xtime(uint8_t(a0 ^ a1)));
                    a[1] = uint8_t(a1 ^ all ^ detail::xtime(uint8_t(a1 ^ a2)));
                    a[2] = uint8_t(a2 ^ all ^ detail::xtime(uint8_t(a2 ^ a3)));
                    a[3] = uint8_t(a3 ^ all ^ detail::xtime(uint8_t(a3 ^ a0)));
                }
            }
            for (int i = 0; i < 16; ++i) s[i] = uint8_t(t[i] ^ rk[round * 16 + i]);
        }
        std::memcpy(out, s, 16);
    }

    // CTR: cifra e decifra sono la stessa operazione. Il contatore (16 byte) parte da "iv".
    void ctr(const uint8_t iv[16], const uint8_t *in, uint8_t *out, size_t len) const {
        uint8_t counter[16], stream[16];
        std::memcpy(counter, iv, 16);
        for (size_t off = 0; off < len; off += 16) {
            encryptBlock(counter, stream);
            const size_t n = (len - off < 16) ? len - off : 16;
            for (size_t i = 0; i < n; ++i) out[off + i] = uint8_t(in[off + i] ^ stream[i]);
            for (int k = 15; k >= 0; --k)
                if (++counter[k]) break;   // incremento a 128 bit, big-endian
        }
    }

private:
    uint8_t rk[240];
};

} // namespace aes256

#endif // AES256_H
