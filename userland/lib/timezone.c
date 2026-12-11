/* Time zones: the clock's time where the computer is (timezone.h). */

#include "gs.h"
#include "json.h"
#include "settings.h"
#include "timezone.h"
#include <string.h>

/* When summer time starts or ends, as the zone's file has it. */
struct change {
    int month;          /* 1 to 12 */
    int week;           /* 1 to 4, or 5 for the last */
    int day;            /* 0 Sunday to 6 Saturday */
    int at;             /* minutes after midnight */
    bool local;         /* by the wall clock, not UTC */
};

struct zone {
    bool read;                              /* tried, so as not to keep trying */
    char name[GS_TIME_ZONE_NAME_MAX];
    char place[GS_TIME_ZONE_NAME_MAX];
    int standard;                           /* minutes ahead of UTC */
    char standard_name[8];
    bool has_summer;
    int summer;
    char summer_name[8];
    struct change starts, ends;
};

static struct zone zone;
static u64 zone_read_at;                    /* gs_uptime, ms */
#define READ_AGAIN_MS 60000

static bool leap(int y)
{
    return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

static int month_days(int y, int m)
{
    static const int days[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    return days[m - 1] + (m == 2 && leap(y));
}

/* Days from 1 January 1970 to a date (1970 or later). */
static i64 days_to(int y, int m, int d)
{
    i64 days = 0;
    for (int i = 1970; i < y; i++)
        days += leap(i) ? 366 : 365;
    for (int i = 1; i < m; i++)
        days += month_days(y, i);
    return days + d - 1;
}

static int weekday_of(i64 days)
{
    return (int)((days + 4) % 7);           /* 1 January 1970 was a Thursday */
}

/* "+01:00" or "-05:30" into minutes; false if it isn't one. */
static bool offset_of(const char *s, int *out)
{
    if (!s || (s[0] != '+' && s[0] != '-') || strlen(s) != 6 || s[3] != ':')
        return false;
    for (int i = 1; i < 6; i++)
        if (i != 3 && (s[i] < '0' || s[i] > '9'))
            return false;
    int h = (s[1] - '0') * 10 + (s[2] - '0'), m = (s[4] - '0') * 10 + (s[5] - '0');
    if (h > 14 || m > 59)
        return false;
    *out = (s[0] == '-' ? -1 : 1) * (h * 60 + m);
    return true;
}

static bool text_of(const gs_json *j, int obj, const char *key, char *out, usize size)
{
    const char *s = gs_json_string(j, gs_json_member(j, obj, key));
    if (!s || strlen(s) >= size)
        return false;
    strlcpy(out, s, size);
    return true;
}

static bool change_of(const gs_json *j, int obj, struct change *c)
{
    static const char *const weeks[5] = { "first", "second", "third", "fourth", "last" };
    static const char *const days[7] = { "Sunday", "Monday", "Tuesday", "Wednesday",
                                         "Thursday", "Friday", "Saturday" };
    char week[8], day[12], at[8], clock[8];
    i64 month;
    if (obj < 0 || !gs_json_whole(j, gs_json_member(j, obj, "month"), &month) || month < 1 || month > 12 ||
        !text_of(j, obj, "week", week, sizeof(week)) || !text_of(j, obj, "day", day, sizeof(day)) ||
        !text_of(j, obj, "at", at, sizeof(at)) || !text_of(j, obj, "clock", clock, sizeof(clock)))
        return false;
    c->month = (int)month;
    c->week = c->day = -1;
    for (int i = 0; i < 5; i++)
        if (strcmp(week, weeks[i]) == 0)
            c->week = i + 1;
    for (int i = 0; i < 7; i++)
        if (strcmp(day, days[i]) == 0)
            c->day = i;
    char signed_at[8] = "+";
    strlcat(signed_at, at, sizeof(signed_at));
    if (c->week < 0 || c->day < 0 || !offset_of(signed_at, &c->at) || c->at >= 24 * 60)
        return false;
    if (strcmp(clock, "UTC") == 0)
        c->local = false;
    else if (strcmp(clock, "local") == 0)
        c->local = true;
    else
        return false;
    return true;
}

/* The zone's file into z; false (z as UTC) if it can't be read. */
static bool read_zone(const char *name, struct zone *z)
{
    memset(z, 0, sizeof(*z));
    z->read = true;
    strlcpy(z->name, "UTC", sizeof(z->name));
    strlcpy(z->place, "UTC", sizeof(z->place));
    strlcpy(z->standard_name, "UTC", sizeof(z->standard_name));
    if (!name[0] || strchr(name, '/'))
        return false;
    struct gs_volume_info vol;
    char root[300] = "/", folder[400], path[512], why[80];
    if (gs_volume(&vol) == GS_OK)
        strlcat(root, vol.name, sizeof(root));
    path_join(folder, sizeof(folder), root, GS_TIME_ZONES_FOLDER);
    path_join(path, sizeof(path), folder, name);
    gs_json *j = gs_json_read_file(path, why, sizeof(why));
    if (!j)
        return false;
    struct zone r;
    memset(&r, 0, sizeof(r));
    r.read = true;
    int top = 0;
    int standard = gs_json_member(j, top, "standard");
    int summer = gs_json_member(j, top, "summer");
    char offset[8];
    bool ok = text_of(j, top, "name", r.name, sizeof(r.name)) &&
              text_of(j, top, "place", r.place, sizeof(r.place)) && standard >= 0 &&
              text_of(j, standard, "name", r.standard_name, sizeof(r.standard_name)) &&
              text_of(j, standard, "offset", offset, sizeof(offset)) && offset_of(offset, &r.standard);
    if (ok && summer >= 0) {
        r.has_summer = true;
        ok = text_of(j, summer, "name", r.summer_name, sizeof(r.summer_name)) &&
             text_of(j, summer, "offset", offset, sizeof(offset)) && offset_of(offset, &r.summer) &&
             change_of(j, gs_json_member(j, summer, "starts"), &r.starts) &&
             change_of(j, gs_json_member(j, summer, "ends"), &r.ends);
    }
    gs_json_dispose(j);
    if (ok)
        *z = r;
    return ok;
}

static const struct zone *the_zone(void)
{
    u64 now = gs_uptime();
    if (zone.read && now - zone_read_at < READ_AGAIN_MS)
        return &zone;
    char name[GS_TIME_ZONE_NAME_MAX];
    gs_settings *s = gs_settings_open_system();
    gs_settings_text(s, GS_SET_TIME_ZONE, name, sizeof(name), GS_TIME_ZONE_DEFAULT);
    gs_settings_close(s);
    read_zone(name, &zone);
    zone_read_at = now;
    return &zone;
}

/* When a change happens in year y, in UTC seconds since 1970. before:
 * the offset the wall clock shows just before it (for "local"). */
static i64 change_at(const struct change *c, int y, int before)
{
    i64 first = days_to(y, c->month, 1);
    int d = 1 + (c->day - weekday_of(first) + 7) % 7 + (c->week - 1) * 7;
    if (d > month_days(y, c->month))
        d -= 7;                             /* "last", in a month with four */
    i64 at = (first + d - 1) * 86400 + (i64)c->at * 60;
    return c->local ? at - (i64)before * 60 : at;
}

static void fill(u64 secs, int offset, struct gs_local_time *out)
{
    i64 t = (i64)secs + (i64)offset * 60;
    if (t < 0)
        t = 0;
    date_from_seconds((u64)t, &out->when);
    out->weekday = weekday_of(t / 86400);
    out->offset = offset;
}

void gs_utc_time(u64 secs, struct gs_local_time *out)
{
    memset(out, 0, sizeof(*out));
    fill(secs, 0, out);
    strlcpy(out->short_name, "UTC", sizeof(out->short_name));
    strlcpy(out->zone, "UTC", sizeof(out->zone));
    strlcpy(out->place, "UTC", sizeof(out->place));
}

void gs_local_time(u64 secs, struct gs_local_time *out)
{
    const struct zone *z = the_zone();
    memset(out, 0, sizeof(*out));
    bool summer = false;
    if (z->has_summer) {
        struct date_time d;
        date_from_seconds(secs, &d);
        i64 starts = change_at(&z->starts, d.year, z->standard);
        i64 ends = change_at(&z->ends, d.year, z->summer);
        i64 t = (i64)secs;
        summer = starts < ends ? t >= starts && t < ends : t >= starts || t < ends;
    }
    fill(secs, summer ? z->summer : z->standard, out);
    out->summer = summer;
    strlcpy(out->short_name, summer ? z->summer_name : z->standard_name, sizeof(out->short_name));
    strlcpy(out->zone, z->name, sizeof(out->zone));
    strlcpy(out->place, z->place, sizeof(out->place));
}
