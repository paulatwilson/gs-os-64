/* libgs's decimals on the Mac (make test-decimals), under the address
 * checker: our strtod (David Gay's dtoa.c) and the shared formatter's
 * %e %f %g, against the Mac's own C library, which is exact too.
 * dtoa.c is built with its names changed (dt_...), so both can be in one
 * program. */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "format.h"

double dt_strtod(const char *s, char **end);

static u64 rng = 1;
static u64 next(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return rng;
}

struct out { char buf[512]; size_t n; };
static void put(char c, void *ctx)
{
    struct out *o = ctx;
    if (o->n < sizeof(o->buf) - 1)
        o->buf[o->n++] = c;
    o->buf[o->n] = 0;
}

static void ours(struct out *o, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    o->n = 0;
    o->buf[0] = 0;
    vformat(put, o, fmt, ap);
    va_end(ap);
}

static long checked, wrong;

static void compare(const char *fmt, double v)
{
    char want[512];
    struct out got;
    /* C may write NaN with a sign (glibc does, as -nan) or without: ours
     * never has one, so C is asked about NaN without its sign. */
    snprintf(want, sizeof(want), fmt, isnan(v) ? fabs(v) : v);
    ours(&got, fmt, v);
    checked++;
    if (strcmp(want, got.buf)) {
        if (wrong++ < 20)
            printf("%s of %a: C says \"%s\", ours \"%s\"\n", fmt, v, want, got.buf);
    }
}

/* Precision on %s: at most that many bytes, never past the end. */
static void compare_text(const char *fmt, int prec, const char *text)
{
    char want[512];
    struct out got;
    snprintf(want, sizeof(want), fmt, prec, text);
    ours(&got, fmt, prec, text);
    checked++;
    if (strcmp(want, got.buf) && wrong++ < 20)
        printf("%s of %d, \"%s\": C says \"%s\", ours \"%s\"\n", fmt, prec, text, want, got.buf);
}

static void read_back(const char *text)
{
    char *e1, *e2;
    double a = strtod(text, &e1), b = dt_strtod(text, &e2);
    checked++;
    if (memcmp(&a, &b, sizeof a) || e1 - text != e2 - text) {
        if (wrong++ < 20)
            printf("strtod(\"%s\"): C says %a (%d read), ours %a (%d read)\n", text, a, (int)(e1 - text), b,
                   (int)(e2 - text));
    }
}

static double any_double(void)
{
    switch (next() % 4) {
    case 0: {                               /* any bits at all */
        u64 bits = next();
        double d;
        memcpy(&d, &bits, sizeof d);
        return d;
    }
    case 1:                                 /* everyday sizes */
        return ((double)(int64_t)next() / 1e15) * pow(10, (int)(next() % 13) - 6);
    case 2:                                 /* whole numbers and halves */
        return (double)((int64_t)(next() % 2000001) - 1000000) / 2;
    default:                                /* round decimals */
        return (double)((int64_t)(next() % 200001) - 100000) / pow(10, (int)(next() % 8));
    }
}

int main(int argc, char **argv)
{
    long rounds = argc > 1 ? atol(argv[1]) : 200000;
    static const char *const fmts[] = {
        "%g", "%e", "%f", "%.0f", "%.1f", "%.3f", "%.17g", "%.15g", "%.0e", "%.20e", "%.3g", "%.0g",
        "%G", "%E", "%12.4f", "%-12.4f|", "%012.4f", "%012g", "%lf", "%.40f", "%20.10e", "%-9g|",
    };
    static const double fixed[] = {
        0.0, -0.0, 1.0, -1.0, 0.1, 0.5, 1.5, 2.5, 9.5, 99.5, 999999.5, 1e21, 1e22, 1e-5, 1e-4, 123456.0,
        1234567.0, 0.30000000000000004, 1e308, 1.7976931348623157e308, 5e-324, 2.2250738585072014e-308,
        9.999999e-5, 0.00001, 100000.0, 999999.0, 9999995.0, 0.000123456,
    };
    double specials[] = { INFINITY, -INFINITY, NAN };
    size_t nf = sizeof(fmts) / sizeof(fmts[0]);
    for (size_t f = 0; f < nf; f++) {
        for (size_t i = 0; i < sizeof(fixed) / sizeof(fixed[0]); i++)
            compare(fmts[f], fixed[i]);
        for (size_t i = 0; i < 3; i++)
            compare(fmts[f], specials[i]);
    }
    for (long r = 0; r < rounds; r++)
        compare(fmts[next() % nf], any_double());

    for (int prec = -1; prec < 8; prec++) {
        compare_text("%.*s|", prec, "hello");
        compare_text("%8.*s|", prec, "hello");
        compare_text("%-8.*s|", prec, "");
    }

    /* Reading back: %.17g always gives text that reads back to the same
     * number; then shorter text, which needs rounding, and odd text. */
    static const char *const texts[] = {
        "0", "-0", "1", "0.1", "1e308", "1.8e308", "1e-400", "4.9e-324", "2.4703282292062327e-324",
        "2.4703282292062328e-324", "2.2250738585072011e-308", "9007199254740993", "0x1.8p1", "inf", "-Infinity",
        "nan", "  42abc", "1e", ".5", "5.", "-.e3", "+3.25e+2", "123456789012345678901234567890",
        "0.30000000000000004", "8.3e26", "6.3876e-16",
    };
    for (size_t i = 0; i < sizeof(texts) / sizeof(texts[0]); i++)
        read_back(texts[i]);
    for (long r = 0; r < rounds; r++) {
        char text[64];
        double v = any_double();
        int digits = (r & 1) ? 17 : (int)(next() % 20) + 1;
        snprintf(text, sizeof text, "%.*g", digits, v);
        read_back(text);
    }

    if (wrong) {
        printf("decimals: %ld of %ld wrong\n", wrong, checked);
        return 1;
    }
    printf("decimals: %ld checks, every one the same as the C library\n", checked);
    return 0;
}
