/* Time, under the usual C names, for outside code we borrow (libsmb2).
 * time() is the clock in seconds since 1970 (gs_time), in
 * userland/lib/libc.c. */
#ifndef GS_TIME_H
#define GS_TIME_H

#ifndef NULL
#define NULL ((void *)0)
#endif

#include <sys/types.h>

struct tm {
    int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year;
    int tm_wday, tm_yday, tm_isdst;
};

struct timespec {
    time_t tv_sec;
    long   tv_nsec;
};

time_t time(time_t *t);

struct tm *gmtime(const time_t *t);
struct tm *gmtime_r(const time_t *t, struct tm *out);
struct tm *localtime(const time_t *t);       /* the computer's time zone (timezone.h) */
struct tm *localtime_r(const time_t *t, struct tm *out);

char *asctime(const struct tm *tm);
char *ctime(const time_t *t);

time_t mktime(struct tm *tm);       /* GS/OS keeps UTC, so this is timegm */
time_t timegm(struct tm *tm);

typedef int clockid_t;
#define CLOCK_REALTIME  0
#define CLOCK_MONOTONIC 1             /* since start-up, to the millisecond */
int clock_gettime(clockid_t clock, struct timespec *tp);

size_t strftime(char *out, size_t size, const char *fmt, const struct tm *tm);

#endif
