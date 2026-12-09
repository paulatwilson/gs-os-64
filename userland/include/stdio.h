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
int fileno(FILE *fp);
FILE *fdopen(int fd, const char *mode);
int    feof(FILE *f);
int    fgetc(FILE *f);
char  *fgets(char *buf, int size, FILE *f);
size_t fread(void *buf, size_t size, size_t count, FILE *f);
size_t fwrite(const void *buf, size_t size, size_t count, FILE *f);
int    fputs(const char *s, FILE *f);
int    fprintf(FILE *f, const char *fmt, ...);
int    vfprintf(FILE *f, const char *fmt, va_list ap);
extern FILE *stdout, *stderr;      /* the program's output, as printf's */

int    fputc(int c, FILE *f);
#define putc(c, f) fputc(c, f)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
int    fseek(FILE *f, long offset, int whence);
long   ftell(FILE *f);
void   rewind(FILE *f);
int    ferror(FILE *f);
void   setbuf(FILE *f, char *buf);     /* streams have no buffer to set: does nothing */
int    fflush(FILE *f);    /* files are written whole when closed: nothing to do */
int    sscanf(const char *s, const char *fmt, ...);
int    vsscanf(const char *s, const char *fmt, va_list ap);
int    remove(const char *path);
int    rename(const char *from, const char *to);   /* replaces `to` if it is there */
extern FILE *stdin;                /* always at its end: programs have no input stream */

#endif
