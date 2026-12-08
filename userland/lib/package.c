/* Making APP packages: see package.h. */

#include "package.h"
#include "settings.h"
#include <string.h>

static int save(const char *path, const void *bytes, usize len)
{
    int fd = gs_open(path, GS_OPEN_WRITE, "BIN");
    if (fd < 0)
        return fd;
    i64 n = gs_write(fd, bytes, len);
    int err = gs_close(fd);
    return n < 0 ? (int)n : (usize)n != len ? GS_ERR_IO : err;
}

/* package.info: a new id if it has none, the name if it has none, and
 * binary always. Everything else in it is kept. */
static int write_info(const char *info, const char *name)
{
    gs_settings *s = gs_settings_open_file(info);
    if (!s)
        return GS_ERR_NO_MEMORY;
    char text[GS_SETTINGS_MAX_VALUE];
    int err = GS_OK;
    if (!gs_settings_text(s, "id", text, sizeof(text), NULL)) {
        u8 bytes[8];
        static const char hex[] = "0123456789abcdef";
        err = gs_random(bytes, sizeof(bytes));
        for (int i = 0; i < 8; i++) {
            text[i * 2] = hex[bytes[i] >> 4];
            text[i * 2 + 1] = hex[bytes[i] & 15];
        }
        text[16] = '\0';
        if (!err)
            err = gs_settings_set_text(s, "id", text);
    }
    if (!err && !gs_settings_text(s, "name", text, sizeof(text), NULL))
        err = gs_settings_set_text(s, "name", name);
    if (!err)
        err = gs_settings_set_text(s, "binary", name);
    if (!err)
        err = gs_settings_save(s);
    gs_settings_close(s);
    if (!err)
        err = gs_set_hidden(info, true);
    return err;
}

int gs_make_package(const char *path, const void *program, usize len)
{
    const char *slash = strrchr(path, '/');
    const char *name = slash ? slash + 1 : path;
    char info[GS_PATH_MAX], binary[GS_PATH_MAX];
    if (!name[0] || snprintf(info, sizeof(info), "%s/package.info", path) >= (int)sizeof(info) ||
        snprintf(binary, sizeof(binary), "%s/%s", path, name) >= (int)sizeof(binary))
        return GS_ERR_BAD_NAME;

    struct gs_file_info about;
    int err = gs_info(path, &about);
    bool made = false;
    if (err == GS_ERR_NOT_FOUND) {
        if ((err = gs_create_folder_type(path, "APP")) != GS_OK)
            return err;
        made = true;
    } else if (err) {
        return err;
    } else if (!(about.flags & GS_FLAG_FOLDER) || strcmp(about.type, "APP") != 0) {
        return GS_ERR_EXISTS;
    }
    err = write_info(info, name);
    if (!err)
        err = save(binary, program, len);
    if (err && made) {
        /* Take back what was made, so nothing is left half done. */
        gs_delete(binary);
        gs_delete(info);
        gs_delete(path);
    }
    return err;
}
