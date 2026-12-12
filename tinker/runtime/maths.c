/* The Maths library: the C behind /Libraries/Maths (tinker/lib/Maths.tnkl),
 * on libgs's math.h. A decimal result goes back to made code, which stops
 * on infinity or NaN with the caller's line (sqrt(-1)). floor, ceil and
 * round give an int (Paul's choice), and stop here, at tk_rt_where, if it
 * doesn't fit. */

#include "runtime.h"
#include <math.h>
#include "gs.h"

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

/* A decimal's 64 bits and back, copied, not converted. Bits that aren't a
 * real number go back to made code, which stops on them. */
i64 tinker_floatBits(double x)
{
    i64 bits;
    __builtin_memcpy(&bits, &x, sizeof(bits));
    return bits;
}

double tinker_bitsFloat(i64 bits)
{
    double x;
    __builtin_memcpy(&x, &bits, sizeof(x));
    return x;
}

/* ---- random ----
 *
 * xoshiro256** (Blackman and Vigna, 2018, public domain), as JavaScript
 * engines use for Math.random: fast, so a game can call it thousands of
 * times a frame, and seeded once from GS/OS's random numbers
 * (gs_random), so each run is different. */

static u64 state[4];
static bool seeded;

static u64 turn(u64 x, int k)
{
    return x << k | x >> (64 - k);
}

double tinker_random(void)
{
    while (!seeded) {
        gs_random(state, sizeof(state));
        seeded = state[0] | state[1] | state[2] | state[3];     /* all 0 would stay 0 */
    }
    u64 out = turn(state[1] * 5, 7) * 9, t = state[1] << 17;
    state[2] ^= state[0];
    state[3] ^= state[1];
    state[1] ^= state[2];
    state[0] ^= state[3];
    state[2] ^= t;
    state[3] = turn(state[3], 45);
    return (double)(out >> 11) * 0x1.0p-53;     /* 53 bits: every float below 1 a step apart */
}
