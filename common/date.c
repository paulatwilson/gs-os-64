/* Turns "seconds since 1 January 1970" into a date and time. */

#include "date.h"

static bool leap(int y)
{
    return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

void date_from_seconds(u64 secs, struct date_time *out)
{
    static const int month_days[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    u64 days = secs / 86400;
    u64 rest = secs % 86400;

    out->hour = (int)(rest / 3600);
    out->minute = (int)(rest % 3600 / 60);
    out->second = (int)(rest % 60);

    int y = 1970;
    while (days >= (u64)(leap(y) ? 366 : 365)) {
        days -= leap(y) ? 366 : 365;
        y++;
    }
    int m = 0;
    for (;;) {
        int len = month_days[m] + (m == 1 && leap(y));
        if (days < (u64)len)
            break;
        days -= len;
        m++;
    }
    out->year = y;
    out->month = m + 1;
    out->day = (int)days + 1;
}
