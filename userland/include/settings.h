/* App settings: one file per app in each person's Home/Settings.
 *
 * Settings files are plain text, type INI, one setting per line:
 *
 *     # GS/Edit settings
 *     word wrap = on
 *     tab width = 4
 *
 * - Names are matched without caring about capitals; spaces at either
 *   end of a name or value don't count.
 * - Values are on / off, whole numbers, or text.
 * - Lines starting with # are comments; blank lines are ignored. A line
 *   with no = is skipped too.
 * - Saving keeps every line the app didn't change, comments included.
 *
 * Use:
 *
 *     gs_settings *s = gs_settings_open("GS Edit");   (Home/Settings/GS Edit.ini)
 *     bool wrap = gs_settings_on(s, "word wrap", true);
 *     ...
 *     gs_settings_set_on(s, "word wrap", false);
 *     gs_settings_save(s);
 *     gs_settings_close(s);
 *
 * A missing file is fine: everything reads as its fallback. A file that
 * couldn't be read properly (too big, unreadable, has a 0 byte in it) is
 * never saved over, so a bad read can't wipe someone's settings.
 */
#ifndef SETTINGS_H
#define SETTINGS_H

#include "gs.h"

typedef struct gs_settings gs_settings;

#define GS_SETTINGS_MAX_FILE  (64 * 1024)   /* a bigger file isn't read */
#define GS_SETTINGS_MAX_NAME  64
#define GS_SETTINGS_MAX_VALUE 1024

/* Home/Settings/<app>.ini. NULL if the app name isn't usable as a file
 * name (empty, has a /, starts with a dot) or memory ran out. */
gs_settings *gs_settings_open(const char *app);
/* Any settings file, by path. NULL only if memory ran out. */
gs_settings *gs_settings_open_file(const char *path);
void gs_settings_close(gs_settings *s);

/* Reading: each returns the fallback if the setting is missing or its
 * value isn't the right kind. */
bool gs_settings_on(gs_settings *s, const char *name, bool fallback);
i64  gs_settings_number(gs_settings *s, const char *name, i64 fallback);
/* Copies the text into out (always ended). False if it's missing or
 * doesn't fit, and then out holds the fallback (or "" if that's NULL). */
bool gs_settings_text(gs_settings *s, const char *name, char *out, usize size, const char *fallback);

/* Changing: GS_OK, GS_ERR_BAD_NAME for a name or value that can't be
 * written (see settings.c), or GS_ERR_NO_MEMORY. */
int  gs_settings_set_on(gs_settings *s, const char *name, bool on);
int  gs_settings_set_number(gs_settings *s, const char *name, i64 n);
int  gs_settings_set_text(gs_settings *s, const char *name, const char *value);

/* Writes the file if anything changed, making Home/Settings first if
 * it's missing. GS_ERR_BAD_FILE if the file couldn't be read when it was
 * opened (so it isn't overwritten). */
int  gs_settings_save(gs_settings *s);

#endif
