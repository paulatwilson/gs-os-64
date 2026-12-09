/* sscanf and vsscanf, for code we borrow (NetSurf): reading numbers and
 * words out of a string. All the usual conversions: d i u o x X c s [ n p,
 * and the decimals a e f g (through strtod), with widths, * to skip, and
 * the sizes hh h l ll j z t L. */

#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>
#include <stddef.h>

enum size { SZ_HH, SZ_H, SZ_DEF, SZ_L, SZ_LL, SZ_J, SZ_Z, SZ_T, SZ_BIGL };

static void store_int(void *p, enum size sz, unsigned long long v)
{
    switch (sz) {
    case SZ_HH:   *(char *)p = (char)v; break;
    case SZ_H:    *(short *)p = (short)v; break;
    case SZ_DEF:  *(int *)p = (int)v; break;
    case SZ_L:    *(long *)p = (long)v; break;
    case SZ_LL:
    case SZ_BIGL: *(long long *)p = (long long)v; break;
    case SZ_J:    *(intmax_t *)p = (intmax_t)v; break;
    case SZ_Z:    *(size_t *)p = (size_t)v; break;
    case SZ_T:    *(ptrdiff_t *)p = (ptrdiff_t)v; break;
    }
}

/* A whole number of the given base (0: as C writes it) from at most
 * `width` characters. Returns how many characters it used, 0 if none. */
static size_t scan_int(const char *s, size_t width, int base, unsigned long long *out)
{
    size_t i = 0;
    int neg = 0;
    unsigned long long v = 0;
    if (i < width && (s[i] == '+' || s[i] == '-'))
        neg = s[i++] == '-';
    if ((base == 0 || base == 16) && i + 1 < width && s[i] == '0' && (s[i + 1] == 'x' || s[i + 1] == 'X')
        && i + 2 < width && isxdigit((unsigned char)s[i + 2])) {
        base = 16;
        i += 2;
    } else if (base == 0) {
        base = (i < width && s[i] == '0') ? 8 : 10;
    }
    size_t digits = 0;
    while (i < width && s[i]) {
        int c = (unsigned char)s[i], d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'z') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'Z') d = c - 'A' + 10;
        else break;
        if (d >= base)
            break;
        v = v * (unsigned)base + (unsigned)d;
        i++;
        digits++;
    }
    if (!digits)
        return 0;
    *out = neg ? (unsigned long long)-(long long)v : v;
    return i;
}

int vsscanf(const char *str, const char *fmt, va_list ap)
{
    const char *s = str;
    int assigned = 0, any = 0;

    while (*fmt) {
        if (isspace((unsigned char)*fmt)) {
            while (isspace((unsigned char)*fmt))
                fmt++;
            while (isspace((unsigned char)*s))
                s++;
            continue;
        }
        if (*fmt != '%' || fmt[1] == '%') {
            if (*fmt == '%') {
                fmt++;
                while (isspace((unsigned char)*s))
                    s++;
            }
            if (*s != *fmt)
                break;
            s++;
            fmt++;
            continue;
        }
        fmt++;

        int skip = 0;
        if (*fmt == '*') {
            skip = 1;
            fmt++;
        }
        size_t width = 0;
        while (isdigit((unsigned char)*fmt))
            width = width * 10 + (size_t)(*fmt++ - '0');
        enum size sz = SZ_DEF;
        switch (*fmt) {
        case 'h': sz = fmt[1] == 'h' ? (fmt++, SZ_HH) : SZ_H; fmt++; break;
        case 'l': sz = fmt[1] == 'l' ? (fmt++, SZ_LL) : SZ_L; fmt++; break;
        case 'j': sz = SZ_J; fmt++; break;
        case 'z': sz = SZ_Z; fmt++; break;
        case 't': sz = SZ_T; fmt++; break;
        case 'L': sz = SZ_BIGL; fmt++; break;
        case 'q': sz = SZ_LL; fmt++; break;
        }
        char conv = *fmt++;
        if (!conv)
            break;

        if (conv == 'n') {
            if (!skip)
                store_int(va_arg(ap, void *), sz, (unsigned long long)(s - str));
            continue;
        }
        if (conv != 'c' && conv != '[')
            while (isspace((unsigned char)*s))
                s++;
        if (!*s)
            return any ? assigned : EOF;
        size_t limit = width ? width : (size_t)-1;

        switch (conv) {
        case 'd': case 'i': case 'u': case 'o': case 'x': case 'X': case 'p': {
            int base = conv == 'd' || conv == 'u' ? 10 : conv == 'i' ? 0 : conv == 'o' ? 8 : 16;
            unsigned long long v;
            size_t used = scan_int(s, limit, base, &v);
            if (!used)
                return assigned;
            s += used;
            if (!skip) {
                if (conv == 'p')
                    *va_arg(ap, void **) = (void *)(uintptr_t)v;
                else
                    store_int(va_arg(ap, void *), sz, v);
                assigned++;
            }
            break;
        }
        case 'a': case 'e': case 'f': case 'g': case 'A': case 'E': case 'F': case 'G': {
            char buf[512];
            size_t n = strlen(s);
            if (n > limit) n = limit;
            if (n > sizeof buf - 1) n = sizeof buf - 1;
            memcpy(buf, s, n);
            buf[n] = 0;
            char *end;
            double v = strtod(buf, &end);
            if (end == buf)
                return assigned;
            s += end - buf;
            if (!skip) {
                if (sz == SZ_L)
                    *va_arg(ap, double *) = v;
                else if (sz == SZ_BIGL)
                    *va_arg(ap, long double *) = v;
                else
                    *va_arg(ap, float *) = (float)v;
                assigned++;
            }
            break;
        }
        case 'c': {
            size_t n = width ? width : 1;
            char *out = skip ? NULL : va_arg(ap, char *);
            size_t i = 0;
            for (; i < n && s[i]; i++)
                if (out)
                    out[i] = s[i];
            if (i < n)
                return assigned;
            s += n;
            if (out)
                assigned++;
            break;
        }
        case 's': {
            char *out = skip ? NULL : va_arg(ap, char *);
            size_t i = 0;
            while (i < limit && s[i] && !isspace((unsigned char)s[i])) {
                if (out)
                    out[i] = s[i];
                i++;
            }
            if (out) {
                out[i] = 0;
                assigned++;
            }
            s += i;
            break;
        }
        case '[': {
            int invert = 0;
            unsigned char set[256] = {0};
            if (*fmt == '^') {
                invert = 1;
                fmt++;
            }
            if (*fmt == ']')
                set[(unsigned char)*fmt++] = 1;
            while (*fmt && *fmt != ']') {
                if (fmt[1] == '-' && fmt[2] && fmt[2] != ']') {
                    for (int c = (unsigned char)fmt[0]; c <= (unsigned char)fmt[2]; c++)
                        set[c] = 1;
                    fmt += 3;
                } else {
                    set[(unsigned char)*fmt++] = 1;
                }
            }
            if (*fmt == ']')
                fmt++;
            char *out = skip ? NULL : va_arg(ap, char *);
            size_t i = 0;
            while (i < limit && s[i] && set[(unsigned char)s[i]] != invert) {
                if (out)
                    out[i] = s[i];
                i++;
            }
            if (!i)
                return assigned;
            if (out) {
                out[i] = 0;
                assigned++;
            }
            s += i;
            break;
        }
        default:
            return assigned;
        }
        any = 1;
    }
    return assigned;
}

int sscanf(const char *str, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsscanf(str, fmt, ap);
    va_end(ap);
    return n;
}
