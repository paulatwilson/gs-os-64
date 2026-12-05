/* App settings: see settings.h.
 *
 * The file is kept as its lines, so saving writes back everything the app
 * didn't change: comments, blank lines, settings from other versions. */

#include "settings.h"

struct gs_settings {
    char path[512];
    char **lines;
    int  count, room;
    bool in_home;       /* Home/Settings/...: make the folder on save */
    bool damaged;       /* couldn't be read properly: never save over it */
    bool changed;
};

/* ---- Small helpers ---- */

static bool is_space(char c) { return c == ' ' || c == '\t'; }

static char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

static char *copy_text(const char *s, usize n)
{
    char *t = malloc(n + 1);
    if (t) {
        memcpy(t, s, n);
        t[n] = '\0';
    }
    return t;
}

static bool add_line(gs_settings *s, char *line)
{
    if (s->count == s->room) {
        int room = s->room ? s->room * 2 : 16;
        char **bigger = realloc(s->lines, (usize)room * sizeof(char *));
        if (!bigger)
            return false;
        s->lines = bigger;
        s->room = room;
    }
    s->lines[s->count++] = line;
    return true;
}

/* Splits "  name = value " into its trimmed name and value. False for
 * blank lines, comments and lines with no = or no name. */
static bool split(const char *line, const char **name, usize *name_len,
                  const char **value, usize *value_len)
{
    while (is_space(*line))
        line++;
    if (*line == '\0' || *line == '#')
        return false;
    const char *eq = strchr(line, '=');
    if (!eq)
        return false;
    const char *end = eq;
    while (end > line && is_space(end[-1]))
        end--;
    if (end == line)
        return false;
    *name = line;
    *name_len = (usize)(end - line);

    const char *v = eq + 1;
    while (is_space(*v))
        v++;
    const char *v_end = v + strlen(v);
    while (v_end > v && is_space(v_end[-1]))
        v_end--;
    *value = v;
    *value_len = (usize)(v_end - v);
    return true;
}

static bool same_name(const char *a, usize a_len, const char *b)
{
    if (strlen(b) != a_len)
        return false;
    for (usize i = 0; i < a_len; i++)
        if (lower(a[i]) != lower(b[i]))
            return false;
    return true;
}

/* The first line setting `name`, or -1. The first one wins, as when
 * reading, so a repeated name can't change what the app sees. */
static int find(gs_settings *s, const char *name, const char **value, usize *value_len)
{
    for (int i = 0; i < s->count; i++) {
        const char *n;
        usize n_len;
        if (split(s->lines[i], &n, &n_len, value, value_len) && same_name(n, n_len, name))
            return i;
    }
    return -1;
}

/* ---- Opening and closing ---- */

static void read_file(gs_settings *s)
{
    int fd = gs_open(s->path, GS_OPEN_READ, NULL);
    if (fd == GS_ERR_NOT_FOUND)
        return;                         /* no settings yet: all fallbacks */
    if (fd < 0) {
        s->damaged = true;
        return;
    }
    char *text = malloc(GS_SETTINGS_MAX_FILE + 1);
    if (!text) {
        gs_close(fd);
        s->damaged = true;
        return;
    }
    usize len = 0;
    for (;;) {
        i64 n = gs_read(fd, text + len, GS_SETTINGS_MAX_FILE + 1 - len);
        if (n < 0) {
            s->damaged = true;
            break;
        }
        if (n == 0)
            break;
        len += (usize)n;
        if (len > GS_SETTINGS_MAX_FILE) {
            s->damaged = true;          /* too big to be a settings file */
            break;
        }
    }
    gs_close(fd);

    for (usize i = 0; i < len && !s->damaged; i++)
        if (text[i] == '\0')
            s->damaged = true;          /* not text: don't touch it */

    usize start = 0;
    while (!s->damaged && start < len) {
        usize end = start;
        while (end < len && text[end] != '\n')
            end++;
        usize line_end = end;
        if (line_end > start && text[line_end - 1] == '\r')
            line_end--;                 /* Windows line endings */
        char *line = copy_text(text + start, line_end - start);
        if (!line || !add_line(s, line)) {
            free(line);
            s->damaged = true;
        }
        start = end + 1;
    }
    free(text);
}

