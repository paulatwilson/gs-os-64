/* The Toolbox's Standard File: the Open and Save dialogs, so every
 * program picks files the same way. Named after the IIgs tool; laid out
 * like macOS (Paul's decision, 5 Dec 2026): places down the left, the
 * folder's contents on the right.
 *
 *   ┌───────────────────────────────────────────────────────────┐
 *   │ rainbow strip                                             │
 *   │  Open                                                     │
 *   │  Home/Documents                       (the folder, grey)  │
 *   │  Open which file?                                         │
 *   │                                                           │
 *   │  Places        Name                       Type    Size    │
 *   │  Home          ▸ Letters                  DIR             │
 *   │  Documents       notes.txt                TXT     2 KB    │
 *   │  Desktop         todo.md                  MD      1 KB    │
 *   │  Apps                                                     │
 *   │  ▪ Main Drive                                              │
 *   │                                                           │
 *   │                                  [ Cancel ]  [< Open >]   │
 *   │  ← Up a folder  → Into a folder  Tab Next  Esc Cancel     │
 *   └───────────────────────────────────────────────────────────┘
 *
 * Save has a "Save as:" field above the lists, and a New Folder button.
 *
 * Keys:
 *   - Places: moving the highlight shows that place at once; Return or
 *     Right moves to the files.
 *   - Files: Return or Right goes into a folder. Return on a file opens
 *     it (Open) or puts its name in the field (Save). Left or Backspace
 *     goes up a folder, and the folder you came from is highlighted.
 *   - Typing a name's first letters jumps to it (as on the IIgs and Mac).
 *   - In Save, moving onto a file puts its name in the field.
 *
 * Each dialog starts in the folder this program last used, or your
 * Documents folder the first time (Paul's choice, 8 Dec 2026: was the
 * shell's current folder). Save As on a file that has a folder in its
 * name starts in that folder.
 *
 * Paths given back are full ones, "/Main Drive/Users/paul/notes.txt",
 * not "Home/notes.txt": the system doesn't know "Home" (only the shell
 * does). The folder line shows "Home/…" to match the shell's prompt. */

#include "tb_private.h"

#define SF_PATH  1024                /* the longest folder path kept */
#define SF_PLACES 12

struct sf_item {
    char *name;
    char type[8];
    bool folder;                     /* one you can go into: not an APP */
    u64 size;
};

struct sf {
    bool saving;
    tb_window *d;
    tb_control *prompt, *field, *places, *files;
    tb_control *open_button, *save_button, *new_button;
    const char *types;               /* Open: "TXT,MD", or NULL for all */
    char folder[SF_PATH];
    char home[SF_PATH];
    struct sf_item *items;
    int count, room;
    char *place_path[SF_PLACES];
    int nplaces;
    int places_seen, files_seen;     /* highlights, to notice moves */
    char typed[32];                  /* type-select: letters so far */
    u64 typed_at;
    char *out;                       /* where the chosen path goes */
    usize max;
    char pending_name[256];          /* Save: the name to start with */
    /* Save with a choice of type (tb_save_file_typed): the drop-down, the
     * extension of each choice ("txt|bas|json"), and where the choice goes */
    tb_control *type_label, *type_dropdown;
    const char *exts;
    int *choice;
};

static char last_folder[SF_PATH];    /* the folder last used, by either dialog */
static struct sf open_sf, save_sf;
static tb_window *new_folder_dialog;
static tb_control *new_folder_field;

/* ---- Small helpers ---- */

static int lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static int compare_names(const char *a, const char *b)
{
    for (;; a++, b++) {
        int x = lower((u8)*a), y = lower((u8)*b);
        if (x != y || !x)
            return x - y;
    }
}

/* Is `type` in the list "TXT,MD"? Case doesn't matter. */
static bool type_listed(const char *types, const char *type)
{
    if (!types || !*types)
        return true;
    const char *s = types;
    while (*s) {
        const char *end = strchr(s, ',');
        usize len = end ? (usize)(end - s) : strlen(s);
        while (len && *s == ' ') { s++; len--; }
        while (len && s[len - 1] == ' ')
            len--;
        usize i = 0;
        while (i < len && type[i] && lower((u8)s[i]) == lower((u8)type[i]))
            i++;
        if (i == len && !type[i])
            return true;
        if (!end)
            break;
        s = end + 1;
    }
    return false;
}

