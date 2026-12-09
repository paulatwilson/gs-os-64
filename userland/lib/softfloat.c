/* The compiler's helper for long double (IEEE quad, 128 bits, on AArch64)
 * to double, which compiler-rt would give: curl's printf uses it. Rounds
 * to nearest, ties to even, like the hardware. */

#include "gs.h"

double __trunctfdf2(long double value)
{
    union { long double q; struct { u64 lo, hi; } w; } in = { .q = value };
    u64 sign = in.w.hi >> 63;
    int exp = (int)((in.w.hi >> 48) & 0x7fff);
    u64 hi = in.w.hi & 0xffffffffffffULL;         /* top 48 of 112 mantissa bits */
    u64 lo = in.w.lo;
    u64 out;

    if (exp == 0x7fff) {                             /* infinity or NaN */
        u64 m = (hi << 4) | (lo >> 60);
        out = (0x7ffULL << 52) | ((hi | lo) ? (m | (1ULL << 51)) : 0);
    } else {
        /* The mantissa as 1.m, with 52 bits kept, a round bit and a
         * sticky bit for everything below. */
        u64 m = (hi << 4) | (lo >> 60);              /* 52 bits */
        u64 rest = lo << 4;                          /* the 60 below, left-aligned */
        int e = exp - 16383 + 1023;
        if (exp == 0)                                /* quad subnormals are far too small */
            e = -2000;
        if (e >= 0x7ff) {
            out = 0x7ffULL << 52;                    /* too big: infinity */
        } else if (e <= 0) {
            /* A double subnormal, or zero: shift the 1.m right. */
            int shift = 1 - e;
            u64 full = m | (1ULL << 52);
            if (exp == 0 || shift > 54) {
                out = 0;                             /* below half the smallest subnormal */
            } else {
                u64 kept = full >> shift;
                u64 lost = full & ((1ULL << shift) - 1);
                u64 half = 1ULL << (shift - 1);
                int sticky = rest != 0;
                if (lost > half || (lost == half && (sticky || (kept & 1))))
                    kept++;
                out = kept;                          /* may carry into the smallest normal: right */
            }
        } else {
            int round = (int)(rest >> 63);
            int sticky = (rest << 1) != 0;
            out = ((u64)e << 52) | m;
            if (round && (sticky || (out & 1)))
                out++;                               /* a carry moves into the exponent: right */
        }
    }
    out |= sign << 63;
    union { u64 u; double d; } res = { .u = out };
    return res.d;
}

/* double to long double (quad): exact, as every double is a quad. */
long double __extenddftf2(double value)
{
    union { double d; u64 u; } in = { .d = value };
    u64 sign = in.u >> 63;
    int exp = (int)((in.u >> 52) & 0x7ff);
    u64 m = in.u & 0xfffffffffffffULL;              /* 52 bits */
    u64 hi, lo;
    if (exp == 0x7ff) {                             /* infinity or NaN */
        hi = (0x7fffULL << 48) | (m >> 4);
        lo = m << 60;
    } else if (exp == 0) {
        if (!m) {
            hi = 0;
            lo = 0;
        } else {                                    /* a subnormal double is a normal quad */
            int shift = 0;
            while (!(m & (1ULL << 52))) {
                m <<= 1;
                shift++;
            }
            m &= 0xfffffffffffffULL;
            int e = 1 - 1023 - shift + 16383;
            hi = ((u64)e << 48) | (m >> 4);
            lo = m << 60;
        }
    } else {
        int e = exp - 1023 + 16383;
        hi = ((u64)e << 48) | (m >> 4);
        lo = m << 60;
    }
    hi |= sign << 63;
    union { long double q; struct { u64 lo, hi; } w; } out = { .w = { lo, hi } };
    return out.q;
}
