/* The system log as text (docs/system-log-spec.md), for logkeeper and the
 * Log Viewer. The kernel's crash report tail uses the same layout.
 *
 * System/Logs/System Log is a TXT file. A first line starting with #
 * says when GS/OS 64 started; then one line per log line, four fields
 * with a tab between:
 *
 *     12.345 <tab> ! <tab> bootscreen <tab> the chime can't play: ...
 *
 *   - seconds since start-up, to the millisecond
 *   - a mark: - an ordinary line, ! a warning, !! a crash
 *   - where it came from: kernel, or the program's name; " (app)" after
 *     the name of a program that isn't a system program
 *   - the text */
#ifndef SYSTEMLOG_H
#define SYSTEMLOG_H

#include "gs.h"

#define GS_LOGS_FOLDER     "System/Logs"
#define GS_LOG_FILE        "System Log"             /* this start-up's */
#define GS_LOG_KEEP        3                        /* System Log.1 to .3: the ones before */
#define GS_LOG_CRASH_NAME  "Crash Log"              /* "Crash Log 2026-12-07 16.56.03", and for a program
                                                       that stopped "Crash Log 2026-12-09 14.30.05 Points" */
#define GS_LOG_UNSEEN      "Unseen"                 /* hidden: crash logs no admin has looked at, one a line */
#define GS_LOG_HEADER      "# GS/OS 64 system log, started "

struct gs_log_entry {
    u64  ms;                 /* since start-up */
    int  kind;               /* GS_LOG_INFO, _WARNING, _CRASHED */
    bool app;                /* from a program that isn't a system program */
    char from[32];           /* without " (app)" */
    const char *text;        /* points into the line given to gs_log_parse */
};

/* A record as a line of text, ending with a newline. Returns its length
 * (cut short, and still ended, if `max` is too small). */
usize gs_log_text(const struct gs_log_line *line, char *out, usize max);
/* A line of the file back into its parts. `line` is changed (the tabs
 * become ends). False for the header, a blank line or one that isn't in
 * the layout. */
bool gs_log_parse(char *line, struct gs_log_entry *out);
/* The record as an entry, without copying its text. */
void gs_log_entry_of(const struct gs_log_line *line, struct gs_log_entry *out);
/* "12.345": seconds since start-up, as the log shows them. */
void gs_log_time(u64 ms, char *out, usize max);
/* A crash report's file name: the kernel's (program NULL) or a
 * program's that stopped, from when it happened (seconds since 1970).
 * Sorts by date in a list; no colons, which other systems refuse. */
void gs_log_crash_name(u64 time, const char *program, char *out, usize max);
/* The folder's full path, and a file's in it ("System Log.1"). */
void gs_log_path(const char *name, char *out, usize max);

#endif
