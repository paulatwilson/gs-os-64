/* GS/Edit: the text editor (Apps/GS Edit). See docs/editor-spec.md.
 *
 * Each file is a TextEdit area in its own full-screen window, so the
 * Toolbox does the editing and this file looks after the menus, files
 * and settings. The pieces started out in tbdemo.
 *
 *   "GS Edit"               an empty Untitled window
 *   "GS Edit" a.txt b.txt   each file in its own window; a name that
 *                           doesn't exist yet is made on the first save */

#include "toolbox.h"
#include "settings.h"
#include "filetypes.h"

#define MAX_DOCS 16
#define PATH_MAX_LEN 512

struct doc {
    bool in_use;
    tb_window *w;
    tb_text *t;
    tb_control *mark;          /* " edited " or " read only ", in the title bar */
    char path[PATH_MAX_LEN];   /* full path, or "" for Untitled */
    char title[64];
    bool crlf;                 /* the file had CR LF line endings */
    bool read_only;            /* we may not change the file: no typing */
    bool held;                 /* another program has it: typing, but Save As only */
    char type[8];              /* its file type ("BAS"), or "" until first saved */
};

static struct doc docs[MAX_DOCS];
static tb_menu *bar[4];
static tb_menu *file_menu, *edit_menu, *search_menu, *view_menu;
static int new_item, open_item, close_item, save_item, save_as_item, revert_item, quit_item;
static int undo_item, redo_item, cut_item, copy_item, paste_item, all_item;
static int find_item, replace_item, line_item;
static int wrap_item, numbers_item;

/* Settings: Home/Settings/GS Edit.ini */
static gs_settings *cfg;
static bool wrap = true, numbers = true, tab_spaces = true;
static int tab_width = 4;

static struct ft_table types;
static bool have_types;

/* The types Save offers, in its "Type:" pop-up: GS/OS's text types
 * (System/File Types), the everyday ones first. */
static const struct kind { const char *type, *name, *ext; } kinds[] = {
    { "TXT",  "Text",                   "txt"  },
    { "MD",   "Markdown text",          "md"   },
    { "BAS",  "BASIC source",           "bas"  },
    { "JSON", "JSON data",              "json" },
    { "CSV",  "Comma-separated values", "csv"  },
    { "INI",  "Settings",               "ini"  },
    { "EXEC", "Script of commands",     "exec" },
    { "HTML", "Web page",               "html" },
    { "CSS",  "Web page styles",        "css"  },
    { "XML",  "XML data",               "xml"  },
    { "YAML", "YAML data",              "yaml" },
    { "C",    "C source",               "c"    },
    { "ASM",  "Assembly source",        "s"    },
    { "JS",   "JavaScript",             "js"   },
    { "PY",   "Python",                 "py"   },
    { "SH",   "Unix shell script",      "sh"   },
    { "SQL",  "SQL",                    "sql"  },
};
#define KINDS ((int)(sizeof(kinds) / sizeof(kinds[0])))
static char kind_names[512], kind_exts[128];   /* "Text|Markdown text|...", "txt|md|..." */

static void make_kind_lists(void)
{
    for (int i = 0; i < KINDS; i++) {
        if (i) {
            strlcat(kind_names, "|", sizeof(kind_names));
            strlcat(kind_exts, "|", sizeof(kind_exts));
        }
        strlcat(kind_names, kinds[i].name, sizeof(kind_names));
        strlcat(kind_exts, kinds[i].ext, sizeof(kind_exts));
    }
}

/* The pop-up's choice for a type, or for a name's ending; Text if none. */
static int kind_of(const char *type, const char *name)
{
    for (int i = 0; type && type[0] && i < KINDS; i++)
        if (strcmp(kinds[i].type, type) == 0)
            return i;
    const char *dot = NULL;
    for (const char *c = name && name[0] ? name + 1 : ""; *c; c++)
        if (*c == '.')
            dot = c;
    if (dot) {
        char ext[16];
        strlcpy(ext, dot + 1, sizeof(ext));
        for (char *c = ext; *c; c++)
            if (*c >= 'A' && *c <= 'Z')
                *c = (char)(*c + 32);
        for (int i = 0; i < KINDS; i++)
            if (strcmp(kinds[i].ext, ext) == 0)
                return i;
    }
    return 0;
}

/* ---- Small helpers ---- */

