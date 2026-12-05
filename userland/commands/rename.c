/* rename: give a file or folder a new name, in the same folder.
 *
 * Its package.info (read by the Makefile):
 *   aliases = ren
 *   description = Rename something in the same folder
 */

#include "gs.h"

int main(int argc, char **argv)
{
    if (argc != 3) {
        printf("Usage: rename <name> <new name>\n");
        return 1;
    }
    if (strchr(argv[2], '/')) {
        printf(C_RED "rename: the new name can't contain /. To move it, use move." C_RESET "\n");
        return 1;
    }
    /* Keep it in the same folder: swap the last part of the path. */
    char to[512];
    strlcpy(to, argv[1], sizeof(to));
    char *last = (char *)path_name(to);
    if (last == to)
        strlcpy(to, argv[2], sizeof(to));
    else
        strlcpy(last, argv[2], sizeof(to) - (usize)(last - to));

    int err = gs_rename(argv[1], to);
    if (err) {
        printf(C_RED "rename: %s: %s" C_RESET "\n", argv[1], gs_error_text(err));
        return 1;
    }
    return 0;
}
