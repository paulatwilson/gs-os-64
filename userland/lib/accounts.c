/* User accounts: see accounts.h.
 *
 * File format: one line per account, fields separated by ":"
 *   name:id:group id:colour:mode:salt (hex):hash (hex):last login
 * Ids are written out in full (gs_id.h).
 */

#include "accounts.h"
#include "settings.h"
#include "sha256.h"

#define PBKDF2_ROUNDS 10000

static void volume_root(char *out, usize size)
{
    struct gs_volume_info v;
    gs_volume(&v);
    strlcpy(out, "/", size);
    strlcat(out, v.name, size);
}

int users_list_save(const struct account *list, int count);

void accounts_path(char *out, usize size)
{
    char root[300];
    volume_root(root, sizeof(root));
    path_join(out, size, root, "System/Accounts");
}

void accounts_home(const struct account *a, char *out, usize size)
{
    char root[300], users[320];
    volume_root(root, sizeof(root));
    path_join(users, sizeof(users), root, "Users");
    path_join(out, size, users, a->name);
}

const gs_id *builtin_id(enum gs_builtin which)
{
    static struct gs_builtin_ids ids;
    static bool loaded;
    if (!loaded) {
        struct gs_volume_info v;
        loaded = gs_volume(&v) == GS_OK;
        if (loaded)
            ids = v.builtin;
    }
    return &ids.id[which];
}

const char *group_name(const gs_id *group)
{
    static const struct {
        enum gs_builtin which;
        const char *name;
    } groups[] = {
        { GS_ID_SYSTEM_GROUP, "system" }, { GS_ID_ADMIN_GROUP, "admin" },
        { GS_ID_USERS_GROUP, "users" },   { GS_ID_GUEST_GROUP, "guest" },
    };
    for (int i = 0; i < 4; i++)
        if (gs_id_set(group) && gs_id_same(group, builtin_id(groups[i].which)))
            return groups[i].name;
    return "unknown";
}

/* ---- Hex and numbers ---- */

static void to_hex(char *out, const u8 *in, int n)
{
    static const char digits[] = "0123456789abcdef";
    for (int i = 0; i < n; i++) {
        out[2 * i] = digits[in[i] >> 4];
        out[2 * i + 1] = digits[in[i] & 15];
    }
    out[2 * n] = '\0';
}

static int hex_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static bool from_hex(u8 *out, const char *in, int n)
{
    for (int i = 0; i < n; i++) {
        int hi = hex_value(in[2 * i]), lo = hex_value(in[2 * i + 1]);
        if (hi < 0 || lo < 0)
            return false;
        out[i] = (u8)(hi << 4 | lo);
    }
    return true;
}

static u64 to_number(const char *s)
{
    u64 v = 0;
    while (*s >= '0' && *s <= '9')
        v = v * 10 + (u64)(*s++ - '0');
    return v;
}

static void number_text(char *out, u64 v)
{
    char tmp[24];
    int n = 0;
    do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    for (int i = 0; i < n; i++)
        out[i] = tmp[n - 1 - i];
    out[n] = '\0';
}

/* ---- Loading and saving ---- */

static bool parse_line(char *line, struct account *a)
{
    char *field[8];
    int n = 0;
    field[n++] = line;
    for (char *c = line; *c && n < 8; c++) {
        if (*c == ':') {
            *c = '\0';
            field[n++] = c + 1;
        }
    }
    if (n != 8)
        return false;
    memset(a, 0, sizeof(*a));
    strlcpy(a->name, field[0], sizeof(a->name));
    if (!gs_id_parse(field[1], strlen(field[1]), &a->uid) || !gs_id_set(&a->uid) ||
        !gs_id_parse(field[2], strlen(field[2]), &a->group) || !gs_id_set(&a->group))
        return false;
    a->colour = (u32)to_number(field[3]) % 6;
    strlcpy(a->mode, field[4], sizeof(a->mode));
    a->last_login = to_number(field[7]);
    return strlen(field[5]) == 32 && strlen(field[6]) == 64 &&
           from_hex(a->salt, field[5], 16) && from_hex(a->hash, field[6], 32) &&
           account_name_ok(a->name);
}

