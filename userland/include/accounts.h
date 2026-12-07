/* User accounts: the System/Accounts file, shared by login, user and
 * password. Passwords are never stored: only a random salt and a
 * PBKDF2-SHA256 hash of the password, so they can't be read back. */
#ifndef ACCOUNTS_H
#define ACCOUNTS_H

#include "gs.h"

#define MAX_ACCOUNTS     32
#define ACCOUNT_NAME_MAX 32

struct account {
    char name[ACCOUNT_NAME_MAX];
    gs_id uid;               /* theirs alone, made when the account is */
    gs_id group;             /* this disk's admin, users or guest group */
    u32  colour;             /* 0 to 5 */
    char mode[8];            /* "cli" or "desktop" */
    u8   salt[16];
    u8   hash[32];
    u64  last_login;         /* seconds since 1970, 0 = never */
};

/* Full paths, built from the volume name. */
void accounts_path(char *out, usize size);
void accounts_home(const struct account *a, char *out, usize size);

/* Returns how many accounts, or an error (GS_ERR_NOT_FOUND if none yet). */
int  accounts_load(struct account *list, int max, int *bad_line);
int  accounts_save(const struct account *list, int count);
int  accounts_find(const struct account *list, int count, const char *name);
int  accounts_find_uid(const struct account *list, int count, const gs_id *uid);

void account_set_password(struct account *a, const char *password);
bool account_check_password(const struct account *a, const char *password);
bool account_name_ok(const char *name);
/* Words login takes as commands rather than names (shutdown): fine in
 * old account lists, but new accounts can't use them. */
bool account_name_reserved(const char *name);

/* Makes the home folder (and its Startup folder) owned by the user. */
int  account_make_home(const struct account *a);

/* This disk's id for the system or a built-in group (gs_id.h). */
const gs_id *builtin_id(enum gs_builtin which);
/* "system", "admin", "users", "guest", or "unknown". */
const char *group_name(const gs_id *group);

/* The public System/Users list: anyone may read it. */
int  users_list_save(const struct account *list, int count);
/* "paul", "system", or "unknown" for someone with no account here (a file
 * from another disk, say). */
void user_name(const gs_id *uid, char *out, usize size);

/* ---- Pictures: each person's own (System/Pictures/People) ---- */
#define GS_PICTURE_NAME_MAX 64
#define GS_PICTURES_MAX     256
void pictures_path(char *out, usize size);
/* The pictures there are, in the folder's order: how many, or an error. */
int  pictures_list(char names[][GS_PICTURE_NAME_MAX], int max);
/* Home/Settings/System Settings.ini for this person. */
void account_settings_path(const struct account *a, char *out, usize size);
/* Their picture's name, if they have one and it's still there. */
bool account_picture(const struct account *a, char *name, usize size);
/* If they have none, gives them one at random, one nobody else has where
 * it can, and writes it into their System Settings. GS_OK if they have
 * one now. */
int  account_give_picture(const struct account *a, const struct account *all, int count);
/* Gives them this one (a name in System/Pictures/People, which must be
 * there): GS_ERR_NOT_FOUND if it isn't. */
int  account_set_picture(const struct account *a, const char *name);

/* ---- Colours: each person's own (System Settings), 0 to 5 ---- */
int  account_colour(const struct account *a);
/* At random, one nobody else (but skip_uid) has where it can. */
int  account_pick_colour(const struct account *all, int count, const gs_id *skip_uid);

#endif
