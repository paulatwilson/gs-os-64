/* Dates: seconds since 1 January 1970 into a calendar date and time. */
#ifndef DATE_H
#define DATE_H

#include "types.h"

struct date_time { int year, month, day, hour, minute, second; };
void date_from_seconds(u64 secs, struct date_time *out);

#endif
