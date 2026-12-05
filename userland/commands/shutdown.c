/* shutdown: turn the computer off. Programs are asked to quit first,
 * so they can save; if one says Cancel, the computer stays on.
 *
 * Its package.info (read by the Makefile):
 *   aliases = shu
 *   description = Shut down
 */

#include "gs.h"

int main(void)
{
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
