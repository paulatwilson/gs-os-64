/* Names and aliases: reading the folders and keeping the lists up to
 * date. The rules themselves are in common/gsnames.c. See names.h. */

#include "names.h"
#include <string.h>
#include "settings.h"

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
    path_join(w->utilities, sizeof(w->utilities), root, "System/Utilities");
    path_join(w->control_panel, sizeof(w->control_panel), root, "System/Utilities/Control Panel");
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
    const char *folders[] = { w.commands, w.utilities, w.control_panel, w.apps };
    return gs_names_stale(w.system_list, folders, 4);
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
    const char *folders[] = { w.commands, w.utilities, w.control_panel, w.apps };
    const int places[] = { GSNAMES_COMMANDS, GSNAMES_UTILITIES, GSNAMES_UTILITIES, GSNAMES_APPS };
    return update(w.system_list, folders, places, 4, NULL, r, new_clashes);
}

int gs_names_update_home(const struct gsnames_report *r, int *new_clashes)
{
    struct gs_names_where w;
    gs_names_where(&w);
    const char *folders[] = { w.home_apps };
    const int places[] = { GSNAMES_HOME_APPS };
    struct gs_file_info info;
    bool is_new = gs_info(w.home_list, &info) == GS_ERR_NOT_FOUND;

    /* One update or answer at a time (several shells may be open). A new
     * list can't be claimed yet: two shells making it at once both build
     * it from the same packages, so nothing is lost. */
    int err;
    if (!is_new && (err = gs_claim(w.home_list, true)) != GS_OK)
        return err;
    gs_db *sys = gs_db_open(w.system_list, GS_DB_READ, &err);
    err = update(w.home_list, folders, places, 1, sys ? gs_db_data(sys) : NULL, r,
                 new_clashes);
    if (sys)
        gs_db_close(sys);
    if (!is_new)
        gs_release(w.home_list);
    if (!err && is_new)                 /* your list is yours alone */
        gs_set_access(w.home_list,
                      GS_ACCESS(GS_PERM_READ | GS_PERM_UPDATE | GS_PERM_DELETE, 0, 0));
    return err;
}

/* ---- Looking names up (the shell now, the Finder later) ---- */

/* Lists from before step 8 have no "clash found" field; they still count. */
static bool full(const gs_db_record *r) { return GSNAMES_RECORD_OK(r->count); }

static bool is_place(const gs_db_record *r, int place)
{
    return strcmp(r->field[GSNAMES_F_PLACE], gsnames_place_text(place)) == 0;
}

/* Is the name on your record h one an /Apps package has (s, filled in)?
 * The system package is the first clash line; any more are other apps
 * of yours that want the name too. */
static bool apps_clash(gs_db *sys, const gs_db_record *h, gs_db_record *s)
{
    char first[GSNAMES_ID_MAX];
    return gsnames_line(h->field[GSNAMES_F_CLASH_ID], 0, first, sizeof(first)) &&
           gs_db_find_nocase(sys, h->field[GSNAMES_F_NAME], s) == GS_OK && full(s) &&
           strcmp(s->field[GSNAMES_F_ID], first) == 0 && is_place(s, GSNAMES_APPS);
}

/* Does your record h have its name? Yes if the system list doesn't have
 * it in any capitals, or an /Apps package has it and you said "use
 * mine". Without the system list, only a name that clashed with nothing
 * at the last update: a system command must never lose its name. */
static bool mine_wins(gs_db *sys, const gs_db_record *h)
{
    if (!sys)
        return h->field[GSNAMES_F_CLASH_ID][0] == '\0';
    gs_db_record s;
    if (gs_db_find_nocase(sys, h->field[GSNAMES_F_NAME], &s) != GS_OK)
        return true;
    return apps_clash(sys, h, &s) && strcmp(h->field[GSNAMES_F_MINE], "yes") == 0;
}

static bool runnable(const char *path)
{
    struct gs_file_info info;
    return gs_info(path, &info) == GS_OK &&
           (strcmp(info.type, "APP") == 0 || strcmp(info.type, "BIN") == 0 ||
            strcmp(info.type, "EXEC") == 0);
}

/* Without its list, a place is looked in directly, by full name. */
static bool in_folder(const char *folder, const char *name, char *path, usize size)
{
    path_join(path, size, folder, name);
    return runnable(path);
}

