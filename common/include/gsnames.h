/* Names and aliases: the rules, shared by libgs (userland/include/names.h,
 * which reads the folders) and mkvol. The design is docs/names-spec.md.
 *
 * A name list is a database (gsdb.h) with one record per name:
 *
 *   0 name        the name or alias, the key ("catalog", "cat")
 *   1 kind        "name" (the app's full name) or "alias"
 *   2 id          the package's id; "path:<path>" if it has none
 *   3 path        where the package is
 *   4 place       "System/Commands", "Apps" or "Home/Apps"
 *   5 first seen  when this package got the name (seconds since 1970)
 *   6 clash id    another package that wants this name, or ""
 *   7 clash path  where that package is, or ""
 *   8 mine        personal lists only: "yes" or "no" once the person has
 *                 said whether their app takes an /Apps name, else ""
 */
#ifndef GSNAMES_H
#define GSNAMES_H

#include "types.h"
#include "gsdb.h"

enum {
    GSNAMES_COMMANDS,             /* System/Commands: always wins */
    GSNAMES_APPS,                 /* /Apps */
    GSNAMES_HOME_APPS,            /* Home/Apps */
};

enum {
    GSNAMES_F_NAME, GSNAMES_F_KIND, GSNAMES_F_ID, GSNAMES_F_PATH, GSNAMES_F_PLACE,
    GSNAMES_F_FIRST_SEEN, GSNAMES_F_CLASH_ID, GSNAMES_F_CLASH_PATH, GSNAMES_F_MINE,
    GSNAMES_FIELDS
};

#define GSNAMES_ALIASES_MAX 8
#define GSNAMES_ALIAS_MAX   16
#define GSNAMES_NAME_MAX    256
#define GSNAMES_PATH_MAX    512
#define GSNAMES_ID_MAX      (GSNAMES_PATH_MAX + 8)

struct gsnames_package {
    char path[GSNAMES_PATH_MAX];
    int  place;
    char id[GSNAMES_ID_MAX];
    char name[GSNAMES_NAME_MAX];
    int  alias_count;
    char aliases[GSNAMES_ALIASES_MAX][GSNAMES_ALIAS_MAX + 1];
};

/* Messages about bad aliases, repeated ids and clashes. `is_new` is
 * false for a clash that was already known at the last update. */
struct gsnames_report {
    void (*say)(void *ctx, const char *message, bool is_new);
    void *ctx;
};

/* Names a person types that the shell keeps for itself. */
bool gsnames_reserved(const char *name);
/* a-z, digits and -, starting with a letter, 2 to 16, not reserved. */
bool gsnames_alias_ok(const char *alias);
const char *gsnames_place_text(int place);

/* Read a package from its package.info text (len 0 if it has none).
 * False (with a message) if it can't be run: no binary line. The name
 * falls back to the folder's own name, and a missing or bad id to
 * "path:" + its path. Bad aliases are skipped with a message. */
bool gsnames_read_info(const char *text, usize len, const char *path, int place,
                       struct gsnames_package *out, const struct gsnames_report *r);

/* Bring a list up to date from every package in its places, given in
 * priority order (System/Commands, then /Apps; or Home/Apps). For a
 * personal list, `system` is the system list (else NULL): a name a
 * system command has can never be taken, and one an /Apps package has
 * is kept with the clash noted, for the person to decide. Returns how
 * many clashes are new since the last update, or GS_ERR_NO_MEMORY (the
 * list is then unchanged). */
int gsnames_update(struct gsdb *list, const struct gsnames_package *pkgs, usize count,
                   const struct gsdb *system, u64 now, const struct gsnames_report *r);

#endif
