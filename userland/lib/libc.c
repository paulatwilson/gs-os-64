/* libgs: standard C library functions under their usual names, for
 * outside code we borrow (lwIP, libsmb2) rather than rewrite (Paul's
 * rule, 8 Dec 2026: don't reinvent the wheel). GS/OS's own programs
 * use gs.h; these sit beside it. Declared in string.h, stdlib.h and
 * stdio.h. */

#include "gs.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#include <sys/time.h>

int errno;

/* ---- Time ---- */

unsigned sleep(unsigned seconds)
{
    gs_sleep((u64)seconds * 1000);
    return 0;
}

int usleep(unsigned long us)
{
    gs_sleep((us + 999) / 1000);
    return 0;
}

int gettimeofday(struct timeval *tv, void *zone)
{
    (void)zone;
    if (tv) {
        /* Seconds from the clock; the part of a second from the uptime. */
        tv->tv_sec = (time_t)gs_time();
        tv->tv_usec = (suseconds_t)(gs_uptime() % 1000) * 1000;
    }
    return 0;
}

/* There's no call for a program's own task id (and no need for one in
 * the kernel just for this): borrowed code only uses it as a seed. */
pid_t getpid(void)
{
    return 1;
}

/* ---- Strings ---- */

size_t strnlen(const char *s, size_t max)
{
    size_t n = 0;
    while (n < max && s[n])
        n++;
    return n;
}

static int lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}

int strncasecmp(const char *a, const char *b, size_t n)
{
    for (; n; n--, a++, b++) {
        int d = lower((unsigned char)*a) - lower((unsigned char)*b);
        if (d || !*a)
            return d;
    }
    return 0;
}

int strcasecmp(const char *a, const char *b)
{
    return strncasecmp(a, b, (size_t)-1);
}

char *strrchr(const char *s, int c)
{
    const char *last = NULL;
    for (;; s++) {
        if (*s == (char)c)
            last = s;
        if (!*s)
            return (char *)last;
    }
}

char *strstr(const char *s, const char *find)
{
    size_t n = strlen(find);
    if (!n)
        return (char *)s;
    for (; *s; s++)
        if (*s == *find && !strncmp(s, find, n))
            return (char *)s;
    return NULL;
}

char *strcpy(char *dst, const char *src)
{
    memcpy(dst, src, strlen(src) + 1);
    return dst;
}

char *strncpy(char *dst, const char *src, size_t n)
{
    size_t i = 0;
    for (; i < n && src[i]; i++)
        dst[i] = src[i];
    for (; i < n; i++)
        dst[i] = 0;
    return dst;
}

char *strcat(char *dst, const char *src)
{
    strcpy(dst + strlen(dst), src);
    return dst;
}

char *strndup(const char *s, size_t n)
{
    n = strnlen(s, n);
    char *d = malloc(n + 1);
    if (d) {
        memcpy(d, s, n);
        d[n] = 0;
    }
    return d;
}

char *strdup(const char *s)
{
    return strndup(s, (size_t)-1);
}

void *memchr(const void *s, int c, size_t n)
{
    const unsigned char *p = s;
    for (; n; n--, p++)
        if (*p == (unsigned char)c)
            return (void *)p;
    return NULL;
}

char *strerror(int err)
{
    static char text[32];
    snprintf(text, sizeof(text), "error %d", err);
    return text;
}

/* ---- Numbers from text ---- */

unsigned long long strtoull(const char *s, char **end, int base)
{
    const char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' || *p == '\f' || *p == '\v')
        p++;
    if (*p == '+')
        p++;
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        p += 2;
        base = 16;
    } else if (base == 0) {
        base = *p == '0' ? 8 : 10;
    }
    unsigned long long v = 0;
    const char *start = p;
    for (;; p++) {
        int d;
        if (*p >= '0' && *p <= '9')      d = *p - '0';
        else if (*p >= 'a' && *p <= 'z') d = *p - 'a' + 10;
        else if (*p >= 'A' && *p <= 'Z') d = *p - 'A' + 10;
        else break;
        if (d >= base)
            break;
        v = v * (unsigned)base + (unsigned)d;
    }
    if (end)
        *end = (char *)(p == start ? s : p);
    return v;
}

long long strtoll(const char *s, char **end, int base)
{
    const char *p = s;
    while (*p == ' ' || *p == '\t')
        p++;
    if (*p == '-') {
        char *e;
        unsigned long long v = strtoull(p + 1, &e, base);
        if (end)
            *end = e == p + 1 ? (char *)s : e;
        return -(long long)v;
    }
    return (long long)strtoull(s, end, base);
}

unsigned long strtoul(const char *s, char **end, int base) { return (unsigned long)strtoull(s, end, base); }
long strtol(const char *s, char **end, int base)           { return (long)strtoll(s, end, base); }
long atol(const char *s)                                   { return (long)strtoll(s, NULL, 10); }
int  atoi(const char *s)                                   { return (int)strtoll(s, NULL, 10); }

/* ---- Random numbers (not for secrets: gs_random is) ---- */

static u64 seed;

void srand(unsigned s)
{
    seed = s ? s : 1;
}

int rand(void)
{
    if (!seed)
        gs_random(&seed, sizeof(seed));
    if (!seed)
        seed = 1;
    seed ^= seed << 13;                /* xorshift64 */
    seed ^= seed >> 7;
    seed ^= seed << 17;
    return (int)(seed >> 33);
}

/* ---- Ending ---- */

void exit(int code)
{
    gs_exit(code);
}

void abort(void)
{
    gs_exit(-1);
}

int sprintf(char *buf, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, (size_t)1 << 30, fmt, ap);
    va_end(ap);
    return n;
}
