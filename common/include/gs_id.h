/* Ids: a 16-byte UUID for each person, group, file and folder.
 * All zeros is the only fixed id: it means "not set".
 *
 * Written as text in the standard way, lowercase with hyphens:
 *   01a24ced-49c9-7878-adb2-b670cd6bbd0b */
#ifndef GS_ID_H
#define GS_ID_H

#include "types.h"

typedef struct {
    u8 b[16];
} gs_id;

#define GS_ID_TEXT_SIZE 37         /* 36 characters and the ending zero */

static inline bool gs_id_same(const gs_id *a, const gs_id *b)
{
    u8 diff = 0;
    for (int i = 0; i < 16; i++)
        diff |= a->b[i] ^ b->b[i];
    return diff == 0;
}

static inline bool gs_id_set(const gs_id *a)
{
    u8 any = 0;
    for (int i = 0; i < 16; i++)
        any |= a->b[i];
    return any != 0;
}

/* A new id, a version 7 UUID: 48 bits of milliseconds since 1970, then
 * 74 random bits (from `random`, 10 bytes), with the version and variant
 * bits set (RFC 9562). */
static inline void gs_id_make(gs_id *id, u64 ms, const u8 random[10])
{
    for (int i = 0; i < 6; i++)
        id->b[i] = (u8)(ms >> (40 - 8 * i));
    for (int i = 0; i < 10; i++)
        id->b[6 + i] = random[i];
    id->b[6] = (u8)(0x70 | (id->b[6] & 0x0f));
    id->b[8] = (u8)(0x80 | (id->b[8] & 0x3f));
}

static inline void gs_id_text(const gs_id *id, char text[GS_ID_TEXT_SIZE])
{
    static const char digits[] = "0123456789abcdef";
    int at = 0;
    for (int i = 0; i < 16; i++) {
        if (i == 4 || i == 6 || i == 8 || i == 10)
            text[at++] = '-';
        text[at++] = digits[id->b[i] >> 4];
        text[at++] = digits[id->b[i] & 15];
    }
    text[at] = '\0';
}

/* Exactly one id in the standard spelling, `len` characters long. */
static inline bool gs_id_parse(const char *text, usize len, gs_id *id)
{
    if (len != GS_ID_TEXT_SIZE - 1)
        return false;
    gs_id out;
    usize at = 0;
    for (int i = 0; i < 16; i++) {
        if ((i == 4 || i == 6 || i == 8 || i == 10) && text[at++] != '-')
            return false;
        int byte = 0;
        for (int j = 0; j < 2; j++) {
            char c = text[at++];
            if (c >= '0' && c <= '9')
                byte = byte * 16 + (c - '0');
            else if (c >= 'a' && c <= 'f')
                byte = byte * 16 + (c - 'a' + 10);
            else
                return false;
        }
        out.b[i] = (u8)byte;
    }
    *id = out;
    return true;
}

/* The ids each disk makes for itself when it's built (mkvol), kept in its
 * volume header: the system's own account and the built-in groups. */
enum gs_builtin {
    GS_ID_SYSTEM,               /* the system itself: init, login, tidy */
    GS_ID_SYSTEM_GROUP,
    GS_ID_ADMIN_GROUP,          /* can do everything */
    GS_ID_USERS_GROUP,
    GS_ID_GUEST_GROUP,
    GS_BUILTIN_COUNT
};

struct gs_builtin_ids {
    gs_id id[GS_BUILTIN_COUNT];
};

#endif
