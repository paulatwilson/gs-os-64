/* libgs's printing, under the usual C names, so outside code builds as
 * is. There are no FILE streams: printf goes to the program's output. */
#ifndef GS_STDIO_H
#define GS_STDIO_H

#include <stdarg.h>

#ifndef GS_SIZE_T
#define GS_SIZE_T
typedef __SIZE_TYPE__ size_t;
#endif

int printf(const char *fmt, ...);
int snprintf(char *buf, size_t size, const char *fmt, ...);
int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap);
int sprintf(char *buf, const char *fmt, ...);

#endif
