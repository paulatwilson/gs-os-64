/* Run lists and rights: see runlist.h. The kernel's side is in
 * kernel/core/process.c (find_program); both read the lines with
 * common/include/gs_run_ids.h. The lists hold ids; people and groups are
 * named only here, for the person changing them. */

#include "gs.h"
#include "settings.h"
#include "runlist.h"
#include "accounts.h"
#include "gs_run_ids.h"

const char *const gs_run_group_names[GS_RUN_GROUP_COUNT] = { "admin", "users", "guest" };
static const enum gs_builtin group_ids[GS_RUN_GROUP_COUNT] = {
    GS_ID_ADMIN_GROUP, GS_ID_USERS_GROUP, GS_ID_GUEST_GROUP
};

/* ---- Names ---- */

static bool same_any_case(const char *a, const char *b)
{
    for (; *a && *b; a++, b++)
        if ((*a | 0x20) != (*b | 0x20))
            return false;
    return *a == *b;
}

static int group_index(const char *name)
{
    for (int i = 0; i < GS_RUN_GROUP_COUNT; i++)
        if (same_any_case(name, gs_run_group_names[i]))
            return i;
    return -1;
}

const char *gs_run_group(const char *name)
{
    int i = group_index(name);
    return i < 0 ? NULL : gs_run_group_names[i];
}

/* System/Users: "name:id:group id" lines, public. */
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

/* Each person in System/Users, with their id, in the list's order. */
static void people_each(void (*fn)(void *ctx, const char *name, const gs_id *id), void *ctx)
{
    static char text[MAX_ACCOUNTS * 112];
    if (read_users(text, sizeof(text)) <= 0)
        return;
    for (char *line = text; *line;) {
        char *nl = strchr(line, '\n');
        char *colon = strchr(line, ':');
        gs_id id;
        if (colon && (!nl || colon < nl) && colon - line < GS_RUN_NAME_MAX &&
            gs_id_parse(colon + 1, GS_ID_TEXT_SIZE - 1, &id)) {
            char name[GS_RUN_NAME_MAX];
            memcpy(name, line, (usize)(colon - line));
            name[colon - line] = '\0';
            if (name[0])
                fn(ctx, name, &id);
        }
        if (!nl)
            break;
        line = nl + 1;
    }
}

struct names_only { void (*fn)(void *ctx, const char *name); void *ctx; };

static void name_only(void *ctx, const char *name, const gs_id *id)
{
    (void)id;
    struct names_only *n = ctx;
    n->fn(n->ctx, name);
}

void gs_run_people_each(void (*fn)(void *ctx, const char *name), void *ctx)
{
    struct names_only n = { fn, ctx };
    people_each(name_only, &n);
}

struct person_find { const char *want; bool found; gs_id id; };

static void person_match(void *ctx, const char *name, const gs_id *id)
{
    struct person_find *f = ctx;
    if (!f->found && strcmp(f->want, name) == 0) {
        f->found = true;
        f->id = *id;
    }
}

/* A person's id from their name (capitals count, as at login). */
static bool person_id(const char *name, gs_id *id)
{
    struct person_find f = { name, false, { { 0 } } };
    people_each(person_match, &f);
    *id = f.id;
    return f.found;
}

bool gs_run_person(const char *name)
{
    gs_id id;
    return person_id(name, &id);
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

/* A list's ids, as package.info has them: "id, id". */
static void ids_text(const struct gs_run_ids *ids, char *out, usize size)
{
    out[0] = '\0';
    for (unsigned i = 0; i < ids->count; i++) {
        char text[GS_ID_TEXT_SIZE];
        gs_id_text(&ids->id[i], text);
        if (i)
            strlcat(out, ", ", size);
        strlcat(out, text, size);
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
    if (u.who & GS_WHO_ADMIN)
        return true;
    int letters;
    if (gs_id_same(&info->owner, &u.uid))
        letters = (info->permissions >> GS_PERM_OWNER_SHIFT) & GS_PERM_ALL;
    else if (gs_id_same(&info->group, &u.group))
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

    static char line[GS_SETTINGS_MAX_VALUE + 1];
    char binary[256];
    struct gs_run_ids ids;
    if (gs_settings_text(s, GS_RUN_GROUPS, line, sizeof(line), NULL)) {
        rl->restricted = true;
        if (!gs_run_ids_parse(line, &ids))
            err = GS_ERR_BAD_FORMAT;
        else
            for (unsigned i = 0; i < ids.count; i++)
                strlcpy(rl->groups[rl->group_count++], group_name(&ids.id[i]), GS_RUN_NAME_MAX);
    }
    if (gs_settings_text(s, GS_RUN_PEOPLE, line, sizeof(line), NULL)) {
        rl->restricted = true;
        if (!gs_run_ids_parse(line, &ids))
            err = GS_ERR_BAD_FORMAT;
        else
            for (unsigned i = 0; i < ids.count; i++)
                user_name(&ids.id[i], rl->people[rl->people_count++], GS_RUN_NAME_MAX);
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
    const gs_id *system = builtin_id(GS_ID_SYSTEM);
    rl->rights_count = gs_id_same(&pkg.owner, system) && gs_id_same(&file.owner, system) &&
                       binary[0] && gs_info(prog_path, &prog) == GS_OK &&
                       gs_id_same(&prog.owner, system);
    return err;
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
    gs_id want;
    if (people) {
        if (!person_id(name, &want))
            return GS_ERR_NOT_FOUND;
    } else {
        int g = group_index(name);
        if (g < 0)
            return GS_ERR_NOT_FOUND;
        want = *builtin_id(group_ids[g]);
    }

    gs_settings *s;
    struct gs_file_info pkg, file;
    int err = open_package(package, &s, &pkg, &file);
    if (err)
        return err;

    const char *key = people ? GS_RUN_PEOPLE : GS_RUN_GROUPS;
    const char *other = people ? GS_RUN_GROUPS : GS_RUN_PEOPLE;
    static char line[GS_SETTINGS_MAX_VALUE + 1], other_line[GS_SETTINGS_MAX_VALUE + 1];
    static struct gs_run_ids ids;
    bool had = gs_settings_text(s, key, line, sizeof(line), NULL);
    bool had_other = gs_settings_text(s, other, other_line, sizeof(other_line), NULL);
    ids.count = 0;
    if (had && !gs_run_ids_parse(line, &ids)) {
        gs_settings_close(s);
        return GS_ERR_BAD_FORMAT;           /* fix it with open or close first */
    }

    int at = -1;
    for (unsigned i = 0; i < ids.count && at < 0; i++)
        if (gs_id_same(&ids.id[i], &want))
            at = (int)i;

    if (add) {
        if (at >= 0) {
            gs_settings_close(s);
            return GS_ERR_EXISTS;
        }
        if (ids.count >= GS_RUN_IDS_MAX) {
            gs_settings_close(s);
            return GS_ERR_TOO_BIG;
        }
        ids.id[ids.count++] = want;
    } else {
        if (at < 0) {
            gs_settings_close(s);
            return GS_ERR_EXISTS;
        }
        for (unsigned i = (unsigned)at; i + 1 < ids.count; i++)
            ids.id[i] = ids.id[i + 1];
        ids.count--;
    }

    ids_text(&ids, line, sizeof(line));
    err = gs_settings_set_text(s, key, line);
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
