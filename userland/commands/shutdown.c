/* shutdown: turn the computer off. Programs are asked to quit first,
 * so they can save; if one says Cancel, the computer stays on.
 *
 *   shutdown        are you sure? (Y), then ask programs to quit and turn off
 *   shutdown -f     force: turn off at once, asking nothing (if other
 *                   people's programs are running, Y to confirm first)
 *
 * Someone given the power right who isn't an admin may ask other people's
 * programs to quit too (process.c, may_quit), so their work isn't lost.
 *
 * Its package.info (read by the Makefile):
 *   aliases = shu
 *   description = Shut down
 *   run groups = admin
 *   rights = power
 */

#include "gs.h"

/* Programs belonging to other people (not the system, not you). */
static int others_programs(void)
{
    static struct gs_task_info list[64];
    struct gs_user_info me;
    if (gs_get_user(&me) != GS_OK)
        return 0;
    int n = gs_tasks(list, 64), count = 0;
    for (int i = 0; i < n; i++)
        if (list[i].is_program && !(list[i].who & GS_WHO_SYSTEM) &&
            !gs_id_same(&list[i].uid, &me.real_uid))
            count++;
    return count;
}

int main(int argc, char **argv)
{
    bool force = argc == 2 && strcmp(argv[1], "-f") == 0;
    if (argc > 2 || (argc == 2 && !force)) {
        printf("Usage: shutdown [-f]\n");
        return 1;
    }
    /* Ask first, so nothing is asked to quit if the answer is no. Only
     * people in this package's run list get this far, and only this
     * package's own program has the right (see process.c). */
    if (gs_power(GS_POWER_CHECK) != GS_OK) {
        printf(C_RED "  You don't have access to %s." C_RESET "\n", "shut down");
        return 1;
    }
    if (force) {
        int others = others_programs();
        if (others > 0) {
            printf(C_YELLOW "  %d of other people's programs %s running, and %s\n"
                   "  lose any unsaved work. Y to turn off anyway, any other key to stop: " C_RESET,
                   others, others == 1 ? "is" : "are", others == 1 ? "it will" : "they will");
            int k;
            while ((k = gs_read_key(1000)) == GS_ERR_NO_KEY)
                ;
            printf("\n");
            if (k != 'y' && k != 'Y') {
                printf("  Not shutting down.\n");
                return 1;
            }
        }
    } else {
        /* Are you sure? Asked before anything is asked to quit. */
        printf(C_YELLOW "  Shut down now? Y to turn off, any other key to stop: " C_RESET);
        int k;
        while ((k = gs_read_key(1000)) == GS_ERR_NO_KEY)
            ;
        printf("\n");
        if (k != 'y' && k != 'Y') {
            printf("  Not shutting down.\n");
            return 1;
        }
        char who[64];
        if (gs_quit_programs(true, who, sizeof(who)) == GS_ERR_QUIT) {
            printf(C_RED "  Shut down cancelled by %s." C_RESET "\n", who);
            return 1;
        }
    }
    printf("  Shutting down. Goodbye.\n");
    gs_power(GS_POWER_SHUTDOWN);
    printf(C_RED "  Shut down isn't available here." C_RESET "\n");
    return 1;
}
