/* exchange: files to and from the host computer, through GS/Bridge
 * (docs/bridge-spec.md). Mac paths are from the Mac home folder.
 *   exchange list [Mac folder]               what's in a folder (the home if none)
 *   exchange get <Mac path> [GS/OS path]     copy a file here
 *   exchange put <GS/OS path> <Mac path>     copy a file to the Mac
 *   exchange allow <task>                    let that task use the host until it
 *                                            ends; needs admin on. Scout runs it
 *                                            through addo, which asks for the
 *                                            password first (docs/addo-spec.md)
 *
 * Its package.info (read by the Makefile):
 *   description = List and copy files on the host computer (the Mac)
 */

#include "host_exchange.h"
#include <string.h>

/* "folder/name" into its folder and name. */
static bool split(const char *path, char folder[HOST_PATH_LIMIT], const char **name)
{
    if (strlen(path) >= HOST_PATH_LIMIT)
        return false;
    strlcpy(folder, path, HOST_PATH_LIMIT);
    char *slash = strrchr(folder, '/');
    if (slash) {
        *slash = 0;
        *name = path + (slash - folder) + 1;
    } else {
        folder[0] = 0;
        *name = path;
    }
    return host_valid_name(*name);
}

static int number(const char *text)
{
    int n = 0;
    for (const char *d = text; *d >= '0' && *d <= '9'; d++)
        n = n * 10 + (*d - '0');
    return n;
}

int main(int argc, char **argv)
{
    const char *what = argc >= 2 ? argv[1] : "";
    bool allow = argc == 3 && !strcmp(what, "allow");
    bool list = (argc == 2 || argc == 3) && !strcmp(what, "list");
    bool get = (argc == 3 || argc == 4) && !strcmp(what, "get");
    bool put = argc == 4 && !strcmp(what, "put");
    if (!(allow || list || get || put)) {
        printf("Usage: exchange list [Mac folder]\n"
               "       exchange get <Mac path> [GS/OS path]\n"
               "       exchange put <GS/OS path> <Mac path>\n");
        return 1;
    }
    if (!host_there()) {
        printf("exchange: there's no host computer (GS/Bridge isn't running)\n");
        return 1;
    }

    int err;
    char folder[HOST_PATH_LIMIT];
    const char *name;
    if (allow) {
        err = host_allow(number(argv[2]));
    } else if (list) {
        char *data;
        err = host_list(argc == 3 ? argv[2] : "", &data);
        if (!err) {
            /* Each line: kind, size, dates, owner, group, access, then the name. */
            for (char *line = data; *line;) {
                char *end = strchr(line, '\n');
                if (end)
                    *end = 0;
                char *name_at = line;
                for (int field = 0; field < 7 && name_at; field++) {
                    name_at = strchr(name_at, ' ');
                    if (name_at)
                        name_at++;
                }
                if (name_at)
                    printf("%s%s\n", name_at, line[0] == 'D' ? "/" : "");
                if (!end)
                    break;
                line = end + 1;
            }
            gs_free_memory(data);
        }
    } else if (get) {
        if (!split(argv[2], folder, &name)) {
            printf("exchange: that isn't a file's path on the Mac\n");
            return 1;
        }
        err = host_get(folder, name, argc == 4 ? argv[3] : name);
    } else {
        if (!split(argv[3], folder, &name)) {
            printf("exchange: that isn't a file's path on the Mac\n");
            return 1;
        }
        err = host_put(argv[2], folder, name);
    }
    if (err && err != HOST_ERROR_REPORTED)
        printf("exchange: %s\n", gs_error_text(err));
    else if (!err && get)
        printf("Imported %s\n", argc == 4 ? argv[3] : name);
    else if (!err && put)
        printf("Exported %s\n", argv[3]);
    return err != GS_OK;
}
