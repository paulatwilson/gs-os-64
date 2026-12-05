/* shutdown: turn the computer off. Programs are asked to quit first,
 * so they can save; if one says Cancel, the computer stays on.
 *
 * Its package.info (read by the Makefile):
 *   aliases = shu
 *   description = Shut down
 *   run groups = admin
 *   rights = power
 */

#include "gs.h"

int main(void)
{
    /* Ask first, so nothing is asked to quit if the answer is no. Only
     * people in this package's run list get this far, and only this
     * package's own program has the right (see process.c). */
    if (gs_power(GS_POWER_CHECK) != GS_OK) {
        printf(C_RED "  You don't have access to %s." C_RESET "\n",
               "shut down");
        return 1;
    }
    char who[64];
    if (gs_quit_programs(true, who, sizeof(who)) == GS_ERR_QUIT) {
        printf(C_RED "  Shut down cancelled by %s." C_RESET "\n", who);
        return 1;
    }
    printf("  Shutting down. Goodbye.\n");
    gs_power(GS_POWER_SHUTDOWN);
    printf(C_RED "  Shut down isn't available here." C_RESET "\n");
    return 1;
}
