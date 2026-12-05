/* online: list the disks, like the ProDOS ON_LINE call.
 *
 * Its package.info (read by the Makefile):
 *   aliases = onl
 *   description = List disks
 */

#include "gs.h"

int main(void)
{
    struct gs_volume_info v;
    int err = gs_volume(&v);
    if (err) {
        printf(C_RED "online: %s" C_RESET "\n", gs_error_text(err));
        return 1;
    }
    printf("  " C_BLUE "/%-20s" C_RESET " %5lu MB, %lu MB free\n", v.name,
           v.total_bytes / (1024 * 1024), v.free_bytes / (1024 * 1024));
    return 0;
}