int accounts_load(struct account *list, int max, int *bad_line)
{
    char path[512], chunk[512], line[320];
    int count = 0, number = 1, err = GS_OK;
    usize used = 0;
    if (bad_line)
        *bad_line = 0;
    accounts_path(path, sizeof(path));
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return fd;
    for (;;) {
        i64 got = gs_read(fd, chunk, sizeof(chunk));
        if (got < 0) {
            err = (int)got;
            break;
        }
        /* Accept a final record without a newline. */
        if (!got && !used)
            break;
        for (i64 i = 0; i < (got ? got : 1); i++) {
            char c = got ? chunk[i] : '\n';
            if (c == '\n') {
                line[used] = 0;
                if (count == max || !parse_line(line, &list[count])) {
                    err = GS_ERR_BAD_FORMAT;
                    break;
                }
                count++;
                number++;
                used = 0;
            } else if (!c || used == sizeof(line) - 1) {
                err = GS_ERR_BAD_FORMAT;
                break;
            } else {
                line[used++] = c;
            }
        }
        if (err || !got)
            break;
    }
    gs_close(fd);
    if (!err && !count)
        err = GS_ERR_BAD_FORMAT;
    if (err == GS_ERR_BAD_FORMAT && bad_line)
        *bad_line = number;
    return err ? err : count;
}

int accounts_save(const struct account *list, int count)
{
    char path[512];
    accounts_path(path, sizeof(path));
    int fd = gs_open(path, GS_OPEN_WRITE, "TXT");
    if (fd < 0)
        return fd;
    for (int i = 0; i < count; i++) {
        const struct account *a = &list[i];
        char line[320], num[24], id[GS_ID_TEXT_SIZE], salt[33], hash[65];
        strlcpy(line, a->name, sizeof(line));
        strlcat(line, ":", sizeof(line));
        gs_id_text(&a->uid, id);         strlcat(line, id, sizeof(line));  strlcat(line, ":", sizeof(line));
        gs_id_text(&a->group, id);       strlcat(line, id, sizeof(line));  strlcat(line, ":", sizeof(line));
        number_text(num, a->colour);     strlcat(line, num, sizeof(line)); strlcat(line, ":", sizeof(line));
        strlcat(line, a->mode, sizeof(line));                              strlcat(line, ":", sizeof(line));
        to_hex(salt, a->salt, 16);       strlcat(line, salt, sizeof(line)); strlcat(line, ":", sizeof(line));
        to_hex(hash, a->hash, 32);       strlcat(line, hash, sizeof(line)); strlcat(line, ":", sizeof(line));
        number_text(num, a->last_login); strlcat(line, num, sizeof(line));
        strlcat(line, "\n", sizeof(line));
        gs_write(fd, line, strlen(line));
    }
    int err = gs_close(fd);
    if (err)
        return err;
    /* Only the system and admins may read it. */
    gs_set_owner(path, builtin_id(GS_ID_SYSTEM), builtin_id(GS_ID_ADMIN_GROUP));
    gs_set_access(path, GS_ACCESS(GS_PERM_READ | GS_PERM_UPDATE | GS_PERM_DELETE, GS_PERM_READ | GS_PERM_UPDATE, 0));
    return users_list_save(list, count);
}

/* ---- The public list: System/Users ----
 *
 * Names, ids and groups only, never passwords, so any program can show
 * "paul" instead of an id. One line each: name:id:group id. Rewritten every time the accounts are
 * saved, so the two always agree. */

static void users_list_path(char *out, usize size)
{
    char root[300];
    volume_root(root, sizeof(root));
    path_join(out, size, root, "System/Users");
}

