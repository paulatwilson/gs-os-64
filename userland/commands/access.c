/* access: see or set who may do what with something.
 *
 *   access "My Notes"                         show it
 *   access "My Notes" everyone R              everyone may read it
 *   access "My Notes" group RU                its group may read and update it
 *   access "My Notes" everyone none           everyone else: nothing
 *   access "My Notes" "-RUD- -R--- -----"     all three at once
 *
 * Who: owner, group or everyone. What: letters from C R U D X, or the
 * words create, read, update, delete, run, or none.
 *   C create   add things inside a folder
 *   R read     open a file; look inside a folder
 *   U update   change it, or rename it
 *   D delete   delete it
 *   X run      run a program or an APP
 *
 * For an app (an APP package), it also shows and changes who may run it,
 * and shows its rights (see runlist.h and process.c):
 *
 *   access "GS Edit" run people + sam      sam may run it too
 *   access "GS Edit" run people - sam      not any more
 *   access "GS Edit" run groups + admin    so may the admin group
 *   access "GS Edit" run owner             only its owner and owner group
 *   access "GS Edit" run open              anyone with X (no run list)
 *
 * Only real people and groups can be added; Tab completes their names.
 * Changing a run list needs U on the app's package.info. Rights are set
 * when GS/OS is built, so they're shown here but can't be changed.
 *
 * Its package.info (read by the Makefile):
 *   aliases = acc
 *   description = See or set access: C R U D X for owner, group, everyone
 */

#include "gs.h"
#include "accounts.h"
#include "access_text.h"
#include "runlist.h"

static const char *const words[5] = { "create", "read", "update", "delete", "run" };

static void describe(u32 letters)
{
    char text[6];
    access_block_text(letters, text);
    for (int i = 0; i < 5; i++)
        printf("%s%c", text[i] == '-' ? C_GREY : C_GREEN, text[i]);
    printf(C_RESET "  ");
    if (!letters) {
        printf(C_GREY "nothing" C_RESET);
        return;
    }
    bool first = true;
    for (int i = 0; i < 5; i++)
        if (letters & (0x10u >> i)) {
            printf("%s%s", first ? "" : ", ", words[i]);
            first = false;
        }
}

/* Letters from the words or letters typed after "who". */
static int parse_what(int count, char **what)
{
    int letters = 0;
    for (int i = 0; i < count; i++) {
        int w = 0;
        while (w < 5 && strcmp(what[i], words[w]) != 0)
            w++;
        if (w < 5) {
            letters |= 0x10 >> w;
            continue;
        }
        int l = access_block_parse(what[i]);
        if (l < 0)
            return -1;
        letters |= l;
    }
    return letters;
}

/* ---- Run lists (apps only) ---- */

static void show_names(const char *label, char names[][GS_RUN_NAME_MAX], int count)
{
    char text[GS_RUN_LIST_MAX + 64];
    printf("  %-20s", label);
    if (!count) {
        printf(C_GREY "none" C_RESET "\n");
        return;
    }
    gs_run_names_text(names, count, text, sizeof(text));
    printf(C_GREEN "%s" C_RESET "\n", text);
}

static void show_run_list(const char *path, const char *owner)
{
    struct gs_run_list rl;
    int err = gs_run_list_read(path, &rl);
    if (err == GS_ERR_BAD_FORMAT) {
        printf("\n  %-20s" C_RED "nobody: its run list is damaged" C_RESET "\n", "Who can run it:");
        printf(C_GREY "  Use run open or run owner to start it again." C_RESET "\n");
        return;
    }
    if (err != GS_OK)
        return;
    printf("\n  %-20s", "Who can run it:");
    if (!rl.restricted) {
        printf("anyone with X " C_GREY "(no run list)" C_RESET "\n");
    } else {
        if (rl.group_count + rl.people_count == 0) {
            printf("only its owner (%s) and its group (%s)\n", owner, group_name(&rl.group));
        } else {
            printf("its owner (%s), its group (%s), and:\n", owner, group_name(&rl.group));
            show_names("  Groups:", rl.groups, rl.group_count);
            show_names("  People:", rl.people, rl.people_count);
        }
    }
    printf("  %-20s", "Rights:");
    if (!rl.rights[0])
        printf(C_GREY "none" C_RESET "\n");
    else if (rl.rights_count)
        printf(C_GREEN "%s" C_RESET "\n", rl.rights);
    else
        printf(C_GREY "%s (don't count: the system doesn't own this app)" C_RESET "\n", rl.rights);
}

static void say_groups(void)
{
    printf(C_GREY "  Groups:");
    for (int i = 0; i < GS_RUN_GROUP_COUNT; i++)
        printf("%s %s", i ? "," : "", gs_run_group_names[i]);
    printf(C_RESET "\n");
}

