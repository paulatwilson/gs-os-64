/* Time zones: the clock's time where the computer is.
 *
 * GS/OS keeps the clock in UTC (gs_time, seconds since 1970). Where the
 * computer is decides the time people see: London is UTC in winter
 * (GMT) and an hour ahead in summer (BST). Paul's choice, 11 Dec 2026:
 * UK time first, more zones later.
 *
 * The zone is the computer's setting, "time zone" in System Settings.ini
 * (settings.h): a name in System/Time Zones. With none set, London. Each
 * zone is a JSON file there (type JSON, no extension), named as people
 * see it, so admins can add more:
 *
 *   {
 *     "name": "London",
 *     "place": "Europe/London",
 *     "standard": { "name": "GMT", "offset": "+00:00" },
 *     "summer": {
 *       "name": "BST", "offset": "+01:00",
 *       "starts": { "month": 3, "week": "last", "day": "Sunday", "at": "01:00", "clock": "UTC" },
 *       "ends": { "month": 10, "week": "last", "day": "Sunday", "at": "01:00", "clock": "UTC" }
 *     }
 *   }
 *
 *   - "place": its name in the world's time zone list (IANA), as
 *     JavaScript gives it.
 *   - "offset": ahead of UTC (+) or behind (-), hours and minutes.
 *   - "summer": leave it out for a zone with no summer time. "week" is
 *     "first", "second", "third", "fourth" or "last" of that "day" in
 *     the month; "at" is the time it changes, by "clock": "UTC", or
 *     "local" (the clock on the wall just before the change, as the US
 *     has it). A summer that crosses New Year (south of the equator)
 *     works too.
 *
 * Read once, then again when the setting or the file might have
 * changed: every minute at most. */
#ifndef TIMEZONE_H
#define TIMEZONE_H

#include "types.h"
#include "date.h"

#define GS_TIME_ZONES_FOLDER "System/Time Zones"
#define GS_TIME_ZONE_DEFAULT "London"
#define GS_TIME_ZONE_NAME_MAX 64

/* The time somewhere: the calendar, the day of the week (0 Sunday to 6
 * Saturday, as JavaScript's getDay), how far ahead of UTC in minutes,
 * whether it's summer time, and the zone's names. */
struct gs_local_time {
    struct date_time when;
    int weekday;
    int offset;
    bool summer;
    char short_name[8];                     /* GMT, BST */
    char zone[GS_TIME_ZONE_NAME_MAX];       /* London */
    char place[GS_TIME_ZONE_NAME_MAX];      /* Europe/London */
};

/* secs (UTC, since 1970) in the computer's time zone. A zone that's
 * missing or can't be read counts as UTC, and says so in zone ("UTC"). */
void gs_local_time(u64 secs, struct gs_local_time *out);

/* The same in UTC itself. */
void gs_utc_time(u64 secs, struct gs_local_time *out);

#endif