static void stop_alert(const char *a, const char *name, const char *b)
{
    char m[700];
    snprintf(m, sizeof(m), "%s\xe2\x80\x9c%s\xe2\x80\x9d%s", a, name, b);
    tb_alert(TB_STOP, m, "OK");
}

/* Clearer words than gs_error_text for the usual reasons a save fails. */
static const char *why(int err)
{
    switch (err) {
    case GS_ERR_DENIED:      return "you don't have access to change it";
    case GS_ERR_LOCKED:      return "it's locked";
    case GS_ERR_NO_SPACE:    return "the disk is full";
    case GS_ERR_FOLDER_FULL: return "its folder is full";
    case GS_ERR_NO_MEMORY:   return "there isn't enough memory";
    case GS_ERR_NOT_FOUND:   return "its folder isn't there any more";
    default:                 return gs_error_text(err);
    }
}

/* The kernel's access rule (as Standard File's allowed()), so a file
 * can be opened read-only up front instead of failing at Save. */
static bool allowed(const struct gs_file_info *info, int want)
{
    struct gs_user_info u;
    if (gs_get_user(&u) != GS_OK)
        return true;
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

static void load_types(void)
{
    struct gs_volume_info vol;
    char root[300] = "/", path[400];
    if (gs_volume(&vol) != GS_OK)
        return;
    strlcat(root, vol.name, sizeof(root));
    path_join(path, sizeof(path), root, "System/File Types");
    static char text[65536];
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return;
    i64 n = gs_read(fd, text, sizeof(text));
    gs_close(fd);
    if (n > 0)
        have_types = ft_parse(&types, text, (usize)n) > 0;
}

/* A relative path made full, so the same file isn't opened twice. */
static void full_path(char *out, usize max, const char *path)
{
    if (path[0] == '/') {
        strlcpy(out, path, max);
        return;
    }
    char here[PATH_MAX_LEN];
    if (gs_get_prefix(here, sizeof(here)) < 0)
        here[0] = '\0';
    path_join(out, max, here, path);
}

static usize parse_number(const char *s)
{
    usize n = 0;
    while (*s == ' ')
        s++;
    for (; *s >= '0' && *s <= '9'; s++)
        n = n * 10 + (usize)(*s - '0');
    return n;
}

/* ---- Settings ---- */

static int text_flags(const struct doc *d)
{
    int f = TB_TEXT_AUTO_INDENT | TB_TEXT_INFO_BAR;
    if (wrap)         f |= TB_TEXT_WRAP;
    if (numbers)      f |= TB_TEXT_LINE_NUMBERS;
    if (tab_spaces)   f |= TB_TEXT_TAB_SPACES;
    if (d->read_only) f |= TB_TEXT_READ_ONLY;
    return f;
}

static void read_settings(void)
{
    cfg = gs_settings_open("GS Edit");
    if (!cfg)
        return;
    wrap = gs_settings_on(cfg, "word wrap", true);
    numbers = gs_settings_on(cfg, "line numbers", true);
    i64 w = gs_settings_number(cfg, "tab width", 4);
    tab_width = w >= 1 && w <= 16 ? (int)w : 4;
    char key[16];
    gs_settings_text(cfg, "tab key", key, sizeof(key), "spaces");
    tab_spaces = strcmp(key, "tab") != 0;
}

static void apply_settings(void)
{
    tb_set_item(view_menu, wrap_item, wrap ? TB_ITEM_TICKED : 0);
    tb_set_item(view_menu, numbers_item, numbers ? TB_ITEM_TICKED : 0);
    for (int i = 0; i < MAX_DOCS; i++)
        if (docs[i].in_use) {
            tb_text_set_flags(docs[i].t, text_flags(&docs[i]));
            tb_text_set_tab_width(docs[i].t, tab_width);
        }
}

/* A change from the View menu is saved straight away. */
static void save_setting(const char *name, bool on)
{
    if (!cfg)
        return;
    int err = gs_settings_set_on(cfg, name, on);
    if (err == GS_OK)
        err = gs_settings_save(cfg);
    if (err == GS_ERR_BAD_FILE)
        tb_alert(TB_CAUTION, "Your settings file, Home/Settings/GS Edit.ini, couldn't be read, "
                 "so it wasn't changed. The change works until you quit.", "OK");
    else if (err != GS_OK) {
        char m[200];
        snprintf(m, sizeof(m), "Your settings couldn't be saved: %s.", why(err));
        tb_alert(TB_CAUTION, m, "OK");
    }
}

/* ---- Documents ---- */

static void set_title(struct doc *d, const char *title)
{
    strlcpy(d->title, title, sizeof(d->title));
    tb_set_title(d->w, title);
}

static struct doc *doc_for(tb_window *w)
{
    for (int i = 0; i < MAX_DOCS; i++)
        if (docs[i].in_use && docs[i].w == w)
            return &docs[i];
    return NULL;
}

static int open_count(void)
{
    int n = 0;
    for (int i = 0; i < MAX_DOCS; i++)
        n += docs[i].in_use;
    return n;
}

/* A free document with a new, empty window. NULL if all are in use. */
static struct doc *new_doc(const char *title)
{
    struct doc *d = NULL;
    for (int i = 0; i < MAX_DOCS && !d; i++)
        if (!docs[i].in_use)
            d = &docs[i];
    if (!d) {
        tb_alert(TB_STOP, "There are too many windows open. Close one first.", "OK");
        return NULL;
    }
    d->w = tb_new_window(title, 0, 0, TB_WINDOW_CLOSE);
    if (!d->w) {
        tb_alert(TB_STOP, "There isn't enough memory for another window.", "OK");
        return NULL;
    }
    tb_set_key_bar(d->w, "^S Save  ^O Open  ^F Find  ^Z Undo  ^Q Quit  ^Space Menus");
    tb_set_menu_bar(d->w, bar, 4);
    d->mark = tb_new_label(d->w, TB_TITLE_BAR, 0, 11, "");
    d->t = tb_new_text(d->w, 0, 0, 0, 0, 0);
    if (!d->t || !d->mark) {
        tb_dispose_window(d->w);
        d->w = NULL;
        tb_alert(TB_STOP, "There isn't enough memory for another window.", "OK");
        return NULL;
    }
    tb_set_colour(d->mark, TB_YELLOW);
    d->in_use = true;
    strlcpy(d->title, title, sizeof(d->title));
    d->path[0] = '\0';
    d->type[0] = '\0';
    d->crlf = d->read_only = d->held = false;
    tb_text_set_flags(d->t, text_flags(d));
    tb_text_set_tab_width(d->t, tab_width);
    return d;
}

/* Frees the window with its text area, text and undo, and lets go of its
 * file. The menus stay: every window shares them. */
static void drop_doc(struct doc *d)
{
    tb_dispose_window(d->w);
    d->in_use = false;
    d->w = NULL;
    d->t = NULL;
    d->mark = NULL;
}

static void new_untitled(void)
{
    char title[32] = "Untitled";       /* then "Untitled 2" and so on */
    for (int n = 2; n < 100; n++) {
        bool taken = false;
        for (int i = 0; i < MAX_DOCS; i++)
            if (docs[i].in_use && strcmp(docs[i].title, title) == 0)
                taken = true;
        if (!taken)
            break;
        snprintf(title, sizeof(title), "Untitled %d", n);
    }
    struct doc *d = new_doc(title);
    if (d)
        tb_show_window(d->w);
}

/* Reads the whole file. NULL with *err set if it can't. */
static char *load(const char *path, u64 size, usize *len, int *err)
{
    char *b = malloc(size + 1);
    if (!b) {
        *err = GS_ERR_NO_MEMORY;
        return NULL;
    }
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0) {
        free(b);
        *err = fd;
        return NULL;
    }
    usize n = 0;
    while (n < size) {
        i64 got = gs_read(fd, b + n, size - n);
        if (got < 0) {
            gs_close(fd);
            free(b);
            *err = (int)got;
            return NULL;
        }
        if (got == 0)
            break;
        n += (usize)got;
    }
    gs_close(fd);
    *len = n;
    return b;
}

