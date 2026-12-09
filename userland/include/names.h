/* Names and aliases: keeping the name lists up to date. The rules are in
 * common/include/gsnames.h (shared with mkvol); the design is
 * docs/names-spec.md.
 *
 * Two lists, each a database (db.h):
 *   System/Names         System/Commands and /Apps, for everyone
 *   Home/Settings/Names  your Home/Apps, and your "use mine" answers
 *
 * A list is checked by reading a few folder dates: if a place's folder
 * changed at or after the list's own date, the list is out of date.
 * Edits inside a package (its package.info) don't change those dates, so
 * System/nameupdate does a full update at startup.
 */
#ifndef NAMES_H
#define NAMES_H

#include "gs.h"
#include "db.h"
#include "gsnames.h"

/* Where everything is, on the startup disk and for this user. */
struct gs_names_where {
    char commands[GSNAMES_PATH_MAX];     /* /Main Drive/System/Commands */
    char utilities[GSNAMES_PATH_MAX];    /* /Main Drive/System/Utilities */
    char control_panel[GSNAMES_PATH_MAX]; /* /Main Drive/System/Utilities/Control Panel,
                                            read as part of Utilities (desktop-spec, question 99) */
    char apps[GSNAMES_PATH_MAX];         /* /Main Drive/Apps */
    char home_apps[GSNAMES_PATH_MAX];    /* Home/Apps, in full */
    char system_list[GSNAMES_PATH_MAX];  /* /Main Drive/System/Names */
    char home_list[GSNAMES_PATH_MAX];    /* Home/Settings/Names, in full */
};
void gs_names_where(struct gs_names_where *w);

/* Read every package (APP folder) in a folder, adding them to *pkgs
 * (grown with realloc; start with NULL and 0, free it when done). A
 * missing folder adds nothing. GS_OK, GS_ERR_NO_MEMORY, or the error
 * from reading the folder. */
int gs_names_read_place(const char *folder, int place, struct gsnames_package **pkgs,
                        usize *count, const struct gsnames_report *r);

/* Is a list missing, or older than any of its folders (dates are whole
 * seconds, so "at the same second" counts as older)? */
bool gs_names_stale(const char *list, const char *const *folders, int n);
bool gs_names_system_stale(void);
bool gs_names_home_stale(void);

/* Bring a list up to date from its folders. *new_clashes (if not NULL)
 * says how many clashes weren't known before. A new personal list is
 * made private. GS_OK, or an error (the list is then unchanged). */
int gs_names_update_system(const struct gsnames_report *r, int *new_clashes);
int gs_names_update_home(const struct gsnames_report *r, int *new_clashes);

/* ---- Looking names up ----
 *
 * The lists are read as they are: bring them up to date first. If a list
 * can't be read, its folders are looked in instead, by full name only
 * (Paul's choice), and its error is set here (GS_OK if it was read). */
struct gs_names_trouble {
    int system_err;                      /* System/Names */
    int home_err;                        /* Home/Settings/Names */
};

/* The package a typed name runs (case sensitive): System/Commands, then
 * /Apps, then Home/Apps, with your "use mine" answers applied. GS_OK
 * with its path, or GS_ERR_NOT_FOUND. The current folder isn't looked
 * in: that comes last, and is the caller's. */
int gs_names_find(const char *name, char *path, usize size, struct gs_names_trouble *t);

/* Every name that can be typed, for Tab: fn is called for each (a name
 * may come twice, in other capitals, if you took it with "use mine"). */
void gs_names_each(void (*fn)(void *ctx, const char *name), void *ctx,
                   struct gs_names_trouble *t);

/* "Use mine" questions not answered yet: your app wants a name that an
 * /Apps package has for everyone. *out is made with malloc (free it). */
