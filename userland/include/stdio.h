/* libgs's printing, under the usual C names, so outside code builds as
 * is. printf goes to the program's output. FILE streams are small: a
 * whole file, read or written in one go (userland/lib/libc.c). */
#ifndef GS_STDIO_H
#define GS_STDIO_H

#ifndef NULL
#define NULL ((void *)0)
#endif

#include <stdarg.h>

#ifndef GS_SIZE_T
#define GS_SIZE_T
typedef __SIZE_TYPE__ size_t;
#endif

int printf(const char *fmt, ...);
int snprintf(char *buf, size_t size, const char *fmt, ...);
int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap);
int sprintf(char *buf, const char *fmt, ...);
int vasprintf(char **out, const char *fmt, va_list ap);
int asprintf(char **out, const char *fmt, ...);

typedef struct gs_stdio_file FILE;
#define EOF (-1)

FILE  *fopen(const char *path, const char *mode);
int    fclose(FILE *f);
int    feof(FILE *f);
int    fgetc(FILE *f);
char  *fgets(char *buf, int size, FILE *f);
size_t fread(void *buf, size_t size, size_t count, FILE *f);
size_t fwrite(const void *buf, size_t size, size_t count, FILE *f);
int    fputs(const char *s, FILE *f);

#endif