/* Joins a folder and a name, or false if it won't fit. */
static bool join(char *out, usize size, const char *folder, const char *name)
{
    if (strlen(folder) + 1 + strlen(name) + 1 > size)
        return false;
    path_join(out, size, folder, name);
    return true;
}

/* The disk's root is "/Main Drive": the one path with a single slash. */
static bool at_root(const char *path)
{
    return path[0] == '/' && !strchr(path + 1, '/');
}

static void parent_of(const char *path, char *out, usize size)
{
    strlcpy(out, path, size);
    char *slash = NULL;
    for (char *p = out + 1; *p; p++)
        if (*p == '/')
            slash = p;
    if (slash)
        *slash = '\0';
}

/* May we do `want` (GS_PERM_ letters) to this item? The kernel decides
 * for real; this is only so Save can say so before the program tries.
 * The same rule as kernel/core/access.c. */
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

static void stop(const char *what, const char *name, const char *after)
{
    char m[512];
    snprintf(m, sizeof(m), "%s\xe2\x80\x9c%s\xe2\x80\x9d%s", what, name, after);
    tb_alert(TB_STOP, m, "OK");
}

static void size_text(char *out, usize room, u64 bytes)
{
    if (bytes >= 1024 * 1024)
        snprintf(out, room, "%lu MB", bytes / (1024 * 1024));
    else if (bytes >= 1024)
        snprintf(out, room, "%lu KB", bytes / 1024);
    else
        snprintf(out, room, "%lu B", bytes);
}

/* ---- The folder's contents ---- */

static void clear_items(struct sf *sf)
{
    for (int i = 0; i < sf->count; i++)
        free(sf->items[i].name);
    sf->count = 0;
}

static bool add_item(struct sf *sf, const struct gs_file_info *info, bool folder)
{
    if (sf->count == sf->room) {
        int room = sf->room ? sf->room * 2 : 64;
        struct sf_item *bigger = realloc(sf->items, (usize)room * sizeof(*bigger));
        if (!bigger)
            return false;
        sf->items = bigger;
        sf->room = room;
    }
    struct sf_item *it = &sf->items[sf->count];
    it->name = tbx_strdup(info->name);
    if (!it->name)
        return false;
    strlcpy(it->type, info->type, sizeof(it->type));
    it->folder = folder;
    it->size = info->size + info->resource_size;    /* both forks, as catalog shows */
    sf->count++;
    return true;
}

/* Folders first, then files, each A to Z ignoring case. A Shell sort:
 * no extra memory, and quick enough for folders of thousands. */
static bool before(const struct sf_item *a, const struct sf_item *b)
{
    if (a->folder != b->folder)
        return a->folder;
    return compare_names(a->name, b->name) < 0;
}

static void sort_items(struct sf *sf)
{
    for (int gap = sf->count / 2; gap > 0; gap /= 2)
        for (int i = gap; i < sf->count; i++) {
            struct sf_item t = sf->items[i];
            int j = i;
            for (; j >= gap && before(&t, &sf->items[j - gap]); j -= gap)
                sf->items[j] = sf->items[j - gap];
            sf->items[j] = t;
        }
}

/* Fills the file list from sf->items. A | in a name would split the
 * list's cells, so it shows as ¦. */
static void fill_list(struct sf *sf)
{
    tb_list_set_count(sf->files, sf->count);
    for (int i = 0; i < sf->count; i++) {
        struct sf_item *it = &sf->items[i];
        char row[400], name[300], size[16] = "";
        usize o = 0;
        strlcpy(name, it->folder ? "\xe2\x96\xb8 " : "  ", sizeof(name));   /* ▸ */
        o = strlen(name);
        for (const char *s = it->name; *s && o + 3 < sizeof(name); s++) {
            if (*s == '|') {
                memcpy(name + o, "\xc2\xa6", 2);
                o += 2;
            } else {
                name[o++] = *s;
            }
        }
        name[o] = '\0';
        if (!it->folder)
            size_text(size, sizeof(size), it->size);
        snprintf(row, sizeof(row), "%s|%s|%7s", name, it->type, size);
        tb_list_set_row(sf->files, i, row);
    }
}

