/* libgs maths: the decimal functions that aren't single instructions.
 *
 * Each brings its number into a small range where a short series is
 * accurate to about 1 part in 10^10, then puts the answer back: plenty for
 * drawing, where a dot is the smallest thing anyone sees. Written for
 * GS/OS 64; the methods are the textbook ones. */

#include "math.h"
#include "types.h"

#define LN2 0.69314718055994530942

/* ---- Sine and cosine ---- */

/* For -pi/4 <= x <= pi/4 (Taylor series, enough terms). */
static double sin_small(double x)
{
    double x2 = x * x;
    return x * (1 - x2 / 6 * (1 - x2 / 20 * (1 - x2 / 42 * (1 - x2 / 72 * (1 - x2 / 110)))));
}

static double cos_small(double x)
{
    double x2 = x * x;
    return 1 - x2 / 2 * (1 - x2 / 12 * (1 - x2 / 30 * (1 - x2 / 56 * (1 - x2 / 90 * (1 - x2 / 132)))));
}

/* Which quarter turn x is nearest, and what's left over. */
static long quarter(double x, double *rest)
{
    double q = floor(x / (M_PI / 2) + 0.5);
    *rest = x - q * (M_PI / 2);
    return (long)q;
}

double sin(double x)
{
    double r;
    switch (quarter(x, &r) & 3) {
    case 0:  return sin_small(r);
    case 1:  return cos_small(r);
    case 2:  return -sin_small(r);
    default: return -cos_small(r);
    }
}

double cos(double x)
{
    double r;
    switch (quarter(x, &r) & 3) {
    case 0:  return cos_small(r);
    case 1:  return -sin_small(r);
    case 2:  return -cos_small(r);
    default: return sin_small(r);
    }
}

float sinf(float x) { return (float)sin(x); }
float cosf(float x) { return (float)cos(x); }
double tan(double x) { return sin(x) / cos(x); }
float tanf(float x) { return (float)tan(x); }

/* ---- Angles from ratios ---- */

double atan(double x)
{
    if (x < 0)
        return -atan(-x);
    if (x > 1)
        return M_PI / 2 - atan(1 / x);
    double base = 0;
    if (x > 0.26794919243112270) {          /* tan(pi/12): shift down by pi/6 */
        const double r3 = 1.73205080756887729;
        x = (x * r3 - 1) / (x + r3);
        base = M_PI / 6;
    }
    double x2 = x * x, term = x, sum = 0;
    for (int n = 1; n <= 21; n += 2) {      /* x - x^3/3 + x^5/5 ... */
        sum += term / n;
        term *= -x2;
    }
    return base + sum;
}

double acos(double x)
{
    if (x >= 1)
        return 0;
    if (x <= -1)
        return M_PI;
    return 2 * atan(sqrt((1 - x) / (1 + x)));
}

/* ---- Logs and powers ---- */

double log(double x)
{
    if (!(x > 0))
        return x == 0 ? -1.0 / 0.0 : 0.0 / 0.0;
    /* x = m * 2^e with 1 <= m < 2, from the number's own bits. */
    union { double d; u64 u; } v = { x };
    int e = (int)((v.u >> 52) & 0x7ff) - 1023;
    if (e == -1023) {                       /* very small: scale up first */
        return log(x * 4503599627370496.0) - 52 * LN2;
    }
    v.u = (v.u & ~(0x7ffULL << 52)) | (1023ULL << 52);
    double m = v.d;
    if (m > 1.41421356237309505) {          /* keep m near 1 */
        m /= 2;
        e++;
    }
    double s = (m - 1) / (m + 1), s2 = s * s, term = s, sum = 0;
    for (int n = 1; n <= 21; n += 2) {      /* log m = 2 (s + s^3/3 + ...) */
        sum += term / n;
        term *= s2;
    }
    return e * LN2 + 2 * sum;
}

double exp(double x)
{
    if (x > 709)
        return 1.0 / 0.0;
    if (x < -745)
        return 0;
    double k = floor(x / LN2 + 0.5);        /* x = k ln2 + r, |r| <= ln2/2 */
    double r = x - k * LN2, term = 1, sum = 1;
    for (int n = 1; n <= 14; n++) {
        term *= r / n;
        sum += term;
    }
    /* times 2^k, in steps so the scale itself never overflows */
    long ki = (long)k;
    while (ki > 1000) { sum *= 0x1p1000; ki -= 1000; }
    while (ki < -1000) { sum *= 0x1p-1000; ki += 1000; }
    union { double d; u64 u; } v = { .u = (u64)(ki + 1023) << 52 };
    return sum * v.d;
}

double pow(double x, double y)
{
    if (y == 0)
        return 1;
    if (x == 0)
        return y > 0 ? 0 : 1.0 / 0.0;
    if (x < 0) {
        if (y != trunc(y))
            return 0.0 / 0.0;               /* no real answer */
        double r = exp(y * log(-x));
        return fmod(y, 2) != 0 ? -r : r;
    }
    return exp(y * log(x));
}

double fmod(double x, double y)
{
    if (y == 0 || x != x || y != y || fabs(x) == 1.0 / 0.0)
        return 0.0 / 0.0;
    /* Exact, as C's fmod is: take away the biggest y * 2^k that fits, and
     * again, until less than y is left. Each step is exact, because what
     * is taken away is between half and all of what's there. */
    double ax = fabs(x), ay = fabs(y);
    while (ax >= ay) {
        double t = ay;
        while (t * 2 <= ax)
            t *= 2;
        ax -= t;
    }
    return x < 0 ? -ax : ax;
}

/* The angle of the point (x, y) from the x axis, -pi to pi. */
double atan2(double y, double x)
{
    if (x > 0)
        return atan(y / x);
    if (x < 0)
        return y >= 0 ? atan(y / x) + M_PI : atan(y / x) - M_PI;
    if (y > 0)
        return M_PI / 2;
    if (y < 0)
        return -M_PI / 2;
    return 0;
}

float atan2f(float y, float x) { return (float)atan2(y, x); }
