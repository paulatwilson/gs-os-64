/* owner: give something a new owner and group (admins only).
 *   owner "Old Ideas" Sam            Sam owns it, in Sam's group
 *   owner "Old Ideas" Sam users      ...in the users group
 *
 * Its package.info (read by the Makefile):
 *   aliases = own
 *   description = Give something a new owner (admins)
 */

#include "gs.h"
#include "accounts.h"

static struct account list[MAX_ACCOUNTS];

int main(int argc, char **argv)
{
    if (argc != 3 && argc != 4) {
        printf("Usage: owner <name> <user> [group]\n");
        return 1;
    }
    int n = accounts_load(list, MAX_ACCOUNTS, NULL);
    int i = n > 0 ? accounts_find(list, n, argv[2]) : -1;
    u32 uid, group;
    if (strcmp(argv[2], "system") == 0) {
        uid = GS_UID_SYSTEM;
        group = GS_GROUP_SYSTEM;
    } else if (i >= 0) {
        uid = list[i].uid;
        group = list[i].group;
    } else {
        printf(C_RED "  There's no user called %s%s." C_RESET "\n", argv[2],
               n < 0 ? " (or you can't read the accounts)" : "");
        return 1;
    }
    if (argc == 4) {
        static const char *names[4] = { "system", "admin", "users", "guest" };
        int g = -1;
        for (int k = 0; k < 4; k++)
            if (strcmp(argv[3], names[k]) == 0)
                g = k;
        if (g < 0) {
            printf(C_RED "  Groups are: system, admin, users, guest." C_RESET "\n");
            return 1;
        }
        group = (u32)g;
    }
    int err = gs_set_owner(argv[1], uid, group);
    if (err) {
        printf(C_RED "  owner: %s: %s" C_RESET "\n", argv[1], gs_error_text(err));
        return 1;
    }
    return 0;
}
