/* copy: copy a file. If the destination is a folder, the copy goes
 * inside it with the same name. The copy keeps the file's type, and
 * both its forks: the data, and the resources (icons, menus...).
 *
 * Its package.info (read by the Makefile):
 *   aliases = cop
 *   description = Copy a file
 */

#include "gs.h"

static char buf[64 * 1024];

/* Copies one fork. `fork` is 0 for the data, GS_OPEN_RESOURCE for the
 * resources. The data goes first, so the new file already exists, with
 * its type, by the time its resources are written. */
static int copy_fork(const char *from, const char *to, const char *type, int fork)
{
    int in = gs_open(from, GS_OPEN_READ | fork, NULL);
    if (in < 0)
        return in;
    int out = gs_open(to, GS_OPEN_WRITE | fork, type);
    if (out < 0) {
        gs_close(in);
        return out;
    }
    i64 n;
    while ((n = gs_read(in, buf, sizeof(buf))) > 0)
        if (gs_write(out, buf, (u64)n) != n) {
            n = GS_ERR_IO;
            break;
        }
    gs_close(in);
    int err = gs_close(out);
    return n < 0 ? (int)n : err;
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        printf("Usage: copy <file> <folder or new name>\n");
        return 1;
    }
    struct gs_file_info from;
    int err = gs_info(argv[1], &from);
    if (err) {
        printf(C_RED "copy: %s: %s" C_RESET "\n", argv[1], gs_error_text(err));
        return 1;
    }
    if (from.flags & GS_FLAG_FOLDER) {
        printf(C_RED "copy: copying whole folders isn't supported yet" C_RESET "\n");
        return 1;
    }

    char to[512];
    struct gs_file_info dest;
    if (gs_info(argv[2], &dest) == GS_OK && (dest.flags & GS_FLAG_FOLDER))
        path_join(to, sizeof(to), argv[2], from.name);
    else
        strlcpy(to, argv[2], sizeof(to));
    if (gs_info(to, &dest) == GS_OK) {
        printf(C_RED "copy: %s already exists" C_RESET "\n", to);
        return 1;
    }

    err = copy_fork(argv[1], to, from.type, 0);
    if (!err && from.resource_size)
        err = copy_fork(argv[1], to, NULL, GS_OPEN_RESOURCE);
    if (err) {
        printf(C_RED "copy: %s" C_RESET "\n", gs_error_text(err));
        return 1;
    }
    return 0;
}
