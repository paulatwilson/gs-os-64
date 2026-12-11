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
 * - Two copies (or two apps) can have the same file open: saving reads the
 *   file again and puts in only this copy's changes, so the other copy's
 *   are kept. For the same setting, the later save wins.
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
#define GS_SETTINGS_MAX_VALUE 1536            /* room for a run list of 32 ids */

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
/* Takes the setting out, so it reads as its fallback again. GS_OK if it
 * wasn't there. */
int  gs_settings_remove(gs_settings *s, const char *name);

/* The names in the file, in order: copies the one at `index` (from 0)
 * into out. False once there are no more (or it doesn't fit). */
bool gs_settings_name_at(gs_settings *s, int index, char *out, usize size);

/* Writes this copy's changes into the file as it is now, if there are
 * any, making Home/Settings first if it's missing. It holds a claim on the
 * file while it saves, waiting up to a second for one held by someone
 * else (then GS_ERR_BUSY). GS_ERR_BAD_FILE if the file can't be read
 * properly (so it isn't overwritten). Afterwards the settings read as the
 * file does, the other copy's changes included. */
int  gs_settings_save(gs_settings *s);

/* A colour, written as its name ("Blue", see gs_colour_names): 0 to 5,
 * or the fallback if it's missing or not one of the six. */
int  gs_settings_colour(gs_settings *s, const char *name, int fallback);
int  gs_settings_set_colour(gs_settings *s, const char *name, int colour);

/* System Settings: each person's own, in Home/Settings/System Settings.ini.
 * The System Settings app changes them; login and the shell read them.
 *
 *     colour = Blue      the CLI colour: the prompt and the welcome
 *     start in = cli     cli or desktop
 *     picture = Vacuum tube   their picture on the login screen
 *     desktop picture = Ribbon     behind the desktop (System/Pictures/Desktop), or None
 *     screen saver = Tiny People   in System/Screen Savers, or None
 *     screen saver after = 5       idle minutes before it starts; 0 never
 *     frame times = off  the desktop's speed shown on the menu bar
 *     draw with gpu = on the window server stacks windows with the GPU, if there is one
 *     cursor blink = 250 the text cursor: ms lit, then dark; 0 never blinks
 *     APP colour = Orange   file colours: see below
 */
#define GS_SYSTEM_SETTINGS  "System Settings"
#define GS_SET_COLOUR       "colour"
#define GS_SET_START_IN     "start in"
#define GS_SET_PICTURE      "picture"     /* a name in System/Pictures/People (accounts.h) */
#define GS_SET_DESKTOP_PICTURE "desktop picture"
#define GS_SET_SCREEN_SAVER    "screen saver"
#define GS_SET_SAVER_AFTER     "screen saver after"
#define GS_SET_FRAME_TIMES     "frame times"
#define GS_SET_DRAW_WITH_GPU   "draw with gpu"
#define GS_SET_POINTER_SIZE    "pointer size"    /* normal or large (the window server) */
#define GS_SET_TEXT_SIZE       "text size"       /* normal, large or larger (the Toolbox and window server) */
#define GS_SET_CONTROLS_THEME  "controls theme"  /* a name in System/Themes/Controls, or None (the Toolbox) */
#define GS_SET_LIGHT_DARK      "light or dark"   /* dark or light: which of a theme's colours (the Toolbox) */
#define GS_SET_TITLE_BAR_THEME "title bar theme" /* a name in System/Themes/Title Bars, or None (the window server) */
#define GS_SET_POINTER_THEME   "pointer theme"   /* a name in System/Themes/Pointers, or None (the window server) */
#define GS_SET_CURSOR_BLINK    "cursor blink"    /* the text cursor: ms lit, then dark; 0 never blinks (the Toolbox) */
/* With no line: these (5 minutes is Paul's choice, 7 Dec 2026; the picture
 * and saver are placeholders until he picks). "None" turns either off. */
