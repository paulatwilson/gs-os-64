/* A saved file's type, worked out by the system (Paul's choice, 6 Dec
 * 2026: "bad programmers will not do it right"). See filetype.c. */
#ifndef KERNEL_FILETYPE_H
#define KERNEL_FILETYPE_H

#include "gsfs.h"

/* The type a file's data fork should have when a save of it finishes.
 * `given` is the type the program asked for ("" for none), `old` the
 * file's type before ("" for a new file), `head` the first bytes saved.
 * Writes the answer (at most 7 characters) to `out`. Call with the files
 * lock held. */
void filetype_at_save(struct gsfs *fs, const char *name, const char *given, const char *old,
                      const u8 *head, usize len, char out[8]);

/* Are two type names the same? */
static inline bool filetype_same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

#endif
