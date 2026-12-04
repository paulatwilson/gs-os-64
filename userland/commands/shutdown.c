/* shutdown: turn the computer off. */

#include "gs.h"

int main(void)
{
    printf("  Shutting down. Goodbye.\n");
    gs_power(GS_POWER_SHUTDOWN);
    printf(C_RED "  Shut down isn't available here." C_RESET "\n");
    return 1;
}