/* The folder line: "Home/Documents" inside your home, as the shell
 * shows it; the full path anywhere else. */
static void show_folder(struct sf *sf)
{
    char shown[SF_PATH + 8];
    usize n = strlen(sf->home);
    if (n && strncmp(sf->folder, sf->home, n) == 0
        && (sf->folder[n] == '\0' || sf->folder[n] == '/'))
        snprintf(shown, sizeof(shown), "Home%s", sf->folder + n);
    else
        strlcpy(shown, sf->folder, sizeof(shown));
    tb_set_info(sf->d, shown);

    /* The sidebar highlights the place we're in, if we're in one. */
    sf->places->value = -1;
    for (int i = 0; i < sf->nplaces; i++)
        if (strcmp(sf->place_path[i], sf->folder) == 0)
            sf->places->value = i;
    sf->places_seen = sf->places->value;
    tbx_invalidate();
}

/* Shows a folder, highlighting `select` if it's there. Says why and
 * returns false if the folder can't be read (no R, gone, not a folder). */
static bool go_to(struct sf *sf, const char *path, const char *select, bool quiet)
{
    struct gs_file_info info;
    int err = gs_info(path, &info);
    if (err == GS_OK && !(info.flags & GS_FLAG_FOLDER))
        err = GS_ERR_NOT_FOUND;
    int fd = err == GS_OK ? gs_open(path, GS_OPEN_READ, NULL) : err;
    if (fd < 0) {
        if (!quiet) {
            char after[160];
            snprintf(after, sizeof(after), " can't be opened: %s.", gs_error_text(fd));
            stop("", path_name(path), after);
        }
        return false;
    }
    clear_items(sf);
    while (gs_read_folder(fd, &info) == 1) {
        if (info.flags & GS_FLAG_INVISIBLE)
            continue;
        bool app = strcmp(info.type, "APP") == 0;
        bool folder = (info.flags & GS_FLAG_FOLDER) && !app;
        if (!folder && !sf->saving && !type_listed(sf->types, info.type))
            continue;
        if (!add_item(sf, &info, folder))
            break;
    }
    gs_close(fd);
    sort_items(sf);
    strlcpy(sf->folder, path, sizeof(sf->folder));
    fill_list(sf);
    int at = 0;
    for (int i = 0; select && i < sf->count; i++)
        if (strcmp(sf->items[i].name, select) == 0)
            at = i;
    sf->files->value = at;
    sf->files->top = 0;
    sf->files_seen = at;
    sf->typed[0] = '\0';
    show_folder(sf);
    return true;
}

static void up_a_folder(struct sf *sf)
{
    if (at_root(sf->folder)) {
        print("\a");
        return;
    }
    char parent[SF_PATH], came_from[256];
    strlcpy(came_from, path_name(sf->folder), sizeof(came_from));
    parent_of(sf->folder, parent, sizeof(parent));
    go_to(sf, parent, came_from, false);
}

static struct sf_item *highlighted(struct sf *sf)
{
    int v = sf->files->value;
    return v >= 0 && v < sf->count ? &sf->items[v] : NULL;
}

static bool into_folder(struct sf *sf, struct sf_item *it)
{
    char path[SF_PATH];
    if (!join(path, sizeof(path), sf->folder, it->name)) {
        stop("The path to ", it->name, " is too long.");
        return false;
    }
    return go_to(sf, path, NULL, false);
}

/* ---- The sidebar ---- */

