/* The host computer's files, through GS/Bridge (docs/bridge-spec.md).
 * GS/Bridge alone talks to the host; these ask it. */

#include "host_exchange.h"

bool host_valid_name(const char *name)
{
    if (!*name || strlen(name) > 255 || !strcmp(name, ".") || !strcmp(name, ".."))
        return false;
    for (const u8 *p = (const u8 *)name; *p; p++)
        if (*p < 32 || *p == 127 || *p == '/')
            return false;
    return true;
}

bool host_there(void)
{
    return gs_box_owner(GS_BRIDGE_BOX) > 0;
}

static bool good_path(const char *path)
{
    usize n = strlen(path);
    return n < HOST_PATH_LIMIT && !strchr(path, '\n') && !strchr(path, '\r') && path[0] != '/';
}

/* "folder/name", or just "name" in the home. */
static int join(char out[HOST_PATH_LIMIT], const char *folder, const char *name)
{
    if (!host_valid_name(name) || !good_path(folder))
        return GS_ERR_BAD_NAME;
    int n = snprintf(out, HOST_PATH_LIMIT, "%s%s%s", folder, *folder ? "/" : "", name);
    return n < HOST_PATH_LIMIT ? GS_OK : GS_ERR_BAD_NAME;
}

/* The host's words, printed as the old exchange did. */
static int said_no(const struct gs_bridge_answer *a)
{
    if (a->why[0]) {
        printf("exchange: %s\n", a->why);
        return HOST_ERROR_REPORTED;
    }
    return a->status;
}

/* Asks with `path` (and `data`) in a share; the answer's data copied out,
 * ending with a 0, when `result` is given. */
static int ask(u32 op, const char *path, const void *data, u64 length, char **result, u64 *result_length)
{
    u64 path_bytes = path ? strlen(path) + 1 : 0;
    i32 share = 0;
    struct gs_bridge_request r = { op, 0, path_bytes, length, 0 };
    if (path_bytes + length) {
        struct gs_share_info out;
        share = gs_share_make(path_bytes + length, &out);
        if (share < 0)
            return share;
        if (path)
            memcpy((void *)out.address, path, path_bytes);
        if (length)
            memcpy((u8 *)out.address + path_bytes, data, length);
        r.share = share;
    }
    struct gs_bridge_answer a;
    int err = gs_bridge_ask(&r, GS_FOREVER, &a);
    if (share > 0)
        gs_share_drop(share);                /* GS/Bridge has its own hold */
    if (err)
        return err;
    if (a.status)
        return said_no(&a);
    if (!result) {
        if (a.share > 0) {
            struct gs_share_info info;
            if (gs_share_open(a.share, &info) == GS_OK)
                gs_share_drop(a.share);
        }
        return GS_OK;
    }
    char *copy = gs_new_memory(a.length + 1);
    if (!copy)
        err = GS_ERR_NO_MEMORY;
    struct gs_share_info in;
    if (a.share > 0 && gs_share_open(a.share, &in) == GS_OK) {
        if (copy && a.length <= in.bytes)
            memcpy(copy, (void *)in.address, a.length);
        else if (copy)
            err = GS_ERR_IO;
        gs_share_drop(a.share);
    } else if (a.length && copy) {
        err = GS_ERR_IO;
    }
    if (err) {
        gs_free_memory(copy);
        return err;
    }
    copy[a.length] = 0;
    *result = copy;
    if (result_length)
        *result_length = a.length;
    return GS_OK;
}

int host_type(char **type)
{
    return ask(GS_BRIDGE_HOST_TYPE, NULL, NULL, 0, type, NULL);
}

int host_list(const char *folder, char **data)
{
    if (!good_path(folder))
        return GS_ERR_BAD_NAME;
    return ask(GS_BRIDGE_FILES_LIST, folder, NULL, 0, data, NULL);
}

int host_get(const char *folder, const char *name, const char *destination)
{
    char path[HOST_PATH_LIMIT];
    int err = join(path, folder, name);
    if (err)
        return err;
    struct gs_file_info info;
    err = gs_info(destination, &info);
    if (err != GS_ERR_NOT_FOUND)
        return err ? err : GS_ERR_EXISTS;
    char *data;
    u64 length;
    if ((err = ask(GS_BRIDGE_FILES_GET, path, NULL, 0, &data, &length)) != GS_OK)
        return err;

    err = gs_create(destination, NULL);
    if (!err) {
        int fd = gs_open(destination, GS_OPEN_WRITE, NULL);
        if (fd < 0) {
            err = fd;
        } else {
            i64 written = gs_write(fd, data, length);
            int closed = gs_close(fd);
            err = written == (i64)length ? closed : GS_ERR_IO;
        }
        if (err)
            gs_delete(destination);
    }
    gs_free_memory(data);
    return err;
}

int host_put(const char *source, const char *folder, const char *name)
{
    char path[HOST_PATH_LIMIT];
    int err = join(path, folder, name);
    if (err)
        return err;
    struct gs_file_info info;
    if ((err = gs_info(source, &info)) != GS_OK)
        return err;
    if (info.flags & GS_FLAG_FOLDER)
        return GS_ERR_IS_FOLDER;
    if (info.size > HOST_FILE_LIMIT)
        return GS_ERR_TOO_BIG;
    int fd = gs_open(source, GS_OPEN_READ, NULL);
    if (fd < 0)
        return fd;
    u8 *data = gs_new_memory(info.size + 1);
    if (!data) {
        gs_close(fd);
        return GS_ERR_NO_MEMORY;
    }
    u64 used = 0;
    while (used < info.size) {
        i64 n = gs_read(fd, data + used, info.size - used);
        if (n <= 0) {
            err = n < 0 ? (int)n : GS_ERR_IO;
            break;
        }
        used += (u64)n;
    }
    gs_close(fd);
    if (!err)
        err = ask(GS_BRIDGE_FILES_PUT, path, data, info.size, NULL, NULL);
    gs_free_memory(data);
    return err;
}

int host_allow(int task)
{
    struct gs_bridge_request r = { GS_BRIDGE_ALLOW, 0, 0, 0, task };
    struct gs_bridge_answer a;
    int err = gs_bridge_ask(&r, GS_FOREVER, &a);
    return err ? err : a.status;
}
