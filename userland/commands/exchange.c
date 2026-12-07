/* exchange: files to and from the host computer.
 *   exchange allow <task>   let that task use the host until it ends; needs
 *                           admin on. Scout runs it through addo, which asks
 *                           for the password first (docs/addo-spec.md)
 *
 * Its package.info (read by the Makefile):
 *   description = List and transfer files in the Mac exchange folder
 */

#include "host_exchange.h"

static int upload(const char *source, const char *name)
{
    struct gs_file_info info;
    int err = gs_info(source, &info);
    if (err)
        return err;
    if (info.flags & GS_FLAG_FOLDER)
        return GS_ERR_IS_FOLDER;
    if (info.size > HOST_FILE_LIMIT) {
        printf("exchange: file exceeds 64 MiB\n");
        return HOST_ERROR_REPORTED;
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
        err = host_transfer(GS_EXCHANGE_WRITE, request, strlen(request));
        if (!err)
            err = host_reply(NULL);
        if (!err)
            err = host_transfer(GS_EXCHANGE_WRITE, data, info.size);
        if (!err)
            err = host_reply(NULL);
    }
    gs_free_memory(data);
    return err;
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "allow")) {
        int task = 0;
        for (const char *d = argv[2]; *d >= '0' && *d <= '9'; d++)
            task = task * 10 + (*d - '0');
        int err = (int)gs_exchange(GS_EXCHANGE_ALLOW, (void *)(usize)task, 0);
        if (err)
            printf("exchange: %s\n", gs_error_text(err));
        return err != GS_OK;
    }
    bool list = argc == 2 && !strcmp(argv[1], "list");
    bool get = (argc == 3 || argc == 4) && !strcmp(argv[1], "get");
    bool put = argc == 4 && !strcmp(argv[1], "put");
    if (!(list || get || put)) {
        printf("Usage: exchange list | exchange get <Mac name> [GS/OS path]\n"
               "       exchange put <GS/OS path> <Mac name>\n");
        return 1;
    }
    if ((get && !host_valid_name(argv[2])) || (put && !host_valid_name(argv[3]))) {
        printf("exchange: expected a filename in the Mac exchange folder\n");
        return 1;
    }

    int err;
    if (list) {
        char *data;
        err = host_list(NULL, &data);
        if (!err) {
            printf("%s\n", data);
            gs_free_memory(data);
        }
    } else if (get) {
        err = host_get(NULL, argv[2], argc == 4 ? argv[3] : argv[2]);
    } else {
        err = (int)gs_exchange(GS_EXCHANGE_OPEN, NULL, 0);
        if (!err)
            err = upload(argv[2], argv[3]);
    }
    if (err && err != HOST_ERROR_REPORTED)
        printf("exchange: %s\n", gs_error_text(err));
    else if (!err && get)
        printf("Imported %s\n", argc == 4 ? argv[3] : argv[2]);
    else if (!err && put)
        printf("Exported %s\n", argv[3]);
    return err != GS_OK;
}
