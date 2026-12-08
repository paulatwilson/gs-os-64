/* init: the first program GS/OS 64 starts. Our launchd (macOS) or
 * systemd (Linux).
 *
 *   - Starts System/musicshop first, which plays every program's sound.
 *   - Then System/bootscreen: the startup screen. As each thing
 *     below is started (and the name list is up to date), init tells it
 *     how far start-up has got, through its letterbox, and its rainbow
 *     bar fills. With no screen, bootscreen ends at once and init stops
 *     telling it.
 *   - Starts System/nameupdate once, to bring the list of command and app
 *     names up to date (it ends when it's done, so it isn't kept running).
 *   - Once the startup screen has faded, asks the kernel whether this is
 *     safe mode (the system key and Esc held while GS/OS started: desktop-
 *     spec, "Safe mode", questions 118 to 122). Deciding then gives the
 *     longest time to press them. Then:
 *   - Starts every program in System/Startup: the system's background
 *     services (a nod to GS/OS's System.Setup folder). Tidy is one.
 *     Not in safe mode.
 *   - Starts login, which asks who's there and starts their shell.
 *   - Starts System/windowserver: it takes the screen, the keyboard and
 *     the pointer. With no screen it ends straight away, which is fine:
 *     it isn't started again. Not in safe mode, where the startup screen
 *     leaves its note up and the serial line is the way in.
 *   - Keeps them running: if one stops, it's started again. A service
 *     that keeps failing straight away is given up on after 5 tries, so
 *     a broken one can't take over the computer. */

#include "gs.h"
#include "bootscreen.h"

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
    bool may_finish;       /* ending with 0 means "nothing to do": don't restart it */
};

static struct service services[MAX_SERVICES];
static int count;

