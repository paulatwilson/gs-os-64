/* addo ("admin do"): run one command as admin.
 *   addo <command> [args]   e.g. addo user add sam
 *   addo                    an admin shell, until you type exit
 *   addo --reason "Scout wants to open the host computer." <command> ...
 *                           the reason is shown when it asks
 *
 * On the desktop it asks in a box of its own (the Toolbox), drawn by this
 * system program, so an app can't fake it or see what's typed. That's how
 * Scout opens the host drive: addo --reason ... exchange allow <task>.
 *
 * Being in the admin group isn't enough to do admin things: admin has to
 * be on, and only addo turns it on, for the one command it runs and
 * whatever that command starts (docs/addo-spec.md). So an admin's
 * everyday programs, and anything nasty they run, can't do everything.
 *
 * It asks for the password of the person who started it. Someone who
 * isn't an admin is asked for an admin's name and password instead, and
 * the command then runs as that admin. Three wrong tries and it stops.
 * Run from something that already has admin on, it doesn't ask again.
 *
 * This program "runs as owner" (the system), like password, so it can
 * read the accounts and start the command as someone with admin on.
 *
 * Its package.info (read by the Makefile):
 *   aliases = ado
 *   description = Run a command as admin
 */

#include "gs.h"
#include "accounts.h"
#include "names.h"
#include "toolbox.h"

#define TRIES 3

static struct account list[MAX_ACCOUNTS];
static char volume_root[300];

static bool is_admin_account(const struct account *a)
{
    return gs_id_same(&a->group, builtin_id(GS_ID_ADMIN_GROUP));
}

static bool runnable(const char *path)
{
    struct gs_file_info info;
    return gs_info(path, &info) == GS_OK &&
           (!strcmp(info.type, "BIN") || !strcmp(info.type, "APP") || !strcmp(info.type, "EXEC"));
}

/* As the shell does: a path is run as it is; a name is looked up in the
 * name lists, then the current folder. */
static bool find_command(const char *name, char *path, usize size)
{
    if (strchr(name, '/') || !strncmp(name, "Home", 4)) {
        strlcpy(path, name, size);
        return runnable(path);
    }
    struct gs_names_trouble t;
    if (gs_names_find(name, path, size, &t) == GS_OK)
        return true;
    char folder[512];
    gs_get_prefix(folder, sizeof(folder));
    path_join(path, size, folder, name);
    return runnable(path);
}

/* Asks for a password until it's right: the account it was right for,
 * or -1 (wrong too often, Ctrl-C, or no account). */
static int ask(int n, int mine)
{
    for (int tries = 0; tries < TRIES; tries++) {
        int who = mine;
        if (mine < 0 || !is_admin_account(&list[mine])) {
            char name[ACCOUNT_NAME_MAX];
            printf(C_YELLOW "  Admin's name: " C_RESET);
            if (gs_read_line(name, sizeof(name), false) < 0)
                return -1;
            who = accounts_find(list, n, name);
        }
        char pw[64];
        if (who == mine)
            printf(C_YELLOW "  Password for %s: " C_RESET, list[mine].name);
        else
            printf(C_YELLOW "  Password: " C_RESET);
        int got = gs_read_line(pw, sizeof(pw), true);
        bool ok = got >= 0 && who >= 0 && is_admin_account(&list[who]) &&
                  account_check_password(&list[who], pw);
        memset(pw, 0, sizeof(pw));
        if (got < 0)
            return -1;
        if (ok)
            return who;
        gs_sleep(2000);                /* slows down guessing */
        printf(C_RED "  That's not right." C_RESET "\n");
    }
    printf(C_RED "  addo: wrong %d times, so not this time." C_RESET "\n", TRIES);
    return -1;
}

