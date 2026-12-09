/* The system log, for programs (docs/system-log-spec.md): writing lines,
 * and reading them back (systemlog.h does the text). */

#include <stdarg.h>
#include "gs.h"

static inline i64 call4(u64 n, u64 a0, u64 a1, u64 a2, u64 a3)
{
    register u64 x8 __asm__("x8") = n;
    register u64 x0 __asm__("x0") = a0;
    register u64 x1 __asm__("x1") = a1;
    register u64 x2 __asm__("x2") = a2;
    register u64 x3 __asm__("x3") = a3;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3) : "memory");
    return (i64)x0;
}

int gs_log_line(int kind, const char *text, usize len)
{
    return (int)call4(GS_CALL_LOG, GS_LOG_WRITE, (u64)text, len, (u64)kind);
}

/* Take the colour codes out, and spaces at either end, and a "[name] "
 * tag at the start (the log already says where a line came from). */
static usize plain(char *s, usize n)
{
    usize o = 0;
    for (usize i = 0; i < n; i++) {
        if (s[i] == 0x1b) {
            i++;
            if (i < n && s[i] == '[')
                while (i + 1 < n && !(s[i + 1] >= 0x40 && s[i + 1] <= 0x7e))
                    i++;
            i++;                              /* the final letter */
            continue;
        }
        s[o++] = s[i];
    }
    usize start = 0;
    while (start < o && (s[start] == ' ' || s[start] == '\n' || s[start] == '\r'))
        start++;
    if (start < o && s[start] == '[') {
        usize close = start;
        while (close < o && s[close] != ']' && s[close] != ' ')
            close++;
        if (close < o && s[close] == ']' && close + 1 < o && s[close + 1] == ' ')
            start = close + 2;
    }
    while (o > start && (s[o - 1] == ' ' || s[o - 1] == '\n' || s[o - 1] == '\r'))
        o--;
    for (usize i = start; i < o; i++)
        s[i - start] = s[i];
    return o > start ? o - start : 0;
}

static int vlog(int kind, const char *fmt, va_list ap)
{
    char text[GS_LOG_TEXT_MAX + 1];
    int n = vsnprintf(text, sizeof(text), fmt, ap);
    usize len = n < 0 ? 0 : (usize)n < sizeof(text) ? (usize)n : sizeof(text) - 1;
    return gs_log_line(kind, text, len);
}

int gs_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vlog(GS_LOG_INFO, fmt, ap);
    va_end(ap);
    return r;
}

int gs_log_warning(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vlog(GS_LOG_WARNING, fmt, ap);
    va_end(ap);
    return r;
}

int gs_log_printf(int kind, const char *fmt, ...)
{
    char text[GS_LOG_TEXT_MAX + 64];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(text, sizeof(text), fmt, ap);
    va_end(ap);
    usize len = n < 0 ? 0 : (usize)n < sizeof(text) ? (usize)n : sizeof(text) - 1;
    gs_write(GS_STDOUT, text, len);
    gs_log_line(kind, text, plain(text, len));
    return n;
}

i64 gs_log_read(void *buffer, usize size, u64 from)
{
    return call4(GS_CALL_LOG, GS_LOG_READ, (u64)buffer, size, from);
}

i64 gs_log_crash(void *buffer, usize size)
{
    return call4(GS_CALL_LOG, GS_LOG_CRASH, (u64)buffer, size, 0);
}

int gs_log_take(void)
{
    return (int)call4(GS_CALL_LOG, GS_LOG_TAKE, 0, 0, 0);
}

i64 gs_log_stops(void *buffer, usize size, u64 from)
{
    return call4(GS_CALL_LOG, GS_LOG_STOPS, (u64)buffer, size, from);
}

int gs_log_stops_bell(int bell)
{
    return (int)call4(GS_CALL_LOG, GS_LOG_STOPS_BELL, (u64)(i64)bell, 0, 0);
}

int gs_log_crash_test(void)
{
    return (int)call4(GS_CALL_LOG, GS_LOG_CRASH_TEST, 0, 0, 0);
}
