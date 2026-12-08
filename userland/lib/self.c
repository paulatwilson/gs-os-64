/* Where a program is: its own package's path.
 *
 * An app's files live in its package (APP folder), so it needs to know
 * where that is now, even after it's been moved or renamed. No path is
 * built by hand: the kernel already knows which package each program
 * came from (gs_task_info.app, its id), and an id always opens what it
 * names, wherever it is. So:
 *
 *   1. gs_get_user gives this program's own task id;
 *   2. the task list gives that task's package id;
 *   3. opening the id gives the package's current path.
 *
 * A plain program (not in a package) gets its own path. */

#include "gs.h"
#include <stdlib.h>

#define MAX_LISTED 64             /* more than the system runs (kernel MAX_TASKS) */

int gs_my_package(char *path, usize size)
{
    struct gs_user_info me;
    int err = gs_get_user(&me);
    if (err)
        return err;
    struct gs_task_info *list = malloc(MAX_LISTED * sizeof(*list));
    if (!list)
        return GS_ERR_NO_MEMORY;
    int n = gs_tasks(list, MAX_LISTED);
    u8 app[16];
    bool found = false;
    for (int i = 0; i < n; i++)
        if (list[i].id == me.task) {
            memcpy(app, list[i].app, sizeof(app));
            found = true;
        }
    free(list);
    if (n < 0)
        return n;
    static const u8 none[16];
    if (!found || memcmp(app, none, sizeof(app)) == 0)
        return GS_ERR_NOT_FOUND;

    int fd = gs_open_id(app, GS_OPEN_READ);
    if (fd < 0)
        return fd;
    struct gs_file_info info;
    char where[GS_PATH_MAX];
    err = gs_info_open(fd, &info, where);
    gs_close(fd);
    if (err)
        return err;
    if (strlen(where) + 1 > size)
        return GS_ERR_TOO_BIG;
    memcpy(path, where, strlen(where) + 1);
    return GS_OK;
}
