/* restart: restart the computer. Programs are asked to quit first,
 * so they can save; if one says Cancel, the computer carries on.
 *
 * Its package.info (read by the Makefile):
 *   aliases = res
 *   description = Restart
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
               "restart");
        return 1;
    }
    char who[64];
    if (gs_quit_programs(true, who, sizeof(who)) == GS_ERR_QUIT) {
        printf(C_RED "  Restart cancelled by %s." C_RESET "\n", who);
        return 1;
    }
    printf("  Restarting...\n");
    gs_power(GS_POWER_RESTART);
    printf(C_RED "  Restart isn't available here." C_RESET "\n");
    return 1;
}
