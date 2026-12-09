/* Ink: reading a whole file (fonts, pictures). */

#include "ink_files.h"
#include "ink.h"

const char ink_out_of_memory[] = "couldn't be read: out of memory";

const char *ink_read_file(const char *path, u64 max, u8 **data, u64 *length)
{
    struct gs_file_info info;
    *data = NULL;
    *length = 0;
    if (gs_info(path, &info) != GS_OK)
        return "isn't there";
    if (info.size > max)
        return "is too big";
    u8 *buf = malloc(info.size ? info.size : 1);
    if (!buf)
        return ink_out_of_memory;
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0) {
        free(buf);
        return "couldn't be opened";
    }
    u64 got = 0;
    while (got < info.size) {
        i64 n = gs_read(fd, buf + got, info.size - got);
        if (n <= 0)
            break;
        got += (u64)n;
    }
    gs_close(fd);
    if (got != info.size) {
        free(buf);
        return "couldn't be read";
    }
    *data = buf;
    *length = got;
    return NULL;
}
