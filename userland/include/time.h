/* Time, under the usual C names, for outside code we borrow (libsmb2).
 * time() is the clock in seconds since 1970 (gs_time), in
 * userland/lib/libc.c. */
#ifndef GS_TIME_H
#define GS_TIME_H

#ifndef NULL
#define NULL ((void *)0)
#endif

#include <sys/types.h>

struct timespec {
    time_t tv_sec;
    long   tv_nsec;
};

time_t time(time_t *t);

#endif
