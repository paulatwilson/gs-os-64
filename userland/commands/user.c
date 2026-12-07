/* user: who you are, and (for admins) managing user accounts.
 *   user                       who you are
 *   user list                  everyone (admins)
 *   user add <name> [admin]    a new user, asked for a password (admins)
 *   user remove <name>         remove a user and everything they own (admins):
 *                              asks first (type their name), then about anything
 *                              locked or in use; anything kept becomes yours
 *
 * Its package.info (read by the Makefile):
 *   aliases = use
 *   description = Who you are; admins: user list, user add, user remove
 */

#include "gs.h"
#include "accounts.h"
#include "settings.h"
#include "removal.h"

static struct account list[MAX_ACCOUNTS];

static int need_admin(void)
{
    struct gs_user_info me;
    gs_get_user(&me);
    if (me.who & GS_WHO_ADMIN)
        return 0;
    if (me.who & GS_WHO_CAN_ADMIN)
        printf(C_RED "  That needs admin: put " C_WHITE "addo" C_RED " in front." C_RESET "\n");
    else
        printf(C_RED "  Only admins can do that." C_RESET "\n");
    return 1;
}

/* A folder already where their home would go: never theirs (their id is
 * new), so it isn't taken over (account_make_home refuses it too). */
static int home_in_the_way(const struct account *a)
{
    char home[512], owner[32];
    struct gs_file_info info;
    accounts_home(a, home, sizeof(home));
    if (gs_info(home, &info) != GS_OK)
        return 0;
    user_name(&info.owner, owner, sizeof(owner));
    printf(C_RED "  %s is in the way (it's %s's): move or rename it first." C_RESET "\n", home, owner);
    return 1;
}

/* ---- user remove (removal.h does the work; this asks the questions) ---- */

static char answer[16];

static char ask(const char *choices)
{
    for (;;) {
        gs_read_line(answer, sizeof(answer), false);
        if (answer[0] && !answer[1] && strchr(choices, answer[0]))
            return answer[0];
        printf(C_YELLOW "  Type one of %s: " C_RESET, choices);
    }
}

static int ask_locked(void *ctx, const char *path)
{
    (void)ctx;
    printf(C_YELLOW "  %s is locked. Unlock and delete it, or keep it (it becomes yours)?\n"
           "  d Delete, k Keep, D Delete all locked, K Keep all locked: " C_RESET, path);
    switch (ask("dkDK")) {
    case 'd': return GS_REMOVAL_DELETE;
    case 'D': return GS_REMOVAL_DELETE_ALL;
    case 'K': return GS_REMOVAL_KEEP_ALL;
    default:  return GS_REMOVAL_KEEP;
    }
}

static int ask_claimed(void *ctx, const char *path, int err)
{
    (void)ctx;
    printf(C_YELLOW "  %s: %s. Try again, or keep it (it becomes yours)?\n"
           "  t Try again, k Keep: " C_RESET, path, gs_error_about(path, err));
    return ask("tk") == 't' ? GS_REMOVAL_TRY_AGAIN : GS_REMOVAL_KEEP;
}

static void note(void *ctx, const char *path, const char *why)
{
    (void)ctx;
    printf("  %s" C_GREY ": %s" C_RESET "\n", path, why);
}

static void size_text(u64 bytes, char *out, usize size)
{
    if (bytes >= 1024 * 1024)
        snprintf(out, size, "%lu MB", (unsigned long)(bytes / (1024 * 1024)));
    else if (bytes >= 1024)
        snprintf(out, size, "%lu KB", (unsigned long)(bytes / 1024));
    else
        snprintf(out, size, "%lu bytes", (unsigned long)bytes);
}

static struct gs_removal removal;

