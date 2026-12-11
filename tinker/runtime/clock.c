/* Clock, Tinker's time and date (tinker/lib/Clock.tnkl): the parts made
 * in C. The calendar itself is worked out in Tinker, in Clock.tnkl. */

#include "gs.h"
#include "runtime.h"
#include "timezone.h"
#include <string.h>

/* When GS/OS started, in ms since 1970. gs_time counts whole seconds,
 * so each reading only says the start was at or after it: the latest
 * reading is kept, and it soon lands within a frame of the truth. It
 * never goes back, so now() never does either. */
static i64 started;

i64 tinker_now(void)
{
    i64 up = (i64)gs_uptime();
    i64 at_least = (i64)gs_time() * 1000 - up;
    if (at_least > started)
        started = at_least;
    return started + up;
}

i64 tinker_uptime(void)
{
    return (i64)gs_uptime();
}

/* Where the computer is, at that time (ms since 1970). */
i64 tinker_offsetAt(i64 time)
{
    if (time < 0)
        time = 0;
    struct gs_local_time l;
    gs_local_time((u64)(time / 1000), &l);
    return l.offset;
}

struct tk_string *tinker_timeZone(void)
{
    struct gs_local_time l;
    gs_local_time(gs_time(), &l);
    return tk_rt_text(l.place, (i64)strlen(l.place));
}
