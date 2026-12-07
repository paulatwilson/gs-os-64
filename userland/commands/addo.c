/* addo ("admin do"): run one command as admin.
 *   addo <command> [args]   e.g. addo user add sam
 *   addo                    an admin shell, until you type exit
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

int main(int argc, char **argv)
{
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
        if (argc >= 2 && strncmp(path, commands, strlen(commands)))
            printf(C_GREY "  This runs %s" C_RESET "\n", path);
        if (mine >= 0 && !is_admin_account(&list[mine]))
            printf("  You're not an admin, so an admin needs to say yes.\n");
        who = ask(n, mine);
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
