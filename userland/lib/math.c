/* libgs maths: the decimal functions that aren't single instructions.
 *
 * sin, cos, tan, atan, atan2, acos, log, exp, pow and scalbn are musl's,
 * borrowed unchanged (userland/third_party/musl-math, Paul's choice,
 * 8 Dec 2026): within a unit in the last place, and exact where the
 * answer is (pow(2, 10) is 1024). Until then libgs had its own short
 * series, good to about 1 part in 10^10, which was enough for drawing but
 * not for Tinker, which prints a decimal's exact shortest text.
 *
 * Here: fmod, and the float versions, which work in double. */

#include "math.h"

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

float sinf(float x) { return (float)sin(x); }
float cosf(float x) { return (float)cos(x); }
float tanf(float x) { return (float)tan(x); }
float atan2f(float y, float x) { return (float)atan2(y, x); }
