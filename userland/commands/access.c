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
 * Its package.info (read by the Makefile):
 *   aliases = acc
 *   description = See or set access: C R U D X for owner, group, everyone
 */

#include "gs.h"
#include "accounts.h"
#include "access_text.h"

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

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: access <name> [owner|group|everyone] <C R U D X letters, or none>\n");
        return 1;
    }
    struct gs_file_info info;
    int err = gs_info(argv[1], &info);
    if (err) {
        printf(C_RED "  access: %s: %s" C_RESET "\n", argv[1], gs_error_text(err));
        return 1;
    }
    u32 perms = info.permissions;

    if (argc >= 3) {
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
    if (info.owner == me.uid)
        strlcpy(owner, "you", sizeof(owner));
    else
        user_name(info.owner, owner, sizeof(owner));

    char label[64];
    printf("  " C_WHITE "%s" C_RESET "\n", info.name);
    strlcpy(label, "Owner (", sizeof(label));
    strlcat(label, owner, sizeof(label));
    strlcat(label, "):", sizeof(label));
    printf("  %-20s", label);
    describe((perms >> GS_PERM_OWNER_SHIFT) & GS_PERM_ALL);
    strlcpy(label, "Group (", sizeof(label));
    strlcat(label, group_name(info.group), sizeof(label));
    strlcat(label, "):", sizeof(label));
    printf("\n  %-20s", label);
    describe((perms >> GS_PERM_GROUP_SHIFT) & GS_PERM_ALL);
    printf("\n  %-20s", "Everyone:");
    describe(perms & GS_PERM_ALL);
    printf("\n");
    if (perms & GS_PERM_RUN_AS_OWNER)
        printf(C_GREY "  Runs as its owner." C_RESET "\n");
    return 0;
}
