/* jumplink: create a filesystem link.
 *   description = Create a JumpLink to a file, folder or app
 */
#include "gs.h"

int main(int argc, char **argv)
{
    if (argc != 3) {
        printf("Usage: jumplink <target> <new link>\n");
        return 1;
    }
    int err = gs_jumplink(argv[1], argv[2]);
    if (err)
        printf("jumplink: %s: %s\n", argv[2], gs_error_text(err));
    return err ? 1 : 0;
}
