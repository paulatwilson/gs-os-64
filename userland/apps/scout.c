/* Scout: browse the boot volume and open applications from a Toolbox list. */
#include "toolbox.h"
#include "access_text.h"
#include "accounts.h"
#include "date.h"
#include "icons.h"
#include "ink.h"
#include "names.h"

#define SCOUT_PATH 1024

enum { OPEN, NEW_FOLDER, RENAME, GET_INFO, UP, HOME, APPS, DISK, QUIT };
enum { NAME, TYPE, SIZE, MODIFIED, OWNER, GROUP, ACCESS, FLAGS, COLUMN_COUNT };
enum { FOLDER_ENTRY, SHARED_APP, PERSONAL_APP, SYSTEM_APP };

struct scout_item {
    struct gs_file_info info;
    int origin;
    bool name_clash;
};

struct listing {
    struct scout_item *items;
    int count, room;
};

struct scout {
    tb_window *window;
    tb_control *list;
    tb_menu *file, *jump;
    char folder[SCOUT_PATH], root[257], home[SCOUT_PATH];
    struct scout_item *items;
    int count;
    bool icons;                     /* on the desktop: the list shows icons */
    bool apps_view;
    struct gs_names_where places;
    int sort_column;
    bool descending;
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

static void format_date(u64 seconds, char *out, usize size)
{
    struct date_time d;
    date_from_seconds(seconds, &d);
    snprintf(out, size, "%04d-%02d-%02d %02d:%02d", d.year, d.month, d.day, d.hour, d.minute);
}

static void format_access(u32 permissions, char out[18])
{
    access_block_text(permissions >> GS_PERM_OWNER_SHIFT, out);
    out[5] = ' ';
    access_block_text(permissions >> GS_PERM_GROUP_SHIFT, out + 6);
    out[11] = ' ';
    access_block_text(permissions, out + 12);
}

static const char *item_folder(const struct scout *s, const struct scout_item *item)
{
    switch (item->origin) {
    case SHARED_APP:   return s->places.apps;
    case PERSONAL_APP: return s->places.home_apps;
    case SYSTEM_APP:   return s->places.utilities;
    default:           return s->folder;
    }
}

static void set_detail_row(tb_control *list, int row, const struct scout_item *entry)
{
    const struct gs_file_info *item = &entry->info;
    char name[sizeof(item->name) + 16], owner[32], size[24] = "-";
    static const char *const origins[] = {"", "Shared: ", "Personal: ", "System: "};
    snprintf(name, sizeof(name), "%s%s", entry->name_clash ? origins[entry->origin] : "",
             item->name);
    /* The list API uses a vertical bar as its column separator. */
    for (char *p = name; *p; p++)
        if (*p == '|')
            *p = '/';

    if (!(item->flags & GS_FLAG_FOLDER))
        snprintf(size, sizeof(size), "%lu", item->size + item->resource_size);
    char modified[24], access[18];
    format_date(item->modified, modified, sizeof(modified));
    format_access(item->permissions, access);
    user_name(item->owner, owner, sizeof(owner));

    char cells[464];
    snprintf(cells, sizeof(cells),
             "%s|%s|%s|%s|%s|%s|%s|%s%s",
             name, item->type, size, modified, owner, group_name(item->group), access,
             item->permissions & GS_PERM_RUN_AS_OWNER ? "Runs as owner " : "",
             item->flags & GS_FLAG_LOCKED ? "Locked" : "");
    tb_list_set_row(list, row, cells);
}

static int compare_number(u64 a, u64 b)
{
    return (a > b) - (a < b);
}

static int compare_column(const struct gs_file_info *a, const struct gs_file_info *b, int column)
{
    switch (column) {
    case TYPE:
        return strcmp(a->type, b->type);
    case SIZE: {
        bool a_blank = a->flags & GS_FLAG_FOLDER;
        bool b_blank = b->flags & GS_FLAG_FOLDER;
        if (a_blank || b_blank)
            return compare_number(b_blank, a_blank);
        return compare_number(a->size + a->resource_size, b->size + b->resource_size);
    }
    case MODIFIED:
        return compare_number(a->modified, b->modified);
    case OWNER: {
        if (a->owner == b->owner)
            return 0;
        char first[32], second[32];
        user_name(a->owner, first, sizeof(first));
        user_name(b->owner, second, sizeof(second));
        return strcmp(first, second);
    }
    case GROUP:
        return strcmp(group_name(a->group), group_name(b->group));
    case ACCESS:
        return compare_number(a->permissions & ~GS_PERM_RUN_AS_OWNER,
                              b->permissions & ~GS_PERM_RUN_AS_OWNER);
    case FLAGS:
        return compare_number((a->flags & GS_FLAG_LOCKED) +
                              (a->permissions & GS_PERM_RUN_AS_OWNER),
                              (b->flags & GS_FLAG_LOCKED) +
                              (b->permissions & GS_PERM_RUN_AS_OWNER));
    default:
        return strcmp(a->name, b->name);
    }
}

static int folded_name(const char *a, const char *b)
{
    while (*a || *b) {
        int x = (u8)*a++, y = (u8)*b++;
        if (x >= 'A' && x <= 'Z')
            x += 'a' - 'A';
        if (y >= 'A' && y <= 'Z')
            y += 'a' - 'A';
        if (x != y)
            return x - y;
    }
    return 0;
}

static void sort_items(struct scout *s, int column, bool descending)
{
    if (column < 0)
        return;

    /* Shell sort uses constant extra space and keeps records intact. */
    for (int gap = s->count / 2; gap; gap /= 2) {
        for (int i = gap; i < s->count; i++) {
            struct scout_item item = s->items[i];
            int j = i;
            while (j >= gap) {
                const struct scout_item *previous = &s->items[j - gap];
                int order = s->apps_view && column == NAME ?
                    folded_name(previous->info.name, item.info.name) :
                    compare_column(&previous->info, &item.info, column);
                if (!order)
                    order = strcmp(previous->info.name, item.info.name);
                if (!order)
                    order = previous->origin - item.origin;
                if (descending ? order >= 0 : order <= 0)
                    break;
                s->items[j] = *previous;
                j -= gap;
            }
            s->items[j] = item;
        }
    }
}

static void fill_list(struct scout *s, const char *selected, int origin)
{
    int row = 0;
    tb_list_set_count(s->list, 0);
    for (int i = 0; i < s->count; i++) {
        const struct scout_item *item = &s->items[i];
        set_detail_row(s->list, i, item);
        if (s->icons)
            tb_list_set_icon(s->list, i, item_icon(item_folder(s, item), &item->info));
        if (selected && origin == item->origin && strcmp(selected, item->info.name) == 0)
            row = i;
    }
    tb_set_value(s->list, row);
}

static void sort_by(struct scout *s, int column)
{
    char selected[sizeof(s->items[0].info.name)];
    int row = tb_get_value(s->list);
    int origin = FOLDER_ENTRY;
    selected[0] = '\0';
    if (row >= 0 && row < s->count) {
        strlcpy(selected, s->items[row].info.name, sizeof(selected));
        origin = s->items[row].origin;
    }
    int previous = s->apps_view && s->sort_column < 0 ? NAME : s->sort_column;
    s->descending = previous == column && !s->descending;
    s->sort_column = column;
    sort_items(s, column, s->descending);
    fill_list(s, selected, origin);
    tb_list_set_sort(s->list, column, s->descending);
}

static int read_listing(struct listing *list, const char *path, int origin)
{
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return fd;

    struct gs_file_info entry;
    int result;
    while ((result = gs_read_folder(fd, &entry)) == 1) {
        if (entry.flags & GS_FLAG_INVISIBLE)
            continue;
        if (origin != FOLDER_ENTRY &&
            (!(entry.flags & GS_FLAG_FOLDER) || strcmp(entry.type, "APP") != 0))
            continue;
        if (list->count == list->room) {
            if (list->room > 0x3fffffff) {
                result = GS_ERR_NO_MEMORY;
                break;
            }
            int room = list->room ? list->room * 2 : 16;
            void *next = realloc(list->items, (usize)room * sizeof(*list->items));
            if (!next) {
                result = GS_ERR_NO_MEMORY;
                break;
            }
            list->items = next;
            list->room = room;
        }
        list->items[list->count++] = (struct scout_item){.info = entry, .origin = origin};
    }
    gs_close(fd);
    return result;
}

static void take_listing(struct scout *s, const struct listing *list, const char *path)
{
    free(s->items);
    s->items = list->items;
    s->count = list->count;
    s->apps_view = path == NULL;
    if (path && path != s->folder)
        strlcpy(s->folder, path, sizeof(s->folder));
    tb_set_title(s->window, path ? path_name(path) : "Apps");
    char info[SCOUT_PATH + 32];
    if (path)
        snprintf(info, sizeof(info), "%d items  %s", s->count, path);
    else
        snprintf(info, sizeof(info), "%d apps", s->count);
    tb_set_info(s->window, info);
}

static int browse(struct scout *s, const char *path, const char *selected)
{
    struct listing list = {0};
    int result = read_listing(&list, path, FOLDER_ENTRY);
    if (result < 0) {
        free(list.items);
        return result;
    }
    take_listing(s, &list, path);
    sort_items(s, s->sort_column, s->descending);
    tb_list_set_sort(s->list, s->sort_column, s->descending);
    fill_list(s, selected, FOLDER_ENTRY);
    return GS_OK;
}

static int browse_apps(struct scout *s)
{
    struct listing list = {0};
    const char *folders[] = {s->places.apps, s->home[0] ? s->places.home_apps : NULL,
                             s->places.utilities};
    for (int i = 0; i < 3; i++) {
        if (!folders[i])
            continue;
        int result = read_listing(&list, folders[i], SHARED_APP + i);
        if (result < 0 && result != GS_ERR_NOT_FOUND && result != GS_ERR_DENIED) {
            free(list.items);
            return result;
        }
    }
    take_listing(s, &list, NULL);
    sort_items(s, NAME, false);
    for (int i = 1; i < s->count; i++) {
        if (folded_name(s->items[i - 1].info.name, s->items[i].info.name) == 0) {
            s->items[i - 1].name_clash = true;
            s->items[i].name_clash = true;
        }
    }
    int column = s->sort_column < 0 ? NAME : s->sort_column;
    if (column != NAME || s->descending)
        sort_items(s, column, s->descending);
    tb_list_set_sort(s->list, column, s->descending);
    fill_list(s, NULL, FOLDER_ENTRY);
    return GS_OK;
}

static const struct scout_item *selected_item(const struct scout *s)
{
    int row = tb_get_value(s->list);
    return row >= 0 && row < s->count ? &s->items[row] : NULL;
}

static bool child_path(const char *folder, const char *name, char path[SCOUT_PATH])
{
    if (strlen(folder) + 1 + strlen(name) >= SCOUT_PATH)
        return false;
    path_join(path, SCOUT_PATH, folder, name);
    return true;
}

static void change_name(struct scout *s, const struct gs_file_info *item)
{
    const char *title = item ? "Rename" : "New Folder";
    const char *failure = item ? "Couldn't rename the item" : "Couldn't create the folder";
    char path[SCOUT_PATH];
    if (item && !child_path(s->folder, item->name, path)) {
        show_error(failure, GS_ERR_BAD_NAME);
        return;
    }
    tb_window *dialog = tb_new_dialog(title, 3, 40);
    if (!dialog) {
        show_error(failure, GS_ERR_NO_MEMORY);
        return;
    }
    tb_control *label = tb_new_label(dialog, 0, 0, 40,
                                     item ? "New name:" : "Name of the new folder:");
    tb_control *field = tb_new_field(dialog, 2, 0, 40, item ? item->name : "untitled folder");
    tb_control *cancel = tb_new_button(dialog, TB_BUTTON_ROW, 0, "Cancel", 0);
    tb_control *confirm = tb_new_button(dialog, TB_BUTTON_ROW, 0,
                                        item ? "Rename" : "Create", TB_BUTTON_DEFAULT);
    if (!label || !field || !cancel || !confirm) {
        tb_dispose_window(dialog);
        show_error(failure, GS_ERR_NO_MEMORY);
        return;
    }
    tb_focus(field);
    char name[sizeof(s->items[0].info.name) + 1];
    while (tb_run_dialog(dialog) == 1) {
        usize len = tb_get_text(field, name, sizeof(name));
        if (!len || len >= sizeof(s->items[0].info.name) || strchr(name, '/') ||
            strcmp(name, ".") == 0 || strcmp(name, "..") == 0 ||
            (!item && !child_path(s->folder, name, path))) {
            show_error(failure, GS_ERR_BAD_NAME);
            continue;
        }
        if (item && strcmp(item->name, name) == 0)
            break;
        int err = item ? gs_rename_in_folder(path, name) : gs_create_folder(path);
        if (err != GS_OK) {
            show_error(failure, err);
            continue;
        }
        const char *refresh_error = item ? "Item renamed, but couldn't refresh the list" :
                                           "Folder created, but couldn't refresh the list";
        err = browse(s, s->folder, name);
        if (err != GS_OK)
            show_error(refresh_error, err);
        break;
    }
    tb_dispose_window(dialog);
}

static int get_info(struct scout *s)
{
    const struct scout_item *item = selected_item(s);
    if (!item)
        return GS_OK;
    char path[SCOUT_PATH];
    const char *folder = item_folder(s, item);
    if (!child_path(folder, item->info.name, path))
        return GS_ERR_BAD_NAME;
    struct gs_file_info info;
    int err = gs_info(path, &info);
    if (err != GS_OK)
        return err;

    char created[24], modified[24], size[100], owner[32];
    format_date(info.created, created, sizeof(created));
    format_date(info.modified, modified, sizeof(modified));
    user_name(info.owner, owner, sizeof(owner));
    if (info.flags & GS_FLAG_FOLDER) {
        snprintf(size, sizeof(size), "Contains:  %lu items", info.items);
    } else {
        snprintf(size, sizeof(size), "Size:      %lu bytes\n           %lu data, %lu resource",
                 info.size + info.resource_size, info.size, info.resource_size);
    }
    char access[18];
    format_access(info.permissions, access);

    char details[SCOUT_PATH + 640];
    snprintf(details, sizeof(details),
             "Name:      %s\nType:      %s\n%s\nCreated:   %s\nModified:  %s\n"
             "Owner:     %s\nGroup:     %s\nAccess:    %s%s%s%s",
             info.name, info.type, size, created, modified, owner, group_name(info.group),
             access, info.permissions & GS_PERM_RUN_AS_OWNER ? "\nRuns as owner" : "",
             info.flags & GS_FLAG_LOCKED ? "\nLocked" : "",
             info.flags & GS_FLAG_INVISIBLE ? "\nHidden" : "");
    if (s->apps_view) {
        strlcat(details, "\nLocation:  ", sizeof(details));
        strlcat(details, folder, sizeof(details));
    }

    tb_window *dialog = tb_new_dialog("Get Info", 12, 60);
    if (!dialog)
        return GS_ERR_NO_MEMORY;
    tb_text *text = tb_new_text(dialog, 0, 0, 12, 60, TB_TEXT_READ_ONLY | TB_TEXT_WRAP);
    tb_control *done = tb_new_button(dialog, TB_BUTTON_ROW, 0, "OK", TB_BUTTON_DEFAULT);
    if (!text || !done || !tb_text_set(text, details, strlen(details))) {
        tb_dispose_window(dialog);
        return GS_ERR_NO_MEMORY;
    }
    tb_focus(done);
    tb_run_dialog(dialog);
    tb_dispose_window(dialog);
    return GS_OK;
}

static int open_selection(struct scout *s)
{
    const struct scout_item *item = selected_item(s);
    if (!item)
        return GS_OK;
    const struct gs_file_info *entry = &item->info;
    char path[SCOUT_PATH];
    if (!child_path(item_folder(s, item), entry->name, path))
        return GS_ERR_BAD_NAME;
    bool app = strcmp(entry->type, "APP") == 0;
    if (!app && (entry->flags & GS_FLAG_FOLDER))
        return browse(s, path, NULL);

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
        if (s->apps_view)
            return browse(s, s->folder, NULL);
        if (strcmp(s->folder, s->root) == 0)
            return GS_OK;
        strlcpy(path, s->folder, sizeof(path));
        path[path_name(path) - path - 1] = '\0';
        return browse(s, path, NULL);
    case HOME:
        return s->home[0] ? browse(s, s->home, NULL) : GS_ERR_NOT_FOUND;
    case APPS:
        return browse_apps(s);
    case DISK:
        return browse(s, s->root, NULL);
    }
    return GS_OK;
}