/* CR LF to LF, in place. True if there were any. */
static bool crlf_to_lf(char *b, usize *len)
{
    usize out = 0;
    bool any = false;
    for (usize i = 0; i < *len; i++) {
        if (b[i] == '\r' && i + 1 < *len && b[i + 1] == '\n') {
            any = true;
            continue;
        }
        b[out++] = b[i];
    }
    *len = out;
    return any;
}

static bool is_text(const char *b, usize len)
{
    if (have_types) {
        const struct ft_type *t = ft_by_header(&types, (const u8 *)b, len);
        if (t)
            return false;      /* a known header: a picture, a program... */
    }
    return ft_looks_like_text((const u8 *)b, len);
}

/* Opens a file in its own window, or brings it forward if it's open.
 * A name that doesn't exist gets an empty window, unless must_exist. */
static void open_file(const char *given, bool must_exist)
{
    char path[PATH_MAX_LEN];
    full_path(path, sizeof(path), given);
    for (int i = 0; i < MAX_DOCS; i++)
        if (docs[i].in_use && strcmp(docs[i].path, path) == 0) {
            tb_show_window(docs[i].w);
            return;
        }

    struct gs_file_info info;
    int err = gs_info(path, &info);
    bool exists = err == GS_OK;
    if (err == GS_ERR_NOT_FOUND && !must_exist) {
        /* made on the first save */
    } else if (err < 0) {
        stop_alert("", path_name(path), err == GS_ERR_NOT_FOUND
                   ? " isn't there any more." : " couldn't be opened.");
        return;
    } else if (info.flags & GS_FLAG_FOLDER) {
        stop_alert("", path_name(path), " is a folder, so it can't be opened in GS/Edit.");
        return;
    }

    /* An untouched Untitled window in front is used for the file. */
    char old_title[64] = "";
    struct doc *d = doc_for(tb_front_window());
    if (d && !d->path[0] && !tb_text_changed(d->t) && tb_text_length(d->t) == 0) {
        strlcpy(old_title, d->title, sizeof(old_title));
        set_title(d, path_name(path));
    } else {
        d = new_doc(path_name(path));
    }
    if (!d)
        return;
    strlcpy(d->path, path, sizeof(d->path));
    /* The window claims the file before it's read, so no other program
     * can save over it in between; reopened with it after a restart. */
    d->held = tb_window_file(d->w, d->path) == GS_ERR_BUSY;

    char *b = NULL;
    usize len = 0;
    if (exists) {
        char m[300];
        if ((err = gs_info(path, &info)) < 0)   /* as it is now it's claimed */
            snprintf(m, sizeof(m), " couldn't be opened: %s.", why(err));
        else if (!(b = load(path, info.size, &len, &err)))
            snprintf(m, sizeof(m), " couldn't be read: %s.",
                     err == GS_ERR_DENIED ? "you don't have R access to it" : why(err));
        else if (!is_text(b, len))
            snprintf(m, sizeof(m), " isn't a text file, so GS/Edit can't open it.");
        else
            m[0] = '\0';
        if (m[0]) {
            free(b);
            if (old_title[0]) {        /* the Untitled window goes back as it was */
                tb_window_file(d->w, NULL);
                d->path[0] = '\0';
                d->held = false;
                set_title(d, old_title);
            } else {
                drop_doc(d);
            }
            stop_alert("", path_name(path), m);
            return;
        }
    }
    if (b) {
        d->crlf = crlf_to_lf(b, &len);
        strlcpy(d->type, info.type, sizeof(d->type));
        d->read_only = !allowed(&info, GS_PERM_UPDATE) || (info.flags & GS_FLAG_LOCKED);
        tb_text_set_flags(d->t, text_flags(d));
        if (!tb_text_set(d->t, b, len))
            tb_alert(TB_STOP, "There isn't enough memory to open all of it.", "OK");
        free(b);
    }
    tb_show_window(d->w);
}

