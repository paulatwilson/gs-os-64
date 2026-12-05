/* unlock: let locked files be changed again.
 *
 * Its package.info (read by the Makefile):
 *   aliases = unl
 *   description = Allow changes again
 */

#include "gs.h"

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: unlock <name> [more names]\n");
        return 1;
    }
    int status = 0;
    for (int i = 1; i < argc; i++) {
        int err = gs_lock(argv[i], false);
        if (err) {
            printf(C_RED "unlock: %s: %s" C_RESET "\n", argv[i], gs_error_text(err));
            status = 1;
        }
    }
    return status;
}
