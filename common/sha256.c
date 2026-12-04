/* SHA-256 (FIPS 180-4), HMAC (RFC 2104) and PBKDF2 (RFC 8018). */

#include "sha256.h"

static const u32 K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void compress(struct sha256 *s, const u8 *p)
{
    u32 w[64];
    for (int i = 0; i < 16; i++)
        w[i] = (u32)p[4 * i] << 24 | (u32)p[4 * i + 1] << 16 | (u32)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
        u32 s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        u32 s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    u32 a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3];
    u32 e = s->h[4], f = s->h[5], g = s->h[6], h = s->h[7];
    for (int i = 0; i < 64; i++) {
        u32 t1 = h + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
        u32 t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d;
    s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}

void sha256_start(struct sha256 *s)
{
    static const u32 init[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    for (int i = 0; i < 8; i++)
        s->h[i] = init[i];
    s->length = 0;
    s->used = 0;
}

void sha256_add(struct sha256 *s, const void *data, usize len)
{
    const u8 *p = data;
    s->length += len;
    while (len--) {
        s->block[s->used++] = *p++;
        if (s->used == 64) {
            compress(s, s->block);
            s->used = 0;
        }
    }
}

void sha256_finish(struct sha256 *s, u8 out[32])
{
    u64 bits = s->length * 8;
    u8 pad = 0x80;
    sha256_add(s, &pad, 1);
    pad = 0;
    while (s->used != 56)
        sha256_add(s, &pad, 1);
    u8 len[8];
    for (int i = 0; i < 8; i++)
        len[i] = (u8)(bits >> (56 - 8 * i));
    sha256_add(s, len, 8);
    for (int i = 0; i < 8; i++) {
        out[4 * i] = (u8)(s->h[i] >> 24);
        out[4 * i + 1] = (u8)(s->h[i] >> 16);
        out[4 * i + 2] = (u8)(s->h[i] >> 8);
        out[4 * i + 3] = (u8)s->h[i];
    }
}

void sha256(const void *data, usize len, u8 out[32])
{
    struct sha256 s;
    sha256_start(&s);
    sha256_add(&s, data, len);
    sha256_finish(&s, out);
}

void hmac_sha256(const u8 *key, usize key_len, const void *msg, usize msg_len, u8 out[32])
{
    u8 k[64] = {0}, pad[64], inner[32];
    if (key_len > 64) {
        sha256(key, key_len, k);
    } else {
        for (usize i = 0; i < key_len; i++)
            k[i] = key[i];
    }
    struct sha256 s;
    for (int i = 0; i < 64; i++)
        pad[i] = k[i] ^ 0x36;
    sha256_start(&s);
    sha256_add(&s, pad, 64);
    sha256_add(&s, msg, msg_len);
    sha256_finish(&s, inner);
    for (int i = 0; i < 64; i++)
        pad[i] = k[i] ^ 0x5c;
    sha256_start(&s);
    sha256_add(&s, pad, 64);
    sha256_add(&s, inner, 32);
    sha256_finish(&s, out);
}

/* One 32-byte block of PBKDF2 output (block number 1). */
void pbkdf2_sha256(const u8 *password, usize password_len, const u8 *salt, usize salt_len,
                   u32 rounds, u8 out[32])
{
    u8 msg[128], u[32];
    usize n = salt_len > 124 ? 124 : salt_len;
    for (usize i = 0; i < n; i++)
        msg[i] = salt[i];
    msg[n] = 0; msg[n + 1] = 0; msg[n + 2] = 0; msg[n + 3] = 1;
    hmac_sha256(password, password_len, msg, n + 4, u);
    for (int i = 0; i < 32; i++)
        out[i] = u[i];
    for (u32 r = 1; r < rounds; r++) {
        hmac_sha256(password, password_len, u, 32, u);
        for (int i = 0; i < 32; i++)
            out[i] ^= u[i];
    }
}