/* Writes the document to `path`, as `type` if given (chosen in Save's
 * pop-up). Otherwise a new file gets its type from its name, or TXT, and
 * one saved in place keeps its own. */
static bool write_file(struct doc *d, const char *path, const char *type)
{
    usize n = tb_text_length(d->t);
    usize lines = d->crlf ? tb_text_lines(d->t) : 0;
    char *all = malloc(n + lines + 1);
    if (!all) {
        stop_alert("", path_name(path), " couldn't be saved: there isn't enough memory.");
        return false;
    }
    tb_text_get(d->t, all, n + 1);
    if (d->crlf) {                     /* LF back to CR LF, from the end */
        usize extra = 0;
        for (usize i = 0; i < n; i++)
            extra += all[i] == '\n';
        usize to = n + extra;
        for (usize i = n; i-- > 0;) {
            all[--to] = all[i];
            if (all[i] == '\n')
                all[--to] = '\r';
        }
        n += extra;
    }
    struct gs_file_info info;
    bool exists = gs_info(path, &info) == GS_OK;
    if (!type && (strcmp(path, d->path) != 0 || !exists)) {
        const struct ft_type *t = have_types ? ft_by_extension(&types, path_name(path)) : NULL;
        type = t ? t->name : "TXT";
    }
    int err = gs_open(path, GS_OPEN_WRITE, type);
    if (err >= 0) {
        int fd = err;
        usize done = 0;
        err = GS_OK;
        while (done < n) {
            i64 put = gs_write(fd, all + done, n - done);
            if (put <= 0) {
                err = put < 0 ? (int)put : GS_ERR_IO;
                break;
            }
            done += (usize)put;
        }
        int closed = gs_close(fd);     /* the file is written here */
        if (err == GS_OK && closed < 0)
            err = closed;
        /* A file that was there keeps its old type through gs_open:
         * a new one chosen is set here. */
        if (err == GS_OK && type && exists && strcmp(info.type, type) != 0)
            err = gs_set_type(path, type);
    }
    free(all);
    if (err < 0) {
        char m[200];
        snprintf(m, sizeof(m), " couldn't be saved: %s.", why(err));
        stop_alert("", path_name(path), m);
        return false;
    }
    return true;
}

