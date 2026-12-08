/* David Gay's dtoa.c (userland/third_party/dtoa, borrowed unchanged):
 * exact conversion between decimals and their text. Programs only: the
 * kernel uses whole numbers. strtod is in stdlib.h.
 *
 * dtoa(d, mode, ndigits, &decpt, &sign, &end) gives the digits of d, with
 * no point and no trailing zeros; the point goes decpt digits in (0 or
 * less: before them). decpt is 9999 for infinity and NaN, whose text is
 * "Infinity" or "NaN". Free the digits with freedtoa.
 *   mode 0: the shortest digits that read back to exactly d
 *   mode 2: at most ndigits digits, rounded properly
 *   mode 3: digits up to ndigits places past the point */
#ifndef DTOA_H
#define DTOA_H

char *dtoa(double d, int mode, int ndigits, int *decpt, int *sign, char **end);
void freedtoa(char *digits);

#define DTOA_SPECIAL 9999       /* decpt for infinity and NaN */

#endif
