/* Tidy: GS/OS 64's background housekeeper, started from System/Startup.
 *
 * Starts 3 minutes after boot. Once a minute it checks how busy the
 * computer has been. If it was at least half idle, it walks the disk,
 * pausing between items:
 *   - small files (20 MB or less) in more than 4 pieces are made whole,
 *     the rule macOS uses
 *   - folders that are at least half empty space give that space back
 * It's an ordinary program: it uses only the public system calls. */

#include "gs.h"
#include "housekeep.h"

#ifndef TIDY_START_MS
#define TIDY_START_MS    (3 * 60 * 1000)
#endif
#ifndef TIDY_INTERVAL_MS
#define TIDY_INTERVAL_MS (60 * 1000)
#endif
#define IDLE_PERCENT     50

/* How much of the CPU's time has the Idle task had, in heartbeats? */
static u64 idle_ticks(void)
{
    struct gs_task_info tasks[32];
    int n = gs_tasks(tasks, 32);
    for (int i = 0; i < n; i++)
        if (tasks[i].id == 0)
            return tasks[i].ticks;
    return 0;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    while (gs_uptime() < TIDY_START_MS)
        gs_sleep(1000);

    struct gs_volume_info vol;
    gs_volume(&vol);
    char root[300] = "/";
    strlcat(root, vol.name, sizeof(root));

    struct hk_options opt = { 4, 20UL * 1024 * 1024, 20, false };
    u64 last_idle = idle_ticks(), last_time = gs_uptime();

    for (;;) {
        gs_sleep(TIDY_INTERVAL_MS);

        u64 idle = idle_ticks(), now = gs_uptime();
        u64 span = (now - last_time) / 10;            /* heartbeats */
        u64 percent = span ? (idle - last_idle) * 100 / span : 0;
        if (percent >= IDLE_PERCENT) {
            struct hk_report r;
            housekeep(root, &opt, &r);
            if (r.files_fixed || r.bytes_given_back)
                gs_log_printf(GS_LOG_INFO, C_GREY "\n  [Tidy] %lu file%s made whole, %lu KB given back" C_RESET "\n",
                       r.files_fixed, r.files_fixed == 1 ? "" : "s", r.bytes_given_back / 1024);
        }
        last_idle = idle_ticks();
        last_time = gs_uptime();
    }
}