static bool save_doc(struct doc *d, bool ask_name)
{
    char path[PATH_MAX_LEN];
    const char *type = NULL;
    strlcpy(path, d->path, sizeof(path));
    if (ask_name || !path[0] || d->read_only || d->held) {
        int choice = kind_of(d->type, d->path[0] ? path_name(d->path) : NULL);
        char suggest[PATH_MAX_LEN];
        if (d->path[0])
            strlcpy(suggest, d->path, sizeof(suggest));
        else
            snprintf(suggest, sizeof(suggest), "%s.%s", d->title, kinds[choice].ext);
        if (!tb_save_file_typed(NULL, suggest, kind_names, kind_exts, &choice, path, sizeof(path)))
            return false;
        if (choice >= 0 && choice < KINDS)
            type = kinds[choice].type;
    }
    if (!write_file(d, path, type))
        return false;
    if (type)
        strlcpy(d->type, type, sizeof(d->type));
    tb_text_saved(d->t);
    strlcpy(d->path, path, sizeof(d->path));
    d->held = tb_window_file(d->w, d->path) == GS_ERR_BUSY;   /* claims a new file */
    set_title(d, path_name(path));
    if (d->read_only) {
        d->read_only = false;
        tb_text_set_flags(d->t, text_flags(d));
    }
    return true;
}

/* "Save changes?" True if it's all right to go on (saved or not wanted). */
static bool ask_save(struct doc *d)
{
    if (!tb_text_changed(d->t))
        return true;
    tb_show_window(d->w);
    char m[400];
    snprintf(m, sizeof(m), "Save the changes to \xe2\x80\x9c%s\xe2\x80\x9d?",
             d->title);
    /* A file another program has can only be saved under a new name. */
    int b = tb_alert(TB_CAUTION, m, d->held ? "Save As\xe2\x80\xa6|Don't Save|Cancel"
                                            : "Save|Don't Save|Cancel");
    if (b == 0)
        return save_doc(d, d->held);
    return b == 1;
}

static void close_doc(struct doc *d)
{
    if (!ask_save(d))
        return;
    drop_doc(d);
    /* The last window closed ends GS/Edit: main's loop stops when no
     * document is open, and the memory goes back (Paul, 6 Dec 2026). */
}

/* Quit, from the menu or because the system asks (logout, shutdown).
 * Cancel on any "Save changes?" stops it; for the system's request
 * that calls off the logout too. */
static void quit_all(bool system_asked)
{
    for (int i = 0; i < MAX_DOCS; i++)
        if (docs[i].in_use && !ask_save(&docs[i])) {
            if (system_asked)
                tb_cancel_quit();
            return;
        }
    tb_quit();
}

static void revert_doc(struct doc *d)
{
    char m[400];
    snprintf(m, sizeof(m), "Go back to the saved \xe2\x80\x9c%s\xe2\x80\x9d? Your changes will be lost.",
             path_name(d->path));
    if (tb_alert(TB_CAUTION, m, "Revert|Cancel") != 0)
        return;
    struct gs_file_info info;
    int err = gs_info(d->path, &info);
    usize len = 0;
    char *b = err < 0 ? NULL : load(d->path, info.size, &len, &err);
    if (!b) {
        char e[200];
        snprintf(e, sizeof(e), " couldn't be read: %s.", why(err));
        stop_alert("", path_name(d->path), e);
        return;
    }
    d->crlf = crlf_to_lf(b, &len);
    tb_text_set(d->t, b, len);
    free(b);
}

