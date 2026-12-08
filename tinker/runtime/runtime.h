/* Tinker's runtime (libtinker): the C that Tinker programs are linked
 * with, on libgs (docs/tinker-spec.md, step 6, built slice by slice with
 * step 5).
 *
 * Two kinds of name:
 *   tinker_NAME  a function a Tinkle file declares with ; in place of { }
 *                (made in C): Tinker's print is tinker_print.
 *   tk_rt_NAME   helpers that made code calls itself.
 *
 * Calls follow the ARM64 C rules: values in x0 to x7, the result in x0. */
#ifndef TINKER_RUNTIME_H
#define TINKER_RUNTIME_H

#include "types.h"

/* A string: counted, so copies share it until one changes (step 6's
 * counting comes with slice 3). count < 0 marks one that's part of the
 * program file itself, a literal, which is never freed. */
struct tk_string {
    i64 count;
    i64 len;
    char bytes[];       /* len bytes, then a 0 for C's sake */
};

#define TK_STRING_COUNT 0       /* offsets, for code made by gen.c */
#define TK_STRING_LEN   8
#define TK_STRING_BYTES 16

/* Why a program stopped (tk_rt_stop). */
enum tk_stop_why {
    TK_STOP_OVERFLOW = 1,       /* a whole number went past an int's limits */
    TK_STOP_DIVIDE_BY_ZERO,
    TK_STOP_OUT_OF_MEMORY,
    TK_STOP_DECIMAL_TOO_BIG,    /* a decimal went to infinity */
    TK_STOP_NOT_A_NUMBER,       /* a decimal isn't a real number (NaN) */
};

/* Built in (Tinker.tnkl) */
void tinker_print(struct tk_string *text);
void tinker_exit(i64 code);

/* For made code */
struct tk_string *tk_rt_string_int(i64 n);
struct tk_string *tk_rt_string_bool(i64 b);
struct tk_string *tk_rt_string_float(double d);
void tk_rt_release(void *value);
void tk_rt_stop(const char *file, i64 line, i64 why);

#endif
