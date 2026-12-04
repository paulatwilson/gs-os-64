/* Access letters as text, shared by cat, access and mkvol.
 *
 *   "CRUD- -R--- -R---"   owner, group, everyone
 *
 * Each block is C R U D X, in that order, with a dash for "no". */
#ifndef ACCESS_TEXT_H
#define ACCESS_TEXT_H

#include "types.h"

#define ACCESS_LETTERS "CRUDX"

/* One person's five letters, e.g. "-RUD-". */
static inline void access_block_text(u32 letters, char out[6])
{
    for (int i = 0; i < 5; i++)
        out[i] = (letters & (0x10u >> i)) ? ACCESS_LETTERS[i] : '-';
    out[5] = '\0';
}

/* One person's letters from text like "RUD", "-RUD-" or "none".
 * Letters can be in any order. Returns -1 if something isn't a letter. */
static inline int access_block_parse(const char *s)
{
    if (s[0] == 'n' && s[1] == 'o' && s[2] == 'n' && s[3] == 'e' && !s[4])
        return 0;
    int letters = 0;
    for (; *s; s++) {
        char c = *s;
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 32);
        if (c == '-')
            continue;
        int i = 0;
        while (i < 5 && ACCESS_LETTERS[i] != c)
            i++;
        if (i == 5)
            return -1;
        letters |= 0x10 >> i;
    }
    return letters;
}

/* All three blocks from text like "CRUD- -R--- -R---". Returns -1 if it
 * isn't three blocks of letters. */
static inline i64 access_parse(const char *s)
{
    i64 out = 0;
    for (int who = 0; who < 3; who++) {
        while (*s == ' ')
            s++;
        char block[8];
        int n = 0;
        while (*s && *s != ' ' && n < 7)
            block[n++] = *s++;
        block[n] = '\0';
        int letters = n ? access_block_parse(block) : -1;
        if (letters < 0)
            return -1;
        out |= (i64)letters << (10 - 5 * who);
    }
    while (*s == ' ')
        s++;
    return *s ? -1 : out;
}

#endif
