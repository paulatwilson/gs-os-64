/* restart: restart the computer. Programs are asked to quit first,
 * so they can save; if one says Cancel, the computer carries on.
 *
 * Its package.info (read by the Makefile):
 *   aliases = res
 *   description = Restart
 */

#include "gs.h"

int main(void)
{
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