#define GS_DEFAULT_DESKTOP_PICTURE "Ribbon"
#define GS_DEFAULT_SCREEN_SAVER    "Tiny People"
#define GS_DEFAULT_SAVER_AFTER     5
#define GS_DEFAULT_CONTROLS_THEME  "Keycap"
#define GS_DEFAULT_TITLE_BAR_THEME "Soft"
#define GS_DEFAULT_POINTER_THEME   "Soft"
#define GS_DEFAULT_CURSOR_BLINK    250   /* Paul's, 11 Dec 2026: as GS/Term's always was */
#define GS_NONE                    "None"

/* The computer's own settings, for everyone: System/Settings/System
 * Settings.ini, the same name and layout as each person's (Paul's choice,
 * 6 Dec 2026). Everyone may read it; only admins and the system change
 * it. First-time setup writes it.
 *
 *     computer name = Paul's Pi
 *     keyboard = British (Mac)      a layout in System/Keyboards (keyboard.h)
 *     time zone = London            a zone in System/Time Zones (timezone.h);
 *                                   with none, London
 *     screen size = 2K              1080p, 2K or 4K: the kernel reads it at
 *                                   start-up (kernel/core/screen.c); with none,
 *                                   the display's own size. The screensize
 *                                   command and System Settings' Display set it
 *
 * Open it with gs_settings_open_system (NULL only if memory ran out). */
#define GS_SYSTEM_SETTINGS_FOLDER  "System/Settings"
#define GS_SET_COMPUTER_NAME "computer name"
#define GS_SET_KEYBOARD      "keyboard"
#define GS_SET_SCREEN_SIZE   "screen size"
#define GS_SET_TIME_ZONE     "time zone"
#define GS_COMPUTER_NAME_MAX 32           /* bytes, with the 0 */
/* -RUD- -RU-- -R---: the system; admins; everyone. */
#define GS_SYSTEM_SETTINGS_ACCESS \
    GS_ACCESS(GS_PERM_READ | GS_PERM_UPDATE | GS_PERM_DELETE, GS_PERM_READ | GS_PERM_UPDATE, GS_PERM_READ)
/* CRUD- -RU-- -R---: the folder. */
#define GS_SYSTEM_SETTINGS_FOLDER_ACCESS \
    GS_ACCESS(GS_PERM_CREATE | GS_PERM_READ | GS_PERM_UPDATE | GS_PERM_DELETE, \
              GS_PERM_READ | GS_PERM_UPDATE, GS_PERM_READ)
gs_settings *gs_settings_open_system(void);
/* Names a person types at setup (and in System Settings later): 1 to 31
 * bytes for the computer, 1 to 63 for a drive; no control characters, no
 * /, not starting or ending with a space; a drive can't be . or .. */
#define GS_DRIVE_NAME_MAX 64
bool gs_computer_name_ok(const char *name);
bool gs_drive_name_ok(const char *name);

/* File colours: the colour each file type is shown in, by cat (and the
 * System Settings File Colours panel). Each is a line in System Settings,
 * "<type> colour = <colour>", for any type, or "folder" for folders:
 *
 *     TXT colour = Red
 *     folder colour = Blue
 *
 * The colours are the six, then White, Grey and Plain (the screen's own).
 * A type with no line, or one that isn't a colour, uses its default, so
 * the file only holds the colours you've changed. */
enum { GS_FILE_WHITE = 6, GS_FILE_GREY, GS_FILE_PLAIN, GS_FILE_COLOURS };
extern const char *const gs_file_colour_names[GS_FILE_COLOURS];

#define GS_FOLDER_TYPE  "folder"
#define GS_FILE_TYPES   7               /* folder, then the standard types */
extern const char *const gs_file_types[GS_FILE_TYPES];

int  gs_file_colour_default(const char *type);
int  gs_file_colour(gs_settings *s, const char *type);     /* s may be NULL */
/* Setting a type to its default takes its line out. */
int  gs_settings_set_file_colour(gs_settings *s, const char *type, int colour);
const char *gs_file_colour_code(int colour);                /* for printing */

#endif