/* ---- Search ---- */

static tb_window *find_dlg, *replace_dlg, *line_dlg;
static tb_control *find_field, *find_case, *find_way;
static tb_control *rep_what, *rep_with, *rep_case;
static tb_control *line_field;
static char find_what[256];   /* the last search, for ^F again */
static int find_how;

static void make_dialogs(void)
{
    find_dlg = tb_new_dialog("Find", 3, 44);
    find_field = tb_new_field(find_dlg, 0, 0, 44, "");
    find_case = tb_new_check(find_dlg, 2, 0, "Match case");
    find_way = tb_new_radio(find_dlg, 2, 20, "Down|Up", 0);
    tb_new_button(find_dlg, TB_BUTTON_ROW, 0, "Cancel", 0);
    tb_new_button(find_dlg, TB_BUTTON_ROW, 0, "Find", TB_BUTTON_DEFAULT);

    replace_dlg = tb_new_dialog("Replace", 5, 50);
    tb_new_label(replace_dlg, 0, 0, 14, "Find:");
    rep_what = tb_new_field(replace_dlg, 0, 14, 36, "");
    tb_new_label(replace_dlg, 2, 0, 14, "Replace with:");
    rep_with = tb_new_field(replace_dlg, 2, 14, 36, "");
    rep_case = tb_new_check(replace_dlg, 4, 0, "Match case");
    tb_new_button(replace_dlg, TB_BUTTON_ROW, 0, "Cancel", 0);
    tb_new_button(replace_dlg, TB_BUTTON_ROW, 0, "Replace All", 0);
    tb_new_button(replace_dlg, TB_BUTTON_ROW, 0, "Replace", TB_BUTTON_DEFAULT);

    line_dlg = tb_new_dialog("Go to Line", 1, 30);
    tb_new_label(line_dlg, 0, 0, 6, "Line:");
    line_field = tb_new_field(line_dlg, 0, 6, 10, "1");
    tb_new_button(line_dlg, TB_BUTTON_ROW, 0, "Cancel", 0);
    tb_new_button(line_dlg, TB_BUTTON_ROW, 0, "Go", TB_BUTTON_DEFAULT);
}

static void not_found(const char *what)
{
    char m[320];
    snprintf(m, sizeof(m), "\xe2\x80\x9c%s\xe2\x80\x9d wasn't found.", what);
    tb_alert(TB_NOTE, m, "OK");
}

/* What's selected, if it's short, starts the Find and Replace fields. */
static void use_selection(struct doc *d, tb_control *field)
{
    char sel[256];
    usize n = tb_text_get_selected(d->t, sel, sizeof(sel));
    if (n > 0 && n < sizeof(sel) && !strchr(sel, '\n'))
        tb_set_text(field, sel);
}

static bool same_text(const char *a, const char *b, bool match_case)
{
    for (; *a && *b; a++, b++) {
        char x = *a, y = *b;
        if (!match_case) {
            if (x >= 'A' && x <= 'Z') x += 32;
            if (y >= 'A' && y <= 'Z') y += 32;
        }
        if (x != y)
            return false;
    }
    return *a == *b;
}

/* ^F: while the last match is still selected, finds the next one at
 * once ("press ^F again"); otherwise asks what to find. */
static void do_find(struct doc *d)
{
    char sel[256];
    usize n = tb_text_get_selected(d->t, sel, sizeof(sel));
    bool again = find_what[0] && n > 0 && n < sizeof(sel)
              && same_text(sel, find_what, find_how & TB_FIND_MATCH_CASE);
    if (!again) {
        use_selection(d, find_field);
        if (tb_run_dialog(find_dlg) != 1)
            return;
        tb_get_text(find_field, find_what, sizeof(find_what));
        find_how = (tb_get_value(find_case) ? TB_FIND_MATCH_CASE : 0)
                 | (tb_get_value(find_way) == 1 ? TB_FIND_BACKWARDS : 0);
    }
    if (find_what[0] && !tb_text_find(d->t, find_what, find_how))
        not_found(find_what);
}