static void start(struct service *s)
{
    char *args[1] = { s->name };
    s->id = gs_spawn(s->path, 1, args);
    s->started = gs_uptime();
    if (s->id < 0) {
        gs_log_printf(GS_LOG_WARNING, C_RED "  [init] couldn't start %s: %s" C_RESET "\n", s->name, gs_error_text(s->id));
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

/* ---- Telling bootscreen how far start-up has got ---- */

static int boot_id = -1;          /* bootscreen's task, or -1 once it's gone */
static struct bootscreen_progress progress;
static bool progress_sent = true;

/* Try to post the latest progress. If bootscreen hasn't opened its
 * letterbox yet (it's only just started), or the letterbox is full, try
 * again on the next round; only the latest message matters. */
static void tell_bootscreen(void)
{
    if (boot_id < 0 || progress_sent)
        return;
    int err = gs_box_post(BOOTSCREEN_BOX, &progress, sizeof(progress));
    if (err == GS_OK) {
        progress_sent = true;
        return;
    }
    struct gs_task_info list[32];
    int n = gs_tasks(list, 32);
    if (!running(boot_id, list, n)) {
        gs_wait(boot_id);         /* no screen, or it's finished */
        boot_id = -1;
    }
}

static void step_done(void)
{
    if (progress.step < progress.steps)
        progress.step++;
    progress_sent = false;
    tell_bootscreen();
}

/* System/Startup's programs, login and the window server; in safe mode
 * only login. */
static void start_the_rest(const char *root, struct service **the_login)
{
    bool safe = gs_safe_mode();
    if (!safe) {
        char folder[512];
        path_join(folder, sizeof(folder), root, "System/Startup");
        int fd = gs_open(folder, GS_OPEN_READ, NULL);
        if (fd >= 0) {
            struct gs_file_info info;
            while (gs_read_folder(fd, &info) == 1 && count < MAX_SERVICES - 2) {
                if (strcmp(info.type, "BIN") != 0 && strcmp(info.type, "SYS") != 0 &&
                    strcmp(info.type, "APP") != 0)        /* programs and background tasks */
                    continue;
                char path[512];
                path_join(path, sizeof(path), folder, info.name);
                add(info.name, path);
                /* Ending with 0 means "nothing to do here" (netserver
                 * with no network card), so it isn't started again. */
                services[count - 1].may_finish = true;
            }
            gs_close(fd);
        }
    }

    /* Login, after them, so it's the one reading the keyboard. */
    char login[512];
    path_join(login, sizeof(login), root, "System/login");
    add("login", login);
    *the_login = &services[count - 1];

    if (!safe) {
        char windowserver[512];
        path_join(windowserver, sizeof(windowserver), root, "System/windowserver");
        add("windowserver", windowserver);
        services[count - 1].may_finish = true;
    }
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    /* Paths from init's own current folder, drive 0's root, never from
     * its name: drive 0 can be renamed while init runs (at setup), and
     * the kernel keeps init's current folder pointing at it, so services
     * restarted later are still found. */
    const char *root = ".";

    /* Music Shop, the sound server, before anything that might make a sound (the
     * startup chime): every program's sound goes through it. Kept
     * running like the services below. Not waited for: libgs tries a
     * moment longer if its letterbox isn't open yet. */
    char musicshop[512];
    path_join(musicshop, sizeof(musicshop), root, "System/musicshop");
    add("musicshop", musicshop);

    /* The startup screen. Not waited for. */
    char bootscreen[512];
    path_join(bootscreen, sizeof(bootscreen), root, "System/bootscreen");
    char *boot_args[1] = { "bootscreen" };
    boot_id = gs_spawn(bootscreen, 1, boot_args);
    if (boot_id < 0) {
        gs_log_printf(GS_LOG_WARNING, C_RED "  [init] couldn't start bootscreen: %s" C_RESET "\n", gs_error_text(boot_id));
        boot_id = -1;
    }

    /* The name list: a full update, in case a package changed while the
     * system was off. Not waited for: a shell that needs the list first
     * waits for nameupdate's claim on it. It's the bar's one step: the
     * rest waits for the fade (question 122). */
    progress.steps = 1;
    progress_sent = false;
    tell_bootscreen();
    char names[512];
    path_join(names, sizeof(names), root, "System/nameupdate");
    char *names_args[2] = { "nameupdate", "-full" };
    int names_id = gs_spawn(names, 2, names_args);
    if (names_id < 0)
        gs_log_printf(GS_LOG_WARNING, C_RED "  [init] couldn't start nameupdate: %s" C_RESET "\n", gs_error_text(names_id));

    /* Keep everything running. While start-up is still going (the name
     * list isn't done, bootscreen hasn't heard, or the rest isn't
     * started), look often; after that, twice a second is plenty. */
    bool names_done = names_id < 0;
    if (names_done)
        step_done();
    struct service *the_login = NULL;
    bool started = false;
    for (;;) {
        bool starting = !names_done || (boot_id >= 0 && !progress_sent) || !started;
        gs_sleep(starting ? 20 : 500);
        struct gs_task_info list[32];
        int n = gs_tasks(list, 32);

        if (!names_done && !running(names_id, list, n)) {
            gs_wait(names_id);              /* the name list is up to date */
            names_done = true;
            step_done();
        }
        tell_bootscreen();

        for (int i = 0; i < count; i++) {
            struct service *s = &services[i];
            if (s->given_up || (s->id >= 0 && running(s->id, list, n)))
                continue;
            int code = s->id >= 0 ? gs_wait(s->id) : -1;   /* collect how it ended */
            if (s->may_finish && code == 0) {
                s->given_up = true;          /* finished: it had nothing to do */
                continue;
            }

            if (s == the_login) {            /* login always comes back */
                start(s);
                continue;
            }
            if (gs_uptime() - s->started >= HEALTHY_MS)
                s->retries = 0;
            if (++s->retries > MAX_RETRIES) {
                s->given_up = true;
                gs_log_printf(GS_LOG_WARNING, C_RED "\n  [init] %s keeps stopping, so it won't be started again." C_RESET "\n",
                       s->name);
                continue;
            }
            gs_log_printf(GS_LOG_WARNING, C_GREY "\n  [init] %s stopped; starting it again." C_RESET "\n", s->name);
            start(s);
        }

        /* The rest, once the startup screen has given the screen back (or
         * left its safe mode note up). (After the check above: `list` is
         * from before they started.) */
        if (!started) {
            if (boot_id >= 0 && !running(boot_id, list, n)) {
                gs_wait(boot_id);
                boot_id = -1;
            }
            if (boot_id < 0) {
                start_the_rest(root, &the_login);
                started = true;
            }
        }
    }
}
