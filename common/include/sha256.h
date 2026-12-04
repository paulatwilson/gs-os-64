/* SHA-256, HMAC-SHA256 and PBKDF2-HMAC-SHA256: for storing passwords
 * safely (salted and slow to guess) and for mixing random numbers. */
#ifndef SHA256_H
#define SHA256_H

#include "types.h"

struct sha256 {
    u32 h[8];
    u64 length;
    u8  block[64];
    u32 used;
};

void sha256_start(struct sha256 *s);
void sha256_add(struct sha256 *s, const void *data, usize len);
void sha256_finish(struct sha256 *s, u8 out[32]);
void sha256(const void *data, usize len, u8 out[32]);

void hmac_sha256(const u8 *key, usize key_len, const void *msg, usize msg_len, u8 out[32]);
void pbkdf2_sha256(const u8 *password, usize password_len, const u8 *salt, usize salt_len,
                   u32 rounds, u8 out[32]);

#endif