static void add_place(struct sf *sf, const char *shown, const char *path)
{
    struct gs_file_info info;
    if (sf->nplaces >= SF_PLACES || gs_info(path, &info) != GS_OK)
        return;
    char *p = tbx_strdup(path);
    if (!p)
        return;
    free(sf->place_path[sf->nplaces]);
    sf->place_path[sf->nplaces] = p;
    tb_list_set_row(sf->places, sf->nplaces, shown);
    sf->nplaces++;
}

/* Made at each run, so a disk that comes or goes would show. Today
 * there's one disk: gs_volume tells us its name. */
static void fill_places(struct sf *sf)
{
    sf->nplaces = 0;
    tb_list_set_count(sf->places, 0);
    char path[SF_PATH];
    struct gs_volume_info v;
    char root[300] = "";
    if (gs_volume(&v) == GS_OK)
        snprintf(root, sizeof(root), "/%s", v.name);
    if (sf->home[0]) {
        add_place(sf, "Home", sf->home);
        if (join(path, sizeof(path), sf->home, "Documents"))
            add_place(sf, "Documents", path);
        if (join(path, sizeof(path), sf->home, "Desktop"))
            add_place(sf, "Desktop", path);
    }
    if (root[0] && join(path, sizeof(path), root, "Apps"))
        add_place(sf, "Apps", path);
    if (root[0]) {
        char shown[300];
        snprintf(shown, sizeof(shown), "\xe2\x96\xaa %s", v.name);    /* ▪ */
        add_place(sf, shown, root);
    }
}

/* ---- Type-select: typing a name's first letters jumps to it ---- */

static void type_select(struct sf *sf, tb_control *list, int key)
{
    u64 now = gs_uptime();
    usize n = strlen(sf->typed);
    if (now - sf->typed_at > 1000)
        n = 0;
    sf->typed_at = now;
    if (n + 1 >= sizeof(sf->typed))
        return;
    sf->typed[n++] = (char)key;
    sf->typed[n] = '\0';
    int count = list == sf->files ? sf->count : sf->nplaces;
    for (int i = 0; i < count; i++) {
        const char *name = list == sf->files ? sf->items[i].name
                                             : path_name(sf->place_path[i]);
        if (list == sf->places && i == 0)
            name = "Home";
        usize k = 0;
        while (k < n && name[k] && lower((u8)name[k]) == lower((u8)sf->typed[k]))
            k++;
        if (k == n) {
            list->value = i;
            return;
        }
    }
    print("\a");
}

/* ---- Finishing ---- */

/* Puts folder/name into the program's buffer, if it fits. */
static bool give_back(struct sf *sf, const char *name)
{
    char path[SF_PATH + 256];
    if (!join(path, sizeof(path), sf->folder, name) || strlen(path) + 1 > sf->max) {
        stop("The path to ", name, " is too long for this program.");
        return false;
    }
    strlcpy(sf->out, path, sf->max);
    strlcpy(last_folder, sf->folder, sizeof(last_folder));
    return true;
}

/* Checks a name typed for Save or New Folder. */
static bool good_name(const char *name)
{
    bool blank = true;
    for (const char *s = name; *s; s++)
        if (*s != ' ')
            blank = false;
    if (blank) {
        print("\a");
        return false;
    }
    if (strchr(name, '/')) {
        tb_alert(TB_STOP, "A name can't have a / in it.", "OK");
        return false;
    }
    if (strlen(name) > 255) {
        tb_alert(TB_STOP, "That name is too long. Names can be up to 255 bytes "
                 "(a letter like \xc3\xa9 takes two).", "OK");
        return false;
    }
    return true;
}

/* May we add something to the folder we're in? */
static bool may_add_here(struct sf *sf)
{
    struct gs_file_info here;
    if (gs_info(sf->folder, &here) == GS_OK && !allowed(&here, GS_PERM_CREATE)) {
        stop("You can't add anything to ", path_name(sf->folder),
             ": you don't have C access to it.");
        return false;
    }
    return true;
}

/* ---- The type drop-down (tb_save_file_typed) ---- */

