/* libgs maths: the decimal-number functions programs use (Ink now,
 * stb_truetype later). The usual C names, so outside code builds as is.
 * Programs may use decimals because the kernel saves each program's
 * decimal registers when it switches (kernel/arch/aarch64/fp.S). */
#ifndef GS_MATH_H
#define GS_MATH_H

#define M_PI_2 1.57079632679489661923
#define M_PI_4 0.78539816339744830962
#define M_PI 3.14159265358979323846

/* The C standard's pieces, for outside code (musl's maths uses them).
 * ARM64 works decimals at their own size, so double_t is double. */
typedef double double_t;
typedef float float_t;
/* C23 puts INFINITY and NAN in float.h too (newer clangs do), so they're
 * only made here if it hasn't. */
#ifndef INFINITY
#define INFINITY    (__builtin_inff())
#endif
#ifndef NAN
#define NAN         (__builtin_nanf(""))
#endif
#define HUGE_VAL    __builtin_huge_val()
#define isnan(x)    __builtin_isnan(x)
#define isinf(x)    __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define signbit(x)  __builtin_signbit(x)

/* These become single instructions. */
static inline float  sqrtf(float x)  { return __builtin_sqrtf(x); }
static inline double sqrt(double x)  { return __builtin_sqrt(x); }
static inline float  fabsf(float x)  { return __builtin_fabsf(x); }
static inline double fabs(double x)  { return __builtin_fabs(x); }
static inline float  floorf(float x) { return __builtin_floorf(x); }
static inline double floor(double x) { return __builtin_floor(x); }
static inline float  ceilf(float x)  { return __builtin_ceilf(x); }
static inline double ceil(double x)  { return __builtin_ceil(x); }

static inline double trunc(double x) { return __builtin_trunc(x); }

/* musl's (userland/third_party/musl-math), within a unit in the last
 * place; fmod and the float versions are userland/lib/math.c. Angles in
 * radians. */
float  sinf(float x);
float  cosf(float x);
double sin(double x);
double cos(double x);
double tan(double x);
float  tanf(float x);
double atan(double x);
double atan2(double y, double x);   /* the angle of the point (x, y), -pi to pi */
float  atan2f(float y, float x);
double acos(double x);       /* -1 <= x <= 1 */
double log(double x);        /* natural log; x > 0 */
double exp(double x);
double pow(double x, double y);
double fmod(double x, double y);
double scalbn(double x, int n);     /* x times 2^n */

#endif
