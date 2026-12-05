/* Run lists and rights: see runlist.h. The kernel's side is in
 * kernel/core/process.c (find_program); the two must read the lines the
 * same way: names between commas or spaces, groups in any capitals,
 * people exactly. */

#include "gs.h"
#include "settings.h"
#include "runlist.h"

const char *const gs_run_group_names[GS_RUN_GROUP_COUNT] = { "admin", "users", "guest" };

/* ---- Names ---- */

static bool same_any_case(const char *a, const char *b)
{
    for (; *a && *b; a++, b++)
        if ((*a | 0x20) != (*b | 0x20))
            return false;
    return *a == *b;
}

const char *gs_run_group(const char *name)
{
    for (int i = 0; i < GS_RUN_GROUP_COUNT; i++)
        if (same_any_case(name, gs_run_group_names[i]))
            return gs_run_group_names[i];
    return NULL;
}

/* System/Users: "name:uid:group" lines, public. */
static i64 read_users(char *text, usize size)
{
    struct gs_volume_info v;
    char root[300], path[512];
    if (gs_volume(&v) != GS_OK)
        return GS_ERR_NOT_FOUND;
    strlcpy(root, "/", sizeof(root));
    strlcat(root, v.name, sizeof(root));
    path_join(path, sizeof(path), root, "System/Users");
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return fd;
    i64 n = gs_read(fd, text, size - 1);
    gs_close(fd);
    text[n > 0 ? n : 0] = '\0';
    return n;
}

void gs_run_people_each(void (*fn)(void *ctx, const char *name), void *ctx)
{
    static char text[4096];
    if (read_users(text, sizeof(text)) <= 0)
        return;
    for (char *line = text; *line;) {
        char *nl = strchr(line, '\n');
        char *colon = strchr(line, ':');
        if (colon && (!nl || colon < nl) && colon - line < GS_RUN_NAME_MAX) {
            char name[GS_RUN_NAME_MAX];
            memcpy(name, line, (usize)(colon - line));
            name[colon - line] = '\0';
            if (name[0])
                fn(ctx, name);
        }
        if (!nl)
            break;
        line = nl + 1;
    }
}

struct person_find { const char *want; bool found; };

static void person_match(void *ctx, const char *name)
{
    struct person_find *f = ctx;
    if (strcmp(f->want, name) == 0)
        f->found = true;
}

bool gs_run_person(const char *name)
{
    struct person_find f = { name, false };
    gs_run_people_each(person_match, &f);
    return f.found;
}

/* Splits "a, b c" into names. Returns how many (at most max). */
static int split_names(const char *text, char names[][GS_RUN_NAME_MAX], int max)
{
    int count = 0;
    for (const char *w = text; *w;) {
        while (*w == ',' || *w == ' ' || *w == '\t')
            w++;
        const char *e = w;
        while (*e && *e != ',' && *e != ' ' && *e != '\t')
            e++;
        if (e > w && count < max && e - w < GS_RUN_NAME_MAX) {
            memcpy(names[count], w, (usize)(e - w));
            names[count][e - w] = '\0';
            count++;
        }
        w = e;
    }
    return count;
}

void gs_run_names_text(char names[][GS_RUN_NAME_MAX], int count, char *out, usize size)
{
    out[0] = '\0';
    for (int i = 0; i < count; i++) {
        if (i)
            strlcat(out, ", ", size);
        strlcat(out, names[i], size);
    }
}

/* ---- Reading ---- */

static void info_path(const char *package, char *out, usize size)
{
    path_join(out, size, package, "package.info");
}

/* The kernel's rule for one person (see stdfile.c's allowed()). */
static bool may(const struct gs_file_info *info, int want)
{
    struct gs_user_info u;
    if (gs_get_user(&u) != GS_OK)
        return false;
    if (u.uid == GS_UID_SYSTEM || u.group == GS_GROUP_ADMIN)
        return true;
    int letters;
    if (info->owner == u.uid)
        letters = (info->permissions >> GS_PERM_OWNER_SHIFT) & GS_PERM_ALL;
    else if (info->group == u.group)
        letters = (info->permissions >> GS_PERM_GROUP_SHIFT) & GS_PERM_ALL;
    else
        letters = info->permissions & GS_PERM_ALL;
    return (letters & want) == want;
}

static int open_package(const char *package, gs_settings **s, struct gs_file_info *pkg,
                        struct gs_file_info *file)
{
    int err = gs_info(package, pkg);
    if (err)
        return err;
    if (!(pkg->flags & GS_FLAG_FOLDER) || strcmp(pkg->type, "APP") != 0)
        return GS_ERR_NOT_PROGRAM;
    char path[600];
    info_path(package, path, sizeof(path));
    if ((err = gs_info(path, file)))
        return err == GS_ERR_NOT_FOUND ? GS_ERR_NOT_PROGRAM : err;
    *s = gs_settings_open_file(path);
    if (!*s)
        return GS_ERR_NO_MEMORY;
    return GS_OK;
}