static void open_lists(const struct gs_names_where *w, gs_db **sys, gs_db **home,
                       struct gs_names_trouble *t)
{
    *sys = gs_db_open(w->system_list, GS_DB_READ, &t->system_err);
    *home = gs_db_open(w->home_list, GS_DB_READ, &t->home_err);
}

static void close_lists(gs_db *sys, gs_db *home)
{
    if (sys)
        gs_db_close(sys);
    if (home)
        gs_db_close(home);
}

int gs_names_find(const char *name, char *path, usize size, struct gs_names_trouble *t)
{
    struct gs_names_where w;
    gs_names_where(&w);
    gs_db *sys, *home;
    open_lists(&w, &sys, &home, t);
    gs_db_record s, h;
    const char *found = NULL;

    /* System/Commands, System/Utilities and /Apps. The system's own
     * (commands and utilities) always win. */
    bool s_ok = sys && gs_db_find(sys, name, &s) == GS_OK && full(&s);
    if (s_ok && (is_place(&s, GSNAMES_COMMANDS) || is_place(&s, GSNAMES_UTILITIES))) {
        found = s.field[GSNAMES_F_PATH];
    } else if (!sys && (in_folder(w.commands, name, path, size) ||
                        in_folder(w.utilities, name, path, size) ||
                        in_folder(w.control_panel, name, path, size) ||
                        in_folder(w.apps, name, path, size))) {
        close_lists(sys, home);
        return GS_OK;
    }

    /* Home/Apps: your own name, or an /Apps name you took. */
    if (!found && home) {
        bool h_ok = gs_db_find(home, name, &h) == GS_OK ||
                    (s_ok && gs_db_find_nocase(home, name, &h) == GS_OK);
        if (h_ok && full(&h) && mine_wins(sys, &h))
            found = h.field[GSNAMES_F_PATH];
    }
    if (!found && s_ok)
        found = s.field[GSNAMES_F_PATH];
    if (!found && !home && !(sys && gs_db_find_nocase(sys, name, &s) == GS_OK) &&
        in_folder(w.home_apps, name, path, size)) {
        close_lists(sys, home);
        return GS_OK;
    }

    int err = GS_ERR_NOT_FOUND;
    if (found) {
        strlcpy(path, found, size);
        err = GS_OK;
    }
    close_lists(sys, home);
    return err;
}

/* Every runnable item in a folder, for a place without its list. */
static void each_in_folder(const char *folder, gs_db *sys,
                           void (*fn)(void *ctx, const char *name), void *ctx)
{
    int fd = gs_open(folder, GS_OPEN_READ, NULL);
    if (fd < 0)
        return;
    struct gs_file_info info;
    gs_db_record s;
    while (gs_read_folder(fd, &info) == 1) {
        if (info.flags & GS_FLAG_INVISIBLE)
            continue;
        if (strcmp(info.type, "APP") != 0 && strcmp(info.type, "BIN") != 0 &&
            strcmp(info.type, "EXEC") != 0)
            continue;
        if (sys && gs_db_find_nocase(sys, info.name, &s) == GS_OK)
            continue;                   /* a system name comes first */
        fn(ctx, info.name);
    }
    gs_close(fd);
}

void gs_names_each(void (*fn)(void *ctx, const char *name), void *ctx,
                   struct gs_names_trouble *t)
{
    struct gs_names_where w;
    gs_names_where(&w);
    gs_db *sys, *home;
    open_lists(&w, &sys, &home, t);
    gs_db_record r;
    if (sys) {
        for (int e = gs_db_first(sys, &r); e == GS_OK; e = gs_db_next(sys, &r))
            fn(ctx, r.field[GSNAMES_F_NAME]);
    } else {
        each_in_folder(w.commands, NULL, fn, ctx);
        each_in_folder(w.utilities, NULL, fn, ctx);
        each_in_folder(w.control_panel, NULL, fn, ctx);
        each_in_folder(w.apps, NULL, fn, ctx);
    }
    if (home) {
        for (int e = gs_db_first(home, &r); e == GS_OK; e = gs_db_next(home, &r))
            if (full(&r) && mine_wins(sys, &r))
                fn(ctx, r.field[GSNAMES_F_NAME]);
    } else {
        each_in_folder(w.home_apps, sys, fn, ctx);
    }
    close_lists(sys, home);
}