/* The n-th of a list split by '|', or "" past its end. */
static void nth_of(const char *list, int n, char *out, usize max)
{
    out[0] = '\0';
    for (int i = 0; list && *list; i++) {
        const char *bar = strchr(list, '|');
        usize len = bar ? (usize)(bar - list) : strlen(list);
        if (i == n) {
            if (len >= max)
                len = max - 1;
            memcpy(out, list, len);
            out[len] = '\0';
            return;
        }
        if (!bar)
            return;
        list = bar + 1;
    }
}

static bool same_letters(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        char x = *a >= 'A' && *a <= 'Z' ? (char)(*a + 32) : *a;
        char y = *b >= 'A' && *b <= 'Z' ? (char)(*b + 32) : *b;
        if (x != y)
            return false;
    }
    return *a == *b;
}

/* Where a name's extension starts (after its last dot), or NULL. A dot
 * at the start (".profile") isn't one. */
static char *extension_of(char *name)
{
    char *dot = NULL;
    for (char *c = name + 1; *c; c++)
        if (*c == '.')
            dot = c;
    return dot && dot[1] ? dot + 1 : NULL;
}

/* The choice whose extension is `ext`, or -1. */
static int choice_for(struct sf *sf, const char *ext)
{
    int count = 1;
    for (const char *s = sf->exts; *s; s++)
        count += *s == '|';
    char e[16];
    for (int i = 0; i < count; i++) {
        nth_of(sf->exts, i, e, sizeof(e));
        if (e[0] && same_letters(e, ext))
            return i;
    }
    return -1;
}

/* A new choice in the drop-down: the name's extension changes to match
 * ("notes.txt" to "notes.bas"), and the part before it is selected. */
static void type_chosen(struct sf *sf)
{
    char name[300], ext[16];
    tb_get_text(sf->field, name, sizeof(name));
    nth_of(sf->exts, tb_get_value(sf->type_dropdown), ext, sizeof(ext));
    if (!ext[0])
        return;
    char *old = extension_of(name);
    if (old)
        *old = '\0';
    else if (name[0])
        strlcat(name, ".", sizeof(name));
    else
        return;
    strlcat(name, ext, sizeof(name));
    tb_set_text(sf->field, name);
    tb_focus(sf->field);
    tb_text_select(sf->field->te, 0, strlen(name) - strlen(ext) - 1);
}

/* At Save: a name with one of the choices' extensions picks that choice
 * (the name wins); one with none gets the chosen one's. */
static void match_type(struct sf *sf, char *name, usize max)
{
    char *ext = extension_of(name);
    if (ext) {
        int i = choice_for(sf, ext);
        if (i >= 0)
            tb_set_value(sf->type_dropdown, i);
        return;
    }
    char want[16];
    nth_of(sf->exts, tb_get_value(sf->type_dropdown), want, sizeof(want));
    if (want[0] && strlen(name) + strlen(want) + 2 <= max) {
        strlcat(name, ".", max);
        strlcat(name, want, max);
        tb_set_text(sf->field, name);
    }
}

static bool try_save(struct sf *sf)
{
    char name[300];
    tb_get_text(sf->field, name, sizeof(name));
    if (!good_name(name))
        return false;
    if (sf->exts)
        match_type(sf, name, sizeof(name));
    char path[SF_PATH + 256];
    if (!join(path, sizeof(path), sf->folder, name)) {
        stop("The path to ", name, " is too long.");
        return false;
    }
    struct gs_file_info info;
    if (gs_info(path, &info) != GS_OK)
        return may_add_here(sf) && give_back(sf, name);

    if (info.flags & GS_FLAG_FOLDER) {
        stop("There's already a folder called ", name, " here. Choose another name.");
        return false;
    }
    if (info.flags & GS_FLAG_LOCKED) {
        stop("", name, " is locked, so it can't be replaced.");
        return false;
    }
    if (!allowed(&info, GS_PERM_UPDATE)) {
        stop("You can't replace ", name, ": you don't have U access to it.");
        return false;
    }
    char m[400];
    snprintf(m, sizeof(m), "\xe2\x80\x9c%s\xe2\x80\x9d is already here.\nReplace it?", name);
    if (tb_alert(TB_CAUTION, m, "Replace|Cancel") != 0)
        return false;
    return give_back(sf, name);
}

