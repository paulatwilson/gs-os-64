/* delete: delete files, or empty folders.
 *
 * Its package.info (read by the Makefile):
 *   aliases = del
 *   description = Delete files or empty folders
 */

#include "gs.h"

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: delete <name> [more names]\n");
        return 1;
    }
    int status = 0;
    for (int i = 1; i < argc; i++) {
        int err = gs_delete(argv[i]);
        if (err) {
            printf(C_RED "delete: %s: %s" C_RESET "\n", argv[i], gs_error_about(argv[i], err));
            status = 1;
        }
    }
    return status;
}
