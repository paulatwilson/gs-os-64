/* type: show what's in a file.
 *
 * Its package.info (read by the Makefile):
 *   aliases = typ
 *   description = Show what's in a file
 */

#include "gs.h"

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: type <file>\n");
        return 1;
    }
    int status = 0;
    for (int i = 1; i < argc; i++) {
        int fd = gs_open(argv[i], GS_OPEN_READ, NULL);
        if (fd < 0) {
            printf(C_RED "type: %s: %s" C_RESET "\n", argv[i], gs_error_text(fd));
            status = 1;
            continue;
        }
        char buf[1024];
        i64 n;
        while ((n = gs_read(fd, buf, sizeof(buf))) > 0)
            gs_write(GS_STDOUT, buf, (u64)n);
        if (n < 0) {
            printf(C_RED "type: %s: %s" C_RESET "\n", argv[i], gs_error_text((int)n));
            status = 1;
        }
        gs_close(fd);
    }
    return status;
}
