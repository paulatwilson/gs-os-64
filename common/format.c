/* Shared printf-style formatting. */

#include "format.h"

#ifdef FORMAT_DECIMALS
#include "dtoa.h"
#endif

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

#ifdef FORMAT_DECIMALS
/* %e, %f and %g, as in C, from dtoa's exact digits (programs only: built
 * with FORMAT_DECIMALS, which the kernel never is). The digits are laid
 * out once: a sign, the whole part, the point and the decimals, then the
 * exponent; their length is worked out first, for the width. */
struct decimal {
    const char *digits;         /* from dtoa: no point, no trailing zeros */
    int len, decpt;             /* the point goes decpt digits in */
    bool neg;
};

/* The digit at place i, counting the first digit as 0: zeros beyond
 * either end. */
static char digit_at(const struct decimal *d, int i)
{
    return i >= 0 && i < d->len ? d->digits[i] : '0';
}

static usize exponent_text(char *buf, int x, bool upper)
{
    usize n = 0;
    buf[n++] = upper ? 'E' : 'e';
    buf[n++] = x < 0 ? '-' : '+';
    if (x < 0)
        x = -x;
    if (x < 10)
        buf[n++] = '0';             /* at least two digits, as C does */
    return n + to_text(buf + n, (u64)x, 10);
}

/* Lay out d with `places` decimals: as d.ddd with an exponent when expo,
 * otherwise as ddd.ddd. */
static void out_decimal(void (*put)(char, void *), void *ctx, const struct decimal *d, int places, bool expo,
                        bool upper, int width, bool left, char pad)
{
    char ebuf[8];
    usize elen = 0;
    int whole = 1, first = 0;           /* digits before the point; place of the first */
    if (expo)
        elen = exponent_text(ebuf, d->len ? d->decpt - 1 : 0, upper);
    else if (d->decpt > 0)
        whole = d->decpt;
    else
        first = d->decpt - 1;           /* a lone 0 before the point */
    int total = d->neg + whole + (places > 0 ? 1 + places : 0) + (int)elen;
    int gap = width - total;
    if (!left && pad == ' ')
        for (; gap > 0; gap--)
            put(' ', ctx);
    if (d->neg)
        put('-', ctx);
    if (!left && pad == '0')
        for (; gap > 0; gap--)
            put('0', ctx);
    for (int i = 0; i < whole; i++)
        put(digit_at(d, first + i), ctx);
    if (places > 0)
        put('.', ctx);
    for (int i = 0; i < places; i++)
        put(digit_at(d, first + whole + i), ctx);
    for (usize i = 0; i < elen; i++)
        put(ebuf[i], ctx);
    for (; gap > 0; gap--)
        put(' ', ctx);
}

static void format_decimal(void (*put)(char, void *), void *ctx, double v, char conv, int prec, int width,
                           bool left, char pad)
{
    bool upper = conv == 'E' || conv == 'F' || conv == 'G';
    char kind = (char)(conv | 0x20);    /* e, f or g */
    if (prec < 0)
        prec = 6;
    if (kind == 'g' && prec == 0)
        prec = 1;
    int mode = kind == 'f' ? 3 : 2;
    int ndigits = kind == 'e' ? prec + 1 : prec;
    struct decimal d;
    int sign;
    char *end;
    char *digits = dtoa(v, mode, ndigits, &d.decpt, &sign, &end);
    if (!digits) {                      /* dtoa's memory ran out */
        out_padded(put, ctx, "?", 1, width, left, ' ');
        return;
    }
    d.digits = digits;
    d.len = (int)(end - digits);
    d.neg = sign != 0;
    if (d.decpt == DTOA_SPECIAL) {      /* infinity or NaN: no zero padding */
        const char *word = digits[0] == 'N' ? (upper ? "NAN" : "nan") : (upper ? "INF" : "inf");
        char buf[4];
        usize n = 0;
        if (d.neg && digits[0] != 'N')
            buf[n++] = '-';
        for (const char *w = word; *w; w++)
            buf[n++] = *w;
        out_padded(put, ctx, buf, n, width, left, ' ');
        freedtoa(digits);
        return;
    }
    if (d.len == 1 && digits[0] == '0')
        d.len = 0;                      /* zero: no digits at all */
    if (d.len == 0)
        d.decpt = 1;                    /* zero, or rounded away to zero */
    switch (kind) {
    case 'e':
        out_decimal(put, ctx, &d, prec, true, upper, width, left, pad);
        break;
    case 'f':
        out_decimal(put, ctx, &d, prec, false, upper, width, left, pad);
        break;
    default: {                          /* g: C's rule for which, then no trailing zeros */
        int x = d.decpt - 1;
        bool expo = x < -4 || x >= prec;
        int places = expo ? d.len - 1 : d.len - d.decpt;
        out_decimal(put, ctx, &d, places > 0 ? places : 0, expo, upper, width, left, pad);
        break;
    }
    }
    freedtoa(digits);
}
#endif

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
        int prec = -1;                      /* none given */
        if (*fmt == '.') {
            fmt++;
            prec = 0;
            if (*fmt == '*') {
                prec = va_arg(ap, int);     /* less than 0: as if none given */
                fmt++;
            }
            while (*fmt >= '0' && *fmt <= '9')
                prec = prec * 10 + (*fmt++ - '0');
        }

        char buf[24];
        usize n;
        switch (*fmt) {
        case 's': {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            usize len = 0;                  /* at most prec bytes, and never past the end */
            while (s[len] && (prec < 0 || len < (usize)prec))
                len++;
            out_padded(put, ctx, s, len, width, left, ' ');
            break;
        }
        case 'c':
            buf[0] = (char)va_arg(ap, int);
            out_padded(put, ctx, buf, 1, width, left, ' ');
            break;
        case 'd':
        case 'i': {         /* %i is %d */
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
#ifdef FORMAT_DECIMALS
            if (*fmt == 'f' || *fmt == 'e' || *fmt == 'g') {    /* %lf is %f */
                format_decimal(put, ctx, va_arg(ap, double), *fmt, prec, width, left, pad);
                break;
            }
#endif
            if (*fmt == 'd' || *fmt == 'i') {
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
#ifdef FORMAT_DECIMALS
        case 'e': case 'E':
        case 'f': case 'F':
        case 'g': case 'G':
            format_decimal(put, ctx, va_arg(ap, double), *fmt, prec, width, left, pad);
            break;
#endif
        case '%':
            put('%', ctx);
            break;
        default:
            put('?', ctx);
            break;
        }
    }
}