struct gs_names_question {
    char name[GSNAMES_NAME_MAX];         /* the name both want */
    char mine[GSNAMES_PATH_MAX];         /* your package */
    char theirs[GSNAMES_PATH_MAX];       /* the /Apps package that has it */
};
int gs_names_questions(struct gs_names_question **out, usize *count);

/* Save your answer for a name in your list ("yes": yours runs). The list
 * is claimed while it changes. */
int gs_names_answer(const char *name, bool yes);

/* ---- What's in the lists (names, help, the login note; the Finder later) ---- */

/* Every name that can be typed, as the lists have it (no folders are
 * looked in: check t). The text is valid only during the call to fn. */
struct gs_names_entry {
    const char *name;                    /* "catalog", "cat" */
    bool        alias;                   /* false for the full name */
    const char *id, *path;               /* the package */
    int         place;                   /* GSNAMES_COMMANDS, _UTILITIES, _APPS or _HOME_APPS */
};
void gs_names_list(void (*fn)(void *ctx, const struct gs_names_entry *e), void *ctx,
                   struct gs_names_trouble *t);

/* Every clash in both lists: one package has a name another wants. */
struct gs_names_clash {
    char name[GSNAMES_NAME_MAX];         /* the name both want */
    char has[GSNAMES_PATH_MAX];          /* the package that has it */
    char wants[GSNAMES_PATH_MAX];        /* the package that wants it */
    int  place;                          /* where `wants` is: GSNAMES_COMMANDS, ... */
    char mine[4];                        /* your app wanting an /Apps or system name:
                                            "yes", "no" or "" (not asked yet) */
    u64  found;                          /* when it was first found; 0: not known */
};
/* *out is made with malloc (free it). GS_OK or GS_ERR_NO_MEMORY; a list
 * that can't be read is left out and its error set in t. */
int gs_names_clashes(struct gs_names_clash **out, usize *count, struct gs_names_trouble *t);

/* A package's "description =" line, into out ("" if it has none). */
bool gs_names_description(const char *package, char *out, usize size);

/* ---- Which app opens a file ----
 *
 * An app says which file types it opens in its package.info, as GS/OS
 * types in any capitals: "opens = TXT, BAS". */

/* Does the app package's opens line list this type? With type NULL:
 * does it have an opens line at all? */
bool gs_app_opens_type(const char *app, const char *type);
/* A text app (its package.info says "text = yes"): it runs in GS/Term,
 * so the desktop opens it in a GS/Term window (GS BASIC). */
bool gs_app_is_text(const char *app);

/* ---- About an app (names-spec, "About the app") ----
 *
 * What Get Info and About <App Name> show, read from the package's
 * package.info. Licences are in number order; a gap ends the list. Each
 * file is a full path inside the package ("" if the line has none, or
 * it would leave the package). */
#define GS_APP_LICENCES_MAX 16

struct gs_app_licence {
    char name[96];
    char file[GSNAMES_PATH_MAX];
};

struct gs_app_about {
    char name[64];                       /* "name", else the folder's name */
    char description[200];
    char copyright[200];
    int  licences;
    struct gs_app_licence licence[GS_APP_LICENCES_MAX];
};

/* Fills about for the app package; false if it has no package.info. */
bool gs_app_about(const char *app, struct gs_app_about *about);

/* The app package whose folder has this file id (struct gs_task_info's
 * app), looked for in Home/Apps, Apps, System/Utilities and the Control
 * Panel, and one plain folder down (Apps/Games). GS_ERR_NOT_FOUND if
 * none. For the badge menu's About <App Name>. */
int gs_app_find_id(const u8 id[16], char *path, usize size);

/* The app that opens files of a type (desktop-spec, question 93): the
 * first package whose opens line lists it, looking in Home/Apps, then
 * /Apps, then System/Utilities, and in each by name (any capitals).
 * Hidden packages are passed over. GS_OK with its path, or
 * GS_ERR_NOT_FOUND. */
int gs_app_for_type(const char *type, char *app, usize size);

#endif
