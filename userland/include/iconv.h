/* Converting between character sets, from musl (userland/third_party/musl-text). */
#ifndef GS_ICONV_H
#define GS_ICONV_H

#include <stddef.h>

typedef void *iconv_t;

iconv_t iconv_open(const char *to, const char *from);
size_t  iconv(iconv_t cd, char **restrict in, size_t *restrict inb, char **restrict out, size_t *restrict outb);
int     iconv_close(iconv_t cd);

#endif
