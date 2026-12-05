/* nameupdate: keeps System/Names, the list of command and app names, up to
 * date. See docs/names-spec.md. (It was System/names until step 8, when
 * the names command took that name.)
 *
 *   nameupdate         update the list if it's out of date (a folder changed)
 *   nameupdate -full   update it anyway (init does this at startup, to
 *                      catch package.info files edited in place)
 *   nameupdate -v      also print every message (clashes, bad aliases)
 *
 * A SYS program, owned by the system with "run as owner", so any user's
 * shell can start it and it can write the list, which only the system
 * (and admins) can change.
 *
 * One update at a time: it claims System/Names first (gs_claim), so a
 * second copy waits, then finds the list up to date and has nothing to
 * do. Quiet unless something goes wrong: the clashes are kept in the
 * list for the login note and the names command to show. */

#include "gs.h"
#include "names.h"

static bool verbose;

static void say(void *ctx, const char *message, bool is_new)
{
    (void)ctx;
    if (verbose)
        printf("  nameupdate: %s%s\n", message, is_new ? "" : " (known)");
}

static void fail(const char *what, int err)
{
    printf(C_GREY "\n  [nameupdate] %s: %s" C_RESET "\n", what, gs_error_text(err));
}

int main(int argc, char **argv)
{
    bool full = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-full"))
            full = true;
        else if (!strcmp(argv[i], "-v"))
            verbose = true;
        else {
            printf("  Usage: nameupdate [-full] [-v]\n");
            return 1;
        }
    }

    struct gs_names_where w;
    gs_names_where(&w);

    /* A claim needs the file, so make an empty list the first time. An
     * empty list is a list with nothing in it. */
    struct gs_file_info info;
    int err = gs_info(w.system_list, &info);
    if (err == GS_ERR_NOT_FOUND) {
        err = gs_create(w.system_list, "TXT");
        if (err == GS_ERR_EXISTS)          /* another copy just made it */
            err = GS_OK;
        full = true;                       /* its date says nothing yet */
    }
    if (!err)
        err = gs_claim(w.system_list, true);
    if (err) {
        fail("couldn't claim System/Names", err);
        return 1;
    }

    /* Checked after claiming: if another copy has just updated it,
     * there's nothing to do. */
    if (!full && !gs_names_system_stale()) {
        if (verbose)
            printf("  nameupdate: System/Names is up to date.\n");
        gs_release(w.system_list);
        return 0;
    }

    struct gsnames_report r = { say, NULL };
    int new_clashes = 0;
    err = gs_names_update_system(&r, &new_clashes);
    gs_release(w.system_list);
    if (err) {
        fail("couldn't update System/Names", err);
        return 1;
    }
    if (verbose)
        printf("  nameupdate: System/Names updated, %d new clash%s.\n", new_clashes,
               new_clashes == 1 ? "" : "es");
    return 0;
}
