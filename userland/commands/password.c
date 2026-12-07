/* password: change your password.
 *   password          your own (asks for the current one first)
 *   password <name>   someone else's (admins)
 *
 * This program "runs as owner" (the system), like Unix's passwd, so it
 * can update the accounts file that ordinary users can't read. It only
 * ever changes the password of the person who started it, unless they're
 * an admin.
 *
 * Its package.info (read by the Makefile):
 *   aliases = pas
 *   description = Change your password
 */

#include "gs.h"
#include "accounts.h"

static struct account list[MAX_ACCOUNTS];

int main(int argc, char **argv)
{
    struct gs_user_info me;
    gs_get_user(&me);

    int n = accounts_load(list, MAX_ACCOUNTS, NULL);
    if (n <= 0) {
        printf(C_RED "  password: can't read the accounts (%s)" C_RESET "\n", gs_error_text(n));
        return 1;
    }
    int mine = accounts_find_uid(list, n, &me.real_uid);
    /* An admin needs admin on (addo) to change someone else's. */
    bool in_admin = mine >= 0 && gs_id_same(&list[mine].group, builtin_id(GS_ID_ADMIN_GROUP));
    bool admin = in_admin && (me.real_who & GS_WHO_ADMIN);

    int target = mine;
    if (argc == 2) {
        target = accounts_find(list, n, argv[1]);
        if (target < 0) {
            printf(C_RED "  There's no user called %s." C_RESET "\n", argv[1]);
            return 1;
        }
        if (target != mine && !admin) {
            if (in_admin)
                printf(C_RED "  That needs admin: " C_WHITE "addo password %s" C_RESET "\n", argv[1]);
            else
                printf(C_RED "  Only admins can change someone else's password." C_RESET "\n");
            return 1;
        }
    }
    if (target < 0) {
        printf(C_RED "  password: you don't have an account." C_RESET "\n");
        return 1;
    }

    char pw[64], again[64];
    if (target == mine) {
        printf(C_YELLOW "  Current password: " C_RESET);
        gs_read_line(pw, sizeof(pw), true);
        if (!account_check_password(&list[mine], pw)) {
            gs_sleep(1000);
            printf(C_RED "  That's not right." C_RESET "\n");
            return 1;
        }
    }
    for (;;) {
        printf(C_YELLOW "  New password: " C_RESET);
        gs_read_line(pw, sizeof(pw), true);
        if (strlen(pw) < 4) {
            printf(C_RED "  Please use at least 4 characters." C_RESET "\n");
            continue;
        }
        printf(C_YELLOW "  Type it again: " C_RESET);
        gs_read_line(again, sizeof(again), true);
        if (strcmp(pw, again) == 0)
            break;
        printf(C_RED "  Those didn't match." C_RESET "\n");
    }
    account_set_password(&list[target], pw);
    memset(pw, 0, sizeof(pw));
    int err = accounts_save(list, n);
    if (err) {
        printf(C_RED "  password: %s" C_RESET "\n", gs_error_text(err));
        return 1;
    }
    printf("  Password changed.\n");
    return 0;
}
