/* Scout: browse the boot volume and open applications from a Toolbox list. */
#include "toolbox.h"
#include "access_text.h"
#include "accounts.h"
#include "date.h"
#include "icons.h"
#include "ink.h"

#define SCOUT_PATH 1024

enum { OPEN, UP, HOME, APPS, DISK, QUIT };

struct scout {
    tb_window *window;
    tb_control *list;
    tb_menu *file, *jump;
    char folder[SCOUT_PATH], root[257], home[SCOUT_PATH];
    struct gs_file_info *items;
    int count;
    bool icons;                     /* on the desktop: the list shows icons */
};

/* ---- Icons (docs/scout-spec.md, "Where Scout lives, and its icons") ----
 * Every icon read is kept, keyed by its file's path and the date it was
 * last changed, so going back to a folder reads nothing again. One Ink
 * can't read is kept as NULL, so it isn't tried again until it changes.
 * A changed icon is read again as a new entry: the old picture stays
 * until Scout quits, as rows may still point at it. */

struct icon {
    char *path;
    u64 modified;
    ink_picture *picture;           /* NULL: Ink couldn't read it */
};

static struct icon *icons;
static int icon_count, icon_room;

static const ink_picture *icon_file(const char *path)
{
    struct gs_file_info info;
    if (gs_info(path, &info) != GS_OK || (info.flags & GS_FLAG_FOLDER) ||
        info.size == 0 || info.size > GS_ICON_MAX)
        return NULL;
    for (int i = 0; i < icon_count; i++)
        if (icons[i].modified == info.modified && strcmp(icons[i].path, path) == 0)
            return icons[i].picture;
    if (icon_count == icon_room) {
        int room = icon_room ? icon_room * 2 : 32;
        struct icon *more = realloc(icons, (usize)room * sizeof(*more));
        if (!more)
            return NULL;
        icons = more;
        icon_room = room;
    }
    char *copy = malloc(strlen(path) + 1);
    if (!copy)
        return NULL;
    memcpy(copy, path, strlen(path) + 1);
    char why[120];
    struct icon *ic = &icons[icon_count++];
    ic->path = copy;
    ic->modified = info.modified;
    ic->picture = ink_open_picture(path, why, sizeof(why));
    return ic->picture;
}

static const ink_picture *standard_icon(const char *name)
{
    char path[SCOUT_PATH];
    gs_standard_icon(name, path, sizeof(path));
    return icon_file(path);
}

/* Its icon (icons.h), or the standard one if Ink can't read that. */
static const ink_picture *item_icon(const char *folder, const struct gs_file_info *item)
{
    char path[SCOUT_PATH];
    const char *fallback;
    gs_item_icon(folder, item, path, sizeof(path), &fallback);
    const ink_picture *pic = icon_file(path);
    return pic ? pic : standard_icon(fallback);
}

static void forget_icons(void)
{
    for (int i = 0; i < icon_count; i++) {
        if (icons[i].picture)
            ink_dispose_picture(icons[i].picture);
        free(icons[i].path);
    }
    free(icons);
}

static void show_error(const char *action, int err)
{
    char message[160];
    snprintf(message, sizeof(message), "%s: %s.", action, gs_error_text(err));
    tb_alert(TB_STOP, message, "OK");
}

static void set_detail_row(tb_control *list, int row, const struct gs_file_info *item)
{
    char name[sizeof(item->name)], owner[32], size[24] = "-";
    strlcpy(name, item->name, sizeof(name));
    /* The list API uses a vertical bar as its column separator. */
    for (char *p = name; *p; p++)
        if (*p == '|')
            *p = '/';

    if (!(item->flags & GS_FLAG_FOLDER))
        snprintf(size, sizeof(size), "%lu", item->size + item->resource_size);
    struct date_time modified;
    date_from_seconds(item->modified, &modified);
    user_name(item->owner, owner, sizeof(owner));

    u32 permissions = item->permissions;
    char own[6], group[6], other[6];
    access_block_text(permissions >> GS_PERM_OWNER_SHIFT, own);
    access_block_text(permissions >> GS_PERM_GROUP_SHIFT, group);
    access_block_text(permissions, other);

    char cells[448];
    snprintf(cells, sizeof(cells),
             "%s|%s|%s|%04d-%02d-%02d %02d:%02d|%s|%s|%s %s %s|%s%s",
             name, item->type, size, modified.year, modified.month, modified.day,
             modified.hour, modified.minute, owner, group_name(item->group),
             own, group, other,
             permissions & GS_PERM_RUN_AS_OWNER ? "Runs as owner " : "",
             item->flags & GS_FLAG_LOCKED ? "Locked" : "");
    tb_list_set_row(list, row, cells);
}

static int browse(struct scout *s, const char *path)
{
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return fd;

    struct gs_file_info entry, *items = NULL;
    int result, count = 0, room = 0;
    while ((result = gs_read_folder(fd, &entry)) == 1) {
        if (entry.flags & GS_FLAG_INVISIBLE)
            continue;
        if (count == room) {
            if (room > 0x3fffffff) {
                result = GS_ERR_NO_MEMORY;
                break;
            }
            room = room ? room * 2 : 16;
            void *next = realloc(items, (usize)room * sizeof(*items));
            if (!next) {
                result = GS_ERR_NO_MEMORY;
                break;
            }
            items = next;
        }
        items[count++] = entry;
    }
    gs_close(fd);
    if (result < 0) {
        free(items);
        return result;
    }

    free(s->items);
    s->items = items;
    s->count = count;
    strlcpy(s->folder, path, sizeof(s->folder));
    tb_set_title(s->window, path_name(path));
    char info[SCOUT_PATH + 32];
    snprintf(info, sizeof(info), "%d items  %s", count, path);
    tb_set_info(s->window, info);

    tb_list_set_count(s->list, 0);
    for (int i = 0; i < count; i++) {
        set_detail_row(s->list, i, &items[i]);
        if (s->icons)
            tb_list_set_icon(s->list, i, item_icon(path, &items[i]));
    }
    tb_set_value(s->list, 0);
    return GS_OK;
}

