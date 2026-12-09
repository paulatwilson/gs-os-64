/* libgs's standard C library bits, under the usual names, so outside
 * code builds as is (userland/lib/libc.c, memory.c). */
#ifndef GS_STDLIB_H
#define GS_STDLIB_H

#ifndef NULL
#define NULL ((void *)0)
#endif

#ifndef GS_SIZE_T
#define GS_SIZE_T
typedef __SIZE_TYPE__ size_t;
#endif

void *bsearch(const void *key, const void *base, size_t count, size_t size,
              int (*compare)(const void *, const void *));
float strtof(const char *s, char **end);
char *realpath(const char *path, char *resolved);  /* resolved: PATH_MAX bytes, or NULL */
int   atexit(void (*fn)(void));
void  qsort(void *items, size_t count, size_t size, int (*compare)(const void *, const void *));
void *malloc(size_t bytes);
void *calloc(size_t count, size_t size);
void *realloc(void *p, size_t bytes);
void  free(void *p);

int           atoi(const char *s);
static inline int  abs(int n)   { return n < 0 ? -n : n; }
static inline long labs(long n) { return n < 0 ? -n : n; }
long          atol(const char *s);
long          strtol(const char *s, char **end, int base);
unsigned long strtoul(const char *s, char **end, int base);
long long     strtoll(const char *s, char **end, int base);
unsigned long long strtoull(const char *s, char **end, int base);
double        strtod(const char *s, char **end);     /* exact: David Gay's dtoa.c */

int  rand(void);
void srand(unsigned seed);
#define RAND_MAX 0x7fffffff
long random(void);
void srandom(unsigned seed);

char *getenv(const char *name);

void abort(void) __attribute__((noreturn));
void exit(int code) __attribute__((noreturn));
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1

#endif
