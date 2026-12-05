/* init: the first program GS/OS 64 starts. Our launchd (macOS) or
 * systemd (Linux).
 *
 *   - Starts System/bootscreen first: the startup screen. (It does its
 *     drawing and ends; with no screen it ends at once.)
 *   - Starts every program in System/Startup: the system's background
 *     services (a nod to GS/OS's System.Setup folder). Tidy is one.
 *   - Starts System/nameupdate once, to bring the list of command and app
 *     names up to date (it ends when it's done, so it isn't kept running).
 *   - Starts login, which asks who's there and starts their shell.
 *   - Keeps them running: if one stops, it's started again. A service
 *     that keeps failing straight away is given up on after 5 tries, so
 *     a broken one can't take over the computer. */

#include "gs.h"

#define MAX_SERVICES   16
#define MAX_RETRIES    5
#define HEALTHY_MS     (60 * 1000)     /* running this long resets the count */

struct service {
    char name[64];
    char path[512];
    int  id;               /* task id, or -1 when not running */
    int  retries;
    u64  started;
    bool given_up;
};

static struct service services[MAX_SERVICES];
static int count;

static void start(struct service *s)
{
    char *args[1] = { s->name };
    s->id = gs_spawn(s->path, 1, args);
    s->started = gs_uptime();
    if (s->id < 0) {
        printf(C_RED "  [init] couldn't start %s: %s" C_RESET "\n", s->name, gs_error_text(s->id));
        s->id = -1;
    }
}

static void add(const char *name, const char *path)
{
    if (count == MAX_SERVICES)
        return;
    struct service *s = &services[count++];
    strlcpy(s->name, name, sizeof(s->name));
    strlcpy(s->path, path, sizeof(s->path));
    start(s);
}

static bool running(int id, const struct gs_task_info *list, int n)
{
    for (int i = 0; i < n; i++)
        if (list[i].id == id && strcmp(list[i].state, "Done") != 0)
            return true;
    return false;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    struct gs_volume_info vol;
    gs_volume(&vol);
    char root[300] = "/";
    strlcat(root, vol.name, sizeof(root));

    /* The startup screen, first of all. Not waited for. */
    char bootscreen[512];
    path_join(bootscreen, sizeof(bootscreen), root, "System/bootscreen");
    char *boot_args[1] = { "bootscreen" };
    int boot_id = gs_spawn(bootscreen, 1, boot_args);
    if (boot_id < 0)
        printf(C_RED "  [init] couldn't start bootscreen: %s" C_RESET "\n", gs_error_text(boot_id));

    /* System services */
    char folder[512];
    path_join(folder, sizeof(folder), root, "System/Startup");
    int fd = gs_open(folder, GS_OPEN_READ, NULL);
    if (fd >= 0) {
        struct gs_file_info info;
        while (gs_read_folder(fd, &info) == 1) {
            if (strcmp(info.type, "BIN") != 0 && strcmp(info.type, "SYS") != 0 &&
                strcmp(info.type, "APP") != 0)        /* programs and background tasks */
                continue;
            char path[512];
            path_join(path, sizeof(path), folder, info.name);
            add(info.name, path);
        }
        gs_close(fd);
    }

    /* The name list: a full update, in case a package changed while the
     * system was off. Not waited for: a shell that needs the list first
     * waits for nameupdate's claim on it. */
    char names[512];
    path_join(names, sizeof(names), root, "System/nameupdate");
    char *names_args[2] = { "nameupdate", "-full" };
    int names_id = gs_spawn(names, 2, names_args);
    if (names_id < 0)
        printf(C_RED "  [init] couldn't start nameupdate: %s" C_RESET "\n", gs_error_text(names_id));

    /* Login, last, so it's the one reading the keyboard. */
    char login[512];
    path_join(login, sizeof(login), root, "System/login");
    add("login", login);
    struct service *the_login = &services[count - 1];

    /* Keep everything running. */
    for (;;) {
        gs_sleep(500);
        struct gs_task_info list[32];
        int n = gs_tasks(list, 32);

        for (int i = 0; i < count; i++) {
            struct service *s = &services[i];
            if (s->given_up || (s->id >= 0 && running(s->id, list, n)))
                continue;
            if (s->id >= 0)
                gs_wait(s->id);              /* collect how it ended */

            if (s == the_login) {            /* login always comes back */
                start(s);
                continue;
            }
            if (gs_uptime() - s->started >= HEALTHY_MS)
                s->retries = 0;
            if (++s->retries > MAX_RETRIES) {
                s->given_up = true;
                printf(C_RED "\n  [init] %s keeps stopping, so it won't be started again." C_RESET "\n",
                       s->name);
                continue;
            }
            printf(C_GREY "\n  [init] %s stopped; starting it again." C_RESET "\n", s->name);
            start(s);
        }
    }
}