gs_settings *gs_settings_open_file(const char *path)
{
    gs_settings *s = calloc(1, sizeof(*s));
    if (!s)
        return NULL;
    strlcpy(s->path, path, sizeof(s->path));
    if (strlen(path) >= sizeof(s->path))
        s->damaged = true;              /* cut short: not the file asked for */
    else
        read_file(s);
    return s;
}

gs_settings *gs_settings_open(const char *app)
{
    /* The app's name becomes a file name, so it mustn't be able to point
     * anywhere else. */
    if (!app || app[0] == '\0' || app[0] == '.' || strchr(app, '/') || strlen(app) > 200)
        return NULL;
    char home[256], folder[300], file[260], path[600];
    if (gs_get_home(home, sizeof(home)) < 0)
        return NULL;
    path_join(folder, sizeof(folder), home, "Settings");
    snprintf(file, sizeof(file), "%s.ini", app);
    path_join(path, sizeof(path), folder, file);
    gs_settings *s = gs_settings_open_file(path);
    if (s)
        s->in_home = true;
    return s;
}

void gs_settings_close(gs_settings *s)
{
    if (!s)
        return;
    for (int i = 0; i < s->count; i++)
        free(s->lines[i]);
    free(s->lines);
    free(s);
}

/* ---- Reading ---- */

bool gs_settings_text(gs_settings *s, const char *name, char *out, usize size, const char *fallback)
{
    const char *v;
    usize v_len;
    if (size == 0)
        return false;
    if (s && find(s, name, &v, &v_len) >= 0 && v_len < size) {
        memcpy(out, v, v_len);
        out[v_len] = '\0';
        return true;
    }
    strlcpy(out, fallback ? fallback : "", size);
    return false;
}

bool gs_settings_on(gs_settings *s, const char *name, bool fallback)
{
    const char *v;
    usize v_len;
    if (!s || find(s, name, &v, &v_len) < 0)
        return fallback;
    if (same_name(v, v_len, "on"))
        return true;
    if (same_name(v, v_len, "off"))
        return false;
    return fallback;
}

i64 gs_settings_number(gs_settings *s, const char *name, i64 fallback)
{
    const char *v;
    usize v_len;
    if (!s || find(s, name, &v, &v_len) < 0 || v_len == 0)
        return fallback;
    usize i = 0;
    bool minus = v[0] == '-';
    if (minus)
        i++;
    if (i == v_len)
        return fallback;
    u64 n = 0;
    u64 limit = minus ? (u64)1 << 63 : ((u64)1 << 63) - 1;
    for (; i < v_len; i++) {
        if (v[i] < '0' || v[i] > '9')
            return fallback;
        u64 digit = (u64)(v[i] - '0');
        if (n > (limit - digit) / 10)
            return fallback;            /* too big */
        n = n * 10 + digit;
    }
    return minus ? (i64)(0 - n) : (i64)n;
}

/* ---- Changing ---- */

/* A name has to read back as itself: no =, no line breaks, no # at the
 * start, no spaces at the ends. A value can't hold a line break. */
static bool good_name(const char *name)
{
    usize len = strlen(name);
    if (len == 0 || len > GS_SETTINGS_MAX_NAME || name[0] == '#')
        return false;
    if (is_space(name[0]) || is_space(name[len - 1]))
        return false;
    for (usize i = 0; i < len; i++)
        if (name[i] == '=' || name[i] == '\n' || name[i] == '\r')
            return false;
    return true;
}

static bool good_value(const char *value)
{
    usize len = strlen(value);
    if (len > GS_SETTINGS_MAX_VALUE)
        return false;
    for (usize i = 0; i < len; i++)
        if (value[i] == '\n' || value[i] == '\r')
            return false;
    return true;
}