int main(void)
{
    struct scout s = {.sort_column = -1};
    struct gs_volume_info volume;
    int err = gs_volume(&volume);
    if (err < 0) {
        eprintf("Scout: %s.\n", gs_error_text(err));
        return 1;
    }
    snprintf(s.root, sizeof(s.root), "/%s", volume.name);
    if (gs_get_home(s.home, sizeof(s.home)) < 0)
        s.home[0] = '\0';
    gs_names_where(&s.places);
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
    tb_menu *view = tb_new_menu("View");
    if (!s.window || !s.list || !s.file || !s.jump || !view) {
        tb_end();
        return 1;
    }

    int make_folder = tb_add_item(s.file, "New Folder", s.icons ? 'N' : 0, 0);
    int open = tb_add_item(s.file, "Open", 'O', 0);
    int info = tb_add_item(s.file, "Get Info", s.icons ? 'I' : 0, 0);
    int rename = tb_add_item(s.file, "Rename", 'R', 0);
    int quit = tb_add_item(s.file, "Quit Scout", 'Q', 0);
    int up = tb_add_item(s.jump, "Up a Folder", 0, 0);
    int home = tb_add_item(s.jump, "Home", 0, 0);
    int apps = tb_add_item(s.jump, "Apps", 0, 0);
    int disk = tb_add_item(s.jump, volume.name, 0, 0);
    int as_icons = -1, as_list = -1;
    if (s.icons) {
        as_icons = tb_add_item(view, "As Icons", 0, 0);
        as_list = tb_add_item(view, "As List", 0, TB_ITEM_TICKED);
        tb_add_separator(view);
        tb_list_icons(s.list, true);
        tb_set_size_limits(s.window, 5, 14, 0, 0);
    }
    static const char *const sort_labels[COLUMN_COUNT] = {
        "Sort by Name", "Sort by Type", "Sort by Size", "Sort by Modified",
        "Sort by Owner", "Sort by Group", "Sort by Access", "Sort by Flags"
    };
    int sort_items_menu[COLUMN_COUNT];
    for (int i = 0; i < COLUMN_COUNT; i++)
        sort_items_menu[i] = tb_add_item(view, sort_labels[i], 0, 0);
    tb_list_clickable_headers(s.list, true);
    tb_menu *menus[] = {s.file, view, s.jump};
    tb_set_menu_bar(s.window, menus, 3);
    tb_show_window(s.window);
    tb_focus(s.list);

    err = browse(&s, s.root, NULL);
    if (err < 0)
        show_error("Couldn't read the disk", err);

    tb_event event;
    while (err >= 0) {
        int selected_flags = selected_item(&s) ? 0 : TB_ITEM_DISABLED;
        tb_set_item(s.file, make_folder, s.apps_view ? TB_ITEM_DISABLED : 0);
        tb_set_item(s.file, info, selected_flags);
        tb_set_item(s.file, rename, s.apps_view ? TB_ITEM_DISABLED : selected_flags);
        if (!tb_next_event(&event, TB_FOREVER))
            break;
        int action = -1;
        if (event.kind == TB_EVENT_CLOSE || event.kind == TB_EVENT_QUIT)
            break;
        if (event.kind == TB_EVENT_COLUMN && event.control == s.list) {
            sort_by(&s, event.item);
            continue;
        }
        if (event.kind == TB_EVENT_MENU && event.menu == view) {
            if (s.icons && (event.item == as_icons || event.item == as_list)) {
                bool grid = event.item == as_icons;
                tb_list_icon_grid(s.list, grid);
                tb_set_item(view, as_icons, grid ? TB_ITEM_TICKED : 0);
                tb_set_item(view, as_list, grid ? 0 : TB_ITEM_TICKED);
            } else {
                for (int i = 0; i < COLUMN_COUNT; i++)
                    if (event.item == sort_items_menu[i])
                        sort_by(&s, i);
            }
            continue;
        }
        if (event.kind == TB_EVENT_CONTROL && event.control == s.list)
            action = OPEN;
        if (event.kind == TB_EVENT_KEY &&
            (event.key == GS_KEY_LEFT || event.key == GS_KEY_BACKSPACE))
            action = UP;
        if (event.kind == TB_EVENT_MENU && event.menu == s.file) {
            if (event.item == make_folder) action = NEW_FOLDER;
            if (event.item == open) action = OPEN;
            if (event.item == info) action = GET_INFO;
            if (event.item == rename) action = RENAME;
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
        if (action == NEW_FOLDER && !s.apps_view) {
            change_name(&s, NULL);
            continue;
        }
        if (action == RENAME && !s.apps_view) {
            const struct scout_item *item = selected_item(&s);
            if (item)
                change_name(&s, &item->info);
            continue;
        }
        if (action == GET_INFO) {
            int result = get_info(&s);
            if (result < 0)
                show_error("Couldn't get info", result);
            continue;
        }
        int result = action == OPEN ? open_selection(&s) : go_to(&s, action);
        if (result < 0)
            show_error("Couldn't open the selection", result);
    }

    free(s.items);
    tb_end();
    forget_icons();
    return err < 0;
}
