/* Removing a person (desktop-spec, "Bit 5, removing a person").
 *
 * Paul's rules: everything they own goes, anywhere on the disk; they come
 * off every run list; anything still running as them is stopped. The
 * filesystem's rules still apply to the admin doing it: a locked item is
 * only deleted if the admin says so, and a claimed one never is (the
 * admin can try again, or keep it). Anything kept goes to that admin, so
 * nothing is left owned by an id nobody has: also a folder of theirs that
 * still holds someone else's things. A home kept that way is renamed,
 * "bob (removed 7 Dec 2026)", so the name is free for someone new. The
 * account goes last.
 *
 * Needs admin on (addo). Shared by `user remove` and, later, System
 * Settings: the program asks the questions, through `struct gs_removal_ui`.
 */
#ifndef REMOVAL_H
#define REMOVAL_H

#include "gs.h"

#define GS_REMOVAL_RUN_LISTS 64     /* run lists that can be changed in one go */

struct gs_removal {
    char  name[32];
    gs_id uid;
    /* What gs_removal_survey found. */
    int   items;
    u64   bytes;                    /* both forks */
    int   run_lists;
    char  run_list[GS_REMOVAL_RUN_LISTS][GS_PATH_MAX];   /* their packages */
    /* What gs_removal_run did. */
    int   stopped, deleted, kept, run_lists_changed;
};

/* The answers to the questions. */
enum {
    GS_REMOVAL_DELETE = 1,          /* locked: unlock it and delete it */
    GS_REMOVAL_KEEP,                /* locked or claimed: it becomes the admin's */
    GS_REMOVAL_DELETE_ALL,          /* ...and every locked item after it */
    GS_REMOVAL_KEEP_ALL,
    GS_REMOVAL_TRY_AGAIN,           /* claimed: ask the program again */
};

struct gs_removal_ui {
    void *ctx;
    /* `path` is locked: GS_REMOVAL_DELETE, _KEEP, _DELETE_ALL or _KEEP_ALL. */
    int  (*locked)(void *ctx, const char *path);
    /* `path` is claimed (`err` names who by, with gs_error_about):
     * GS_REMOVAL_TRY_AGAIN or GS_REMOVAL_KEEP. */
    int  (*claimed)(void *ctx, const char *path, int err);
    /* Something to tell the admin about `path`: kept (now theirs) and
     * why, or a run list that couldn't be changed. */
    void (*note)(void *ctx, const char *path, const char *why);
};

/* Who it is, and what removing them would touch. GS_ERR_NOT_FOUND: no
 * such person; GS_ERR_DENIED: admin isn't on. */
int  gs_removal_survey(const char *name, struct gs_removal *r);
/* Does it: stops their programs, takes them off run lists, deletes what
 * they own (insides first), gives the admin what stays, and last removes
 * the account. Its error if the account couldn't be removed. */
int  gs_removal_run(struct gs_removal *r, const struct gs_removal_ui *ui);

#endif