int users_list_save(const struct account *list, int count)
{
    char path[512];
    users_list_path(path, sizeof(path));
    int fd = gs_open(path, GS_OPEN_WRITE, "TXT");
    if (fd < 0)
        return fd;
    for (int i = 0; i < count; i++) {
        char line[128], id[GS_ID_TEXT_SIZE];
        strlcpy(line, list[i].name, sizeof(line));
        strlcat(line, ":", sizeof(line));
        gs_id_text(&list[i].uid, id);   strlcat(line, id, sizeof(line)); strlcat(line, ":", sizeof(line));
        gs_id_text(&list[i].group, id); strlcat(line, id, sizeof(line)); strlcat(line, "\n", sizeof(line));
        gs_write(fd, line, strlen(line));
    }
    int err = gs_close(fd);
    if (err)
        return err;
    gs_set_owner(path, builtin_id(GS_ID_SYSTEM), builtin_id(GS_ID_SYSTEM_GROUP));
    gs_set_access(path, GS_ACCESS(GS_PERM_READ | GS_PERM_UPDATE | GS_PERM_DELETE, GS_PERM_READ, GS_PERM_READ));
    return GS_OK;
}

void user_name(const gs_id *uid, char *out, usize size)
{
    static char text[MAX_ACCOUNTS * 112];
    static bool loaded;
    if (gs_id_same(uid, builtin_id(GS_ID_SYSTEM))) {
        strlcpy(out, "system", size);
        return;
    }
    if (!loaded) {
        loaded = true;
        char path[512];
        users_list_path(path, sizeof(path));
        int fd = gs_open(path, GS_OPEN_READ, NULL);
        if (fd >= 0) {
            i64 n = gs_read(fd, text, sizeof(text) - 1);
            text[n > 0 ? n : 0] = '\0';
            gs_close(fd);
        }
    }
    for (char *line = text; *line; ) {
        char *colon = strchr(line, ':');
        gs_id id;
        if (!colon)
            break;
        if (gs_id_parse(colon + 1, GS_ID_TEXT_SIZE - 1, &id) && gs_id_same(&id, uid)) {
            usize n = (usize)(colon - line) + 1;
            strlcpy(out, line, n < size ? n : size);
            return;
        }
        char *nl = strchr(line, '\n');
        if (!nl)
            break;
        line = nl + 1;
    }
    strlcpy(out, "unknown", size);
}

int accounts_find(const struct account *list, int count, const char *name)
{
    for (int i = 0; i < count; i++)
        if (strcmp(list[i].name, name) == 0)
            return i;
    return -1;
}

int accounts_find_uid(const struct account *list, int count, const gs_id *uid)
{
    for (int i = 0; i < count; i++)
        if (gs_id_same(&list[i].uid, uid))
            return i;
    return -1;
}

/* ---- Passwords ---- */

void account_set_password(struct account *a, const char *password)
{
    gs_random(a->salt, sizeof(a->salt));
    pbkdf2_sha256((const u8 *)password, strlen(password), a->salt, sizeof(a->salt),
                  PBKDF2_ROUNDS, a->hash);
}

bool account_check_password(const struct account *a, const char *password)
{
    u8 hash[32];
    pbkdf2_sha256((const u8 *)password, strlen(password), a->salt, sizeof(a->salt),
                  PBKDF2_ROUNDS, hash);
    u8 diff = 0;                     /* compare every byte, so timing gives nothing away */
    for (int i = 0; i < 32; i++)
        diff |= hash[i] ^ a->hash[i];
    return diff == 0;
}

