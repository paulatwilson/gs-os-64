/* tasks: list everything that's running, like the task menu.
 *
 * Its package.info (read by the Makefile):
 *   aliases = tas
 *   description = List running tasks (or press Ctrl-T for the task menu)
 */

#include "gs.h"

int main(void)
{
    struct gs_task_info list[32];
    int n = gs_tasks(list, 32);
    u64 total = gs_uptime() / 10;
    if (!total)
        total = 1;

    printf(C_GREY "  %-4s %-14s %-11s %5s   %s" C_RESET "\n", "ID", "Task", "State", "CPU", "Kind");
    for (int i = 0; i < n; i++) {
        const char *colour = strcmp(list[i].state, "Active") == 0 ? C_GREEN
                           : strcmp(list[i].state, "Background") == 0 ? C_YELLOW : C_GREY;
        /* Programs running with admin on (addo) say so, in the admin gold. */
        bool admin = list[i].is_program && (list[i].who & GS_WHO_ADMIN) &&
                     !(list[i].who & GS_WHO_SYSTEM);
        printf("  %-4d %-14s %s%-11s" C_RESET " %4lu%%   %s\n", list[i].id, list[i].name,
               colour, list[i].state, list[i].ticks * 100 / total,
               admin ? "\x1b[38;5;178madmin" C_RESET : list[i].is_program ? "program" : "system");
    }
    struct gs_system_info si;
    gs_system(&si);
    printf(C_GREY "  Memory: %lu MB free of %lu MB" C_RESET "\n",
           si.memory_free / (1024 * 1024), si.memory_total / (1024 * 1024));
    return 0;
}