int gs_settings_set_text(gs_settings *s, const char *name, const char *value)
{
    if (!s || !name || !value || !good_name(name) || !good_value(value))
        return GS_ERR_BAD_NAME;

    const char *old;
    usize old_len;
    int i = find(s, name, &old, &old_len);
    /* Spaces at the ends of a value don't survive reading, so they don't
     * count when checking for a change either. */
    const char *v = value;
    while (is_space(*v))
        v++;
    usize v_len = strlen(v);
    while (v_len > 0 && is_space(v[v_len - 1]))
        v_len--;
    if (i >= 0 && old_len == v_len && memcmp(old, v, v_len) == 0)
        return GS_OK;                   /* already so: keep the line as written */

    usize size = strlen(name) + v_len + 4;
    char *line = malloc(size);
    if (!line)
        return GS_ERR_NO_MEMORY;
    snprintf(line, size, "%s = ", name);
    memcpy(line + strlen(name) + 3, v, v_len);
    line[strlen(name) + 3 + v_len] = '\0';

    if (i >= 0) {
        free(s->lines[i]);
        s->lines[i] = line;
    } else if (!add_line(s, line)) {
        free(line);
        return GS_ERR_NO_MEMORY;
    }
    s->changed = true;
    return GS_OK;
}

int gs_settings_remove(gs_settings *s, const char *name)
{
    if (!s || !name)
        return GS_ERR_BAD_NAME;
    const char *v;
    usize v_len;
    int i;
    while ((i = find(s, name, &v, &v_len)) >= 0) {   /* every copy, or the next would show */
        free(s->lines[i]);
        memmove(&s->lines[i], &s->lines[i + 1], (usize)(s->count - i - 1) * sizeof(char *));
        s->count--;
        s->changed = true;
    }
    return GS_OK;
}

/* A line that already means the same (ON for on, 007 for 7) is left as
 * the person wrote it. Asking twice with different fallbacks tells "set
 * to this" apart from "missing or unreadable". */
int gs_settings_set_on(gs_settings *s, const char *name, bool on)
{
    if (gs_settings_on(s, name, true) == on && gs_settings_on(s, name, false) == on)
        return GS_OK;
    return gs_settings_set_text(s, name, on ? "on" : "off");
}

int gs_settings_set_number(gs_settings *s, const char *name, i64 n)
{
    if (gs_settings_number(s, name, 0) == n && gs_settings_number(s, name, 1) == n)
        return GS_OK;
    char text[24];
    snprintf(text, sizeof(text), "%ld", n);
    return gs_settings_set_text(s, name, text);
}

/* ---- Saving ---- */

int gs_settings_save(gs_settings *s)
{
    if (!s)
        return GS_ERR_BAD_CALL;
    if (s->damaged)
        return GS_ERR_BAD_FILE;
    if (!s->changed)
        return GS_OK;

    struct gs_file_info info;
    bool is_new = gs_info(s->path, &info) == GS_ERR_NOT_FOUND;
    if (s->in_home) {
        /* Login makes Home/Settings, but it may have been deleted. */
        char folder[512];
        strlcpy(folder, s->path, sizeof(folder));
        char *slash = folder + strlen(folder);
        while (slash > folder && *slash != '/')
            slash--;
        *slash = '\0';
        if (gs_info(folder, &info) == GS_ERR_NOT_FOUND && gs_create_folder(folder) == GS_OK)
            gs_set_access(folder, GS_ACCESS(GS_PERM_CREATE | GS_PERM_READ | GS_PERM_UPDATE | GS_PERM_DELETE, 0, 0));
    }

    /* Put the whole file together first, so it goes to the system in one
     * write (GS_OPEN_WRITE replaces the contents on close). */
    usize total = 0;
    for (int i = 0; i < s->count; i++)
        total += strlen(s->lines[i]) + 1;
    char *text = malloc(total ? total : 1);
    if (!text)
        return GS_ERR_NO_MEMORY;
    usize at = 0;
    for (int i = 0; i < s->count; i++) {
        usize len = strlen(s->lines[i]);
        memcpy(text + at, s->lines[i], len);
        at += len;
        text[at++] = '\n';
    }

    int fd = gs_open(s->path, GS_OPEN_WRITE, "INI");
    if (fd < 0) {
        free(text);
        return fd;
    }
    int err = GS_OK;
    if (total && gs_write(fd, text, total) != (i64)total)
        err = GS_ERR_IO;
    free(text);
    int close_err = gs_close(fd);
    if (err == GS_OK)
        err = close_err;
    if (err == GS_OK) {
        s->changed = false;
        if (is_new)                     /* settings are private */
            gs_set_access(s->path, GS_ACCESS(GS_PERM_READ | GS_PERM_UPDATE | GS_PERM_DELETE, 0, 0));
    }
    return err;
}

