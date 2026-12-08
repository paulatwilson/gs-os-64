/* The Maths library: the C behind /Libraries/Maths (tinker/lib/Maths.tnkl),
 * on libgs's math.h. A decimal result goes back to made code, which stops
 * on infinity or NaN with the caller's line (sqrt(-1)). floor, ceil and
 * round give an int (Paul's choice), and stop here, at tk_rt_where, if it
 * doesn't fit. */

#include "runtime.h"
#include <math.h>

/* A whole decimal as an int: it fits if -2^63 <= w < 2^63. */
static i64 whole(double w)
{
    if (!(w >= -9223372036854775808.0 && w < 9223372036854775808.0))
        tk_rt_stop_here(TK_STOP_OVERFLOW);
    return (i64)w;
}

double tinker_sqrt(double x) { return sqrt(x); }
double tinker_abs(double x) { return fabs(x); }
i64 tinker_floor(double x) { return whole(floor(x)); }
i64 tinker_ceil(double x) { return whole(ceil(x)); }

/* Halves go away from zero, as C's round: round(2.5) is 3, round(-2.5) is
 * -3. Worked out from the cut-off part, which is exact (x + 0.5 isn't:
 * 0.49999999999999994 + 0.5 rounds up to 1). */
i64 tinker_round(double x)
{
    double w = trunc(x), part = x - w;
    if (part >= 0.5)
        w += 1;
    else if (part <= -0.5)
        w -= 1;
    return whole(w);
}

double tinker_pow(double x, double y) { return pow(x, y); }
double tinker_sin(double x) { return sin(x); }
double tinker_cos(double x) { return cos(x); }
double tinker_tan(double x) { return tan(x); }
double tinker_atan2(double y, double x) { return atan2(y, x); }
double tinker_log(double x) { return log(x); }
double tinker_exp(double x) { return exp(x); }
