/* The few things musl's borrowed text code (userland/third_party/musl-text)
 * finds elsewhere in musl. */
#include <locale.h>
#include "locale_impl.h"

hidden locale_t __gs_current_locale;

char *setlocale(int category, const char *name)
{
    (void)category;
    (void)name;
    return "C.UTF-8";
}