int gs_names_questions(struct gs_names_question **out, usize *count)
{
    *out = NULL;
    *count = 0;
    struct gs_names_where w;
    gs_names_where(&w);
    struct gs_names_trouble t;
    gs_db *sys, *home;
    open_lists(&w, &sys, &home, &t);
    int err = GS_OK;
    if (sys && home) {
        gs_db_record h, s;
        for (int e = gs_db_first(home, &h); e == GS_OK && !err; e = gs_db_next(home, &h)) {
            if (!full(&h) || h.field[GSNAMES_F_MINE][0] || !apps_clash(sys, &h, &s))
                continue;
            struct gs_names_question *more = realloc(*out, (*count + 1) * sizeof(**out));
            if (!more) {
                err = GS_ERR_NO_MEMORY;
                break;
            }
            *out = more;
            struct gs_names_question *q = &(*out)[(*count)++];
            strlcpy(q->name, h.field[GSNAMES_F_NAME], sizeof(q->name));
            strlcpy(q->mine, h.field[GSNAMES_F_PATH], sizeof(q->mine));
            strlcpy(q->theirs, s.field[GSNAMES_F_PATH], sizeof(q->theirs));
        }
    }
    close_lists(sys, home);
    if (err) {
        free(*out);
        *out = NULL;
        *count = 0;
    }
    return err;
}

int gs_names_answer(const char *name, bool yes)
{
    struct gs_names_where w;
    gs_names_where(&w);
    int err = gs_claim(w.home_list, true);
    if (err)
        return err;
    gs_db *home = gs_db_open(w.home_list, GS_DB_WRITE, &err);
    if (home) {
        gs_db_record h;
        err = gs_db_find(home, name, &h);
        if (!err && !full(&h))
            err = GS_ERR_BAD_FILE;
        if (!err) {
            h.field[GSNAMES_F_MINE] = yes ? "yes" : "no";
            err = gs_db_update(home, &h);
        }
        int close_err = gs_db_close(home);
        if (!err)
            err = close_err;
    }
    gs_release(w.home_list);
    return err;
}

/* ---- What's in the lists ---- */

static int place_of(const gs_db_record *r)
{
    for (int p = GSNAMES_COMMANDS; p <= GSNAMES_HOME_APPS; p++)
        if (is_place(r, p))
            return p;
    return GSNAMES_HOME_APPS;
}

static void entry(const gs_db_record *r, void (*fn)(void *, const struct gs_names_entry *),
                  void *ctx)
{
    struct gs_names_entry e = { r->field[GSNAMES_F_NAME],
                                strcmp(r->field[GSNAMES_F_KIND], "alias") == 0,
                                r->field[GSNAMES_F_ID], r->field[GSNAMES_F_PATH],
                                place_of(r) };
    fn(ctx, &e);
}

void gs_names_list(void (*fn)(void *ctx, const struct gs_names_entry *e), void *ctx,
                   struct gs_names_trouble *t)
{
    struct gs_names_where w;
    gs_names_where(&w);
    gs_db *sys, *home;
    open_lists(&w, &sys, &home, t);
    gs_db_record r;
    if (sys)
        for (int e = gs_db_first(sys, &r); e == GS_OK; e = gs_db_next(sys, &r))
            if (full(&r))
                entry(&r, fn, ctx);
    if (home)
        for (int e = gs_db_first(home, &r); e == GS_OK; e = gs_db_next(home, &r))
            if (full(&r) && mine_wins(sys, &r))
                entry(&r, fn, ctx);
    close_lists(sys, home);
}

/* Is path inside folder? */
static bool inside(const char *path, const char *folder)
{
    usize n = strlen(folder);
    return strncmp(path, folder, n) == 0 && path[n] == '/';
}

static u64 number(const char *s)
{
    u64 n = 0;
    for (; *s >= '0' && *s <= '9'; s++)
        n = n * 10 + (u64)(*s - '0');
    return n;
}

