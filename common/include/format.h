/* Shared printf-style formatting, used by the kernel's kprintf and by
 * libgs's printf for programs. */
#ifndef FORMAT_H
#define FORMAT_H

#include <stdarg.h>
#include "types.h"

/* Supports %s %c %d %u %lu %x %lx %p %%, with width (or *), '-' and '0',
 * and a precision (.N or .*) for %s: at most that many bytes.
 * Built with FORMAT_DECIMALS (libgs, never the kernel): %e %f %g (and %E
 * %F %G, %lf), exactly as C has them, with a precision (6 if none).
 * Calls put() once per character. */
void vformat(void (*put)(char c, void *ctx), void *ctx, const char *fmt, va_list ap);

#endif
