/* Wide characters, for code we borrow (musl's iconv and regex in
 * userland/third_party/musl-text). Characters are Unicode; the only
 * multibyte encoding is UTF-8. */
#ifndef GS_WCHAR_H
#define GS_WCHAR_H

#include <stddef.h>

#ifndef GS_WINT_T
#define GS_WINT_T
typedef __WINT_TYPE__ wint_t;
#endif
typedef struct { unsigned __opaque1, __opaque2; } mbstate_t;

#define WEOF ((wint_t)-1)
#ifndef WCHAR_MIN
#define WCHAR_MIN __WCHAR_MIN__
#define WCHAR_MAX __WCHAR_MAX__
#endif

size_t mbrtowc(wchar_t *wc, const char *s, size_t n, mbstate_t *st);
size_t wcrtomb(char *s, wchar_t wc, mbstate_t *st);
int    mbsinit(const mbstate_t *st);
wint_t btowc(int c);
int     mbtowc(wchar_t *wc, const char *s, size_t n);
int     wctomb(char *s, wchar_t wc);
size_t  wcslen(const wchar_t *s);
wchar_t *wcschr(const wchar_t *s, wchar_t c);

#endif