static void do_replace(struct doc *d)
{
    if (d->read_only) {
        tb_alert(TB_NOTE, "This file is read only. Use Save As to make a copy you can change.", "OK");
        return;
    }
    use_selection(d, rep_what);
    int b = tb_run_dialog(replace_dlg);
    if (b < 1)
        return;
    char what[256], with[256], m[320];
    tb_get_text(rep_what, what, sizeof(what));
    tb_get_text(rep_with, with, sizeof(with));
    if (!what[0])
        return;
    bool match_case = tb_get_value(rep_case);
    int how = match_case ? TB_FIND_MATCH_CASE : 0;
    strlcpy(find_what, what, sizeof(find_what));
    find_how = how;
    if (b == 1) {                       /* Replace All */
        usize n = tb_text_replace_all(d->t, what, with, how);
        if (!n) {
            not_found(what);
            return;
        }
        snprintf(m, sizeof(m), "Replaced %lu.", n);
        tb_alert(TB_NOTE, m, "OK");
        return;
    }
    /* Replace: the selection, if it's a match, then on to the next. */
    char sel[256];
    usize n = tb_text_get_selected(d->t, sel, sizeof(sel));
    if (n > 0 && n < sizeof(sel) && same_text(sel, what, match_case))
        tb_text_insert(d->t, with, strlen(with));
    if (!tb_text_find(d->t, what, how))
        not_found(what);
}

static void do_go_to_line(struct doc *d)
{
    if (tb_run_dialog(line_dlg) != 1)
        return;
    char num[16];
    tb_get_text(line_field, num, sizeof(num));
    usize line = parse_number(num);
    if (line < 1 || line > tb_text_lines(d->t)) {
        char m[160];
        snprintf(m, sizeof(m), "There's no line %s. Lines go from 1 to %lu.", num, tb_text_lines(d->t));
        tb_alert(TB_CAUTION, m, "OK");
    } else {
        tb_text_go_to_line(d->t, line);
    }
}

/* ---- Menus ---- */

static void make_menus(void)
{
    file_menu = tb_new_menu("File");
    new_item = tb_add_item(file_menu, "New", 0, 0);       /* Ctrl-N is the system's */
    open_item = tb_add_item(file_menu, "Open\xe2\x80\xa6", 'O', 0);
    close_item = tb_add_item(file_menu, "Close", 'W', 0);
    tb_add_separator(file_menu);
    save_item = tb_add_item(file_menu, "Save", 'S', 0);
    save_as_item = tb_add_item(file_menu, "Save As\xe2\x80\xa6", 0, 0);
    revert_item = tb_add_item(file_menu, "Revert to Saved", 0, 0);
    tb_add_separator(file_menu);
    quit_item = tb_add_item(file_menu, "Quit", 'Q', 0);

    edit_menu = tb_new_menu("Edit");
    undo_item = tb_add_item(edit_menu, "Undo", 'Z', TB_ITEM_DISABLED);
    redo_item = tb_add_item(edit_menu, "Redo", 'Y', TB_ITEM_DISABLED);
    tb_add_separator(edit_menu);
    cut_item = tb_add_item(edit_menu, "Cut", 'X', 0);
    copy_item = tb_add_item(edit_menu, "Copy", 'C', 0);
    paste_item = tb_add_item(edit_menu, "Paste", 'V', 0);
    tb_add_separator(edit_menu);
    all_item = tb_add_item(edit_menu, "Select All", 'A', 0);

    search_menu = tb_new_menu("Search");
    find_item = tb_add_item(search_menu, "Find\xe2\x80\xa6", 'F', 0);
    replace_item = tb_add_item(search_menu, "Replace\xe2\x80\xa6", 'R', 0);
    line_item = tb_add_item(search_menu, "Go to Line\xe2\x80\xa6", 'G', 0);

    view_menu = tb_new_menu("View");
    wrap_item = tb_add_item(view_menu, "Word Wrap", 0, 0);
    numbers_item = tb_add_item(view_menu, "Line Numbers", 0, 0);

    bar[0] = file_menu;
    bar[1] = edit_menu;
    bar[2] = search_menu;
    bar[3] = view_menu;
}

/* Greys out what can't be done in the front window, and marks each
 * window "edited" or "read only". */
