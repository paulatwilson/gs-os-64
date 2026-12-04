/* Shared printf-style formatting, used by the kernel's kprintf and by
 * libgs's printf for programs. */
#ifndef FORMAT_H
#define FORMAT_H

#include <stdarg.h>
#include "types.h"

/* Supports %s %c %d %u %lu %x %lx %p %%, with width (or *), '-' and '0'.
 * Calls put() once per character. */
void vformat(void (*put)(char c, void *ctx), void *ctx, const char *fmt, va_list ap);

#endif
