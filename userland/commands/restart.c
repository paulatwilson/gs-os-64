/* restart: restart the computer. */

#include "gs.h"

int main(void)
{
    printf("  Restarting...\n");
    gs_power(GS_POWER_RESTART);
    printf(C_RED "  Restart isn't available here." C_RESET "\n");
    return 1;
}
