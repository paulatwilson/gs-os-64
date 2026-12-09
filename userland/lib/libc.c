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
#include <time.h>
#include <ctype.h>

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

time_t time(time_t *t)
{
    time_t now = (time_t)gs_time();
    if (t)
        *t = now;
    return now;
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

/* The ones borrowed code meets most, in GS/OS's plain words. */
char *strerror(int err)
{
    static const struct { int err; const char *text; } known[] = {
        { EPERM, "not allowed" },              { ENOENT, "not found" },
        { EINTR, "interrupted" },              { EIO, "input or output error" },
        { EBADF, "not open" },                 { EAGAIN, "try again" },
        { ENOMEM, "not enough memory" },       { EACCES, "permission denied" },
        { EEXIST, "already exists" },          { ENOTDIR, "not a folder" },
        { EISDIR, "is a folder" },             { EINVAL, "invalid argument" },
        { ENOSPC, "no space left" },           { EPIPE, "connection closed" },
        { ENOTSUP, "not supported" },          { ENETDOWN, "the network is down" },
        { ENETUNREACH, "network unreachable" }, { ECONNABORTED, "connection aborted" },
        { ECONNRESET, "connection reset" },    { ENOTCONN, "not connected" },
        { ETIMEDOUT, "timed out" },            { ECONNREFUSED, "connection refused" },
        { EHOSTUNREACH, "no route to the computer" },
    };
    for (usize i = 0; i < sizeof(known) / sizeof(known[0]); i++)
        if (known[i].err == err)
            return (char *)known[i].text;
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

/* random() is for secrets in the code we borrow: libsmb2 makes its
 * sign-in challenge and its encryption nonces with it. So each one comes
 * from the kernel's strong random numbers, and a seed changes nothing. */
long random(void)
{
    u32 r = 0;
    gs_random(&r, sizeof(r));
    return (long)(r & 0x7fffffff);
}

void srandom(unsigned s)
{
    (void)s;
}

/* ---- Letters (ASCII only) ---- */

int isdigit(int c)  { return c >= '0' && c <= '9'; }
int isupper(int c)  { return c >= 'A' && c <= 'Z'; }
int islower(int c)  { return c >= 'a' && c <= 'z'; }
int isalpha(int c)  { return isupper(c) || islower(c); }
int isalnum(int c)  { return isalpha(c) || isdigit(c); }
int isxdigit(int c) { return isdigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
int isspace(int c)  { return c == ' ' || (c >= '\t' && c <= '\r'); }
int isprint(int c)  { return c >= 0x20 && c < 0x7f; }
int toupper(int c)  { return islower(c) ? c - 'a' + 'A' : c; }
int tolower(int c)  { return isupper(c) ? c - 'A' + 'a' : c; }

/* ---- The person and the environment ---- */

/* GS/OS has no environment variables. */
char *getenv(const char *name)
{
    (void)name;
    return NULL;
}

/* The signed-in person's name. */
int getlogin_r(char *name, size_t len)
{
    struct gs_user_info me;
    if (gs_get_user(&me) < 0 || !me.name[0])
        return ENOENT;
    if (strlen(me.name) >= len)
        return ERANGE;
    strcpy(name, me.name);
    return 0;
}

/* ---- Printing into new memory ---- */

int vasprintf(char **out, const char *fmt, va_list ap)
{
    va_list again;
    va_copy(again, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    *out = NULL;
    if (n < 0) {
        va_end(again);
        return -1;
    }
    char *buf = malloc((size_t)n + 1);
    if (!buf) {
        va_end(again);
        return -1;
    }
    vsnprintf(buf, (size_t)n + 1, fmt, again);
    va_end(again);
    *out = buf;
    return n;
}

int asprintf(char **out, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vasprintf(out, fmt, ap);
    va_end(ap);
    return n;
}

/* ---- FILE streams ----
 * Small and simple: reading takes the whole file into memory at fopen;
 * writing gathers it all and saves it at fclose (GS/OS replaces a file's
 * contents on close anyway). Enough for the settings files borrowed code
 * reads. */

struct gs_stdio_file {
    int    fd;          /* open for writing, else -1 */
    char  *data;
    size_t size, room, at;
    int    eof;
};

/* stdout and stderr: the program's output, as printf's. */
#define FD_OUTPUT (-2)
static FILE program_output = { .fd = FD_OUTPUT };
FILE *stdout = &program_output, *stderr = &program_output;
/* stdin: programs have no input stream, so it is always at its end. */
static FILE no_input = { .fd = -1, .eof = 1 };
FILE *stdin = &no_input;


FILE *fopen(const char *path, const char *mode)
{
    FILE *f = calloc(1, sizeof(FILE));
    if (!f)
        return NULL;
    f->fd = -1;
    if (mode[0] == 'r') {
        int fd = gs_open(path, GS_OPEN_READ, NULL);
        if (fd < 0) {
            free(f);
            errno = ENOENT;
            return NULL;
        }
        for (;;) {
            if (f->size + 4096 > f->room) {
                size_t room = f->room ? f->room * 2 : 8192;
                char *more = realloc(f->data, room);
                if (!more)
                    break;
                f->data = more;
                f->room = room;
            }
            i64 n = gs_read(fd, f->data + f->size, f->room - f->size);
            if (n <= 0)
                break;
            f->size += (size_t)n;
        }
        gs_close(fd);
        return f;
    }
    if (mode[0] == 'w' || mode[0] == 'a') {
        f->fd = gs_open(path, GS_OPEN_WRITE, NULL);
        if (f->fd < 0)
            f->fd = gs_create(path, NULL) < 0 ? -1 : gs_open(path, GS_OPEN_WRITE, NULL);
        if (f->fd >= 0)
            return f;
    }
    free(f);
    errno = mode[0] != 'r' ? EACCES : EINVAL;
    return NULL;
}

int fclose(FILE *f)
{
    int r = 0;
    if (f->fd == FD_OUTPUT)
        return 0;
    if (f->fd >= 0) {
        if (f->size && gs_write(f->fd, f->data, f->size) != (i64)f->size)
            r = EOF;
        if (gs_close(f->fd) < 0)
            r = EOF;
    }
    free(f->data);
    free(f);
    return r;
}

int feof(FILE *f)
{
    return f->eof;
}

int fgetc(FILE *f)
{
    if (f->fd >= 0 || f->at >= f->size) {
        f->eof = 1;
        return EOF;
    }
    return (unsigned char)f->data[f->at++];
}

char *fgets(char *buf, int size, FILE *f)
{
    int n = 0;
    while (n < size - 1) {
        int c = fgetc(f);
        if (c == EOF)
            break;
        buf[n++] = (char)c;
        if (c == '\n')
            break;
    }
    if (size > 0)
        buf[n] = 0;
    return n ? buf : NULL;
}

size_t fread(void *buf, size_t size, size_t count, FILE *f)
{
    if (!size || f->fd >= 0)
        return 0;
    size_t left = f->size - f->at, want = size * count;
    if (want > left) {
        want = left - left % size;
        f->eof = 1;
    }
    memcpy(buf, f->data + f->at, want);
    f->at += want;
    return want / size;
}

size_t fwrite(const void *buf, size_t size, size_t count, FILE *f)
{
    size_t len = size * count;
    if (f->fd == FD_OUTPUT) {
        if (len)
            printf("%.*s", (int)len, (const char *)buf);
        return count;
    }
    if (f->fd < 0 || !len)
        return 0;
    if (f->size + len > f->room) {
        size_t room = f->room ? f->room : 8192;
        while (room < f->size + len)
            room *= 2;
        char *more = realloc(f->data, room);
        if (!more)
            return 0;
        f->data = more;
        f->room = room;
    }
    memcpy(f->data + f->size, buf, len);
    f->size += len;
    return count;
}

int fputc(int c, FILE *f)
{
    unsigned char b = (unsigned char)c;
    return fwrite(&b, 1, 1, f) == 1 ? b : EOF;
}

/* Seeking works on files open for reading (they are all in memory). */
int fseek(FILE *f, long offset, int whence)
{
    if (f->fd != -1) {
        errno = ESPIPE;
        return -1;
    }
    long base = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? (long)f->at : (long)f->size;
    long to = base + offset;
    if (whence > SEEK_END || to < 0) {
        errno = EINVAL;
        return -1;
    }
    f->at = (size_t)to > f->size ? f->size : (size_t)to;
    f->eof = 0;
    return 0;
}

long ftell(FILE *f)
{
    return f->fd == -1 ? (long)f->at : (long)f->size;
}

int fflush(FILE *f)
{
    (void)f;
    return 0;
}

int ferror(FILE *f)
{
    (void)f;
    return 0;    /* failures show in the counts fread and fwrite return */
}

void setbuf(FILE *f, char *buf)
{
    (void)f;
    (void)buf;
}

void rewind(FILE *f)
{
    fseek(f, 0, SEEK_SET);
}

int fputs(const char *s, FILE *f)
{
    size_t len = strlen(s);
    return fwrite(s, 1, len, f) == len ? 0 : EOF;
}

int vfprintf(FILE *f, const char *fmt, va_list ap)
{
    char *s;
    int n = vasprintf(&s, fmt, ap);
    if (n < 0)
        return -1;
    if (fwrite(s, 1, (size_t)n, f) != (size_t)n)
        n = -1;
    free(s);
    return n;
}

int fprintf(FILE *f, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vfprintf(f, fmt, ap);
    va_end(ap);
    return n;
}

/* ---- Ending ---- */

/* atexit: up to 32 functions, run newest first by exit. */
static void (*at_exit[32])(void);
static int at_exit_count;

int atexit(void (*fn)(void))
{
    if (at_exit_count == 32)
        return -1;
    at_exit[at_exit_count++] = fn;
    return 0;
}

void exit(int code)
{
    while (at_exit_count > 0)
        at_exit[--at_exit_count]();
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

/* The file's descriptor: only files open for writing have one. */
int fileno(FILE *fp)
{
    return fp ? fp->fd : -1;
}

/* A FILE over an open descriptor: writing only, as GS/OS files are
   read whole by fopen. */
FILE *fdopen(int fd, const char *mode)
{
    if (fd < 0 || mode[0] == 'r') {
        errno = EINVAL;
        return NULL;
    }
    FILE *f = calloc(1, sizeof(FILE));
    if (!f)
        return NULL;
    f->fd = fd;
    return f;
}