int gs_run_list_read(const char *package, struct gs_run_list *rl)
{
    memset(rl, 0, sizeof(*rl));
    gs_settings *s;
    struct gs_file_info pkg, file;
    int err = open_package(package, &s, &pkg, &file);
    if (err)
        return err;

    char line[GS_RUN_LIST_MAX], binary[256];
    if (gs_settings_text(s, GS_RUN_GROUPS, line, sizeof(line), NULL)) {
        rl->restricted = true;
        rl->group_count = split_names(line, rl->groups, GS_RUN_NAMES_MAX);
    }
    if (gs_settings_text(s, GS_RUN_PEOPLE, line, sizeof(line), NULL)) {
        rl->restricted = true;
        rl->people_count = split_names(line, rl->people, GS_RUN_NAMES_MAX);
    }
    gs_settings_text(s, GS_RIGHTS, rl->rights, sizeof(rl->rights), NULL);
    gs_settings_text(s, "binary", binary, sizeof(binary), NULL);
    gs_settings_close(s);

    rl->owner = pkg.owner;
    rl->group = pkg.group;
    rl->can_change = may(&file, GS_PERM_UPDATE);

    /* Rights only count from a package the system owns (process.c). */
    struct gs_file_info prog;
    char prog_path[600];
    path_join(prog_path, sizeof(prog_path), package, binary);
    rl->rights_count = pkg.owner == GS_UID_SYSTEM && file.owner == GS_UID_SYSTEM &&
                       binary[0] && gs_info(prog_path, &prog) == GS_OK &&
                       prog.owner == GS_UID_SYSTEM;
    return GS_OK;
}

/* ---- Changing ---- */

static int save(gs_settings *s)
{
    int err = gs_settings_save(s);
    gs_settings_close(s);
    return err;
}

static int change(const char *package, bool people, const char *name, bool add)
{
    char proper[GS_RUN_NAME_MAX];
    if (people) {
        if (!gs_run_person(name))
            return GS_ERR_NOT_FOUND;
        strlcpy(proper, name, sizeof(proper));
    } else {
        const char *g = gs_run_group(name);
        if (!g)
            return GS_ERR_NOT_FOUND;
        strlcpy(proper, g, sizeof(proper));
    }

    gs_settings *s;
    struct gs_file_info pkg, file;
    int err = open_package(package, &s, &pkg, &file);
    if (err)
        return err;

    const char *key = people ? GS_RUN_PEOPLE : GS_RUN_GROUPS;
    const char *other = people ? GS_RUN_GROUPS : GS_RUN_PEOPLE;
    char line[GS_RUN_LIST_MAX], other_line[GS_RUN_LIST_MAX];
    static char names[GS_RUN_NAMES_MAX + 1][GS_RUN_NAME_MAX];
    bool had = gs_settings_text(s, key, line, sizeof(line), NULL);
    bool had_other = gs_settings_text(s, other, other_line, sizeof(other_line), NULL);
    int count = had ? split_names(line, names, GS_RUN_NAMES_MAX) : 0;

    int at = -1;
    for (int i = 0; i < count && at < 0; i++)
        if (people ? strcmp(names[i], proper) == 0 : same_any_case(names[i], proper))
            at = i;

    if (add) {
        if (at >= 0) {
            gs_settings_close(s);
            return GS_ERR_EXISTS;
        }
        if (count >= GS_RUN_NAMES_MAX) {
            gs_settings_close(s);
            return GS_ERR_TOO_BIG;
        }
        strlcpy(names[count++], proper, GS_RUN_NAME_MAX);
    } else {
        if (at < 0) {
            gs_settings_close(s);
            return GS_ERR_EXISTS;
        }
        for (int i = at; i + 1 < count; i++)
            strlcpy(names[i], names[i + 1], GS_RUN_NAME_MAX);
        count--;
    }

    char text[GS_RUN_LIST_MAX + GS_RUN_NAME_MAX + 4];
    gs_run_names_text(names, count, text, sizeof(text));
    if (strlen(text) + strlen(key) + 3 >= GS_RUN_LIST_MAX) {
        gs_settings_close(s);
        return GS_ERR_TOO_BIG;          /* the kernel would skip the line */
    }
    err = gs_settings_set_text(s, key, text);
    /* Adding to an open app makes it restricted; the other line goes in
     * empty, so the file says plainly who else may run it: nobody. */
    if (err == GS_OK && add && !had && !had_other)
        err = gs_settings_set_text(s, other, "");
    if (err) {
        gs_settings_close(s);
        return err;
    }
    return save(s);
}

int gs_run_list_add(const char *package, bool people, const char *name)
{
    return change(package, people, name, true);
}

int gs_run_list_remove(const char *package, bool people, const char *name)
{
    return change(package, people, name, false);
}

static int set_both(const char *package, bool open)
{
    gs_settings *s;
    struct gs_file_info pkg, file;
    int err = open_package(package, &s, &pkg, &file);
    if (err)
        return err;
    if (open) {
        err = gs_settings_remove(s, GS_RUN_GROUPS);
        if (!err)
            err = gs_settings_remove(s, GS_RUN_PEOPLE);
    } else {
        err = gs_settings_set_text(s, GS_RUN_GROUPS, "");
        if (!err)
            err = gs_settings_set_text(s, GS_RUN_PEOPLE, "");
    }
    if (err) {
        gs_settings_close(s);
        return err;
    }
    return save(s);
}

int gs_run_list_open(const char *package)
{
    return set_both(package, true);
}

int gs_run_list_close(const char *package)
{
    return set_both(package, false);
}