/* The same on the desktop, in a box. */
static int ask_box(int n, int mine, const char *reason)
{
    if (!tb_start())
        return -1;
    bool admin = mine >= 0 && is_admin_account(&list[mine]);
    tb_window *d = tb_new_dialog("Admin", 7, 46);
    tb_new_label(d, 0, 0, 46, reason && *reason ? reason : "This needs admin.");
    tb_new_label(d, 1, 0, 46, admin ? "Type your password to allow it."
                                    : "An admin needs to type their name and password.");
    tb_new_label(d, 3, 0, 10, "Name:");
    tb_control *name_field = NULL;
    if (admin)
        tb_new_label(d, 3, 11, 35, list[mine].name);
    else
        name_field = tb_new_field(d, 3, 10, 36, "");
    tb_new_label(d, 4, 0, 10, "Password:");
    tb_control *pw_field = tb_new_password_field(d, 4, 10, 36);
    tb_control *message = tb_new_label(d, 6, 0, 46, "");
    tb_set_colour(message, TB_RED);
    tb_new_button(d, TB_BUTTON_ROW, 0, "Cancel", 0);
    tb_new_button(d, TB_BUTTON_ROW, 0, "OK", TB_BUTTON_DEFAULT);

    int result = -1;
    for (int tries = 0; tries < TRIES; tries++) {
        tb_focus(name_field ? name_field : pw_field);
        if (tb_run_dialog(d) != 1)
            break;                     /* Cancel or Esc */
        int who = mine;
        if (name_field) {
            char name[ACCOUNT_NAME_MAX];
            tb_get_text(name_field, name, sizeof(name));
            who = accounts_find(list, n, name);
        }
        char pw[64];
        tb_get_text(pw_field, pw, sizeof(pw));
        tb_set_text(pw_field, "");
        bool ok = who >= 0 && is_admin_account(&list[who]) &&
                  account_check_password(&list[who], pw);
        memset(pw, 0, sizeof(pw));
        if (ok) {
            result = who;
            break;
        }
        gs_sleep(2000);                /* slows down guessing */
        tb_set_text(message, "That's not right.");
        if (tries == TRIES - 1)
            tb_alert(TB_STOP, "Wrong 3 times, so not this time.", "OK");
    }
    tb_end();
    return result;
}

int main(int argc, char **argv)
{
    const char *reason = NULL;
    if (argc >= 3 && !strcmp(argv[1], "--reason")) {
        reason = argv[2];
        argv[2] = argv[0];
        argv += 2;
        argc -= 2;
    }
    bool desktop = gs_on_desktop();

    struct gs_volume_info vol;
    gs_volume(&vol);
    volume_root[0] = '/';
    strlcpy(volume_root + 1, vol.name, sizeof(volume_root) - 1);

    /* No command: an admin shell (a system program, so not found by name). */
    char path[512];
    char *shell_args[1] = { "shell" };
    char **cmd = argv + 1;
    int cmd_count = argc - 1;
    if (argc < 2) {
        path_join(path, sizeof(path), volume_root, "System/shell");
        cmd = shell_args;
        cmd_count = 1;
    } else if (!find_command(argv[1], path, sizeof(path))) {
        printf(C_RED "  addo: there's no command called %s." C_RESET "\n", argv[1]);
        return 1;
    }

    struct gs_user_info me;
    gs_get_user(&me);
    int n = accounts_load(list, MAX_ACCOUNTS, NULL);
    if (n <= 0) {
        printf(C_RED "  addo: can't read the accounts (%s)" C_RESET "\n", gs_error_text(n));
        return 1;
    }
    int mine = accounts_find_uid(list, n, &me.real_uid);

    int who;
    if (me.real_who & GS_WHO_ADMIN) {
        who = mine;                    /* admin is on already: no need to ask */
        if (who < 0) {
            printf(C_RED "  addo: you don't have an account." C_RESET "\n");
            return 1;
        }
    } else {
        /* Say what will run, so a changed name list can't slip
         * something else in unseen. */
        char commands[400];
        path_join(commands, sizeof(commands), volume_root, "System/Commands/");
        if (desktop) {
            who = ask_box(n, mine, reason);
        } else {
            if (reason)
                printf("  %s\n", reason);
            if (argc >= 2 && strncmp(path, commands, strlen(commands)))
                printf(C_GREY "  This runs %s" C_RESET "\n", path);
            if (mine >= 0 && !is_admin_account(&list[mine]))
                printf("  You're not an admin, so an admin needs to say yes.\n");
            who = ask(n, mine);
        }
        if (who < 0)
            return 1;
    }

    const struct account *a = &list[who];
    struct gs_identity id;
    memset(&id, 0, sizeof(id));
    id.uid = a->uid;
    id.group = a->group;
    id.colour = (u32)account_colour(a);
    strlcpy(id.name, a->name, sizeof(id.name));
    accounts_home(a, id.home, sizeof(id.home));
    id.flags = GS_IDENTITY_ADMIN;     /* the folder and console stay ours */

    int task = gs_spawn_as(path, cmd_count, cmd, &id);
    if (task < 0) {
        printf(C_RED "  addo: couldn't start %s (%s)" C_RESET "\n", cmd[0], gs_error_text(task));
        return 1;
    }
    return gs_wait(task);
}