static int remove_person(const char *name)
{
    struct gs_removal *r = &removal;
    int err = gs_removal_survey(name, r);
    if (err) {
        printf(C_RED "  user: %s" C_RESET "\n", gs_error_text(err));
        return 1;
    }
    char size[32];
    size_text(r->bytes, size, sizeof(size));
    printf("  %s owns %d item%s (%s), and is on %d run list%s.\n", r->name, r->items,
           r->items == 1 ? "" : "s", size, r->run_lists, r->run_lists == 1 ? "" : "s");
    printf("  Anything running as %s is stopped, everything %s owns is deleted\n"
           "  (not to the Bin), and the account removed. Anything kept becomes yours.\n",
           r->name, r->name);
    printf(C_YELLOW "  Type %s to go ahead: " C_RESET, r->name);
    char typed[64];
    gs_read_line(typed, sizeof(typed), false);
    if (strcmp(typed, r->name) != 0) {
        printf("  Nothing changed.\n");
        return 1;
    }
    struct gs_removal_ui ui = { NULL, ask_locked, ask_claimed, note };
    err = gs_removal_run(r, &ui);
    printf("  %s: %d deleted, %d kept (now yours), off %d run list%s, %d program%s stopped.\n",
           err ? "Not finished" : "Removed", r->deleted, r->kept, r->run_lists_changed,
           r->run_lists_changed == 1 ? "" : "s", r->stopped, r->stopped == 1 ? "" : "s");
    if (err) {
        printf(C_RED "  The account couldn't be removed: %s" C_RESET "\n", gs_error_text(err));
        return 1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    struct gs_user_info me;
    gs_get_user(&me);

    if (argc == 1) {
        gs_settings *s = gs_settings_open(GS_SYSTEM_SETTINGS);
        int colour = gs_settings_colour(s, GS_SET_COLOUR, (int)(me.colour % 6));
        gs_settings_close(s);
        printf("  You are %s%s" C_RESET ", in the %s group.\n", gs_colours[colour],
               me.name, group_name(&me.group));
        printf(C_GREY "  Home: %s" C_RESET "\n", me.home);
        return 0;
    }

    if (strcmp(argv[1], "list") == 0) {
        if (need_admin())
            return 1;
        int n = accounts_load(list, MAX_ACCOUNTS, NULL);
        if (n < 0) {
            printf(C_RED "  user: %s" C_RESET "\n", gs_error_text(n));
            return 1;
        }
        /* Colours are each person's own (System Settings), so not here. */
        printf(C_GREY "  %-20s %s" C_RESET "\n", "Name", "Group");
        for (int i = 0; i < n; i++)
            printf("  %-20s %s\n", list[i].name, group_name(&list[i].group));
        return 0;
    }

    if (strcmp(argv[1], "add") == 0 && (argc == 3 || argc == 4)) {
        if (need_admin())
            return 1;
        int n = accounts_load(list, MAX_ACCOUNTS, NULL);
        if (n < 0) {
            printf(C_RED "  user: %s" C_RESET "\n", gs_error_text(n));
            return 1;
        }
        if (!account_name_ok(argv[2])) {
            printf(C_RED "  Use letters, numbers, - _ or . only, up to 31 of them." C_RESET "\n");
            return 1;
        }
        if (account_name_reserved(argv[2])) {
            printf(C_RED "  %s can't be a user name: typing it at the login prompt shuts down." C_RESET "\n", argv[2]);
            return 1;
        }
        if (accounts_find(list, n, argv[2]) >= 0) {
            printf(C_RED "  There's already a user called %s." C_RESET "\n", argv[2]);
            return 1;
        }
        if (n == MAX_ACCOUNTS) {
            printf(C_RED "  There's no room for more users." C_RESET "\n");
            return 1;
        }
        struct account *a = &list[n];
        memset(a, 0, sizeof(*a));
        strlcpy(a->name, argv[2], sizeof(a->name));
        gs_new_id(&a->uid);
        a->group = *builtin_id(argc == 4 && strcmp(argv[3], "admin") == 0 ? GS_ID_ADMIN_GROUP
                                                                          : GS_ID_USERS_GROUP);
        a->colour = (u32)account_pick_colour(list, n, &a->uid);   /* their own setting from first login */
        strlcpy(a->mode, "cli", sizeof(a->mode));

        char pw[64], again[64];
        for (;;) {
            printf(C_YELLOW "  Password for %s: " C_RESET, a->name);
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
        account_set_password(a, pw);
        memset(pw, 0, sizeof(pw));
        int err = home_in_the_way(a);
        if (err)
            return 1;
        err = accounts_save(list, n + 1);
        if (!err)
            err = account_make_home(a);
        if (err) {
            printf(C_RED "  user: %s" C_RESET "\n", gs_error_text(err));
            return 1;
        }
        char picture[GS_PICTURE_NAME_MAX];
        account_give_picture(a, list, n + 1);   /* a picture for the login screen */
        printf("  Added %s%s" C_RESET ", in the %s group", gs_colours[a->colour], a->name, group_name(&a->group));
        if (account_picture(a, picture, sizeof(picture)))
            printf(", with the picture \"%s\"", picture);
        printf(".\n");
        return 0;
    }

    if (strcmp(argv[1], "remove") == 0 && argc == 3) {
        if (need_admin())
            return 1;
        int n = accounts_load(list, MAX_ACCOUNTS, NULL);
        int i = n > 0 ? accounts_find(list, n, argv[2]) : -1;
        if (i < 0) {
            printf(C_RED "  There's no user called %s." C_RESET "\n", argv[2]);
            return 1;
        }
        if (gs_id_same(&list[i].uid, &me.real_uid)) {
            printf(C_RED "  You can't remove yourself." C_RESET "\n");
            return 1;
        }
        int admins = 0;
        for (int k = 0; k < n; k++)
            if (gs_id_same(&list[k].group, builtin_id(GS_ID_ADMIN_GROUP)))
                admins++;
        if (gs_id_same(&list[i].group, builtin_id(GS_ID_ADMIN_GROUP)) && admins == 1) {
            printf(C_RED "  That's the last admin, so they have to stay." C_RESET "\n");
            return 1;
        }
        return remove_person(list[i].name);
    }

    printf("Usage: user | user list | user add <name> [admin] | user remove <name>\n");
    return 1;
}
