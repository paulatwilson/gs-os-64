/* Names and aliases: reading the folders and keeping the lists up to
 * date. The rules themselves are in common/gsnames.c. See names.h. */

#include "names.h"

#define INFO_MAX (64 * 1024)     /* a bigger package.info isn't read */

void gs_names_where(struct gs_names_where *w)
{
    struct gs_volume_info vol;
    char root[300] = "/";
    if (gs_volume(&vol) == GS_OK)
        strlcpy(root + 1, vol.name, sizeof(root) - 1);
    char home[GSNAMES_PATH_MAX] = "";
    gs_get_home(home, sizeof(home));

    path_join(w->commands, sizeof(w->commands), root, "System/Commands");
    path_join(w->apps, sizeof(w->apps), root, "Apps");
    path_join(w->system_list, sizeof(w->system_list), root, "System/Names");
    path_join(w->home_apps, sizeof(w->home_apps), home, "Apps");
    path_join(w->home_list, sizeof(w->home_list), home, "Settings/Names");
}

/* A package's package.info, whole. len 0 if it has none or it can't be
 * read (the package then has no binary line, and is reported). */
static char *read_info(const char *package, usize *len)
{
    char path[GSNAMES_PATH_MAX + 16];
    path_join(path, sizeof(path), package, "package.info");
    *len = 0;
    char *text = malloc(INFO_MAX);
    if (!text)
        return NULL;
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return text;
    for (;;) {
        i64 n = gs_read(fd, text + *len, INFO_MAX - *len);
        if (n <= 0)
            break;
        *len += (usize)n;
        if (*len == INFO_MAX) {
            *len = 0;                   /* too big to be a package.info */
            break;
        }
    }
    gs_close(fd);
    return text;
}

int gs_names_read_place(const char *folder, int place, struct gsnames_package **pkgs,
                        usize *count, const struct gsnames_report *r)
{
    int fd = gs_open(folder, GS_OPEN_READ, NULL);
    if (fd == GS_ERR_NOT_FOUND)
        return GS_OK;
    if (fd < 0)
        return fd;
    int err = GS_OK;
    struct gs_file_info info;
    while (!err && gs_read_folder(fd, &info) == 1) {
        if (!(info.flags & GS_FLAG_FOLDER) || strcmp(info.type, "APP") != 0)
            continue;
        struct gsnames_package *more = realloc(*pkgs, (*count + 1) * sizeof(**pkgs));
        if (!more) {
            err = GS_ERR_NO_MEMORY;
            break;
        }
        *pkgs = more;
        char path[GSNAMES_PATH_MAX];
        path_join(path, sizeof(path), folder, info.name);
        usize len;
        char *text = read_info(path, &len);
        if (!text) {
            err = GS_ERR_NO_MEMORY;
            break;
        }
        if (gsnames_read_info(text, len, path, place, &(*pkgs)[*count], r))
            (*count)++;
        free(text);
    }
    gs_close(fd);
    return err;
}

bool gs_names_stale(const char *list, const char *const *folders, int n)
{
    struct gs_file_info l, f;
    if (gs_info(list, &l) != GS_OK)
        return true;
    for (int i = 0; i < n; i++)
        if (gs_info(folders[i], &f) == GS_OK && f.modified >= l.modified)
            return true;
    return false;
}

bool gs_names_system_stale(void)
{
    struct gs_names_where w;
    gs_names_where(&w);
    const char *folders[] = { w.commands, w.apps };
    return gs_names_stale(w.system_list, folders, 2);
}

bool gs_names_home_stale(void)
{
    struct gs_names_where w;
    gs_names_where(&w);
    const char *folders[] = { w.home_apps, w.system_list };
    return gs_names_stale(w.home_list, folders, 2);
}

/* Read the places, apply the rules, save the list. */
static int update(const char *list_path, const char *const *folders, const int *places,
                  int n, const struct gsdb *system, const struct gsnames_report *r,
                  int *new_clashes)
{
    struct gsnames_package *pkgs = NULL;
    usize count = 0;
    int err = GS_OK;
    for (int i = 0; i < n && !err; i++)
        err = gs_names_read_place(folders[i], places[i], &pkgs, &count, r);

    gs_db *db = NULL;
    if (!err)
        db = gs_db_open(list_path, GS_DB_WRITE, &err);
    if (err == GS_ERR_BAD_FILE) {
        /* A damaged list: it's only ever built from the packages, so
         * start it again. */
        if ((err = gs_delete(list_path)) == GS_OK)
            db = gs_db_open(list_path, GS_DB_WRITE, &err);
    }
    if (!err) {
        int c = gsnames_update(gs_db_data(db), pkgs, count, system, gs_time(), r);
        if (c < 0)
            err = c;
        else if (new_clashes)
            *new_clashes = c;
    }
    free(pkgs);
    if (db) {
        /* Always saved, even unchanged, so its date says it's up to date. */
        gs_db_changed(db);
        int close_err = gs_db_close(db);
        if (!err)
            err = close_err;
    }
    /* The lists are hidden, as mkvol makes them. One made here (the
     * first time, or after it was damaged) is hidden now. */
    struct gs_file_info info;
    if (!err && gs_info(list_path, &info) == GS_OK && !(info.flags & GS_FLAG_INVISIBLE))
        err = gs_set_hidden(list_path, true);
    return err;
}

int gs_names_update_system(const struct gsnames_report *r, int *new_clashes)
{
    struct gs_names_where w;
    gs_names_where(&w);
    const char *folders[] = { w.commands, w.apps };
    const int places[] = { GSNAMES_COMMANDS, GSNAMES_APPS };
    return update(w.system_list, folders, places, 2, NULL, r, new_clashes);
}

int gs_names_update_home(const struct gsnames_report *r, int *new_clashes)
{
    struct gs_names_where w;
    gs_names_where(&w);
    const char *folders[] = { w.home_apps };
    const int places[] = { GSNAMES_HOME_APPS };
    struct gs_file_info info;
    bool is_new = gs_info(w.home_list, &info) == GS_ERR_NOT_FOUND;

    int err;
    gs_db *sys = gs_db_open(w.system_list, GS_DB_READ, &err);
    err = update(w.home_list, folders, places, 1, sys ? gs_db_data(sys) : NULL, r,
                 new_clashes);
    if (sys)
        gs_db_close(sys);
    if (!err && is_new)                 /* your list is yours alone */
        gs_set_access(w.home_list,
                      GS_ACCESS(GS_PERM_READ | GS_PERM_UPDATE | GS_PERM_DELETE, 0, 0));
    return err;
}