static void update(void)
{
    for (int i = 0; i < MAX_DOCS; i++) {
        struct doc *d = &docs[i];
        if (d->in_use)
            tb_set_text(d->mark, d->read_only || d->held ? " read only "
                                 : tb_text_changed(d->t) ? " edited " : "");
    }
    struct doc *d = doc_for(tb_front_window());
    if (!d)
        return;
    int change = d->read_only ? TB_ITEM_DISABLED : 0;
    tb_set_item(edit_menu, undo_item, tb_text_can_undo(d->t) ? 0 : TB_ITEM_DISABLED);
    tb_set_item(edit_menu, redo_item, tb_text_can_redo(d->t) ? 0 : TB_ITEM_DISABLED);
    tb_set_item(edit_menu, cut_item, change);
    tb_set_item(edit_menu, paste_item, change);
    tb_set_item(search_menu, replace_item, change);
    tb_set_item(file_menu, save_item, d->held ? TB_ITEM_DISABLED : 0);
    tb_set_item(file_menu, revert_item,
                d->path[0] && tb_text_changed(d->t) ? 0 : TB_ITEM_DISABLED);
}

static void menu_chosen(tb_menu *m, int item, struct doc *d)
{
    if (m == file_menu) {
        if (item == new_item)          new_untitled();
        else if (item == open_item) {
            char path[PATH_MAX_LEN];
            if (tb_open_file(NULL, NULL, path, sizeof(path)))
                open_file(path, true);
        } else if (item == quit_item)  quit_all(false);
        else if (!d)                   return;
        else if (item == close_item)   close_doc(d);
        else if (item == save_item)    save_doc(d, false);
        else if (item == save_as_item) save_doc(d, true);
        else if (item == revert_item)  revert_doc(d);
    } else if (!d) {
        return;
    } else if (m == edit_menu) {
        if (item == undo_item)       tb_text_undo(d->t);
        else if (item == redo_item)  tb_text_redo(d->t);
        else if (item == cut_item)   tb_text_cut(d->t);
        else if (item == copy_item)  tb_text_copy(d->t);
        else if (item == paste_item) tb_text_paste(d->t);
        else if (item == all_item)   tb_text_select_all(d->t);
    } else if (m == search_menu) {
        if (item == find_item)          do_find(d);
        else if (item == replace_item)  do_replace(d);
        else if (item == line_item)     do_go_to_line(d);
    } else if (m == view_menu) {
        if (item == wrap_item) {
            wrap = !wrap;
            save_setting("word wrap", wrap);
        } else if (item == numbers_item) {
            numbers = !numbers;
            save_setting("line numbers", numbers);
        }
        apply_settings();
    }
}

/* Files dropped on a window open here, each as File > Open would; one
 * that isn't text says so (desktop-spec, "Drag and drop, bit 4"). The
 * names are copied first: an alert reads events, which ends them. */
static void open_dropped(void)
{
    int count = tb_drag_count();
    char (*paths)[PATH_MAX_LEN] = count > 0 ? malloc((usize)count * PATH_MAX_LEN) : NULL;
    if (!paths)
        return;
    for (int i = 0; i < count; i++)
        strlcpy(paths[i], tb_drag_file(i, NULL), PATH_MAX_LEN);
    for (int i = 0; i < count; i++)
        open_file(paths[i], true);
    free(paths);
}

int main(int argc, char **argv)
{
    if (!tb_start())
        return 1;
    read_settings();
    load_types();
    make_menus();
    make_dialogs();
    make_kind_lists();
    apply_settings();

    for (int i = 1; i < argc; i++)
        open_file(argv[i], false);
    if (!open_count())
        new_untitled();
    update();

    tb_event e;
    while (open_count() && tb_next_event(&e, TB_FOREVER)) {
        struct doc *d = doc_for(e.window ? e.window : tb_front_window());
        if (e.kind == TB_EVENT_MENU)
            menu_chosen(e.menu, e.item, d);
        else if (e.kind == TB_EVENT_CLOSE && d)
            close_doc(d);
        else if (e.kind == TB_EVENT_QUIT)
            quit_all(true);
        else if (e.kind == TB_EVENT_DRAG_OVER)
            tb_drag_answer(TB_DRAG_OPEN, -1);   /* files shown only at the drop */
        else if (e.kind == TB_EVENT_DROP)
            open_dropped();
        else if (e.kind == TB_EVENT_OPEN)
            open_file(e.path, false);           /* from `open`, GS Edit already running */
        update();          /* after every event, TB_EVENT_FRONT included */
    }
    tb_end();
    gs_settings_close(cfg);
    return 0;
}