/* Each clash line of record r, added to *out. */
static int add_clashes(const gs_db_record *r, bool personal, const struct gs_names_where *w,
                       struct gs_names_clash **out, usize *count)
{
    char other[GSNAMES_PATH_MAX], found[24];
    for (usize i = 0; gsnames_line(r->field[GSNAMES_F_CLASH_PATH], i, other, sizeof(other));
         i++) {
        struct gs_names_clash *more = realloc(*out, (*count + 1) * sizeof(**out));
        if (!more)
            return GS_ERR_NO_MEMORY;
        *out = more;
        struct gs_names_clash *c = &(*out)[(*count)++];
        memset(c, 0, sizeof(*c));
        strlcpy(c->name, r->field[GSNAMES_F_NAME], sizeof(c->name));
        if (personal && !inside(other, w->home_apps)) {
            /* Your app wants a name a system package has. */
            strlcpy(c->has, other, sizeof(c->has));
            strlcpy(c->wants, r->field[GSNAMES_F_PATH], sizeof(c->wants));
            c->place = GSNAMES_HOME_APPS;
            strlcpy(c->mine, r->field[GSNAMES_F_MINE], sizeof(c->mine));
        } else {
            strlcpy(c->has, r->field[GSNAMES_F_PATH], sizeof(c->has));
            strlcpy(c->wants, other, sizeof(c->wants));
            c->place = personal ? GSNAMES_HOME_APPS :
                       inside(other, w->commands) ? GSNAMES_COMMANDS :
                       inside(other, w->utilities) ? GSNAMES_UTILITIES : GSNAMES_APPS;
        }
        if (r->count > GSNAMES_F_CLASH_FOUND &&
            gsnames_line(r->field[GSNAMES_F_CLASH_FOUND], i, found, sizeof(found)))
            c->found = number(found);
    }
    return GS_OK;
}

int gs_names_clashes(struct gs_names_clash **out, usize *count, struct gs_names_trouble *t)
{
    *out = NULL;
    *count = 0;
    struct gs_names_where w;
    gs_names_where(&w);
    gs_db *sys, *home;
    open_lists(&w, &sys, &home, t);
    int err = GS_OK;
    gs_db_record r;
    if (sys)
        for (int e = gs_db_first(sys, &r); e == GS_OK && !err; e = gs_db_next(sys, &r))
            if (full(&r))
                err = add_clashes(&r, false, &w, out, count);
    if (home)
        for (int e = gs_db_first(home, &r); e == GS_OK && !err; e = gs_db_next(home, &r))
            if (full(&r))
                err = add_clashes(&r, true, &w, out, count);
    close_lists(sys, home);
    if (err) {
        free(*out);
        *out = NULL;
        *count = 0;
    }
    return err;
}

bool gs_names_description(const char *package, char *out, usize size)
{
    out[0] = '\0';
    usize len;
    char *text = read_info(package, &len);
    if (!text)
        return false;
    bool found = gsnames_info_value(text, len, "description", out, size);
    free(text);
    return found;
}

/* ---- About an app (names-spec, "About the app") ---- */

bool gs_app_about(const char *app, struct gs_app_about *about)
{
    memset(about, 0, sizeof(*about));
    const char *last = strrchr(app, '/');
    strlcpy(about->name, last ? last + 1 : app, sizeof(about->name));
    usize len;
    char *text = read_info(app, &len);
    if (!text)
        return false;
    char name[sizeof(about->name)];
    if (gsnames_info_value(text, len, "name", name, sizeof(name)) && name[0])
        strlcpy(about->name, name, sizeof(about->name));
    gsnames_info_value(text, len, "description", about->description, sizeof(about->description));
    gsnames_info_value(text, len, "copyright", about->copyright, sizeof(about->copyright));
    for (int i = 0; i < GS_APP_LICENCES_MAX; i++) {
        struct gs_app_licence *l = &about->licence[i];
        char key[32], file[GSNAMES_PATH_MAX];
        snprintf(key, sizeof(key), "licence %d name", i + 1);
        if (!gsnames_info_value(text, len, key, l->name, sizeof(l->name)) || !l->name[0])
            break;                       /* a gap ends the list */
        snprintf(key, sizeof(key), "licence %d file", i + 1);
        /* Inside the package only: no leading slash, no "..". */
        if (gsnames_info_value(text, len, key, file, sizeof(file)) && file[0] &&
            file[0] != '/' && !strstr(file, ".."))
            path_join(l->file, sizeof(l->file), app, file);
        about->licences = i + 1;
    }
    free(text);
    return true;
}