/* ---- Colours ---- */

int gs_settings_colour(gs_settings *s, const char *name, int fallback)
{
    char v[16];
    if (gs_settings_text(s, name, v, sizeof(v), NULL))
        for (int i = 0; i < 6; i++)
            if (same_name(v, strlen(v), gs_colour_names[i]))
                return i;
    return fallback;
}

int gs_settings_set_colour(gs_settings *s, const char *name, int colour)
{
    if (colour < 0 || colour > 5)
        return GS_ERR_BAD_NAME;
    if (gs_settings_colour(s, name, -1) == colour)
        return GS_OK;                   /* "blue" already means Blue */
    return gs_settings_set_text(s, name, gs_colour_names[colour]);
}

/* ---- File colours ---- */

const char *const gs_file_colour_names[GS_FILE_COLOURS] = {
    "Green", "Yellow", "Orange", "Red", "Purple", "Blue", "White", "Grey", "Plain"
};

/* The defaults match the Finder's folder colours: Apps orange, System
 * blue, Documents purple. */
const char *const gs_file_types[GS_FILE_TYPES] = {
    GS_FOLDER_TYPE, "APP", "SYS", "BIN", "TXT", "JSON", "DAT"
};
static const int file_defaults[GS_FILE_TYPES] = {
    GS_FILE_WHITE, 2 /* Orange */, 5 /* Blue */, 0 /* Green */, 4 /* Purple */,
    1 /* Yellow */, GS_FILE_GREY
};

int gs_file_colour_default(const char *type)
{
    for (int i = 0; i < GS_FILE_TYPES; i++)
        if (same_name(type, strlen(type), gs_file_types[i]))
            return file_defaults[i];
    return GS_FILE_PLAIN;
}

static void file_colour_name(char *out, usize size, const char *type)
{
    snprintf(out, size, "%s colour", type);
}

int gs_file_colour(gs_settings *s, const char *type)
{
    char name[32], v[16];
    file_colour_name(name, sizeof(name), type);
    if (s && gs_settings_text(s, name, v, sizeof(v), NULL)) {
        for (int i = 0; i < GS_FILE_COLOURS; i++)
            if (same_name(v, strlen(v), gs_file_colour_names[i]))
                return i;
        if (same_name(v, strlen(v), "Gray"))
            return GS_FILE_GREY;
    }
    return gs_file_colour_default(type);
}

int gs_settings_set_file_colour(gs_settings *s, const char *type, int colour)
{
    if (colour < 0 || colour >= GS_FILE_COLOURS)
        return GS_ERR_BAD_NAME;
    char name[32];
    file_colour_name(name, sizeof(name), type);
    if (colour == gs_file_colour_default(type))
        return gs_settings_remove(s, name);
    if (gs_file_colour(s, type) == colour)
        return GS_OK;                   /* "red" already means Red */
    return gs_settings_set_text(s, name, gs_file_colour_names[colour]);
}

const char *gs_file_colour_code(int colour)
{
    if (colour >= 0 && colour < 6)
        return gs_colours[colour];
    if (colour == GS_FILE_WHITE)
        return C_WHITE;
    if (colour == GS_FILE_GREY)
        return C_GREY;
    return "";
}
