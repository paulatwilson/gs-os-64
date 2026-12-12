#include "host_exchange.h"

#define TIMEOUT_MS 5000

int host_transfer(int op, void *buffer, u64 length)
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
            return HOST_ERROR_REPORTED;
        } else if (++idle_polls == 128) {
            /* The virtual UART refills its small FIFO between polls. */
            idle_polls = 0;
            gs_sleep(1);
        }
    }
    return GS_OK;
}

int host_reply(u64 *length)
{
    char line[256];
    usize used = 0;
    while (used < sizeof(line) - 1) {
        int err = host_transfer(GS_EXCHANGE_READ, line + used, 1);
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
        return HOST_ERROR_REPORTED;
    }
    if (!length)
        return strcmp(line, "OK") ? GS_ERR_IO : GS_OK;

    if (strncmp(line, "OK ", 3) || !line[3])
        return GS_ERR_IO;
    u64 size = 0;
    for (const char *p = line + 3; *p; p++) {
        if (*p < '0' || *p > '9' || size > HOST_FILE_LIMIT)
            return GS_ERR_IO;
        size = size * 10 + (*p - '0');
    }
    if (size > HOST_FILE_LIMIT)
        return GS_ERR_IO;
    *length = size;
    return GS_OK;
}

bool host_valid_name(const char *name)
{
    if (!*name || strlen(name) > 255 || !strcmp(name, ".") || !strcmp(name, ".."))
        return false;
    for (const u8 *p = (const u8 *)name; *p; p++)
        if (*p < 32 || *p == 127 || *p == '/')
            return false;
    return true;
}

/* All commands use the same length-prefixed response and release the port
 * before returning the buffered data to the caller. */
static int receive(char *request, char **result, u64 *size)
{
    int err = host_transfer(GS_EXCHANGE_WRITE, request, strlen(request));
    u64 length = 0;
    if (!err)
        err = host_reply(&length);
    if (err)
        return err;

    u8 *data = gs_new_memory(length + 1);
    if (!data) {
        /* Consume the response so the serial connection stays in sync. */
        u8 discard[256];
        while (length) {
            u64 n = length > sizeof(discard) ? sizeof(discard) : length;
            err = host_transfer(GS_EXCHANGE_READ, discard, n);
            if (err)
                return err;
            length -= n;
        }
        return GS_ERR_NO_MEMORY;
    }
    err = host_transfer(GS_EXCHANGE_READ, data, length);
    if (err) {
        gs_free_memory(data);
        return err;
    }
    data[length] = 0;
    *result = (char *)data;
    *size = length;
    return GS_OK;
}

static int request_data(char *request, char **data, u64 *size)
{
    int err = (int)gs_exchange(GS_EXCHANGE_OPEN, NULL, 0);
    if (err)
        return err;
    err = receive(request, data, size);
    gs_exchange(GS_EXCHANGE_CLOSE, NULL, 0);
    return err;
}

int host_type(char **type)
{
    char request[] = "HOSTTYPE\n";
    u64 size;
    return request_data(request, type, &size);
}

int host_list(const char *directory, char **data)
{
    char request[HOST_PATH_LIMIT + 16];
    if (directory) {
        if (strlen(directory) >= HOST_PATH_LIMIT || strchr(directory, '\n') ||
            strchr(directory, '\r'))
            return GS_ERR_BAD_NAME;
        snprintf(request, sizeof(request), "BROWSE %s\n", directory);
    } else {
        strlcpy(request, "LIST\n", sizeof(request));
    }
    u64 size;
    return request_data(request, data, &size);
}

int host_get(const char *directory, const char *name, const char *destination)
{
    if (!host_valid_name(name))
        return GS_ERR_BAD_NAME;
    char request[HOST_PATH_LIMIT + 16];
    if (directory) {
        if (strlen(directory) + strlen(name) + 1 >= HOST_PATH_LIMIT ||
            strchr(directory, '\n') || strchr(directory, '\r'))
            return GS_ERR_BAD_NAME;
        snprintf(request, sizeof(request), "FETCH %s%s%s\n",
                 directory, *directory ? "/" : "", name);
    } else {
        snprintf(request, sizeof(request), "GET %s\n", name);
    }
    struct gs_file_info info;
    int err = gs_info(destination, &info);
    if (err != GS_ERR_NOT_FOUND)
        return err ? err : GS_ERR_EXISTS;
    char *data;
    u64 length;
    err = request_data(request, &data, &length);
    if (err)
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

/* "<count>\n" at the start of a clipboard answer; the rest is the text. */
static int read_count(const char *data, u64 size, i64 *count, u64 *used)
{
    i64 n = 0;
    u64 i = 0;
    for (; i < size && data[i] >= '0' && data[i] <= '9'; i++)
        n = n * 10 + (data[i] - '0');
    if (!i || n < 0)
        return GS_ERR_IO;
    if (used) {
        if (i >= size || data[i] != '\n')
            return GS_ERR_IO;
        *used = i + 1;
    } else if (i != size) {
        return GS_ERR_IO;
    }
    *count = n;
    return GS_OK;
}

int host_clip_get(i64 since, i64 *count, char **text, u64 *length)
{
    char request[40];
    snprintf(request, sizeof(request), "CLIPGET %lld\n", (long long)since);
    char *data;
    u64 size, used;
    int err = request_data(request, &data, &size);
    if (err)
        return err;
    err = read_count(data, size, count, &used);
    *text = NULL;
    *length = 0;
    if (!err && *count != since) {
        /* Move the text to the front, keeping the end 0. */
        memmove(data, data + used, size - used + 1);
        *text = data;
        *length = size - used;
        return GS_OK;
    }
    gs_free_memory(data);
    return err;
}

int host_clip_put(const char *text, u64 length, i64 *count)
{
    if (length > HOST_FILE_LIMIT)
        return GS_ERR_TOO_BIG;
    int err = (int)gs_exchange(GS_EXCHANGE_OPEN, NULL, 0);
    if (err)
        return err;
    char request[40];
    snprintf(request, sizeof(request), "CLIPPUT %llu\n", (unsigned long long)length);
    err = host_transfer(GS_EXCHANGE_WRITE, request, strlen(request));
    if (!err)
        err = host_reply(NULL);
    if (!err && length)
        err = host_transfer(GS_EXCHANGE_WRITE, (void *)text, length);
    u64 size = 0;
    if (!err)
        err = host_reply(&size);
    char answer[24];
    if (!err && size >= sizeof(answer))
        err = GS_ERR_IO;
    if (!err)
        err = host_transfer(GS_EXCHANGE_READ, answer, size);
    if (!err)
        err = read_count(answer, size, count, NULL);
    gs_exchange(GS_EXCHANGE_CLOSE, NULL, 0);
    return err;
}