static void new_folder(struct sf *sf)
{
    if (!may_add_here(sf))
        return;
    if (!new_folder_dialog) {
        new_folder_dialog = tb_new_dialog("New Folder", 3, 40);
        tb_new_label(new_folder_dialog, 0, 1, 39, "Name of the new folder:");
        new_folder_field = tb_new_field(new_folder_dialog, 2, 0, 40, "");
        tb_new_button(new_folder_dialog, TB_BUTTON_ROW, 0, "Cancel", 0);
        tb_new_button(new_folder_dialog, TB_BUTTON_ROW, 0, "Create", TB_BUTTON_DEFAULT);
    }
    tb_set_text(new_folder_field, "untitled folder");
    tb_focus(new_folder_field);
    for (;;) {
        if (tb_run_dialog(new_folder_dialog) != 1)
            return;
        char name[300], path[SF_PATH + 256];
        tb_get_text(new_folder_field, name, sizeof(name));
        if (!good_name(name))
            continue;
        if (!join(path, sizeof(path), sf->folder, name)) {
            stop("The path to ", name, " is too long.");
            continue;
        }
        struct gs_file_info info;
        if (gs_info(path, &info) == GS_OK) {
            stop("There's already something called ", name, " here.");
            continue;
        }
        int err = gs_create_folder(path);
        if (err != GS_OK) {
            char after[160];
            snprintf(after, sizeof(after), " couldn't be made: %s.", gs_error_text(err));
            stop("", name, after);
            continue;
        }
        go_to(sf, path, NULL, false);
        tb_focus(sf->field);
        return;
    }
}

/* ---- The hooks tbd_run calls ---- */

/* Save: the field starts with the name selected up to its last dot,
 * so typing replaces "notes" and keeps ".txt" (as macOS does). */
static void started(void *data)
{
    struct sf *sf = data;
    if (!sf->saving) {
        tb_focus(sf->files);
        return;
    }
    tb_focus(sf->field);
    const char *name = sf->pending_name;
    const char *dot = NULL;
    for (const char *s = name; *s; s++)
        if (*s == '.' && s != name)
            dot = s;
    if (dot)
        tb_text_select(sf->field->te, 0, (usize)(dot - name));
}

/* After any key: if the sidebar's highlight moved, go there; in Save,
 * if the file list's moved onto a file, put its name in the field. */
static void notice_moves(struct sf *sf)
{
    if (sf->places->value != sf->places_seen && sf->places->value >= 0) {
        sf->places_seen = sf->places->value;
        go_to(sf, sf->place_path[sf->places->value], NULL, false);
    }
    if (sf->files->value != sf->files_seen) {
        sf->files_seen = sf->files->value;
        struct sf_item *it = highlighted(sf);
        if (sf->saving && tbw_focus(sf->d) == sf->files && it && !it->folder)
            tb_set_text(sf->field, it->name);
    }
}

static bool on_key(int key, void *data)
{
    struct sf *sf = data;
    tb_control *f = tbw_focus(sf->d);
    if (f != sf->files && f != sf->places)
        return false;
    if (f == sf->files) {
        if (key == GS_KEY_LEFT || key == GS_KEY_BACKSPACE) {
            up_a_folder(sf);
            return true;
        }
        if (key == GS_KEY_RIGHT) {
            struct sf_item *it = highlighted(sf);
            if (it && it->folder)
                into_folder(sf, it);
            else
                print("\a");
            return true;
        }
    } else if (key == GS_KEY_RIGHT) {
        tb_focus(sf->files);
        return true;
    }
    if (key > ' ' && key < 0x7f) {
        type_select(sf, f, key);
        notice_moves(sf);
        return true;
    }
    return false;
}

