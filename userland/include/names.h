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
 * System/names does a full update at startup.
 */
#ifndef NAMES_H
#define NAMES_H

#include "gs.h"
#include "db.h"
#include "gsnames.h"

/* Where everything is, on the startup disk and for this user. */
struct gs_names_where {
    char commands[GSNAMES_PATH_MAX];     /* /Hard Disk/System/Commands */
    char apps[GSNAMES_PATH_MAX];         /* /Hard Disk/Apps */
    char home_apps[GSNAMES_PATH_MAX];    /* Home/Apps, in full */
    char system_list[GSNAMES_PATH_MAX];  /* /Hard Disk/System/Names */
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

#endif
