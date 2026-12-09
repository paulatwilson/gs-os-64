/* The compiler's limits.h, and the longest path GS/OS takes. */
#ifndef GS_LIMITS_H
#define GS_LIMITS_H
#include_next <limits.h>
#ifndef PATH_MAX
#define PATH_MAX 512    /* GS_PATH_MAX */
#endif
#ifndef RE_DUP_MAX
#define RE_DUP_MAX 255
#define CHARCLASS_NAME_MAX 14
#endif
#endif
