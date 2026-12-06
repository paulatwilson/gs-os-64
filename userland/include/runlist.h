/* Run lists and rights: who may run an app, and what its program may do.
 *
 * They live in the app's hidden package.info (see process.c, which
 * checks them when the app is started):
 *
 *     run groups = 01a24ced-49c9-7878-adb2-b670cd6bbd0b
 *     run people = 01a24cf0-..., 01a24cf3-...
 *     rights     = power
 *
 * Run lists hold ids only (gs_id.h), up to 32 on one line, so a person
 * who later takes a removed person's name gets nothing of theirs. The
 * functions here take and give names, and turn them into ids.
 *
 * - With no run lines, anyone with X may run the app ("open").
 * - With either line, only the package's owner, its owner group, and
 *   the groups and people listed may run it, admins too. A line with
 *   nothing after the = still counts: owner and owner group only.
 * - Rights are read here but never changed: they're set when GS/OS is
 *   built (Paul's decision, 5 Dec 2026).
 *
 * Who may change a list: anyone with U on package.info (Paul's decision),
 * the same rule as for any file. By default that's the owner and admins.
 * The kernel makes the final check when the file is saved.
 *
 * Only real people and groups can be added: people from System/Users
 * (capitals count), groups from the built-in set (capitals don't). A
 * person or group with no name on this disk shows as "unknown". Shared by
 * the access command and the System Settings Apps panel.
 */
#ifndef RUNLIST_H
#define RUNLIST_H

#include "gs.h"

#define GS_RUN_GROUPS     "run groups"
#define GS_RUN_PEOPLE     "run people"
#define GS_RIGHTS         "rights"
#define GS_RUN_LIST_MAX   256       /* for rights */
#define GS_RUN_NAMES_MAX  32
#define GS_RUN_NAME_MAX   32

struct gs_run_list {
    bool restricted;                /* has a run line */
    int  group_count, people_count;
    char groups[GS_RUN_NAMES_MAX][GS_RUN_NAME_MAX];
    char people[GS_RUN_NAMES_MAX][GS_RUN_NAME_MAX];
    char rights[GS_RUN_LIST_MAX];   /* as written; "" for none */
    bool rights_count;              /* the system owns the package, its
                                       package.info and its program */
    gs_id owner, group;             /* the package's */
    bool can_change;                /* U on package.info (a guess; the
                                       kernel decides when saving) */
};

/* GS_ERR_NOT_PROGRAM if `package` isn't an APP package with a
 * package.info; GS_ERR_DENIED if package.info can't be read;
 * GS_ERR_BAD_FORMAT if a run list isn't all ids (the kernel won't run
 * it: open or close it to start again). */
int  gs_run_list_read(const char *package, struct gs_run_list *rl);

/* Adds or takes off one group (people false) or person (people true).
 * GS_ERR_NOT_FOUND: no such person or group. GS_ERR_EXISTS: already on
 * the list (add) or not on it (remove). GS_ERR_TOO_BIG: 32 on it already.
 * GS_ERR_BAD_FORMAT: the list isn't all ids. Otherwise what saving gives (GS_ERR_DENIED
 * without U on package.info). Adding to an open app restricts it to the
 * owner, owner group and the new name. Taking the last name off leaves
 * it restricted (owner and owner group only); use gs_run_list_open. */
int  gs_run_list_add(const char *package, bool people, const char *name);
int  gs_run_list_remove(const char *package, bool people, const char *name);

/* Takes both run lines out: anyone with X may run it. */
int  gs_run_list_open(const char *package);
/* Owner and owner group only: both lines, empty. */
int  gs_run_list_close(const char *package);

/* The built-in groups that can be listed: admin, users, guest. */
#define GS_RUN_GROUP_COUNT 3
extern const char *const gs_run_group_names[GS_RUN_GROUP_COUNT];
/* The group's proper name (lower case), or NULL if there's none. */
const char *gs_run_group(const char *name);
bool gs_run_person(const char *name);
/* Calls fn with each person in System/Users, in the list's order. */
void gs_run_people_each(void (*fn)(void *ctx, const char *name), void *ctx);

/* "admin, users" from a list's names (out always ended). */
void gs_run_names_text(char names[][GS_RUN_NAME_MAX], int count, char *out, usize size);

#endif
