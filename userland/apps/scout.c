/* Scout: browse the boot volume and open applications from a Toolbox list. */
#include "toolbox.h"
#include "access_text.h"
#include "accounts.h"
#include "date.h"
#include "icons.h"
#include "host_exchange.h"
#include "ink.h"
#include "names.h"

#define SCOUT_PATH 1024

enum { OPEN, NEW_FOLDER, RENAME, GET_INFO, MOVE_BIN, OPEN_BIN, EMPTY_BIN, RESTORE_BIN, UP, HOME, DOCUMENTS, APPS, COMMON, DISK,
       HOST, HOST_REFRESH, HOST_COPY, QUIT };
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
    tb_window *desktop;
    tb_control *desktop_icons, *desktop_drive, *desktop_bin;
    char desktop_path[SCOUT_PATH];
    struct listing desktop_items;
    tb_menu *file, *jump;
    char folder[SCOUT_PATH], root[257], home[SCOUT_PATH];
    struct scout_item *items;
    int count;
    bool icons;                     /* on the desktop: the list shows icons */
    bool apps_view;
    bool host_view;
    bool host_mounted;
    char host_folder[HOST_PATH_LIMIT];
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

static void escape_list_name(char *name)
{
    /* The list API uses a vertical bar as its column separator. */
    for (char *p = name; *p; p++)
        if (*p == '|')
            *p = '/';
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

static void set_detail_row(tb_control *list, int row, const struct scout_item *entry,
                           bool host_view)
{
    const struct gs_file_info *item = &entry->info;
    char name[sizeof(item->name) + 16], owner[32], size[24] = "-";
    static const char *const origins[] = {"", "Shared: ", "Personal: ", "System: "};
    snprintf(name, sizeof(name), "%s%s", entry->name_clash ? origins[entry->origin] : "",
             item->name);
    escape_list_name(name);

    if (host_view) {
        char modified[24], cells[464], host_owner[24], host_group[24];
        format_date(item->modified, modified, sizeof(modified));
        snprintf(host_owner, sizeof(host_owner), "%u", item->owner);
        snprintf(host_group, sizeof(host_group), "%u", item->group);
        if (!(item->flags & GS_FLAG_FOLDER))
            snprintf(size, sizeof(size), "%lu", item->size);
        snprintf(cells, sizeof(cells), "%s|%s|%s|%s|%s|%s|%03u|",
                 name, item->type, size, modified, host_owner, host_group,
                 ((item->permissions / 64) * 100 + ((item->permissions / 8) % 8) * 10 + item->permissions % 8));
        tb_list_set_row(list, row, cells);
        return;
    }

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
        set_detail_row(s->list, i, item, s->host_view);
        if (s->icons)
            tb_list_set_icon(s->list, i, s->host_view ?
                             standard_icon(item->info.flags & GS_FLAG_FOLDER ?
                                           "Folder" : "Document") :
                             item_icon(item_folder(s, item), &item->info));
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

static const struct { const char *name; int action; } desktop_places[] = {
    {"Apps", APPS}, {"Home", HOME}, {"Common", COMMON}, {"Documents", DOCUMENTS},
};
enum { DESKTOP_PLACES = sizeof(desktop_places) / sizeof(desktop_places[0]) };

static void place_path(const struct scout *s, int action, char path[SCOUT_PATH])
{
    switch (action) {
    case APPS: strlcpy(path, s->places.apps, SCOUT_PATH); break;
    case HOME: strlcpy(path, s->home, SCOUT_PATH); break;
    case DOCUMENTS: path_join(path, SCOUT_PATH, s->home, "Documents"); break;
    case COMMON: path_join(path, SCOUT_PATH, s->root, "Common"); break;
    default: path[0] = '\0'; break;
    }
}

static const ink_picture *place_icon(const struct scout *s, int action)
{
    char path[SCOUT_PATH];
    place_path(s, action, path);
    struct gs_file_info item;
    if (!path[0] || gs_info(path, &item) != GS_OK || !(item.flags & GS_FLAG_FOLDER))
        return standard_icon("Folder");
    usize name_at = (usize)(path_name(path) - path);
    path[name_at > 1 ? name_at - 1 : 1] = '\0';
    return item_icon(path, &item);
}

static void refresh_desktop(struct scout *s)
{
    if (s->desktop_bin) {
        char bin[SCOUT_PATH];
        path_join(bin, sizeof(bin), s->home, ".Bin");
        int fd = gs_open(bin, GS_OPEN_READ, NULL);
        struct gs_file_info entry;
        int full = fd >= 0 && gs_read_folder(fd, &entry) == 1;
        if (fd >= 0)
            gs_close(fd);
        tb_list_set_icon(s->desktop_bin, 0, standard_icon(full ? "Bin Full" : "Bin"));
    }
    struct listing list = {0};
    int err = read_listing(&list, s->desktop_path, FOLDER_ENTRY);
    if (err != GS_OK && err != GS_ERR_NOT_FOUND && err != GS_ERR_DENIED) {
        free(list.items);
        return;
    }
    int selected = tb_get_value(s->desktop_icons);
    const char *selected_name = selected >= DESKTOP_PLACES &&
        selected - DESKTOP_PLACES < s->desktop_items.count ?
        s->desktop_items.items[selected - DESKTOP_PLACES].info.name : NULL;
    int row = selected >= 0 && selected < DESKTOP_PLACES ? selected : 0;

    tb_list_set_count(s->desktop_icons, DESKTOP_PLACES + list.count);
    for (int i = 0; i < list.count; i++) {
        const struct gs_file_info *item = &list.items[i].info;
        char name[sizeof(item->name)];
        strlcpy(name, item->name, sizeof(name));
        escape_list_name(name);
        tb_list_set_row(s->desktop_icons, DESKTOP_PLACES + i, name);
        tb_list_set_icon(s->desktop_icons, DESKTOP_PLACES + i,
                         item_icon(s->desktop_path, item));
        if (selected_name && strcmp(selected_name, item->name) == 0)
            row = DESKTOP_PLACES + i;
    }
    tb_set_value(s->desktop_icons, row);
    free(s->desktop_items.items);
    s->desktop_items = list;
}

static bool start_desktop(struct scout *s, const char *volume_name)
{
    s->desktop = tb_new_desktop();
    if (!s->desktop)
        return false;
    path_join(s->desktop_path, sizeof(s->desktop_path), s->home, "Desktop");
    int rows, columns;
    tb_content_size(s->desktop, &rows, &columns);
    const int drive_columns = 15;
    if (rows < 8 || columns <= drive_columns + 13) {
        tb_dispose_window(s->desktop);
        s->desktop = NULL;
        return false;
    }
    s->desktop_icons = tb_new_list(s->desktop, 0, 0, 0, columns - drive_columns, NULL, NULL);
    s->desktop_drive = tb_new_list(s->desktop, 0, columns - drive_columns, rows - 4,
                                  drive_columns, NULL, NULL);
    s->desktop_bin = tb_new_list(s->desktop, rows - 4, columns - drive_columns, 4,
                                drive_columns, NULL, NULL);
    if (!s->desktop_icons || !s->desktop_drive || !s->desktop_bin) {
        tb_dispose_window(s->desktop);
        s->desktop = NULL;
        return false;
    }
    tb_list_icon_grid(s->desktop_icons, true);
    tb_list_icon_grid(s->desktop_drive, true);
    tb_list_icon_grid(s->desktop_bin, true);
    tb_list_double_click(s->desktop_icons, true);
    tb_list_double_click(s->desktop_drive, true);
    tb_list_double_click(s->desktop_bin, true);
    tb_list_pick_several(s->desktop_icons, true);
    tb_list_drags(s->desktop_icons, true);
    tb_list_set_row(s->desktop_bin, 0, "Bin");
    for (int i = 0; i < DESKTOP_PLACES; i++) {
        tb_list_set_row(s->desktop_icons, i, desktop_places[i].name);
        tb_list_set_icon(s->desktop_icons, i, place_icon(s, desktop_places[i].action));
    }
    char drive_name[sizeof(s->root)];
    strlcpy(drive_name, volume_name, sizeof(drive_name));
    escape_list_name(drive_name);
    tb_list_set_row(s->desktop_drive, 0, drive_name);
    tb_list_set_icon(s->desktop_drive, 0, standard_icon("Drive SSD"));
    refresh_desktop(s);
    tb_focus(s->desktop_icons);
    return true;
}

static void take_listing(struct scout *s, const struct listing *list, const char *path)
{
    free(s->items);
    s->items = list->items;
    s->count = list->count;
    s->host_view = false;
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

static int browse_host(struct scout *s, const char *path)
{
    char *names;
    int err = host_list(path, &names);
    if (err)
        return err;

    struct listing list = {0};
    for (char *line = names; *line;) {
        char *end = strchr(line, '\n');
        if (end)
            *end = 0;
        char *part = line + 2;
        u64 values[6] = {0};
        bool valid = (line[0] == 'D' || line[0] == 'F') && line[1] == ' ';
        for (int i = 0; valid && i < 6; i++) {
            if (*part < '0' || *part > '9') {
                valid = false;
                break;
            }
            while (*part >= '0' && *part <= '9') {
                values[i] = values[i] * 10 + (*part - '0');
                part++;
            }
            if (*part != ' ')
                valid = false;
            else
                part++;
        }
        if (valid && *part && strlen(part) < sizeof(list.items[0].info.name)) {
            if (list.count == list.room) {
                int room = list.room ? list.room * 2 : 16;
                void *items = realloc(list.items, (usize)room * sizeof(*list.items));
                if (!items) {
                    free(list.items);
                    gs_free_memory(names);
                    return GS_ERR_NO_MEMORY;
                }
                list.items = items;
                list.room = room;
            }
            struct scout_item *item = &list.items[list.count++];
            *item = (struct scout_item){0};
            if (line[0] == 'D')
                item->info.flags = GS_FLAG_FOLDER;
            strlcpy(item->info.name, part, sizeof(item->info.name));
            strlcpy(item->info.type, line[0] == 'D' ? "DIR" : "", sizeof(item->info.type));
            item->info.size = values[0];
            item->info.created = values[1];
            item->info.modified = values[2];
            item->info.owner = values[3];
            item->info.group = values[4];
            item->info.permissions = values[5];
        }
        if (!end)
            break;
        line = end + 1;
    }
    gs_free_memory(names);

    free(s->items);
    s->items = list.items;
    s->count = list.count;
    s->host_view = true;
    s->apps_view = false;
    if (path != s->host_folder)
        strlcpy(s->host_folder, path, sizeof(s->host_folder));
    tb_set_title(s->window, *path ? path_name(path) : "Host Computer");
    char status[HOST_PATH_LIMIT + 32];
    snprintf(status, sizeof(status), "%d items  Host Computer/%s", s->count, path);
    tb_set_info(s->window, status);
    sort_items(s, s->sort_column, s->descending);
    fill_list(s, NULL, FOLDER_ENTRY);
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

/* Create the personal Bin only when it is first used. */
static int bin_folder(struct scout *s, char path[SCOUT_PATH])
{
    if (!s->home[0] || !child_path(s->home, ".Bin", path))
        return GS_ERR_BAD_NAME;
    struct gs_file_info info;
    int err = gs_info(path, &info);
    if (err == GS_ERR_NOT_FOUND) {
        err = gs_create_folder(path);
        if (err == GS_OK)
            gs_set_hidden(path, true);
        if (err == GS_OK || err == GS_ERR_EXISTS)
            err = gs_info(path, &info);
    }
    if (err != GS_OK)
        return err;
    return (info.flags & GS_FLAG_FOLDER) ? GS_OK : GS_ERR_NOT_FOLDER;
}

static int bin_metadata(struct scout *s, const char *name, char path[SCOUT_PATH])
{
    char folder[SCOUT_PATH];
    if (!child_path(s->home, ".Bin Info", folder) || !child_path(folder, name, path))
        return GS_ERR_BAD_NAME;
    int err = gs_create_folder(folder);
    if (err == GS_OK)
        gs_set_hidden(folder, true);
    if (err != GS_OK && err != GS_ERR_EXISTS)
        return err;
    return GS_OK;
}

/* Into the Bin, noting where it came from for Put Back. The windows
 * aren't refreshed here. */
static int path_to_bin(struct scout *s, const char *source)
{
    char bin[SCOUT_PATH], metadata[SCOUT_PATH];
    int err = bin_folder(s, bin);
    if (err != GS_OK)
        return err;
    usize bin_len = strlen(bin);
    if (!strcmp(source, bin) || (!strncmp(source, bin, bin_len) && source[bin_len] == '/'))
        return GS_ERR_BAD_NAME;
    err = bin_metadata(s, path_name(source), metadata);
    if (err != GS_OK)
        return err;
    err = gs_create(metadata, "TXT");
    if (err != GS_OK)
        return err;
    int fd = gs_open(metadata, GS_OPEN_WRITE, "TXT");
    if (fd < 0) {
        gs_delete(metadata);
        return fd;
    }
    usize len = strlen(source);
    err = gs_write(fd, source, len) == (i64)len ? GS_OK : GS_ERR_IO;
    int close_err = gs_close(fd);
    if (err == GS_OK)
        err = close_err;
    if (err == GS_OK)
        err = gs_rename(source, bin);
    if (err != GS_OK)
        gs_delete(metadata);
    return err;
}

static int move_to_bin(struct scout *s, const struct scout_item *item)
{
    char source[SCOUT_PATH];
    if (!child_path(item_folder(s, item), item->info.name, source))
        return GS_ERR_BAD_NAME;
    int err = path_to_bin(s, source);
    if (err == GS_OK) {
        err = browse(s, s->folder, NULL);
        if (s->desktop)
            refresh_desktop(s);
    }
    return err;
}

static int restore_from_bin(struct scout *s, const struct scout_item *item)
{
    char metadata[SCOUT_PATH], source[SCOUT_PATH], target[SCOUT_PATH];
    int err = bin_metadata(s, item->info.name, metadata);
    if (err != GS_OK || !child_path(s->folder, item->info.name, source))
        return err != GS_OK ? err : GS_ERR_BAD_NAME;
    int fd = gs_open(metadata, GS_OPEN_READ, NULL);
    if (fd < 0)
        return fd;
    i64 len = gs_read(fd, target, sizeof(target) - 1);
    gs_close(fd);
    if (len <= 0 || len >= (i64)sizeof(target) - 1)
        return GS_ERR_BAD_FORMAT;
    target[len] = '\0';
    struct gs_file_info existing;
    err = gs_info(target, &existing);
    if (err == GS_OK)
        return GS_ERR_EXISTS;
    if (err != GS_ERR_NOT_FOUND)
        return err;
    err = gs_rename(source, target);
    if (err == GS_OK) {
        gs_delete(metadata);
        err = browse(s, s->folder, NULL);
        if (s->desktop)
            refresh_desktop(s);
    }
    return err;
}

static int delete_contents(const char *folder)
{
    int fd = gs_open(folder, GS_OPEN_READ, NULL);
    if (fd < 0)
        return fd;
    struct gs_file_info item;
    int result;
    while ((result = gs_read_folder(fd, &item)) == 1) {
        char path[SCOUT_PATH];
        if (!child_path(folder, item.name, path)) {
            result = GS_ERR_BAD_NAME;
            break;
        }
        if (item.flags & GS_FLAG_FOLDER) {
            result = delete_contents(path);
            if (result < 0)
                break;
        }
        result = gs_delete(path);
        if (result < 0)
            break;
    }
    gs_close(fd);
    return result;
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
        if (s->desktop && strcmp(s->folder, s->desktop_path) == 0)
            refresh_desktop(s);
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

static int open_item(struct scout *s, const char *folder, const struct gs_file_info *entry)
{
    char path[SCOUT_PATH];
    if (!child_path(folder, entry->name, path))
        return GS_ERR_BAD_NAME;
    bool app = strcmp(entry->type, "APP") == 0;
    if (!app && (entry->flags & GS_FLAG_FOLDER)) {
        int err = browse(s, path, NULL);
        if (err == GS_OK)
            tb_show_window(s->window);
        return err;
    }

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

static int open_selection(struct scout *s)
{
    const struct scout_item *item = selected_item(s);
    if (!item)
        return GS_OK;
    if (!s->host_view)
        return open_item(s, item_folder(s, item), &item->info);
    if (!(item->info.flags & GS_FLAG_FOLDER))
        return GS_OK;

    char path[HOST_PATH_LIMIT];
    int length = snprintf(path, sizeof(path), "%s%s%s", s->host_folder,
                          *s->host_folder ? "/" : "", item->info.name);
    if (length < 0 || (usize)length >= sizeof(path))
        return GS_ERR_BAD_NAME;
    return browse_host(s, path);
}

static int go_to(struct scout *s, int action)
{
    char path[SCOUT_PATH];
    switch (action) {
    case UP:
        if (s->host_view && *s->host_folder) {
            strlcpy(path, s->host_folder, sizeof(path));
            const char *name = path_name(path);
            char *slash = name == path ? path : path + (name - path - 1);
            *slash = 0;
            return browse_host(s, path);
        }
        if (s->apps_view || s->host_view)
            return browse(s, s->folder, NULL);
        if (strcmp(s->folder, s->root) == 0)
            return GS_OK;
        strlcpy(path, s->folder, sizeof(path));
        path[path_name(path) - path - 1] = '\0';
        return browse(s, path, NULL);
    case APPS:
        return browse_apps(s);
    case HOME:
    case DOCUMENTS:
    case COMMON:
        place_path(s, action, path);
        return path[0] ? browse(s, path, NULL) : GS_ERR_NOT_FOUND;
    case DISK:
        return browse(s, s->root, NULL);
    }
    return GS_OK;
}

static int open_desktop_icon(struct scout *s, tb_control *control, int row)
{
    if (row < 0)
        return GS_OK;
    if (control == s->desktop_bin) {
        char path[SCOUT_PATH];
        int err = bin_folder(s, path);
        if (!err)
            err = browse(s, path, NULL);
        if (!err)
            tb_show_window(s->window);
        return err;
    }
    int action = DISK;
    if (control == s->desktop_drive && row == 1 && s->host_mounted) {
        int err = browse_host(s, "");
        if (!err)
            tb_show_window(s->window);
        return err;
    }
    if (control == s->desktop_icons) {
        if (row >= DESKTOP_PLACES) {
            int i = row - DESKTOP_PLACES;
            return i < s->desktop_items.count ?
                open_item(s, s->desktop_path, &s->desktop_items.items[i].info) : GS_OK;
        }
        action = desktop_places[row].action;
    }
    int err = go_to(s, action);
    if (err == GS_OK)
        tb_show_window(s->window);
    return err;
}

/* ---- Drag and drop (desktop-spec, "Drag and drop", bit 3) ----
 * Dragged: the browser's rows and the desktop's own items. The drive and
 * the Apps, Home, Common and Documents icons stay put (Paul's answer, 6
 * Dec 2026) but take drops, as does the Bin. Move or copy (question 62):
 * the same drive moves, another copies, the system key flips it; the Bin
 * always moves. A name already there asks Replace or Stop; a copy into
 * its own folder is "name copy" (Paul's answers, 6 Dec 2026). */

enum { DROP_NONE, DROP_FOLDER, DROP_BIN };

static bool takes_drops(const struct gs_file_info *info)
{
    return (info->flags & GS_FLAG_FOLDER) && strcmp(info->type, "APP") != 0;
}

/* Where a drop at this place would go: the folder, and the row to light
 * (-1: none). */
static int drop_target(struct scout *s, const tb_event *e, char folder[SCOUT_PATH], int *light)
{
    *light = -1;
    folder[0] = '\0';
    if (e->window == s->window) {
        if (s->host_view)
            return DROP_NONE;
        if (e->control == s->list && e->item >= 0 && e->item < s->count &&
            takes_drops(&s->items[e->item].info)) {
            const struct scout_item *item = &s->items[e->item];
            if (!child_path(item_folder(s, item), item->info.name, folder))
                return DROP_NONE;
            *light = e->item;
        } else if (s->apps_view) {
            return DROP_NONE;
        } else {
            strlcpy(folder, s->folder, SCOUT_PATH);
        }
    } else if (s->desktop && e->window == s->desktop) {
        if (e->control == s->desktop_bin && e->item == 0) {
            *light = 0;
            return DROP_BIN;
        }
        if (e->control == s->desktop_drive && e->item == 0) {
            strlcpy(folder, s->root, SCOUT_PATH);
            *light = 0;
        } else if (e->control == s->desktop_icons && e->item >= 0 && e->item < DESKTOP_PLACES) {
            place_path(s, desktop_places[e->item].action, folder);
            *light = e->item;
        } else if (e->control == s->desktop_icons && e->item >= DESKTOP_PLACES &&
                   e->item - DESKTOP_PLACES < s->desktop_items.count &&
                   takes_drops(&s->desktop_items.items[e->item - DESKTOP_PLACES].info)) {
            const struct gs_file_info *info = &s->desktop_items.items[e->item - DESKTOP_PLACES].info;
            if (!child_path(s->desktop_path, info->name, folder))
                return DROP_NONE;
            *light = e->item;
        } else if (e->control == s->desktop_drive && e->item == 1) {
            return DROP_NONE;               /* Local Host: not a GS/OS folder */
        } else {
            strlcpy(folder, s->desktop_path, SCOUT_PATH);
        }
    } else {
        return DROP_NONE;
    }
    char bin[SCOUT_PATH];
    if (!folder[0])
        return DROP_NONE;
    if (s->home[0] && child_path(s->home, ".Bin", bin) && !strcmp(folder, bin))
        return DROP_BIN;                    /* the Bin's own window */
    return DROP_FOLDER;
}

/* The folder a path is in, as a length of it. */
static usize parent_length(const char *path)
{
    usize at = (usize)(path_name(path) - path);
    return at > 1 ? at - 1 : 1;
}

static bool in_folder(const char *path, const char *folder)
{
    usize n = parent_length(path);
    return strlen(folder) == n && !strncmp(path, folder, n);
}

/* `path` is `folder`, or inside it. */
static bool within(const char *path, const char *folder)
{
    usize n = strlen(folder);
    return !strncmp(path, folder, n) && (path[n] == '\0' || path[n] == '/');
}

/* The drive: the first part of a path. */
static bool same_drive(const char *a, const char *b)
{
    const char *ea = strchr(a + 1, '/'), *eb = strchr(b + 1, '/');
    usize na = ea ? (usize)(ea - a) : strlen(a), nb = eb ? (usize)(eb - b) : strlen(b);
    return na == nb && !strncmp(a, b, na);
}

static int drag_rule(struct scout *s, int kind, const char *folder, bool flip,
                     int count, const char *const *paths)
{
    if (kind == DROP_NONE)
        return TB_DRAG_NO;
    char bin[SCOUT_PATH];
    bool have_bin = s->home[0] && child_path(s->home, ".Bin", bin);
    bool move = !flip;
    if (count > 0 && kind == DROP_FOLDER)
        move = same_drive(paths[0], folder) != flip;
    for (int i = 0; i < count; i++) {
        if (within(folder, paths[i]))
            return TB_DRAG_NO;              /* a folder into itself */
        if (kind == DROP_BIN && have_bin && within(paths[i], bin))
            return TB_DRAG_NO;              /* already in the Bin */
        if (kind == DROP_FOLDER && move && in_folder(paths[i], folder))
            return TB_DRAG_NO;              /* already there */
    }
    if (kind == DROP_BIN)
        return TB_DRAG_MOVE;
    return move ? TB_DRAG_MOVE : TB_DRAG_COPY;
}

static void start_drag(struct scout *s, tb_control *list)
{
    int rows = list == s->list ? s->count : list == s->desktop_icons ?
               DESKTOP_PLACES + s->desktop_items.count : 0;
    if (!rows || (list == s->list && s->host_view))
        return;
    char (*buf)[SCOUT_PATH] = malloc((usize)rows * SCOUT_PATH);
    const char **paths = malloc((usize)rows * sizeof(*paths));
    u8 (*ids)[16] = malloc((usize)rows * 16);
    int n = 0;
    for (int row = 0; buf && paths && ids && row < rows; row++) {
        if (!tb_list_picked(list, row))
            continue;
        const struct scout_item *item;
        const char *folder;
        if (list == s->list) {
            item = &s->items[row];
            folder = item_folder(s, item);
        } else if (row < DESKTOP_PLACES) {
            tb_list_pick(list, row, false); /* these stay put */
            continue;
        } else {
            item = &s->desktop_items.items[row - DESKTOP_PLACES];
            folder = s->desktop_path;
        }
        if (!child_path(folder, item->info.name, buf[n]))
            continue;
        memcpy(ids[n], item->info.id, 16);
        paths[n] = buf[n];
        n++;
    }
    if (n)
        tb_start_drag(list, n, paths, (const u8 (*)[16])ids);
    free(buf);
    free(paths);
    free(ids);
}

static void answer_drag(struct scout *s, const tb_event *e)
{
    char folder[SCOUT_PATH];
    int light;
    int kind = drop_target(s, e, folder, &light);
    int count = tb_drag_count();
    const char **paths = count ? malloc((usize)count * sizeof(*paths)) : NULL;
    if (count && !paths) {
        tb_drag_answer(TB_DRAG_NO, -1);
        return;
    }
    for (int i = 0; i < count; i++)
        paths[i] = tb_drag_file(i, NULL);
    tb_drag_answer(drag_rule(s, kind, folder, e->flip, count, paths), light);
    free(paths);
}

static char copy_buffer[64 * 1024];

/* One fork: 0 the data, GS_OPEN_RESOURCE the resources (as copy does). */
static int copy_fork(const char *from, const char *to, const char *type, int fork)
{
    int in = gs_open(from, GS_OPEN_READ | fork, NULL);
    if (in < 0)
        return in;
    int out = gs_open(to, GS_OPEN_WRITE | fork, type);
    if (out < 0) {
        gs_close(in);
        return out;
    }
    i64 n;
    while ((n = gs_read(in, copy_buffer, sizeof(copy_buffer))) > 0)
        if (gs_write(out, copy_buffer, (u64)n) != n) {
            n = GS_ERR_IO;
            break;
        }
    gs_close(in);
    int err = gs_close(out);
    return n < 0 ? (int)n : err;
}

/* A file with both forks, or a folder and everything in it. */
static int copy_item(const char *from, const char *to)
{
    struct gs_file_info info;
    int err = gs_info(from, &info);
    if (err != GS_OK)
        return err;
    if (!(info.flags & GS_FLAG_FOLDER)) {
        err = copy_fork(from, to, info.type, 0);
        if (err == GS_OK && info.resource_size)
            err = copy_fork(from, to, NULL, GS_OPEN_RESOURCE);
        return err;
    }
    err = gs_create_folder(to);
    if (err != GS_OK)
        return err;
    if (strcmp(info.type, "DIR") != 0)
        gs_set_type(to, info.type);         /* an APP folder stays one */
    int fd = gs_open(from, GS_OPEN_READ, NULL);
    if (fd < 0)
        return fd;
    struct gs_file_info entry;
    int result;
    while ((result = gs_read_folder(fd, &entry)) == 1) {
        char a[SCOUT_PATH], b[SCOUT_PATH];
        if (!child_path(from, entry.name, a) || !child_path(to, entry.name, b)) {
            result = GS_ERR_BAD_NAME;
            break;
        }
        result = copy_item(a, b);
        if (result < 0)
            break;
        if (entry.flags & GS_FLAG_INVISIBLE)
            gs_set_hidden(b, true);
    }
    gs_close(fd);
    return result < 0 ? result : GS_OK;
}

static int remove_item(const char *path)
{
    struct gs_file_info info;
    int err = gs_info(path, &info);
    if (err == GS_OK && (info.flags & GS_FLAG_FOLDER))
        err = delete_contents(path);
    return err < 0 ? err : gs_delete(path);
}

/* "name copy", then "name copy 2", ...: the first free one in `folder`. */
static int copy_name(const char *folder, const char *name, char path[SCOUT_PATH])
{
    struct gs_file_info info;
    for (int n = 1; n < 1000; n++) {
        char want[sizeof(info.name) + 16];
        if (n == 1)
            snprintf(want, sizeof(want), "%s copy", name);
        else
            snprintf(want, sizeof(want), "%s copy %d", name, n);
        if (strlen(want) >= sizeof(info.name) || !child_path(folder, want, path))
            return GS_ERR_BAD_NAME;
        int err = gs_info(path, &info);
        if (err == GS_ERR_NOT_FOUND)
            return GS_OK;
        if (err != GS_OK)
            return err;
    }
    return GS_ERR_EXISTS;
}

/* After a move or copy: both the browser and the desktop. */
static void refresh_views(struct scout *s)
{
    if (s->apps_view)
        browse_apps(s);
    else if (!s->host_view && browse(s, s->folder, NULL) != GS_OK)
        browse(s, s->root, NULL);           /* its folder was moved away */
    if (s->desktop)
        refresh_desktop(s);
}

/* One file of a drop. Returns false to stop the rest. */
static bool drop_one(struct scout *s, int kind, const char *folder, int how, const char *source)
{
    const char *name = path_name(source);
    char message[SCOUT_PATH + 80];
    int err;
    if (kind == DROP_BIN) {
        err = path_to_bin(s, source);
        if (err != GS_OK) {
            snprintf(message, sizeof(message), "Couldn't move \"%s\" to the Bin", name);
            show_error(message, err);
        }
        return err == GS_OK;
    }
    char dest[SCOUT_PATH], bin[SCOUT_PATH];
    bool copy = how == TB_DRAG_COPY;
    if (copy && in_folder(source, folder)) {
        err = copy_name(folder, name, dest);
    } else if (!child_path(folder, name, dest)) {
        err = GS_ERR_BAD_NAME;
    } else {
        struct gs_file_info there;
        err = gs_info(dest, &there);
        if (err == GS_OK && within(source, dest)) {
            err = GS_ERR_EXISTS;            /* replacing it would take the source too */
        } else if (err == GS_OK) {
            snprintf(message, sizeof(message),
                     "\"%s\" is already in \"%s\". Replace it?", name, path_name(folder));
            if (tb_alert(TB_CAUTION, message, "Replace|Stop") != 0)
                return false;
            err = remove_item(dest);
        } else if (err == GS_ERR_NOT_FOUND) {
            err = GS_OK;
        }
    }
    if (err == GS_OK)
        err = copy ? copy_item(source, dest) : gs_rename(source, dest);
    if (err != GS_OK) {
        snprintf(message, sizeof(message), "Couldn't %s \"%s\"", copy ? "copy" : "move", name);
        show_error(message, err);
        return false;
    }
    /* Moved out of the Bin: Put Back's note goes. */
    if (!copy && s->home[0] && child_path(s->home, ".Bin", bin) && in_folder(source, bin)) {
        char metadata[SCOUT_PATH];
        if (bin_metadata(s, name, metadata) == GS_OK)
            gs_delete(metadata);
    }
    return true;
}

static void take_drop(struct scout *s, const tb_event *e)
{
    char folder[SCOUT_PATH];
    int light;
    int kind = drop_target(s, e, folder, &light);
    /* The files are good only until the next event, and an alert reads
     * events: keep copies. */
    int count = tb_drag_count();
    char (*buf)[SCOUT_PATH] = count ? malloc((usize)count * SCOUT_PATH) : NULL;
    const char **paths = count ? malloc((usize)count * sizeof(*paths)) : NULL;
    if (!count || !buf || !paths) {
        free(buf);
        free(paths);
        return;
    }
    for (int i = 0; i < count; i++) {
        strlcpy(buf[i], tb_drag_file(i, NULL), SCOUT_PATH);
        paths[i] = buf[i];
    }
    /* Asked again with the files known (another program's drag shows
     * none until now); it must still say yes. */
    int how = drag_rule(s, kind, folder, e->flip, count, paths);
    if (how != TB_DRAG_NO) {
        if (kind == DROP_FOLDER && !strcmp(folder, s->desktop_path))
            gs_create_folder(folder);       /* made when first used */
        for (int i = 0; i < count; i++)
            if (!drop_one(s, kind, folder, how, paths[i]))
                break;
        refresh_views(s);
    }
    free(buf);
    free(paths);
}

int main(int argc, char **argv)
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
    tb_menu *special = tb_new_menu("Special");
    if (!s.window || !s.list || !s.file || !s.jump || !view || !special) {
        tb_end();
        return 1;
    }

    int make_folder = tb_add_item(s.file, "New Folder", s.icons ? 'N' : 0, 0);
    int open = tb_add_item(s.file, "Open", 'O', 0);
    int info = tb_add_item(s.file, "Get Info", s.icons ? 'I' : 0, 0);
    int rename = tb_add_item(s.file, "Rename", 'R', 0);
    int move_bin = tb_add_item(s.file, "Move to Bin", 0, 0);
    int restore_bin = tb_add_item(s.file, "Put Back", 0, 0);
    int host_copy = tb_add_item(s.file, "Copy to Home", 0, 0);
    int host_refresh = tb_add_item(s.file, "Refresh Host Folder", 0, 0);
    bool login_launch = s.icons && argc == 2 && strcmp(argv[1], "--desktop") == 0;
    int quit = tb_add_item(s.file, login_launch ? "Close Window" : "Quit Scout",
                           login_launch ? 'W' : 'Q', 0);
    int up = tb_add_item(s.jump, "Up a Folder", 0, 0);
    int home = tb_add_item(s.jump, "Home", 0, 0);
    int apps = tb_add_item(s.jump, "Apps", 0, 0);
    int common = tb_add_item(s.jump, "Common", 0, 0);
    int bin = tb_add_item(s.jump, "Bin", 0, 0);
    int empty_bin = tb_add_item(special, "Empty Bin", 0, 0);
    int disk = tb_add_item(s.jump, volume.name, 0, 0);
    int host = tb_add_item(s.jump, "Local Host", 0, 0);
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
    tb_list_double_click(s.list, true);
    tb_list_pick_several(s.list, true);
    tb_list_drags(s.list, true);
    tb_menu *menus[] = {s.file, view, s.jump, special};
    tb_set_menu_bar(s.window, menus, 4);
    tb_show_window(s.window);
    tb_focus(s.list);

    if (login_launch && start_desktop(&s, volume.name)) {
        tb_set_menu_bar(s.desktop, menus, 4);
        strlcpy(s.folder, s.root, sizeof(s.folder));
        tb_close_window(s.window);
    } else {
        err = browse(&s, s.root, NULL);
        if (err < 0)
            show_error("Couldn't read the disk", err);
    }

    tb_event event;
    while (err >= 0) {
        bool on_desktop = s.desktop && tb_front_window() == s.desktop;
        tb_control *focus = on_desktop ? tb_get_focus(s.desktop) : NULL;
        int row = focus ? tb_get_value(focus) : -1;
        const struct scout_item *selected = selected_item(&s);
        if (on_desktop) {
            int i = row - DESKTOP_PLACES;
            selected = focus == s.desktop_icons && i >= 0 && i < s.desktop_items.count ?
                       &s.desktop_items.items[i] : NULL;
        }
        bool host_view = !on_desktop && s.host_view;
        int selected_flags = selected ? 0 : TB_ITEM_DISABLED;
        bool host_folder_selected = host_view && selected &&
                                    (selected->info.flags & GS_FLAG_FOLDER);
        bool local_folder = on_desktop || (!s.apps_view && !host_view);
        char bin_path[SCOUT_PATH];
        bool in_bin = !on_desktop && s.home[0] && child_path(s.home, ".Bin", bin_path) &&
                      local_folder && !strcmp(s.folder, bin_path);
        tb_set_item(s.file, make_folder, local_folder ? 0 : TB_ITEM_DISABLED);
        tb_set_item(s.file, info, host_view ? TB_ITEM_DISABLED : selected_flags);
        tb_set_item(s.file, open, on_desktop ? (row >= 0 ? 0 : TB_ITEM_DISABLED) :
                    host_view && !host_folder_selected ?
                    TB_ITEM_DISABLED : selected_flags);
        tb_set_item(s.file, rename, local_folder && !in_bin ? selected_flags : TB_ITEM_DISABLED);
        tb_set_item(s.file, move_bin, local_folder && !in_bin && s.home[0] ? selected_flags : TB_ITEM_DISABLED);
        tb_set_item(s.file, restore_bin, in_bin ? selected_flags : TB_ITEM_DISABLED);
        tb_set_item(s.file, host_copy, host_view && !host_folder_selected && s.home[0] ?
                    selected_flags : TB_ITEM_DISABLED);
        tb_set_item(s.file, host_refresh, host_view ? 0 : TB_ITEM_DISABLED);
        tb_set_item(s.file, quit, on_desktop ? TB_ITEM_DISABLED : 0);
        if (!tb_next_event(&event, TB_FOREVER))
            break;
        int action = -1;
        if (event.kind == TB_EVENT_QUIT)
            break;
        if (event.kind == TB_EVENT_CLOSE) {
            if (!s.desktop)
                break;
            if (event.window == s.window)
                tb_close_window(s.window);
            continue;
        }
        if (event.kind == TB_EVENT_DRAG_START) {
            start_drag(&s, event.control);
            continue;
        }
        if (event.kind == TB_EVENT_DRAG_OVER) {
            answer_drag(&s, &event);
            continue;
        }
        if (event.kind == TB_EVENT_DROP) {
            take_drop(&s, &event);
            continue;
        }
        if (event.kind == TB_EVENT_DRAG_DONE) {
            if (event.how != TB_DRAG_NO)
                refresh_views(&s);      /* moved by another program, or by us */
            continue;
        }
        bool desktop_event = s.desktop && event.window == s.desktop;
        if (desktop_event && event.kind != TB_EVENT_MENU) {
            if (event.kind == TB_EVENT_FRONT)
                refresh_desktop(&s);
            if (event.kind == TB_EVENT_CONTROL &&
                (event.control == s.desktop_icons || event.control == s.desktop_drive ||
                 event.control == s.desktop_bin)) {
                int result = open_desktop_icon(&s, event.control, event.item);
                if (result < 0)
                    show_error("Couldn't open the desktop item", result);
            }
            continue;
        }
        if (event.kind == TB_EVENT_COLUMN && event.control == s.list) {
            sort_by(&s, event.item);
            continue;
        }
        if (desktop_event && event.menu == s.file && event.item == open) {
            tb_control *control = tb_get_focus(s.desktop);
            if (control) {
                int result = open_desktop_icon(&s, control, tb_get_value(control));
                if (result < 0)
                    show_error("Couldn't open the desktop item", result);
            }
            continue;
        }
        if (desktop_event && (event.menu == view || event.menu == s.file)) {
            const char *name = selected ? selected->info.name : NULL;
            int result = browse(&s, s.desktop_path, name);
            if (result < 0) {
                show_error("Couldn't read the Desktop folder", result);
                continue;
            }
            if (name && (!selected_item(&s) || strcmp(selected_item(&s)->info.name, name)))
                continue;
            if (event.menu == view)
                tb_show_window(s.window);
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
            if (event.item == move_bin) action = MOVE_BIN;
            if (event.item == restore_bin) action = RESTORE_BIN;
            if (event.item == host_copy) action = HOST_COPY;
            if (event.item == host_refresh) action = HOST_REFRESH;
            if (event.item == quit) action = QUIT;
        }
        if (event.kind == TB_EVENT_MENU && event.menu == s.jump) {
            if (event.item == up) action = desktop_event ? HOME : UP;
            if (event.item == home) action = HOME;
            if (event.item == apps) action = APPS;
            if (event.item == common) action = COMMON;
            if (event.item == bin) action = OPEN_BIN;
            if (event.item == disk) action = DISK;
            if (event.item == host) action = HOST;
        }
        if (event.kind == TB_EVENT_MENU && event.menu == special && event.item == empty_bin)
            action = EMPTY_BIN;
        if (action == QUIT) {
            if (!s.desktop)
                break;
            tb_close_window(s.window);
            continue;
        }
        if (action == HOST || action == HOST_REFRESH) {
            int result = browse_host(&s, action == HOST ? "" : s.host_folder);
            if (!result && desktop_event)
                tb_show_window(s.window);
            if (!result && action == HOST && s.desktop && !s.host_mounted) {
                char *type;
                int type_err = host_type(&type);
                if (!type_err) {
                    const char *icon = "Drive SSD";
                    if (!strcmp(type, "mac")) icon = "Drive Mac";
                    else if (!strcmp(type, "linux")) icon = "Drive Linux";
                    else if (!strcmp(type, "windows")) icon = "Drive Windows";
                    else if (!strcmp(type, "pi")) icon = "Drive Pi";
                    tb_list_set_row(s.desktop_drive, 1, "Local Host");
                    tb_list_set_icon(s.desktop_drive, 1, standard_icon(icon));
                    s.host_mounted = true;
                    gs_free_memory(type);
                }
            }
            if (result == HOST_ERROR_REPORTED)
                tb_alert(TB_STOP, "Couldn't read the Mac folder.", "OK");
            else if (result < 0)
                show_error("Couldn't connect to Host Computer", result);
            continue;
        }
        if (action == HOST_COPY) {
            const struct scout_item *item = selected_item(&s);
            char path[SCOUT_PATH];
            if (s.host_view && item && !(item->info.flags & GS_FLAG_FOLDER) && s.home[0] &&
                child_path(s.home, item->info.name, path)) {
                int result = host_get(s.host_folder, item->info.name, path);
                if (result == HOST_ERROR_REPORTED)
                    tb_alert(TB_STOP, "Couldn't read the selected Mac file.", "OK");
                else if (result < 0)
                    show_error("Couldn't copy the file", result);
                else
                    tb_alert(TB_NOTE, "Copied to Home.", "OK");
            }
            continue;
        }
        if (action == NEW_FOLDER && !s.apps_view) {
            change_name(&s, NULL);
            continue;
        }
        if (action == MOVE_BIN) {
            const struct scout_item *item = selected_item(&s);
            if (item) {
                int result = move_to_bin(&s, item);
                if (result < 0)
                    show_error("Couldn't move the item to the Bin", result);
            }
            continue;
        }
        if (action == RESTORE_BIN) {
            const struct scout_item *item = selected_item(&s);
            if (item) {
                int result = restore_from_bin(&s, item);
                if (result < 0)
                    show_error("Couldn't put the item back", result);
            }
            continue;
        }
        if (action == OPEN_BIN) {
            char path[SCOUT_PATH];
            int result = bin_folder(&s, path);
            if (result == GS_OK)
                result = browse(&s, path, NULL);
            if (result < 0)
                show_error("Couldn't open the Bin", result);
            else if (desktop_event)
                tb_show_window(s.window);
            continue;
        }
        if (action == EMPTY_BIN) {
            if (tb_alert(TB_CAUTION, "Empty the Bin? Items will be deleted for good.",
                         "Empty|Cancel") == 0) {
                char path[SCOUT_PATH] = {0};
                int result = bin_folder(&s, path);
                if (result == GS_OK)
                    result = delete_contents(path);
                if (result == GS_OK) {
                    char metadata[SCOUT_PATH];
                    if (child_path(s.home, ".Bin Info", metadata)) {
                        int cleanup = delete_contents(metadata);
                        if (cleanup != GS_OK && cleanup != GS_ERR_NOT_FOUND)
                            result = cleanup;
                    }
                }
                if (!strcmp(s.folder, path))
                    browse(&s, path, NULL);
                if (s.desktop)
                    refresh_desktop(&s);
                if (result < 0)
                    show_error("Couldn't empty the Bin", result);
            }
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
        if (result == GS_OK && desktop_event && action >= 0)
            tb_show_window(s.window);
        if (result == HOST_ERROR_REPORTED)
            tb_alert(TB_STOP, "Couldn't read the Mac folder.", "OK");
        else if (result < 0)
            show_error("Couldn't open the selection", result);
    }

    free(s.items);
    free(s.desktop_items.items);
    tb_end();
    forget_icons();
    return err < 0;
}
