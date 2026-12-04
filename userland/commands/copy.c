/* copy: copy a file. If the destination is a folder, the copy goes
 * inside it with the same name. The copy keeps the file's type. */

#include "gs.h"

static char buf[64 * 1024];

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

    int in = gs_open(argv[1], GS_OPEN_READ, NULL);
    int out = gs_open(to, GS_OPEN_WRITE, from.type);
    if (in < 0 || out < 0) {
        printf(C_RED "copy: %s" C_RESET "\n", gs_error_text(in < 0 ? in : out));
        return 1;
    }
    i64 n;
    while ((n = gs_read(in, buf, sizeof(buf))) > 0)
        if (gs_write(out, buf, (u64)n) != n)
            break;
    gs_close(in);
    err = gs_close(out);
    if (n < 0 || err) {
        printf(C_RED "copy: %s" C_RESET "\n", gs_error_text(n < 0 ? (int)n : err));
        return 1;
    }
    return 0;
}