static bool find_id_in(const char *folder, const u8 id[16], int depth, char *path, usize size)
{
    int fd = gs_open(folder, GS_OPEN_READ, NULL);
    if (fd < 0)
        return false;
    struct gs_file_info info;
    bool found = false;
    while (!found && gs_read_folder(fd, &info) == 1) {
        if (!(info.flags & GS_FLAG_FOLDER))
            continue;
        char child[GSNAMES_PATH_MAX];
        path_join(child, sizeof(child), folder, info.name);
        if (strcmp(info.type, "APP") == 0) {
            if (memcmp(info.id, id, 16) == 0) {
                strlcpy(path, child, size);
                found = true;
            }
        } else if (depth > 0) {
            found = find_id_in(child, id, depth - 1, path, size);
        }
    }
    gs_close(fd);
    return found;
}

int gs_app_find_id(const u8 id[16], char *path, usize size)
{
    static const u8 none[16];
    if (memcmp(id, none, 16) == 0)
        return GS_ERR_NOT_FOUND;
    struct gs_names_where w;
    gs_names_where(&w);
    const char *folders[] = {w.home_apps, w.apps, w.utilities, w.control_panel};
    for (int i = 0; i < 4; i++)
        if (find_id_in(folders[i], id, 1, path, size))
            return GS_OK;
    return GS_ERR_NOT_FOUND;
}

/* ---- Which app opens a file (desktop-spec, "Stage 7", question 93) ---- */

static char lower(char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
}

static bool type_listed(const char *list, const char *type)
{
    usize n = strlen(type);
    for (const char *p = list; *p;) {
        while (*p == ' ' || *p == ',')
            p++;
        const char *start = p;
        while (*p && *p != ' ' && *p != ',')
            p++;
        if ((usize)(p - start) != n || !n)
            continue;
        usize i = 0;
        while (i < n && lower(start[i]) == lower(type[i]))
            i++;
        if (i == n)
            return true;
    }
    return false;
}

bool gs_app_opens_type(const char *app, const char *type)
{
    char info_path[GSNAMES_PATH_MAX + 16], list[GS_SETTINGS_MAX_VALUE];
    path_join(info_path, sizeof(info_path), app, "package.info");
    gs_settings *settings = gs_settings_open_file(info_path);
    bool have = settings && gs_settings_text(settings, "opens", list, sizeof(list), NULL);
    gs_settings_close(settings);
    if (!have || !list[0])
        return false;
    return !type || type_listed(list, type);
}

bool gs_app_is_text(const char *app)
{
    char info_path[GSNAMES_PATH_MAX + 16], value[16];
    path_join(info_path, sizeof(info_path), app, "package.info");
    gs_settings *settings = gs_settings_open_file(info_path);
    bool have = settings && gs_settings_text(settings, "text", value, sizeof(value), NULL);
    gs_settings_close(settings);
    return have && (strcmp(value, "yes") == 0 || strcmp(value, "true") == 0);
}

static int name_order(const char *a, const char *b)
{
    while (*a && lower(*a) == lower(*b))
        a++, b++;
    return (unsigned char)lower(*a) - (unsigned char)lower(*b);
}

/* The first package by name in one folder that opens the type. */
static bool app_in_folder(const char *folder, const char *type, char *app, usize size)
{
    int fd = gs_open(folder, GS_OPEN_READ, NULL);
    if (fd < 0)
        return false;
    char best[sizeof(((struct gs_file_info *)0)->name)] = "";
    struct gs_file_info info;
    while (gs_read_folder(fd, &info) == 1) {
        if (!(info.flags & GS_FLAG_FOLDER) || (info.flags & GS_FLAG_INVISIBLE) ||
            strcmp(info.type, "APP") != 0)
            continue;
        if (best[0] && name_order(info.name, best) >= 0)
            continue;
        char path[GSNAMES_PATH_MAX];
        path_join(path, sizeof(path), folder, info.name);
        if (gs_app_opens_type(path, type))
            strlcpy(best, info.name, sizeof(best));
    }
    gs_close(fd);
    if (!best[0])
        return false;
    path_join(app, size, folder, best);
    return true;
}

int gs_app_for_type(const char *type, char *app, usize size)
{
    if (!type || !type[0])
        return GS_ERR_NOT_FOUND;
    struct gs_names_where w;
    gs_names_where(&w);
    const char *folders[] = {w.home_apps, w.apps, w.utilities, w.control_panel};
    for (int i = 0; i < 4; i++)
        if (app_in_folder(folders[i], type, app, size))
            return GS_OK;
    return GS_ERR_NOT_FOUND;
}
