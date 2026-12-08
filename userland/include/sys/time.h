#ifndef GS_SYS_TIME_H
#define GS_SYS_TIME_H

#include <sys/types.h>

struct timeval {
    time_t      tv_sec;
    suseconds_t tv_usec;
};

int gettimeofday(struct timeval *tv, void *zone);

#include <sys/select.h>   /* as on Linux */

#endif
