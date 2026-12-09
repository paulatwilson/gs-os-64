/* The system log as text: see systemlog.h for the layout. */

#include "systemlog.h"
#include "date.h"

void gs_log_time(u64 ms, char *out, usize max)
{
    snprintf(out, max, "%lu.%03lu", (unsigned long)(ms / 1000), (unsigned long)(ms % 1000));
}

static const char *mark(int kind)
{
    return kind == GS_LOG_CRASHED ? "!!" : kind == GS_LOG_WARNING ? "!" : "-";
}

usize gs_log_text(const struct gs_log_line *line, char *out, usize max)
{
    char t[24];
    gs_log_time(line->ms, t, sizeof(t));
    int n = snprintf(out, max, "%s\t%s\t%s%s\t%s\n", t, mark(line->kind), line->from,
                     (line->flags & GS_LOG_APP) ? " (app)" : "", line->text);
    if (n < 0)
        return 0;
    if ((usize)n >= max) {               /* cut short: keep the newline */
        if (max < 2)
            return 0;
        out[max - 2] = '\n';
        return max - 1;
    }
    return (usize)n;
}

void gs_log_entry_of(const struct gs_log_line *line, struct gs_log_entry *out)
{
    out->ms = line->ms;
    out->kind = line->kind;
    out->app = (line->flags & GS_LOG_APP) != 0;
    strlcpy(out->from, line->from, sizeof(out->from));
    out->text = line->text;
}

bool gs_log_parse(char *line, struct gs_log_entry *out)
{
    if (!line[0] || line[0] == '#')
        return false;
    char *field[4];
    int n = 0;
    field[n++] = line;
    for (char *p = line; *p && n < 4; p++)
        if (*p == '\t') {
            *p = 0;
            field[n++] = p + 1;
        }
    if (n < 4)
        return false;
    usize len = strlen(field[3]);
    while (len && (field[3][len - 1] == '\n' || field[3][len - 1] == '\r'))
        field[3][--len] = 0;

    /* seconds.milliseconds */
    u64 secs = 0, ms = 0;
    const char *p = field[0];
    if (*p < '0' || *p > '9')
        return false;
    while (*p >= '0' && *p <= '9')
        secs = secs * 10 + (u64)(*p++ - '0');
    if (*p == '.') {
        p++;
        int digits = 0;
        while (*p >= '0' && *p <= '9' && digits < 3) {
            ms = ms * 10 + (u64)(*p++ - '0');
            digits++;
        }
        while (digits++ < 3)
            ms *= 10;
    }
    out->ms = secs * 1000 + ms;
    out->kind = !strcmp(field[1], "!!") ? GS_LOG_CRASHED : !strcmp(field[1], "!") ? GS_LOG_WARNING : GS_LOG_INFO;
    const char *app = " (app)";
    usize flen = strlen(field[2]), alen = strlen(app);
    out->app = flen > alen && !strcmp(field[2] + flen - alen, app);
    if (out->app)
        field[2][flen - alen] = 0;
    strlcpy(out->from, field[2], sizeof(out->from));
    out->text = field[3];
    return true;
}

void gs_log_crash_name(u64 time, const char *program, char *out, usize max)
{
    struct date_time d;
    date_from_seconds(time, &d);
    snprintf(out, max, "%s %d-%02d-%02d %02d.%02d.%02d%s%s", GS_LOG_CRASH_NAME, d.year, d.month, d.day,
             d.hour, d.minute, d.second, program ? " " : "", program ? program : "");
}

void gs_log_path(const char *name, char *out, usize max)
{
    struct gs_volume_info v;
    char folder[300];
    if (gs_volume(&v) == GS_OK)
        snprintf(folder, sizeof(folder), "/%s/%s", v.name, GS_LOGS_FOLDER);
    else
        strlcpy(folder, GS_LOGS_FOLDER, sizeof(folder));
    if (name && *name)
        path_join(out, max, folder, name);
    else
        strlcpy(out, folder, max);
}
