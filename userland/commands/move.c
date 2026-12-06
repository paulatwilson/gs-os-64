/* move: move a file or folder. If the destination is a folder, it goes
 * inside it and keeps its name.
 *
 * Its package.info (read by the Makefile):
 *   aliases = mov
 *   description = Move a file or folder
 */

#include "gs.h"

int main(int argc, char **argv)
{
    if (argc != 3) {
        printf("Usage: move <name> <folder or new path>\n");
        return 1;
    }
    int err = gs_rename(argv[1], argv[2]);
    if (err) {
        printf(C_RED "move: %s: %s" C_RESET "\n", argv[1], gs_error_about(argv[1], err));
        return 1;
    }
    return 0;
}
