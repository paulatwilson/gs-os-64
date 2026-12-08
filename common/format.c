/* Shared printf-style formatting. */

#include "format.h"

static usize text_len(const char *s)
{
    usize n = 0;
    while (s[n])
        n++;
    return n;
}

static void out_padded(void (*put)(char, void *), void *ctx, const char *s, usize len,
                       int width, bool left, char pad)
{
    int gap = width - (int)len;
    if (!left)
        while (gap-- > 0)
            put(pad, ctx);
    for (usize i = 0; i < len; i++)
        put(s[i], ctx);
    if (left)
        while (gap-- > 0)
            put(' ', ctx);
}

static usize to_text(char *buf, u64 v, unsigned base)
{
    char tmp[24];
    usize n = 0;
    do {
        unsigned d = v % base;
        tmp[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
        v /= base;
    } while (v);
    for (usize i = 0; i < n; i++)
        buf[i] = tmp[n - 1 - i];
    return n;
}

void vformat(void (*put)(char c, void *ctx), void *ctx, const char *fmt, va_list ap)
{
    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            put(*fmt, ctx);
            continue;
        }
        fmt++;

        bool left = false;
        char pad = ' ';
        int width = 0;
        if (*fmt == '-') { left = true; fmt++; }
        if (*fmt == '0') { pad = '0'; fmt++; }
        if (*fmt == '*') {                  /* width given as an argument */
            width = va_arg(ap, int);
            if (width < 0) { left = true; width = -width; }
            fmt++;
        }
        while (*fmt >= '0' && *fmt <= '9')
            width = width * 10 + (*fmt++ - '0');

        char buf[24];
        usize n;
        switch (*fmt) {
        case 's': {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            out_padded(put, ctx, s, text_len(s), width, left, ' ');
            break;
        }
        case 'c':
            buf[0] = (char)va_arg(ap, int);
            out_padded(put, ctx, buf, 1, width, left, ' ');
            break;
        case 'd': {
            i64 v = va_arg(ap, int);
            usize off = 0;
            if (v < 0) { buf[off++] = '-'; v = -v; }
            n = off + to_text(buf + off, (u64)v, 10);
            out_padded(put, ctx, buf, n, width, left, pad);
            break;
        }
        case 'u':
            n = to_text(buf, va_arg(ap, unsigned), 10);
            out_padded(put, ctx, buf, n, width, left, pad);
            break;
        case 'l':           /* %lu, %ld, %lx: 64-bit; %llu and %zu are too */
        case 'z':
            fmt++;
            if (*fmt == 'l')
                fmt++;
            if (*fmt == 'd') {
                i64 v = va_arg(ap, i64);
                usize off = 0;
                if (v < 0) { buf[off++] = '-'; v = -v; }
                n = off + to_text(buf + off, (u64)v, 10);
            } else {
                n = to_text(buf, va_arg(ap, u64), *fmt == 'x' ? 16 : 10);
            }
            out_padded(put, ctx, buf, n, width, left, pad);
            break;
        case 'x':
            n = to_text(buf, va_arg(ap, unsigned), 16);
            out_padded(put, ctx, buf, n, width, left, pad);
            break;
        case 'p':
            put('0', ctx);
            put('x', ctx);
            n = to_text(buf, (u64)va_arg(ap, void *), 16);
            out_padded(put, ctx, buf, n, width, left, pad);
            break;
        case '%':
            put('%', ctx);
            break;
        default:
            put('?', ctx);
            break;
        }
    }
}