static int open_selection(struct scout *s)
{
    int row = tb_get_value(s->list);
    if (row < 0 || row >= s->count)
        return GS_OK;

    const struct gs_file_info *entry = &s->items[row];
    char path[SCOUT_PATH];
    if (strlen(s->folder) + 1 + strlen(entry->name) >= sizeof(path))
        return GS_ERR_BAD_NAME;
    path_join(path, sizeof(path), s->folder, entry->name);
    bool app = strcmp(entry->type, "APP") == 0;
    if (!app && (entry->flags & GS_FLAG_FOLDER))
        return browse(s, path);

    if (!app && strcmp(entry->type, "BIN") != 0) {
        tb_alert(TB_NOTE, "Opening documents will come in a later step.", "OK");
        return GS_OK;
    }
    if (!gs_on_desktop()) {
        tb_alert(TB_NOTE, "Start Scout with open scout to launch apps on the desktop.", "OK");
        return GS_OK;
    }
    char *args[] = {path, NULL};
    return gs_spawn_on_desktop(path, 1, args);
}

static int go_to(struct scout *s, int action)
{
    char path[SCOUT_PATH];
    switch (action) {
    case UP:
        if (strcmp(s->folder, s->root) == 0)
            return GS_OK;
        strlcpy(path, s->folder, sizeof(path));
        path[path_name(path) - path - 1] = '\0';
        return browse(s, path);
    case HOME:
        return s->home[0] ? browse(s, s->home) : GS_ERR_NOT_FOUND;
    case APPS:
        path_join(path, sizeof(path), s->root, "Apps");
        return browse(s, path);
    case DISK:
        return browse(s, s->root);
    }
    return GS_OK;
}

int main(void)
{
    struct scout s = {0};
    struct gs_volume_info volume;
    int err = gs_volume(&volume);
    if (err < 0) {
        eprintf("Scout: %s.\n", gs_error_text(err));
        return 1;
    }
    snprintf(s.root, sizeof(s.root), "/%s", volume.name);
    if (gs_get_home(s.home, sizeof(s.home)) < 0)
        s.home[0] = '\0';
    if (!tb_start())
        return 1;

    /* On the desktop the Name column has two more cells, for the icons. */
    s.icons = gs_on_desktop();
    static const int widths[] = {25, 6, 15, 18, 11, 8, 18, 0};
    static const int icon_widths[] = {27, 6, 15, 18, 11, 8, 18, 0};
    s.window = tb_new_window("Scout", 18, s.icons ? 128 : 126, TB_WINDOW_CLOSE);
    s.list = tb_new_list(s.window, 1, 1, 0, 0,
                         "Name|Type|Size (B)|Modified|Owner|Group|Access|Flags",
                         s.icons ? icon_widths : widths);
    s.file = tb_new_menu("File");
    s.jump = tb_new_menu("Jump");
    if (!s.window || !s.list || !s.file || !s.jump) {
        tb_end();
        return 1;
    }

    int open = tb_add_item(s.file, "Open", 'O', 0);
    int quit = tb_add_item(s.file, "Quit Scout", 'Q', 0);
    int up = tb_add_item(s.jump, "Up a Folder", 0, 0);
    int home = tb_add_item(s.jump, "Home", 0, 0);
    int apps = tb_add_item(s.jump, "Apps", 0, 0);
    int disk = tb_add_item(s.jump, volume.name, 0, 0);
    if (s.icons)
        tb_list_icons(s.list, true);
    tb_menu *menus[] = {s.file, s.jump};
    tb_set_menu_bar(s.window, menus, 2);
    tb_show_window(s.window);
    tb_focus(s.list);

    err = browse(&s, s.root);
    if (err < 0)
        show_error("Couldn't read the disk", err);

    tb_event event;
    while (err >= 0 && tb_next_event(&event, TB_FOREVER)) {
        int action = -1;
        if (event.kind == TB_EVENT_CLOSE || event.kind == TB_EVENT_QUIT)
            break;
        if (event.kind == TB_EVENT_CONTROL && event.control == s.list)
            action = OPEN;
        if (event.kind == TB_EVENT_KEY &&
            (event.key == GS_KEY_LEFT || event.key == GS_KEY_BACKSPACE))
            action = UP;
        if (event.kind == TB_EVENT_MENU && event.menu == s.file) {
            if (event.item == open) action = OPEN;
            if (event.item == quit) action = QUIT;
        }
        if (event.kind == TB_EVENT_MENU && event.menu == s.jump) {
            if (event.item == up) action = UP;
            if (event.item == home) action = HOME;
            if (event.item == apps) action = APPS;
            if (event.item == disk) action = DISK;
        }
        if (action == QUIT)
            break;
        int result = action == OPEN ? open_selection(&s) : go_to(&s, action);
        if (result < 0)
            show_error("Couldn't open the selection", result);
    }

    free(s.items);
    tb_end();
    forget_icons();
    return err < 0;
}
