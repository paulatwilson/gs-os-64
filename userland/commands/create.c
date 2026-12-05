/* create: make a folder, like ProDOS CREATE.
 *   create "Old Ideas"          a new folder
 *   create -t TXT "My Notes"    a new, empty file of that type
 *
 * Its package.info (read by the Makefile):
 *   aliases = cre
 *   description = Make a folder; -t TYPE makes an empty file
 */

#include "gs.h"

int main(int argc, char **argv)
{
    const char *type = NULL;
    int first = 1;
    if (argc >= 3 && strcmp(argv[1], "-t") == 0) {
        type = argv[2];
        first = 3;
    }
    if (first >= argc) {
        printf("Usage: create <folder>   or   create -t <TYPE> <file>\n");
        return 1;
    }
    int status = 0;
    for (int i = first; i < argc; i++) {
        int err = type ? gs_create(argv[i], type) : gs_create_folder(argv[i]);
        if (err) {
            printf(C_RED "create: %s: %s" C_RESET "\n", argv[i], gs_error_text(err));
            status = 1;
        }
    }
    return status;
}
