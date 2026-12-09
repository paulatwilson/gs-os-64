/* What musl's iconv, regex and multibyte code (userland/third_party/
 * musl-text) wants from musl's locale_impl.h. GS/OS has one locale, and
 * it is UTF-8, so the current one is always UTF-8. */
#ifndef GS_MUSLPORT_LOCALE_IMPL_H
#define GS_MUSLPORT_LOCALE_IMPL_H

#include <features.h>
#include <wctype.h>

/* iconv saves the locale, sets UTF-8 and puts it back: one word does. */
extern hidden locale_t __gs_current_locale;
#define CURRENT_LOCALE (__gs_current_locale)
#define UTF8_LOCALE    ((locale_t)0)
#define CURRENT_UTF8   1
#undef MB_CUR_MAX
#define MB_CUR_MAX     4
#define LCTRANS_CUR(msg) (msg)

#endif