static int after(tb_event *e, void *data)
{
    struct sf *sf = data;
    notice_moves(sf);
    if (e->kind != TB_EVENT_CONTROL)
        return TBD_GO_ON;

    tb_control *c = e->control;
    if (c == sf->places) {
        if (sf->places->value >= 0 && strcmp(sf->place_path[sf->places->value], sf->folder))
            go_to(sf, sf->place_path[sf->places->value], NULL, false);
        tb_focus(sf->files);
        return TBD_GO_ON;
    }
    if (c == sf->files || c == sf->open_button) {
        struct sf_item *it = highlighted(sf);
        if (!it) {
            print("\a");
        } else if (it->folder) {
            into_folder(sf, it);
        } else if (!sf->saving) {
            if (give_back(sf, it->name))
                return 0;
        } else {
            tb_set_text(sf->field, it->name);
            tb_focus(sf->field);
        }
        return TBD_GO_ON;
    }
    if (c == sf->save_button) {
        if (!try_save(sf))
            return TBD_GO_ON;
        if (sf->choice)
            *sf->choice = tb_get_value(sf->type_dropdown);
        return 0;
    }
    if (c == sf->type_dropdown) {
        type_chosen(sf);
        return TBD_GO_ON;
    }
    if (c == sf->new_button) {
        new_folder(sf);
        return TBD_GO_ON;
    }
    if (c->kind == TBC_BUTTON)
        return -1;                   /* Cancel */
    return TBD_GO_ON;
}

/* ---- Making and sizing the dialogs ---- */

static void make(struct sf *sf, bool saving)
{
    sf->saving = saving;
    sf->d = tb_new_dialog(saving ? "Save" : "Open", 10, 60);
    sf->prompt = tb_new_label(sf->d, 0, 1, 60, "");     /* in line with the lists */
    if (saving)
        sf->field = tb_new_field(sf->d, 1, 0, 60, "");
    sf->places = tb_new_list(sf->d, 3, 0, 6, 14, "Places", NULL);
    static const int widths[] = { 30, 7, 0 };
    sf->files = tb_new_list(sf->d, 3, 16, 6, 44, "Name|Type|Size", widths);
    if (saving) {
        sf->type_label = tb_new_label(sf->d, 2, 1, 6, "Type:");
        sf->type_dropdown = tb_new_dropdown(sf->d, 2, 7, 0, "");
        tb_show_control(sf->type_label, false);
        tb_show_control(sf->type_dropdown, false);
        sf->new_button = tb_new_button(sf->d, TB_BUTTON_ROW, 0, "New Folder", 0);
    }
    tb_new_button(sf->d, TB_BUTTON_ROW, 0, "Cancel", 0);
    if (saving)
        sf->save_button = tb_new_button(sf->d, TB_BUTTON_ROW, 0, "Save", TB_BUTTON_DEFAULT);
    else
        sf->open_button = tb_new_button(sf->d, TB_BUTTON_ROW, 0, "Open", TB_BUTTON_DEFAULT);
    tb_set_key_bar(sf->d, "\xe2\x86\x90 Up a folder  \xe2\x86\x92 Into a folder  "
                          "Tab Next  Esc Cancel");
}

/* Sizes the dialog to the screen as it is now: as big as fits, up to
 * 84 columns by 18 rows of content (a dialog, not a whole screen). */
static void place(struct sf *sf)
{
    int rows, cols;
    tb_screen_size(&rows, &cols);
    int w = cols - 4;
    if (w > 84) w = 84;
    if (w < 30) w = 30;
    int h = rows - 10;              /* the frame, strip, title, folder, buttons, keys */
    if (h > 18) h = 18;
    if (h < 6) h = 6;
    sf->d->rows = h;
    sf->d->columns = w;

    int top = sf->saving ? (sf->exts ? 4 : 3) : 2;    /* the type drop-down: a row more */
    int side = w >= 50 ? 16 : 13;   /* room for "Documents", "▪ Main Drive" */
    sf->prompt->columns = w - 1;
    if (sf->field) {
        sf->field->column = 1;      /* inside its [ ] */
        sf->field->columns = w - 2;
    }
    sf->places->row = sf->files->row = top;
    sf->places->rows = sf->files->rows = h - top;
    sf->places->columns = side - 2;
    sf->files->column = side;
    sf->files->columns = w - side;
    int name = w - side - 7 - 9;    /* Type 7, Size the 9 left */
    sf->files->widths[0] = name > 8 ? name : 8;
    sf->files->widths[1] = 7;
    tbx_invalidate();
}

