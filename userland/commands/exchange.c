/* Its package.info (read by the Makefile):
 *   description = List and transfer files in the Mac exchange folder
 */

#include "gs.h"

#define LIMIT (64UL * 1024 * 1024)
#define TIMEOUT_MS 5000
#define ERROR_REPORTED (-1000)

static int transfer(int op, void *buffer, u64 length)
{
    u8 *bytes = buffer;
    u64 deadline = gs_uptime() + TIMEOUT_MS;
    unsigned idle_polls = 0;
    while (length) {
        i64 n = gs_exchange(op, bytes, length);
        if (n < 0)
            return (int)n;
        if (n) {
            idle_polls = 0;
            bytes += n;
            length -= (u64)n;
            deadline = gs_uptime() + TIMEOUT_MS;
        } else if (gs_uptime() >= deadline) {
            printf("exchange: timed out waiting for the Mac helper\n");
            return ERROR_REPORTED;
        } else if (++idle_polls == 128) {
            /* The virtual UART refills its small FIFO between polls. */
            idle_polls = 0;
            gs_sleep(1);
        }
    }
    return GS_OK;
}

static int reply(u64 *length)
{
    char line[256];
    usize used = 0;
    while (used < sizeof(line) - 1) {
        int err = transfer(GS_EXCHANGE_READ, line + used, 1);
        if (err)
            return err;
        if (line[used] == '\n')
            break;
        used++;
    }
    if (used == sizeof(line) - 1)
        return GS_ERR_IO;
    line[used] = 0;
    if (!strncmp(line, "ERR ", 4)) {
        printf("exchange: %s\n", line + 4);
        return ERROR_REPORTED;
    }
    if (!length)
        return strcmp(line, "OK") ? GS_ERR_IO : GS_OK;

    if (strncmp(line, "OK ", 3) || !line[3])
        return GS_ERR_IO;
    u64 size = 0;
    for (const char *p = line + 3; *p; p++) {
        if (*p < '0' || *p > '9' || size > LIMIT)
            return GS_ERR_IO;
        size = size * 10 + (*p - '0');
    }
    if (size > LIMIT)
        return GS_ERR_IO;
    *length = size;
    return GS_OK;
}

static bool valid_name(const char *name)
{
    if (!*name || strlen(name) > 255 || !strcmp(name, ".") || !strcmp(name, ".."))
        return false;
    for (const u8 *p = (const u8 *)name; *p; p++)
        if (*p < 32 || *p == 127 || *p == '/')
            return false;
    return true;
}

static int receive(const char *name, const char *destination)
{
    char request[272];
    if (destination) {
        struct gs_file_info info;
        int err = gs_info(destination, &info);
        if (err != GS_ERR_NOT_FOUND)
            return err ? err : GS_ERR_EXISTS;
        snprintf(request, sizeof(request), "GET %s\n", name);
    } else {
        strlcpy(request, "LIST\n", sizeof(request));
    }

    int err = transfer(GS_EXCHANGE_WRITE, request, strlen(request));
    u64 length = 0;
    if (!err)
        err = reply(&length);
    if (err)
        return err;

    u8 *data = gs_new_memory(length + 1);
    if (!data) {
        /* Consume the response so the serial connection stays in sync. */
        u8 discard[256];
        while (length) {
            u64 n = length > sizeof(discard) ? sizeof(discard) : length;
            err = transfer(GS_EXCHANGE_READ, discard, n);
            if (err)
                return err;
            length -= n;
        }
        return GS_ERR_NO_MEMORY;
    }
    err = transfer(GS_EXCHANGE_READ, data, length);
    if (!err && !destination) {
        data[length] = 0;
        printf("%s\n", (char *)data);
    } else if (!err) {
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
    }
    gs_free_memory(data);
    return err;
}

static int upload(const char *source, const char *name)
{
    struct gs_file_info info;
    int err = gs_info(source, &info);
    if (err)
        return err;
    if (info.flags & GS_FLAG_FOLDER)
        return GS_ERR_IS_FOLDER;
    if (info.size > LIMIT) {
        printf("exchange: file exceeds 64 MiB\n");
        return ERROR_REPORTED;
    }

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

    if (!err) {
        char request[288];
        snprintf(request, sizeof(request), "PUT %lu %s\n", info.size, name);
        err = transfer(GS_EXCHANGE_WRITE, request, strlen(request));
        if (!err)
            err = reply(NULL);
        if (!err)
            err = transfer(GS_EXCHANGE_WRITE, data, info.size);
        if (!err)
            err = reply(NULL);
    }
    gs_free_memory(data);
    return err;
}

int main(int argc, char **argv)
{
    bool list = argc == 2 && !strcmp(argv[1], "list");
    bool get = (argc == 3 || argc == 4) && !strcmp(argv[1], "get");
    bool put = argc == 4 && !strcmp(argv[1], "put");
    if (!(list || get || put)) {
        printf("Usage: exchange list | exchange get <Mac name> [GS/OS path]\n"
               "       exchange put <GS/OS path> <Mac name>\n");
        return 1;
    }
    if ((get && !valid_name(argv[2])) || (put && !valid_name(argv[3]))) {
        printf("exchange: expected a filename in the Mac exchange folder\n");
        return 1;
    }

    int err = (int)gs_exchange(GS_EXCHANGE_OPEN, NULL, 0);
    if (err == GS_ERR_NOT_FOUND) {
        printf("exchange: start QEMU with EXCHANGE_SOCKET set\n");
        return 1;
    }
    if (!err) {
        if (list)
            err = receive(NULL, NULL);
        else if (get)
            err = receive(argv[2], argc == 4 ? argv[3] : argv[2]);
        else
            err = upload(argv[2], argv[3]);
    }
    if (err && err != ERROR_REPORTED)
        printf("exchange: %s\n", gs_error_text(err));
    else if (!err && get)
        printf("Imported %s\n", argc == 4 ? argv[3] : argv[2]);
    else if (!err && put)
        printf("Exported %s\n", argv[3]);
    return err != GS_OK;
}