/* Letters, digits, - _ and . only: easy to type at a login prompt. */
bool account_name_ok(const char *name)
{
    usize n = strlen(name);
    if (n == 0 || n >= ACCOUNT_NAME_MAX)
        return false;
    for (usize i = 0; i < n; i++) {
        char c = name[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
        if (!ok)
            return false;
    }
    return strcmp(name, "system") != 0 && strcmp(name, "Home") != 0;
}

bool account_name_reserved(const char *name)
{
    return strcmp(name, "shutdown") == 0;
}

/* Each user's home and the standard folders in it. Anything already
 * there is left as it is, so this is safe to run at every login: it
 * fills in folders that newer versions of GS/OS 64 add. */
static void make_owned(const char *path, const struct account *a, u32 access)
{
    if (gs_create_folder(path) != GS_OK)
        return;                         /* already there (or can't): leave it */
    gs_set_owner(path, &a->uid, &a->group);
    gs_set_access(path, access);
}

int account_make_home(const struct account *a)
{
    char home[512], sub[600];
    accounts_home(a, home, sizeof(home));
    struct gs_file_info info;
    bool existed = gs_info(home, &info) == GS_OK;
    /* Someone else's folder by that name (a removed person's, kept) is
     * never taken over as a home. */
    if (existed && !gs_id_same(&info.owner, &a->uid))
        return GS_ERR_EXISTS;
    /* Private to its owner. */
    make_owned(home, a, GS_ACCESS(GS_PERM_CREATE | GS_PERM_READ | GS_PERM_UPDATE | GS_PERM_DELETE, 0, 0));
    if (!existed && gs_info(home, &info) != GS_OK)
        return GS_ERR_NOT_FOUND;

    static const char *standard[] = { "Apps", "Desktop", "Documents", "Startup" };
    for (int i = 0; i < 4; i++) {
        path_join(sub, sizeof(sub), home, standard[i]);
        make_owned(sub, a, GS_ACCESS(GS_PERM_CREATE | GS_PERM_READ | GS_PERM_UPDATE | GS_PERM_DELETE,
                                     GS_PERM_READ, GS_PERM_READ));
    }
    /* Each app's settings for this person (settings.h): private. */
    path_join(sub, sizeof(sub), home, "Settings");
    make_owned(sub, a, GS_ACCESS(GS_PERM_CREATE | GS_PERM_READ | GS_PERM_UPDATE | GS_PERM_DELETE, 0, 0));
    return GS_OK;
}

/* ---- Pictures ----
 * Each person has a picture (Paul's design, 5 Dec 2026): one of the SVG
 * files in System/Pictures/People, named in their own System Settings
 * ("picture = Vacuum tube"). The login screen shows it. */

void pictures_path(char *out, usize size)
{
    char root[300];
    volume_root(root, sizeof(root));
    path_join(out, size, root, "System/Pictures/People");
}

void account_settings_path(const struct account *a, char *out, usize size)
{
    char home[512], file[64];
    accounts_home(a, home, sizeof(home));
    snprintf(file, sizeof(file), "Settings/%s.ini", GS_SYSTEM_SETTINGS);
    path_join(out, size, home, file);
}

bool account_picture(const struct account *a, char *name, usize size)
{
    char path[700], folder[400], file[700];
    name[0] = '\0';
    account_settings_path(a, path, sizeof(path));
    gs_settings *s = gs_settings_open_file(path);
    bool set = gs_settings_text(s, GS_SET_PICTURE, name, size, "");
    gs_settings_close(s);
    if (!set || !name[0] || strchr(name, '/'))
        return name[0] = '\0', false;
    pictures_path(folder, sizeof(folder));
    path_join(file, sizeof(file), folder, name);
    struct gs_file_info info;
    if (gs_info(file, &info) != GS_OK || strcmp(info.type, "SVG") != 0)
        return name[0] = '\0', false;          /* gone since: as if none */
    return true;
}

int pictures_list(char names[][GS_PICTURE_NAME_MAX], int max)
{
    char folder[400];
    pictures_path(folder, sizeof(folder));
    int fd = gs_open(folder, GS_OPEN_READ, NULL);
    if (fd < 0)
        return fd;
    struct gs_file_info info;
    int n = 0;
    while (n < max && gs_read_folder(fd, &info) == 1)
        if (strcmp(info.type, "SVG") == 0 && strlen(info.name) < GS_PICTURE_NAME_MAX &&
            !strchr(info.name, '|'))                    /* | parts drop-down choices */
            strlcpy(names[n++], info.name, GS_PICTURE_NAME_MAX);
    gs_close(fd);
    return n;
}

int account_give_picture(const struct account *a, const struct account *all, int count)
{
    char name[GS_PICTURE_NAME_MAX];
    if (account_picture(a, name, sizeof(name)))
        return GS_OK;

    /* The pictures there are, and which are someone else's already. */
    static char names[GS_PICTURES_MAX][GS_PICTURE_NAME_MAX];
    static bool taken[GS_PICTURES_MAX];
    int n = pictures_list(names, GS_PICTURES_MAX);
    if (n < 0)
        return n;
    for (int k = 0; k < n; k++)
        taken[k] = false;
    if (!n)
        return GS_ERR_NOT_FOUND;
    int free_count = n;
    for (int i = 0; i < count; i++) {
        if (gs_id_same(&all[i].uid, &a->uid) || !account_picture(&all[i], name, sizeof(name)))
            continue;
        for (int k = 0; k < n; k++)
            if (!taken[k] && strcmp(names[k], name) == 0) {
                taken[k] = true;
                free_count--;
            }
    }

    /* One at random: from those nobody has, if there are any. */
    u32 r;
    gs_random(&r, sizeof(r));
    int pick = (int)(r % (u32)(free_count ? free_count : n));
    int chosen = 0;
    for (int k = 0; k < n; k++) {
        if (free_count && taken[k])
            continue;
        if (pick-- == 0) {
            chosen = k;
            break;
        }
    }

    return account_set_picture(a, names[chosen]);
}

int account_set_picture(const struct account *a, const char *name)
{
    char folder[400], path[700];
    struct gs_file_info info;
    if (!name[0] || strchr(name, '/') || strlen(name) >= GS_PICTURE_NAME_MAX)
        return GS_ERR_BAD_NAME;
    pictures_path(folder, sizeof(folder));
    path_join(path, sizeof(path), folder, name);
    if (gs_info(path, &info) != GS_OK)
        return GS_ERR_NOT_FOUND;
    account_settings_path(a, path, sizeof(path));
    bool is_new = gs_info(path, &info) == GS_ERR_NOT_FOUND;
    gs_settings *s = gs_settings_open_file(path);
    if (!s)
        return GS_ERR_NO_MEMORY;
    gs_settings_set_text(s, GS_SET_PICTURE, name);
    int err = gs_settings_save(s);
    gs_settings_close(s);
    if (!err && is_new)
        gs_set_owner(path, &a->uid, &a->group);  /* theirs, not the system's */
    return err;
}

/* ---- Colours ----
 * Each person's colour (0 to 5) is in their own System Settings; the one
 * in System/Accounts is only where it starts, before their first login. */

int account_colour(const struct account *a)
{
    char path[700];
    account_settings_path(a, path, sizeof(path));
    gs_settings *s = gs_settings_open_file(path);
    int c = gs_settings_colour(s, GS_SET_COLOUR, (int)(a->colour % 6));
    gs_settings_close(s);
    return c;
}

/* A colour at random for a new person, one nobody else has where it can
 * (Paul's choice, 5 Dec 2026), so rings on the login screen differ. */
int account_pick_colour(const struct account *all, int count, const gs_id *skip_uid)
{
    bool taken[6] = { false };
    int free_count = 6;
    for (int i = 0; i < count; i++) {
        if (gs_id_same(&all[i].uid, skip_uid))
            continue;
        int c = account_colour(&all[i]);
        if (!taken[c]) {
            taken[c] = true;
            free_count--;
        }
    }
    u32 r;
    gs_random(&r, sizeof(r));
    int pick = (int)(r % (u32)(free_count ? free_count : 6));
    for (int c = 0; c < 6; c++) {
        if (free_count && taken[c])
            continue;
        if (pick-- == 0)
            return c;
    }
    return 5;
}
