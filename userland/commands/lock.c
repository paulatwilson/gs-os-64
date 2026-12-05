/* lock: protect files from being changed, renamed or deleted.
 *
 * Its package.info (read by the Makefile):
 *   aliases = loc
 *   description = Protect a file from changes
 */

#include "gs.h"

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: lock <name> [more names]\n");
        return 1;
    }
    int status = 0;
    for (int i = 1; i < argc; i++) {
        int err = gs_lock(argv[i], true);
        if (err) {
            printf(C_RED "lock: %s: %s" C_RESET "\n", argv[i], gs_error_text(err));
            status = 1;
        }
    }
    return status;
}
