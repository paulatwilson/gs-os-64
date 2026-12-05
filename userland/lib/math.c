/* libgs maths: sine and cosine.
 *
 * The angle is brought into -pi/4 to pi/4 (by quarter turns), where short
 * polynomials are accurate to about one part in ten million: plenty for
 * drawing, where a dot is the smallest thing anyone sees. */

#include "math.h"

/* sin and cos for -pi/4 <= x <= pi/4 (Taylor series, enough terms). */
static double sin_small(double x)
{
    double x2 = x * x;
    return x * (1 - x2 / 6 * (1 - x2 / 20 * (1 - x2 / 42 * (1 - x2 / 72))));
}

static double cos_small(double x)
{
    double x2 = x * x;
    return 1 - x2 / 2 * (1 - x2 / 12 * (1 - x2 / 30 * (1 - x2 / 56 * (1 - x2 / 90))));
}

/* Which quarter turn x is nearest, and what's left over. */
static long quarter(double x, double *rest)
{
    double q = floor(x / (M_PI / 2) + 0.5);
    *rest = x - q * (M_PI / 2);
    return (long)q;
}

float sinf(float x)
{
    double r;
    switch (quarter(x, &r) & 3) {
    case 0:  return (float)sin_small(r);
    case 1:  return (float)cos_small(r);
    case 2:  return (float)-sin_small(r);
    default: return (float)-cos_small(r);
    }
}

float cosf(float x)
{
    double r;
    switch (quarter(x, &r) & 3) {
    case 0:  return (float)cos_small(r);
    case 1:  return (float)-sin_small(r);
    case 2:  return (float)-cos_small(r);
    default: return (float)sin_small(r);
    }
}
