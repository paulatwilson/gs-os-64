/* The theme speed test's clock and memory count, built against the
 * machine's own headers (the harness uses GS/OS's). */
#define _GNU_SOURCE
#include <time.h>
#include <malloc.h>

double ts_now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

long ts_heap(void)
{
    struct mallinfo2 m = mallinfo2();
    return (long)m.uordblks;
}