/* "run ..." after the app's name. False after printing what went wrong. */
static bool change_run_list(const char *path, const char *name, int argc, char **argv)
{
    if (argc < 1) {
        printf(C_RED "  Say what: run people, run groups, run owner or run open." C_RESET "\n");
        return false;
    }
    int err;
    if (strcmp(argv[0], "open") == 0 && argc == 1) {
        if ((err = gs_run_list_open(path)) == GS_OK)
            return true;
    } else if (strcmp(argv[0], "owner") == 0 && argc == 1) {
        if ((err = gs_run_list_close(path)) == GS_OK)
            return true;
    } else if (strcmp(argv[0], "people") == 0 || strcmp(argv[0], "groups") == 0) {
        bool people = argv[0][0] == 'p';
        int sign = 0;                       /* +1 add, -1 take off */
        bool any = false;
        for (int i = 1; i < argc; i++) {
            const char *w = argv[i];
            if (w[0] == '+' || w[0] == '-') {
                sign = w[0] == '+' ? 1 : -1;
                w++;
                if (!*w)
                    continue;
            }
            if (!sign) {
                printf(C_RED "  Put + before names to add them, or - to take them off." C_RESET "\n");
                return false;
            }
            any = true;
            err = sign > 0 ? gs_run_list_add(path, people, w) : gs_run_list_remove(path, people, w);
            if (err == GS_ERR_NOT_FOUND) {
                if (people) {
                    printf(C_RED "  No one is called %s." C_RESET "\n", w);
                } else {
                    printf(C_RED "  There's no group called %s." C_RESET "\n", w);
                    say_groups();
                }
                return false;
            }
            if (err == GS_ERR_EXISTS) {
                printf(C_GREY "  %s %s on the list." C_RESET "\n", w,
                       sign > 0 ? "is already" : "isn't");
                continue;
            }
            if (err == GS_ERR_TOO_BIG) {
                printf(C_RED "  The list is full." C_RESET "\n");
                return false;
            }
            if (err)
                goto failed;
        }
        if (!any) {
            printf(C_RED "  Say who, e.g. run %s + %s" C_RESET "\n", argv[0],
                   people ? "sam" : "admin");
            return false;
        }
        return true;
    } else {
        printf(C_RED "  Say what: run people, run groups, run owner or run open." C_RESET "\n");
        return false;
    }
failed:
    if (err == GS_ERR_DENIED)
        printf(C_RED "  You can't change who can run %s: you need U on its package.info." C_RESET "\n",
               name);
    else
        printf(C_RED "  access: %s" C_RESET "\n", gs_error_text(err));
    return false;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: access <name> [owner|group|everyone] <C R U D X letters, or none>\n"
               "       access <app> run people|groups + or - <names>, run owner, run open\n");
        return 1;
    }
    struct gs_file_info info;
    int err = gs_info(argv[1], &info);
    if (err) {
        printf(C_RED "  access: %s: %s" C_RESET "\n", argv[1], gs_error_text(err));
        return 1;
    }
    u32 perms = info.permissions;
    bool app = (info.flags & GS_FLAG_FOLDER) && strcmp(info.type, "APP") == 0;

    if (argc >= 3 && (strcmp(argv[2], "run") == 0 || strcmp(argv[2], "rights") == 0)) {
        if (!app) {
            printf(C_RED "  Run lists and rights are only for apps (APP packages)." C_RESET "\n");
            return 1;
        }
        if (argv[2][1] == 'i') {
            printf(C_RED "  Rights are set when GS/OS is built, so they can't be changed here."
                   C_RESET "\n");
            return 1;
        }
        if (!change_run_list(argv[1], info.name, argc - 3, argv + 3))
            return 1;
    } else if (argc >= 3) {
        i64 all = argc == 3 ? access_parse(argv[2]) : -1;
        if (all >= 0) {
            perms = (perms & GS_PERM_RUN_AS_OWNER) | (u32)all;
        } else {
            int shift = strcmp(argv[2], "owner") == 0 ? GS_PERM_OWNER_SHIFT
                      : strcmp(argv[2], "group") == 0 ? GS_PERM_GROUP_SHIFT
                      : strcmp(argv[2], "everyone") == 0 ? 0 : -1;
            if (shift < 0 || argc < 4) {
                printf(C_RED "  Say who: owner, group or everyone, then what (C R U D X, or none)."
                       C_RESET "\n");
                return 1;
            }
            int letters = parse_what(argc - 3, argv + 3);
            if (letters < 0) {
                printf(C_RED "  Use the letters C R U D X, or none." C_RESET "\n");
                return 1;
            }
            perms = (perms & ~((u32)GS_PERM_ALL << shift)) | ((u32)letters << shift);
        }
        if ((err = gs_set_access(argv[1], perms))) {
            printf(C_RED "  access: %s" C_RESET "\n", gs_error_text(err));
            return 1;
        }
    }

    struct gs_user_info me;
    gs_get_user(&me);
    char owner[40];
    if (gs_id_same(&info.owner, &me.uid))
        strlcpy(owner, "you", sizeof(owner));
    else
        user_name(&info.owner, owner, sizeof(owner));

    char label[64];
    printf("  " C_WHITE "%s" C_RESET "\n", info.name);
    strlcpy(label, "Owner (", sizeof(label));
    strlcat(label, owner, sizeof(label));
    strlcat(label, "):", sizeof(label));
    printf("  %-20s", label);
    describe((perms >> GS_PERM_OWNER_SHIFT) & GS_PERM_ALL);
    strlcpy(label, "Group (", sizeof(label));
    strlcat(label, group_name(&info.group), sizeof(label));
    strlcat(label, "):", sizeof(label));
    printf("\n  %-20s", label);
    describe((perms >> GS_PERM_GROUP_SHIFT) & GS_PERM_ALL);
    printf("\n  %-20s", "Everyone:");
    describe(perms & GS_PERM_ALL);
    printf("\n");
    if (perms & GS_PERM_RUN_AS_OWNER)
        printf(C_GREY "  Runs as its owner." C_RESET "\n");
    if (app)
        show_run_list(argv[1], owner);
    return 0;
}
