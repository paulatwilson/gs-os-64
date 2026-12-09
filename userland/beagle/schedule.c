/* Part of Beagle, the GS/OS 64 web browser: under the GNU General Public
 * License version 2 (NOTICES.md), as it is built on NetSurf.
 *
 * NetSurf's timers: it asks for a callback in some milliseconds (or for a
 * waiting one to be dropped, with a negative time). The main loop runs
 * the due ones and sleeps until the next. */
#include "beagle.h"
#include "gs.h"
#include <stdlib.h>

#include "utils/errors.h"

struct timer {
    struct timer *next;
    u64 due;                       /* gs_uptime milliseconds */
    void (*callback)(void *p);
    void *p;
};

static struct timer *timers;

/* Drop any waiting call of callback(p). */
static void unschedule(void (*callback)(void *p), void *p)
{
    struct timer **link = &timers;
    while (*link) {
        struct timer *t = *link;
        if (t->callback == callback && t->p == p) {
            *link = t->next;
            free(t);
        } else {
            link = &t->next;
        }
    }
}

nserror beagle_schedule(int ms, void (*callback)(void *p), void *p)
{
    unschedule(callback, p);
    if (ms < 0)
        return NSERROR_OK;
    struct timer *t = malloc(sizeof *t);
    if (!t)
        return NSERROR_NOMEM;
    t->due = gs_uptime() + (u64)ms;
    t->callback = callback;
    t->p = p;
    /* Kept in order, soonest first; equal times run in the order asked. */
    struct timer **link = &timers;
    while (*link && (*link)->due <= t->due)
        link = &(*link)->next;
    t->next = *link;
    *link = t;
    return NSERROR_OK;
}

int beagle_run_schedule(void)
{
    u64 now = gs_uptime();
    /* Only those due now: a callback that schedules itself again at 0
     * runs on the next turn of the loop, not for ever in this one. */
    u64 limit = now;
    while (timers && timers->due <= limit) {
        struct timer *t = timers;
        timers = t->next;
        void (*callback)(void *) = t->callback;
        void *p = t->p;
        free(t);
        callback(p);
    }
    if (!timers)
        return -1;
    now = gs_uptime();
    return timers->due <= now ? 0 : (int)(timers->due - now);
}