static bool run(struct sf *sf, const char *prompt, char *path, usize max)
{
    if (!path || max == 0)
        return false;
    place(sf);
    tb_set_text(sf->prompt, prompt ? prompt : sf->saving ? "Save as:" : "Open which file?");
    sf->out = path;
    sf->max = max;
    struct tbd_hooks h = { started, on_key, after, sf };
    return tbd_run(sf->d, &h) == 0;
}

/* Shows the folder to start in: `wanted` if given and readable, else
 * the last one used, Documents, home, or the disk. */
static void start_in(struct sf *sf, const char *wanted)
{
    char documents[SF_PATH] = "";
    if (!sf->home[0] || !join(documents, sizeof(documents), sf->home, "Documents"))
        documents[0] = '\0';
    const char *tries[] = { wanted, last_folder, documents, sf->home };
    for (usize i = 0; i < sizeof(tries) / sizeof(tries[0]); i++)
        if (tries[i] && tries[i][0] && go_to(sf, tries[i], NULL, true))
            return;
    for (int i = sf->nplaces - 1; i >= 0; i--)          /* the disk is last */
        if (go_to(sf, sf->place_path[i], NULL, true))
            return;
}

bool tb_open_file(const char *prompt, const char *types, char *path, usize max)
{
    struct sf *sf = &open_sf;
    if (!sf->d)
        make(sf, false);
    sf->types = types;
    /* The places are needed before choosing where to start. */
    if (gs_get_home(sf->home, sizeof(sf->home)) != GS_OK)
        sf->home[0] = '\0';
    fill_places(sf);
    start_in(sf, NULL);
    tb_focus(sf->files);
    return run(sf, prompt, path, max);
}

bool tb_save_file(const char *prompt, const char *suggested, char *path, usize max)
{
    return tb_save_file_typed(prompt, suggested, NULL, NULL, NULL, path, max);
}

bool tb_save_file_typed(const char *prompt, const char *suggested, const char *names,
                        const char *extensions, int *choice, char *path, usize max)
{
    struct sf *sf = &save_sf;
    if (!sf->d)
        make(sf, true);
    bool typed = names && names[0] && extensions && choice;
    sf->exts = typed ? extensions : NULL;
    sf->choice = typed ? choice : NULL;
    tb_show_control(sf->type_label, typed);
    tb_show_control(sf->type_dropdown, typed);
    if (typed) {
        tb_set_text(sf->type_dropdown, names);
        tb_set_value(sf->type_dropdown, *choice >= 0 ? *choice : 0);
    }
    if (gs_get_home(sf->home, sizeof(sf->home)) != GS_OK)
        sf->home[0] = '\0';
    fill_places(sf);

    /* "notes.txt", or "/Main Drive/Users/paul/notes.txt" for Save As on
     * a file already open: then start in its folder. */
    const char *name = suggested ? path_name(suggested) : "";
    char wanted[SF_PATH] = "";
    if (suggested && name != suggested) {
        char folder[SF_PATH];
        usize n = (usize)(name - suggested);
        if (n >= sizeof(folder))
            n = sizeof(folder) - 1;
        memcpy(folder, suggested, n);
        folder[n] = '\0';
        if (n > 1 && folder[n - 1] == '/')
            folder[n - 1] = '\0';
        if (folder[0] == '/') {
            strlcpy(wanted, folder, sizeof(wanted));
        } else {
            char prefix[SF_PATH] = "";
            gs_get_prefix(prefix, sizeof(prefix));
            join(wanted, sizeof(wanted), prefix, folder);
        }
    }
    start_in(sf, wanted);
    strlcpy(sf->pending_name, name, sizeof(sf->pending_name));
    tb_set_text(sf->field, name);
    return run(sf, prompt, path, max);
}
