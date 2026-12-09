/* libgs strings and memory, under the usual C names, so outside code
 * (lwIP, libsmb2) builds as is. The same functions gs.h has; the rest
 * are in userland/lib/libc.c. */
#ifndef GS_STRING_H
#define GS_STRING_H

#ifndef NULL
#define NULL ((void *)0)
#endif

#ifndef GS_SIZE_T
#define GS_SIZE_T
typedef __SIZE_TYPE__ size_t;
#endif

size_t strlen(const char *s);
size_t strnlen(const char *s, size_t max);
int    strcmp(const char *a, const char *b);
int    strncmp(const char *a, const char *b, size_t n);
int    strcasecmp(const char *a, const char *b);
int    strncasecmp(const char *a, const char *b, size_t n);
char  *strchr(const char *s, int c);
char  *strrchr(const char *s, int c);
char  *strstr(const char *s, const char *find);
char  *strcpy(char *dst, const char *src);
char  *strncpy(char *dst, const char *src, size_t n);
char  *strcat(char *dst, const char *src);
char  *strdup(const char *s);
char  *strndup(const char *s, size_t n);
void  *memcpy(void *dst, const void *src, size_t n);
void  *memset(void *dst, int c, size_t n);
void  *memmove(void *dst, const void *src, size_t n);
int    memcmp(const void *a, const void *b, size_t n);
void  *memchr(const void *s, int c, size_t n);
char  *strerror(int err);

size_t strspn(const char *s, const char *accept);
size_t strcspn(const char *s, const char *reject);
char  *strpbrk(const char *s, const char *accept);

char  *strtok(char *s, const char *sep);
char  *strtok_r(char *s, const char *sep, char **save);

#endif
