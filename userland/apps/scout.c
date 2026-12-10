/* Scout: browse the boot volume and open applications from a Toolbox list. */
#include "toolbox.h"
#include "access_text.h"
#include "accounts.h"
#include "date.h"
#include "icons.h"
#include "host_exchange.h"
#include "gs_smb.h"
#include "gs_find.h"
#include <string.h>
#include <strings.h>
#include "ink.h"
#include "names.h"
#include "settings.h"
#include "windowserver.h"

#define SCOUT_PATH 1024

enum { OPEN, NEW_FOLDER, RENAME, GET_INFO, MOVE_BIN, OPEN_BIN, EMPTY_BIN, RESTORE_BIN, UP, HOME, DOCUMENTS, APPS, COMMON, DISK,
       HOST, HOST_REFRESH, HOST_COPY, CLOSE, DUPLICATE, SYSTEM, NETWORK, NET_PUT,
       CONNECT, BACK };
enum { NAME, TYPE, SIZE, MODIFIED, OWNER, GROUP, ACCESS, FLAGS, COLUMN_COUNT };
enum { FOLDER_ENTRY, SHARED_APP, PERSONAL_APP, SYSTEM_APP };

struct scout_item {
    struct gs_file_info info;
    u32 host_owner, host_group;     /* a Mac file's owner and group numbers */
    int origin;
    bool name_clash;
};

struct listing {
    struct scout_item *items;
    int count, room;
};

/* One browser window (Paul's choice, 9 Dec 2026, replacing 6 Dec's
 * window per folder): a folder opened inside a window opens in that same
 * window, as on the Mac and Unix desktops, with Back to return. Only the
 * desktop's icons, and Open in New Window, make new windows. A folder
 * given a view keeps it; one never given one takes its window's view
 * (a new window's: the view last chosen). */
#define BROWSER_HISTORY 16
#define COLUMN_LISTS 8              /* As Columns: the folders above, at most */

/* How a window shows its folder: View > As List, As Icons, As Columns. */
enum { STYLE_LIST, STYLE_ICONS, STYLE_COLUMNS };
static const char *const style_names[] = {"list", "icons", "columns"};

/* One row of the side tree: a place, or a folder inside one. */
struct tree_node {
    char path[SCOUT_PATH];
    char name[256];
    int kind;                       /* VIEW_FOLDER, VIEW_APPS or VIEW_SERVERS */
    int depth;
    bool open;
};
struct browser {
    struct browser *next;
    tb_window *window;
    tb_control *list;
    char key[36];                   /* the first folder's id, "Apps" or "Host ...": its line
                                       in Windows.ini and Scout.ini */
    char here[36];                  /* the key of what it shows now */
    int back_kind[BROWSER_HISTORY]; /* Back: where it has been, newest last */
    char back_path[BROWSER_HISTORY][SCOUT_PATH];
    int back_count;
    char folder[SCOUT_PATH];
    char host_folder[HOST_PATH_LIMIT];
    struct scout_item *items;
    int count;
    u64 folder_stamp, folder_items;
    bool apps_view;
    bool host_view;
    bool net_view;                  /* a network share's folder, or its server's shares */
    bool servers_view;              /* the Network window: the servers found */
    char net_folder[SCOUT_PATH];    /* "" (the shares), "Share" or "Share/Notes" */
    int style;                      /* STYLE_ */
    /* The tab on the left edge, and the tree it opens (Paul, 9 Dec 2026) */
    tb_control *tab, *tree;
    bool tree_open;
    struct tree_node *nodes;
    int node_count, node_room;
    /* As Columns: a list for each folder above this one, the nearest last */
    tb_control *col_lists[COLUMN_LISTS];
    char col_path[COLUMN_LISTS][SCOUT_PATH];
    struct listing col_items[COLUMN_LISTS];
    int col_count;
    int laid_rows, laid_columns, laid_min;  /* what lay_out last worked from and set */
    int sort_column;
    bool descending;
};

#define NETWORK_SERVERS 32

struct scout {
    struct browser *browsers;       /* every browser window */
    struct browser *b;              /* the one being worked on */
    tb_window *desktop;
    tb_control *desktop_icons, *desktop_drive, *desktop_bin;
    char desktop_path[SCOUT_PATH];
    struct listing desktop_items;
    u64 desktop_stamp, desktop_count;
    tb_menu *file, *jump, *view;
    tb_menu *menus[5];
    int menu_count;
    char root[257], home[SCOUT_PATH];
    bool icons;                     /* on the desktop: the list shows icons */
    bool host_shown;                /* Local Host is on the desktop (DRIVE_HOST) */
    struct gs_names_where places;
    int sort_column;                /* the last chosen, for folders with none of their own */
    bool descending;
    int last_style;                 /* the view last chosen: new windows take it */
    bool in_place;                  /* open folders in s->b, not a new window */
    bool going_back;                /* this move is Back: don't remember it */
    bool place_new;                 /* new desktop items go under this point (a drop's, */
    int place_x, place_y;           /* a right-click's), not the first free spot */
    bool just_placed;               /* the drag ending was icons put somewhere: nothing moved */
    struct network *net;            /* the server signed in to, if any */
    struct finding *finding;        /* looking for servers, if it is */
    struct gs_found_server found[NETWORK_SERVERS];
    int found_count;
    char find_why[GS_FIND_WHY];     /* why it couldn't look, if it couldn't */
};

static void update_columns(struct scout *s, struct browser *b);

/* The drives on the desktop, top to bottom. Local Host is there only
 * when GS/OS runs on another computer that can share its files. */
enum { DRIVE_DISK, DRIVE_NETWORK, DRIVE_HOST };

/* Not a folder here: the Mac's (Host) or a network share's. Scout can't
 * rename, drag or bin these; it copies them in and out. */
static bool remote(const struct browser *b)
{
    return b->host_view || b->net_view || b->servers_view;
}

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
    char link[SCOUT_PATH], target[SCOUT_PATH];
    struct gs_file_info resolved;
    if (item->flags & GS_FLAG_JUMPLINK) {
        path_join(link, sizeof(link), folder, item->name);
        if (gs_real_path(link, target, sizeof(target)) == GS_OK && gs_info(target, &resolved) == GS_OK) {
            usize cut = (usize)(path_name(target) - target);
            if (cut) {
                target[cut - 1] = 0;
                folder = target;
                item = &resolved;
            }
        }
    }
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
    default:           return s->b->folder;
    }
}

static void set_detail_row(tb_control *list, int row, const struct scout_item *entry,
                           bool host_view, bool net_view)
{
    const struct gs_file_info *item = &entry->info;
    char name[sizeof(item->name) + 16], owner[32], size[24] = "-";
    static const char *const origins[] = {"", "Shared: ", "Personal: ", "System: "};
    snprintf(name, sizeof(name), "%s%s", entry->name_clash ? origins[entry->origin] : "",
             item->name);
    escape_list_name(name);

    if (net_view) {
        /* A share has no GS/OS owners or access to show. */
        char modified[24] = "", cells[464];
        if (item->modified)
            format_date(item->modified, modified, sizeof(modified));
        if (!(item->flags & GS_FLAG_FOLDER))
            snprintf(size, sizeof(size), "%lu", item->size);
        snprintf(cells, sizeof(cells), "%s|%s|%s|%s||||", name, item->type, size, modified);
        tb_list_set_row(list, row, cells);
        return;
    }

    if (host_view) {
        char modified[24], cells[464], host_owner[24], host_group[24];
        format_date(item->modified, modified, sizeof(modified));
        snprintf(host_owner, sizeof(host_owner), "%u", entry->host_owner);
        snprintf(host_group, sizeof(host_group), "%u", entry->host_group);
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
    user_name(&item->owner, owner, sizeof(owner));

    char cells[464];
    snprintf(cells, sizeof(cells),
             "%s|%s|%s|%s|%s|%s|%s|%s%s",
             name, item->type, size, modified, owner, group_name(&item->group), access,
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
        if (gs_id_same(&a->owner, &b->owner))
            return 0;
        char first[32], second[32];
        user_name(&a->owner, first, sizeof(first));
        user_name(&b->owner, second, sizeof(second));
        return strcmp(first, second);
    }
    case GROUP:
        return strcmp(group_name(&a->group), group_name(&b->group));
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
    for (int gap = s->b->count / 2; gap; gap /= 2) {
        for (int i = gap; i < s->b->count; i++) {
            struct scout_item item = s->b->items[i];
            int j = i;
            while (j >= gap) {
                const struct scout_item *previous = &s->b->items[j - gap];
                int order = s->b->apps_view && column == NAME ?
                    folded_name(previous->info.name, item.info.name) :
                    compare_column(&previous->info, &item.info, column);
                if (!order)
                    order = strcmp(previous->info.name, item.info.name);
                if (!order)
                    order = previous->origin - item.origin;
                if (descending ? order >= 0 : order <= 0)
                    break;
                s->b->items[j] = *previous;
                j -= gap;
            }
            s->b->items[j] = item;
        }
    }
}

static void fill_list(struct scout *s, const char *selected, int origin)
{
    int row = 0;
    tb_list_set_count(s->b->list, 0);
    for (int i = 0; i < s->b->count; i++) {
        const struct scout_item *item = &s->b->items[i];
        set_detail_row(s->b->list, i, item, s->b->host_view,
                       s->b->net_view || s->b->servers_view);
        if (s->icons)
            tb_list_set_icon(s->b->list, i, s->b->servers_view ? standard_icon("Server") :
                             remote(s->b) ?
                             standard_icon(item->info.flags & GS_FLAG_FOLDER ?
                                           "Folder" : "Document") :
                             item_icon(item_folder(s, item), &item->info));
        tb_list_link_badge(s->b->list, i, (item->info.flags & GS_FLAG_JUMPLINK) != 0);
        if (selected && origin == item->origin && strcmp(selected, item->info.name) == 0)
            row = i;
    }
    tb_set_value(s->b->list, row);
}

static void sort_by(struct scout *s, int column)
{
    char selected[sizeof(s->b->items[0].info.name)];
    int row = tb_get_value(s->b->list);
    int origin = FOLDER_ENTRY;
    selected[0] = '\0';
    if (row >= 0 && row < s->b->count) {
        strlcpy(selected, s->b->items[row].info.name, sizeof(selected));
        origin = s->b->items[row].origin;
    }
    int previous = s->b->apps_view && s->b->sort_column < 0 ? NAME : s->b->sort_column;
    s->b->descending = previous == column && !s->b->descending;
    s->b->sort_column = column;
    s->sort_column = column;
    s->descending = s->b->descending;
    sort_items(s, column, s->b->descending);
    fill_list(s, selected, origin);
    tb_list_set_sort(s->b->list, column, s->b->descending);
}

static bool is_app(const struct gs_file_info *info);

/* View > Show Hidden Files: one switch for every window and the desktop,
 * kept in Scout.ini as "show hidden" (desktop-spec, "Stage 7", question
 * 94). */
static bool show_hidden;

static int read_listing(struct listing *list, const char *path, int origin)
{
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return fd;

    struct gs_file_info entry;
    int result;
    while ((result = gs_read_folder(fd, &entry)) == 1) {
        if ((entry.flags & GS_FLAG_INVISIBLE) && !show_hidden)
            continue;
        /* The Apps view shows apps and the folders that group them (Games),
         * never loose files. */
        if (origin != FOLDER_ENTRY && !(entry.flags & GS_FLAG_FOLDER))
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
    {"Home", HOME}, {"Documents", DOCUMENTS}, {"Apps", APPS}, {"Common", COMMON},
};
enum { DESKTOP_PLACES = sizeof(desktop_places) / sizeof(desktop_places[0]) };

static void place_path(const struct scout *s, int action, char path[SCOUT_PATH])
{
    switch (action) {
    case APPS: strlcpy(path, s->places.apps, SCOUT_PATH); break;
    case HOME: strlcpy(path, s->home, SCOUT_PATH); break;
    case DOCUMENTS: path_join(path, SCOUT_PATH, s->home, "Documents"); break;
    case COMMON: path_join(path, SCOUT_PATH, s->root, "Common"); break;
    case SYSTEM: path_join(path, SCOUT_PATH, s->root, "System"); break;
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

static bool folder_changed(const char *path, u64 *stamp, u64 *count)
{
    struct gs_file_info info;
    if (gs_info(path, &info) < 0)
        return false;
    bool changed = *stamp != info.modified || *count != info.items;
    *stamp = info.modified;
    *count = info.items;
    return changed;
}

/* ---- Desktop icons where they're put (Paul's choice, 7 Dec 2026) ----
 * Home, Documents, Apps and Common keep the first four spots, across the
 * top. Everything else stays where it's put, kept in Scout.ini by its
 * file's id, so a rename or a move and back keeps it: `Desktop 0a1b... =
 * 120, 340` (points from the top left). A new item goes under the point
 * it was dropped or right-clicked at, otherwise in the first free spot,
 * and is kept from then on. Places of items no longer there are dropped. */

static void hex_key(const u8 *bytes, int count, char *out);
static void save_settings(struct scout *s, gs_settings *settings);

#define PLACE_PREFIX "Desktop "

static void place_key(const struct gs_file_info *info, char key[48])
{
    strlcpy(key, PLACE_PREFIX, 48);
    hex_key(info->id, 16, key + strlen(key));
}

static void keep_place(struct scout *s, gs_settings *settings, int row)
{
    int x, y, i = row - DESKTOP_PLACES;
    if (i < 0 || i >= s->desktop_items.count || !tb_list_place_of(s->desktop_icons, row, &x, &y))
        return;
    char key[48], value[32];
    place_key(&s->desktop_items.items[i].info, key);
    snprintf(value, sizeof(value), "%d, %d", x, y);
    gs_settings_set_text(settings, key, value);
}

/* "120, 340": two whole numbers, a comma between. */
static bool read_number(const char **p, int *out)
{
    const char *s = *p;
    while (*s == ' ')
        s++;
    bool minus = *s == '-';
    if (minus)
        s++;
    if (*s < '0' || *s > '9')
        return false;
    int n = 0;
    while (*s >= '0' && *s <= '9' && n < 1000000)
        n = n * 10 + (*s++ - '0');
    while (*s == ' ')
        s++;
    *out = minus ? -n : n;
    *p = s;
    return true;
}

static bool read_place(const char *value, int *x, int *y)
{
    return read_number(&value, x) && *value++ == ',' && read_number(&value, y) && !*value;
}

static void place_desktop(struct scout *s, bool listed)
{
    tb_control *l = s->desktop_icons;
    tb_list_clear_places(l);
    for (int i = 0; i < DESKTOP_PLACES; i++) {
        int x, y;
        tb_list_free_spot(l, &x, &y);
        tb_list_place(l, i, x, y);
    }
    gs_settings *settings = gs_settings_open("Scout");
    if (!settings)
        return;
    bool changed = false;
    char key[48], value[32];
    for (int i = 0; i < s->desktop_items.count; i++) {
        int x, y;
        place_key(&s->desktop_items.items[i].info, key);
        if (gs_settings_text(settings, key, value, sizeof(value), NULL) &&
            read_place(value, &x, &y))
            tb_list_place(l, DESKTOP_PLACES + i, x, y);
    }
    int fresh = 0;
    for (int i = 0; i < s->desktop_items.count; i++) {
        int row = DESKTOP_PLACES + i, x, y;
        if (tb_list_place_of(l, row, &x, &y))
            continue;
        if (s->place_new) {                 /* each a little down and right of the last */
            tb_list_place_under(l, row, s->place_x + 16 * fresh, s->place_y + 16 * fresh);
            fresh++;
        } else {
            tb_list_free_spot(l, &x, &y);
            tb_list_place(l, row, x, y);
        }
        keep_place(s, settings, row);
        changed = true;
    }
    s->place_new = false;
    /* Places of items gone from the desktop: only once it's been read. */
    for (int n = 0; listed && gs_settings_name_at(settings, n, key, sizeof(key)); ) {
        bool here = strncmp(key, PLACE_PREFIX, strlen(PLACE_PREFIX)) != 0;
        for (int i = 0; !here && i < s->desktop_items.count; i++) {
            char mine[48];
            place_key(&s->desktop_items.items[i].info, mine);
            here = !strcmp(key, mine);
        }
        if (here) {
            n++;
        } else {
            gs_settings_remove(settings, key);
            changed = true;
        }
    }
    if (changed)
        save_settings(s, settings);
    gs_settings_close(settings);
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
    folder_changed(s->desktop_path, &s->desktop_stamp, &s->desktop_count);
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
        tb_list_link_badge(s->desktop_icons, DESKTOP_PLACES + i, (item->flags & GS_FLAG_JUMPLINK) != 0);
        if (selected_name && strcmp(selected_name, item->name) == 0)
            row = DESKTOP_PLACES + i;
    }
    tb_set_value(s->desktop_icons, row);
    free(s->desktop_items.items);
    s->desktop_items = list;
    place_desktop(s, err == GS_OK);
}

static bool host_there(void);
static void show_host_drive(struct scout *s, bool learn_type);
static void open_host(struct scout *s);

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
    tb_list_free_places(s->desktop_icons, true);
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
    tb_list_set_row(s->desktop_drive, DRIVE_DISK, drive_name);
    tb_list_set_icon(s->desktop_drive, DRIVE_DISK, standard_icon("Drive SSD"));
    tb_list_set_row(s->desktop_drive, DRIVE_NETWORK, "Network");
    tb_list_set_icon(s->desktop_drive, DRIVE_NETWORK, standard_icon("Network"));
    if (host_there())
        show_host_drive(s, false);
    refresh_desktop(s);
    tb_focus(s->desktop_icons);
    return true;
}

static void take_listing(struct scout *s, const struct listing *list, const char *path)
{
    free(s->b->items);
    s->b->items = list->items;
    s->b->count = list->count;
    s->b->host_view = false;
    s->b->net_view = false;
    s->b->servers_view = false;
    s->b->apps_view = path == NULL;
    if (path && path != s->b->folder)
        strlcpy(s->b->folder, path, sizeof(s->b->folder));
    /* Reopened at the next login with this: the folder, or for the Apps
     * view (not a folder of its own) the word --apps. */
    tb_window_file(s->b->window, path ? path : "--apps");
    char title[64];
    strlcpy(title, path ? path_name(path) : "Apps", sizeof(title));
    if (path) {
        char home[SCOUT_PATH], real_home[SCOUT_PATH];
        if (gs_get_home(home, sizeof(home)) >= 0 &&
            gs_real_path(home, real_home, sizeof(real_home)) == GS_OK &&
            strcmp(path, real_home) == 0)
            strlcpy(title, "Home", sizeof(title));
    }
    tb_set_title(s->b->window, title);
    char info[SCOUT_PATH + 32];
    if (path)
        snprintf(info, sizeof(info), "%d items  %s", s->b->count, path);
    else {
        int apps = 0;
        for (int i = 0; i < s->b->count; i++)
            apps += is_app(&s->b->items[i].info);
        int folders = s->b->count - apps;
        snprintf(info, sizeof(info), folders ? "%d apps, %d folder%s" : "%d apps", apps, folders,
                 folders == 1 ? "" : "s");
    }
    tb_set_info(s->b->window, info);
}

static int browse(struct scout *s, const char *path, const char *selected)
{
    struct listing list = {0};
    folder_changed(path, &s->b->folder_stamp, &s->b->folder_items);
    int result = read_listing(&list, path, FOLDER_ENTRY);
    if (result < 0) {
        free(list.items);
        return result;
    }
    take_listing(s, &list, path);
    sort_items(s, s->b->sort_column, s->b->descending);
    tb_list_set_sort(s->b->list, s->b->sort_column, s->b->descending);
    fill_list(s, selected, FOLDER_ENTRY);
    if (s->b->here[0])
        update_columns(s, s->b);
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
            item->host_owner = (u32)values[3];
            item->host_group = (u32)values[4];
            item->info.permissions = values[5];
        }
        if (!end)
            break;
        line = end + 1;
    }
    gs_free_memory(names);

    free(s->b->items);
    s->b->items = list.items;
    s->b->count = list.count;
    s->b->host_view = true;
    s->b->net_view = false;
    s->b->servers_view = false;
    s->b->apps_view = false;
    if (path != s->b->host_folder)
        strlcpy(s->b->host_folder, path, sizeof(s->b->host_folder));
    tb_window_file(s->b->window, NULL);    /* the Mac's folders aren't reopened */
    tb_set_title(s->b->window, *path ? path_name(path) : "Host Computer");
    char status[HOST_PATH_LIMIT + 32];
    snprintf(status, sizeof(status), "%d items  Host Computer/%s", s->b->count, path);
    tb_set_info(s->b->window, status);
    if (s->b->here[0])
        update_columns(s, s->b);
    sort_items(s, s->b->sort_column, s->b->descending);
    fill_list(s, NULL, FOLDER_ENTRY);
    return GS_OK;
}


/* ---- The network (docs/network-spec.md, step 4) ----
 * One server at a time, signed in with Jump > Network. libsmb2 (through
 * gs_smb.h) talks to one share per connection, so Scout keeps one for
 * the list of shares and one for each share opened, made when first
 * needed. The password stays in memory until Scout signs in somewhere
 * else or quits, so other shares open without asking again. */

#define NET_SHARES 8

struct network {
    struct gs_smb_where where;         /* the server and the name signed in as */
    char label[GS_FIND_NAME];          /* the name it announced, if found that way */
    char password[128];
    struct { char name[256]; struct smb2_context *smb2; } shares[NET_SHARES];
    char why[GS_SMB_WHY];              /* the last thing that went wrong */
};

#define NET_ERROR_REPORTED (-1000)     /* net->why says what */

static void net_forget(struct network *net, int i)
{
    gs_smb_disconnect(net->shares[i].smb2);
    net->shares[i].smb2 = NULL;
    net->shares[i].name[0] = 0;
}

static void net_close(struct network *net)
{
    if (!net)
        return;
    for (int i = 0; i < NET_SHARES; i++)
        net_forget(net, i);
    memset(net->password, 0, sizeof(net->password));
    free(net);
}

/* The connection for a share ("" for the list of shares). */
static struct smb2_context *net_share(struct network *net, const char *share)
{
    int free_slot = -1;
    for (int i = 0; i < NET_SHARES; i++) {
        if (net->shares[i].smb2 && strcmp(net->shares[i].name, share) == 0)
            return net->shares[i].smb2;
        if (!net->shares[i].smb2 && free_slot < 0)
            free_slot = i;
    }
    if (free_slot < 0) {
        free_slot = 0;                 /* all in use: let the first go */
        net_forget(net, 0);
    }
    struct gs_smb_where where = net->where;
    strlcpy(where.share, share, sizeof(where.share));
    struct smb2_context *smb2 = gs_smb_connect(&where, net->password, net->why);
    if (smb2) {
        strlcpy(net->shares[free_slot].name, share, sizeof(net->shares[free_slot].name));
        net->shares[free_slot].smb2 = smb2;
    }
    return smb2;
}

/* The connection's gone (the server closed it after a quiet spell, say):
 * the next use makes a new one. */
static void net_drop(struct network *net, const char *share)
{
    for (int i = 0; i < NET_SHARES; i++)
        if (net->shares[i].smb2 && strcmp(net->shares[i].name, share) == 0)
            net_forget(net, i);
}

/* "Share/Notes/a.txt" into the share and the path inside it. */
static void net_split(const char *path, char share[256], const char **inside)
{
    const char *slash = strchr(path, '/');
    usize n = slash ? (usize)(slash - path) : strlen(path);
    if (n > 255)
        n = 255;
    memcpy(share, path, n);
    share[n] = 0;
    *inside = slash ? slash + 1 : "";
}

static bool net_add(struct listing *list, const char *name, bool folder, u64 size, u64 modified,
                    u64 created)
{
    if (strlen(name) >= sizeof(list->items[0].info.name))
        return true;                   /* too long for GS/OS: left out */
    if (list->count == list->room) {
        int room = list->room ? list->room * 2 : 16;
        void *items = realloc(list->items, (usize)room * sizeof(*list->items));
        if (!items)
            return false;
        list->items = items;
        list->room = room;
    }
    struct scout_item *item = &list->items[list->count++];
    *item = (struct scout_item){0};
    strlcpy(item->info.name, name, sizeof(item->info.name));
    if (folder) {
        item->info.flags = GS_FLAG_FOLDER;
        strlcpy(item->info.type, "DIR", sizeof(item->info.type));
    }
    item->info.size = size;
    item->info.modified = modified;
    item->info.created = created;
    return true;
}

struct net_listing {
    struct listing list;
    bool short_of_memory;
};

static void net_share_came(const char *name, const char *remark, void *arg)
{
    (void)remark;
    struct net_listing *l = arg;
    if (!net_add(&l->list, name, true, 0, 0, 0))
        l->short_of_memory = true;
}

static void net_item_came(const struct gs_smb_item *item, void *arg)
{
    struct net_listing *l = arg;
    if (!show_hidden && item->name[0] == '.')
        return;
    if (!net_add(&l->list, item->name, item->folder, item->size, item->modified, item->created))
        l->short_of_memory = true;
}

static int net_list(struct network *net, const char *path, struct net_listing *l)
{
    char share[256];
    const char *inside;
    net_split(path, share, &inside);
    /* Once more with a new connection if the old one has gone. */
    for (int attempt = 0; attempt < 2; attempt++) {
        free(l->list.items);
        *l = (struct net_listing){0};
        struct smb2_context *smb2 = net_share(net, share);
        if (!smb2)
            return NET_ERROR_REPORTED;
        int err = *share ? gs_smb_list(smb2, inside, net_item_came, l, net->why) :
                           gs_smb_shares(smb2, net_share_came, l, net->why);
        if (err == GS_OK)
            return l->short_of_memory ? GS_ERR_NO_MEMORY : GS_OK;
        net_drop(net, share);
    }
    free(l->list.items);
    l->list.items = NULL;
    return NET_ERROR_REPORTED;
}

static int browse_net(struct scout *s, const char *path)
{
    if (!s->net)
        return GS_ERR_NOT_FOUND;
    struct net_listing l = {0};
    int err = net_list(s->net, path, &l);
    if (err) {
        free(l.list.items);
        return err;
    }
    free(s->b->items);
    s->b->items = l.list.items;
    s->b->count = l.list.count;
    s->b->host_view = false;
    s->b->net_view = true;
    s->b->servers_view = false;
    s->b->apps_view = false;
    if (path != s->b->net_folder)
        strlcpy(s->b->net_folder, path, sizeof(s->b->net_folder));
    tb_window_file(s->b->window, NULL);    /* network folders aren't reopened */
    tb_set_title(s->b->window, *path ? path_name(path) :
                 s->net->label[0] ? s->net->label : s->net->where.server);
    char status[SCOUT_PATH + 300];
    snprintf(status, sizeof(status), "%d %s  //%s/%s", s->b->count,
             *path ? "items" : "shares", s->net->where.server, path);
    tb_set_info(s->b->window, status);
    if (s->b->here[0])
        update_columns(s, s->b);
    sort_items(s, s->b->sort_column, s->b->descending);
    fill_list(s, NULL, FOLDER_ENTRY);
    return GS_OK;
}

/* ---- The Network window: servers found by themselves ----
 * Opened from the Network icon on the desktop. Scout asks once by
 * Bonjour (gs_find.h), then takes the answers on a timer as they come,
 * so it keeps answering while it waits. It asks again after a second (an
 * answer can be lost) and stops after three. Servers found stay listed
 * until Refresh looks again. */

#define FIND_TICK     200              /* ms between looks for answers */
#define FIND_AGAIN    1000             /* ms: ask a second time */
#define FIND_FOR      3000             /* ms: stop looking */

struct finding {
    struct gs_find *find;
    int timer;
    u64 started;
    bool asked_again;
};

static int browse_servers(struct scout *s);

static void server_came(const struct gs_found_server *server, void *arg)
{
    struct scout *s = arg;
    for (int i = 0; i < s->found_count; i++)
        if (!strcmp(s->found[i].name, server->name)) {
            s->found[i] = *server;     /* the same server, maybe a new address */
            return;
        }
    if (s->found_count < NETWORK_SERVERS)
        s->found[s->found_count++] = *server;
}

/* Every Network window shows the list again (there's one as a rule). */
static void show_servers(struct scout *s)
{
    struct browser *was = s->b;
    for (struct browser *b = s->browsers; b; b = b->next)
        if (b->servers_view) {
            s->b = b;
            browse_servers(s);
        }
    s->b = was;
}

static void stop_finding(struct scout *s)
{
    if (!s->finding)
        return;
    tb_stop_timer(s->finding->timer);
    gs_find_stop(s->finding->find);
    free(s->finding);
    s->finding = NULL;
}

/* Looks again from the start: Refresh, or the first Network window. */
static void start_finding(struct scout *s)
{
    stop_finding(s);
    s->found_count = 0;
    s->find_why[0] = 0;
    struct finding *f = calloc(1, sizeof(*f));
    if (!f) {
        strlcpy(s->find_why, "not enough memory", sizeof(s->find_why));
        return;
    }
    f->find = gs_find_start(s->find_why);
    if (!f->find) {
        free(f);
        return;
    }
    f->timer = tb_set_timer(FIND_TICK, true);
    f->started = gs_uptime();
    s->finding = f;
}

/* The timer: answers that have come, and whether to ask again or stop. */
static void finding_tick(struct scout *s)
{
    struct finding *f = s->finding;
    bool changed = gs_find_poll(f->find, server_came, s) > 0;
    u64 spent = gs_uptime() - f->started;
    if (!f->asked_again && spent >= FIND_AGAIN) {
        gs_find_ask(f->find);
        f->asked_again = true;
    }
    if (spent >= FIND_FOR) {
        stop_finding(s);
        changed = true;                /* its line says it's done */
    }
    if (changed)
        show_servers(s);
}

/* The server signed in to, as the Network window shows it. */
static void signed_in_server(const struct network *net, struct gs_found_server *out)
{
    strlcpy(out->name, net->label[0] ? net->label : net->where.server, sizeof(out->name));
    strlcpy(out->address, net->where.server, sizeof(out->address));
    out->port = 445;
}

static int browse_servers(struct scout *s)
{
    if (!s->finding && !s->found_count && !s->find_why[0])
        start_finding(s);
    char selected[GS_FIND_NAME] = "";
    int row = tb_get_value(s->b->list);
    if (s->b->servers_view && row >= 0 && row < s->b->count)
        strlcpy(selected, s->b->items[row].info.name, sizeof(selected));
    /* The servers found, and the one signed in to if it didn't announce
     * itself (typed in with Connect to Server). */
    struct gs_found_server own;
    bool add_own = false;
    if (s->net) {
        signed_in_server(s->net, &own);
        add_own = true;
        for (int i = 0; i < s->found_count; i++)
            if (!strcmp(s->found[i].name, own.name) || !strcmp(s->found[i].address, own.address))
                add_own = false;
    }
    struct listing list = {0};
    for (int i = 0; i < s->found_count + add_own; i++) {
        const struct gs_found_server *server = i < s->found_count ? &s->found[i] : &own;
        if (!net_add(&list, server->name, true, 0, 0, 0)) {
            free(list.items);
            return GS_ERR_NO_MEMORY;
        }
        strlcpy(list.items[list.count - 1].info.type, "SMB", sizeof(list.items[0].info.type));
    }
    free(s->b->items);
    s->b->items = list.items;
    s->b->count = list.count;
    s->b->host_view = false;
    s->b->net_view = false;
    s->b->servers_view = true;
    s->b->apps_view = false;
    tb_window_file(s->b->window, NULL);
    tb_set_title(s->b->window, "Network");
    char status[GS_FIND_WHY + 64];
    if (s->find_why[0])
        snprintf(status, sizeof(status), "Can't look for servers: %s", s->find_why);
    else if (s->finding)
        snprintf(status, sizeof(status), "Looking for servers...");
    else if (!s->b->count)
        snprintf(status, sizeof(status), "No servers found. File > Connect to Server types one in.");
    else
        snprintf(status, sizeof(status), "%d server%s", s->b->count, s->b->count == 1 ? "" : "s");
    tb_set_info(s->b->window, status);
    sort_items(s, s->b->sort_column, s->b->descending);
    fill_list(s, selected[0] ? selected : NULL, FOLDER_ENTRY);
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
    for (int i = 1; i < s->b->count; i++) {
        /* Two apps with one name clash; two Games folders (yours and the
         * shared one) don't, they just both show. */
        if (is_app(&s->b->items[i - 1].info) && is_app(&s->b->items[i].info) &&
            folded_name(s->b->items[i - 1].info.name, s->b->items[i].info.name) == 0) {
            s->b->items[i - 1].name_clash = true;
            s->b->items[i].name_clash = true;
        }
    }
    int column = s->b->sort_column < 0 ? NAME : s->b->sort_column;
    if (column != NAME || s->b->descending)
        sort_items(s, column, s->b->descending);
    tb_list_set_sort(s->b->list, column, s->b->descending);
    fill_list(s, NULL, FOLDER_ENTRY);
    return GS_OK;
}

static bool child_path(const char *folder, const char *name, char path[SCOUT_PATH])
{
    if (strlen(folder) + 1 + strlen(name) >= SCOUT_PATH)
        return false;
    path_join(path, SCOUT_PATH, folder, name);
    return true;
}

/* ---- Browser windows (Paul's choices, 6 Dec 2026) ----
 * On the desktop each folder opens in a window of its own, from the
 * desktop and from other windows alike; opening one already open brings
 * it to the front. Each keeps its place and size (the window server, in
 * Windows.ini, under the folder's id) and its view and sort (Scout's own
 * Home/Settings/Scout.ini, hidden): `0a1b... = icons, Size, reversed`. */

enum { VIEW_FOLDER, VIEW_APPS, VIEW_HOST, VIEW_NET, VIEW_SERVERS };

static const char *const column_names[COLUMN_COUNT] = {
    "Name", "Type", "Size", "Modified", "Owner", "Group", "Access", "Flags"
};

static void hex_key(const u8 *bytes, int count, char *out)
{
    static const char digits[] = "0123456789abcdef";
    for (int i = 0; i < count; i++) {
        out[i * 2] = digits[bytes[i] >> 4];
        out[i * 2 + 1] = digits[bytes[i] & 15];
    }
    out[count * 2] = '\0';
}

/* A path's own number, for what has no id (a Mac folder). */
static void path_key(const char *prefix, const char *path, char key[36])
{
    u64 h = 0xcbf29ce484222325ull;
    for (const char *c = path; *c; c++)
        h = (h ^ (u8)*c) * 0x100000001b3ull;
    u8 bytes[8];
    for (int i = 0; i < 8; i++)
        bytes[i] = (u8)(h >> (56 - 8 * i));
    strlcpy(key, prefix, 36);
    usize n = strlen(key);
    hex_key(bytes, 8, key + n);
}

/* A folder is known by its id, so it keeps its window when it's renamed
 * or moved. */
static void view_key(int kind, const char *path, char key[36])
{
    if (kind == VIEW_APPS) {
        strlcpy(key, "Apps", 36);
        return;
    }
    if (kind == VIEW_SERVERS) {
        strlcpy(key, "Network", 36);
        return;
    }
    if (kind == VIEW_HOST) {
        path_key("Host ", path, key);
        return;
    }
    if (kind == VIEW_NET) {
        path_key("Net ", path, key);
        return;
    }
    struct gs_file_info info;
    static const u8 none[16];
    if (gs_info(path, &info) == GS_OK && memcmp(info.id, none, 16) != 0)
        hex_key(info.id, 16, key);
    else
        path_key("Path ", path, key);
}

static void settings_path(const struct scout *s, char path[SCOUT_PATH])
{
    char folder[SCOUT_PATH];
    path[0] = '\0';
    if (s->home[0] && child_path(s->home, "Settings", folder))
        child_path(folder, "Scout.ini", path);
}

/* A folder's own view and sort, if it has been given one; otherwise the
 * window keeps what it has (a new one: the view last chosen). */
static void load_view(struct scout *s, struct browser *b, const char *key)
{
    gs_settings *settings = s->icons ? gs_settings_open("Scout") : NULL;
    char value[64];
    bool have = settings && gs_settings_text(settings, key, value, sizeof(value), NULL);
    gs_settings_close(settings);
    if (!have)
        return;
    char *word = value, *next;
    for (int part = 0; word; part++, word = next) {
        next = strchr(word, ',');
        if (next)
            *next++ = '\0';
        while (*word == ' ')
            word++;
        usize n = strlen(word);
        while (n && word[n - 1] == ' ')
            word[--n] = '\0';
        if (part == 0) {
            for (int i = 0; i < 3; i++)
                if (strcmp(word, style_names[i]) == 0)
                    b->style = i;
        } else if (part == 1) {
            b->sort_column = -1;
            for (int i = 0; i < COLUMN_COUNT; i++)
                if (strcmp(word, column_names[i]) == 0)
                    b->sort_column = i;
            b->descending = false;
        } else if (part == 2) {
            b->descending = strcmp(word, "reversed") == 0;
        }
    }
}

static void save_setting(struct scout *s, const char *key, const char *value);

static void save_view(struct scout *s, const struct browser *b)
{
    if (!s->icons || !b->here[0])
        return;
    char value[64];
    snprintf(value, sizeof(value), "%s", style_names[b->style]);
    if (b->sort_column >= 0 && b->sort_column < COLUMN_COUNT) {
        strlcat(value, ", ", sizeof(value));
        strlcat(value, column_names[b->sort_column], sizeof(value));
        if (b->descending)
            strlcat(value, ", reversed", sizeof(value));
    }
    save_setting(s, b->here, value);
}

static void save_setting(struct scout *s, const char *key, const char *value)
{
    gs_settings *settings = gs_settings_open("Scout");
    if (!settings)
        return;
    gs_settings_set_text(settings, key, value);
    save_settings(s, settings);
    gs_settings_close(settings);
}

static void save_settings(struct scout *s, gs_settings *settings)
{
    int err = gs_settings_save(settings);
    char path[SCOUT_PATH];
    struct gs_file_info info;
    settings_path(s, path);
    if (err == GS_OK && path[0] && gs_info(path, &info) == GS_OK &&
        !(info.flags & GS_FLAG_INVISIBLE))
        gs_set_hidden(path, true);          /* Scout's own: kept out of sight */
}

static struct browser *browser_of(const struct scout *s, const tb_window *w)
{
    for (struct browser *b = s->browsers; b; b = b->next)
        if (b->window == w)
            return b;
    return NULL;
}

static struct browser *new_browser(struct scout *s, const char *key)
{
    /* On the desktop the Name column has two more cells, for the icons. */
    static const int widths[] = {25, 6, 15, 18, 11, 8, 18, 0};
    static const int icon_widths[] = {27, 6, 15, 18, 11, 8, 18, 0};
    struct browser *b = calloc(1, sizeof(*b));
    if (!b)
        return NULL;
    b->window = tb_new_window("Scout", 18, s->icons ? 128 : 126, TB_WINDOW_CLOSE | TB_WINDOW_STILL);
    if (b->window)
        b->list = tb_new_list(b->window, 1, 1, 0, 0,
                              "Name|Type|Size (B)|Modified|Owner|Group|Access|Flags",
                              s->icons ? icon_widths : widths);
    if (!b->list) {
        if (b->window)
            tb_dispose_window(b->window);
        free(b);
        return NULL;
    }
    strlcpy(b->key, key, sizeof(b->key));
    tb_keep_place_as(b->window, key);
    b->sort_column = s->sort_column;
    b->descending = s->descending;
    b->style = s->last_style;
    load_view(s, b, key);
    if (s->icons) {
        tb_list_icons(b->list, true);
        tb_list_icon_grid(b->list, b->style == STYLE_ICONS);
        b->tab = tb_new_button(b->window, 1, -1, ">", TB_BUTTON_EDGE);
        tb_set_size_limits(b->window, 5, 14, 0, 0);
    }
    tb_list_clickable_headers(b->list, true);
    tb_list_double_click(b->list, true);
    tb_list_pick_several(b->list, true);
    tb_list_drags(b->list, true);
    tb_set_menu_bar(b->window, s->menus, s->menu_count);
    tb_focus(b->list);
    b->next = s->browsers;
    s->browsers = b;
    return b;
}

static void dispose_browser(struct scout *s, struct browser *b)
{
    for (struct browser **p = &s->browsers; *p; p = &(*p)->next) {
        if (*p == b) {
            *p = b->next;
            break;
        }
    }
    tb_dispose_window(b->window);
    free(b->items);
    free(b->nodes);
    for (int i = 0; i < COLUMN_LISTS; i++)
        free(b->col_items[i].items);
    free(b);
    if (s->b == b)
        s->b = s->browsers;
}

/* Shows a folder (or Apps, or a Mac folder) in its own window, made if
 * it isn't open, brought to the front if it is. In text, the one window
 * goes there. `show` false: made but kept closed (the desktop's File
 * menu works on its items through a Desktop window it doesn't show). */
static int browse_net(struct scout *s, const char *path);
static bool browser_alive(const struct scout *s, const struct browser *b);

static int open_view(struct scout *s, int kind, const char *path, const char *selected,
                     bool show)
{
    char key[36], where[SCOUT_PATH];
    strlcpy(where, path ? path : "", sizeof(where));    /* path may be a window's own */
    if (kind == VIEW_FOLDER) {
        int err = gs_real_path(path, where, sizeof(where));
        if (err)
            return err;
    }
    view_key(kind, where, key);
    bool moving = s->in_place && s->b && browser_alive(s, s->b);
    struct browser *b = moving ? s->b : s->icons ? NULL : s->browsers;
    for (struct browser *o = s->browsers; !b && o; o = o->next)
        if (strcmp(o->here, key) == 0)
            b = o;
    bool made = false;
    if (!b) {
        if (!(b = new_browser(s, key)))
            return GS_ERR_NO_MEMORY;
        made = true;
        if (!show)
            tb_close_window(b->window);
    }
    struct browser *was = s->b;
    s->b = b;
    /* Moving a window on: remember where it was, for Back. */
    bool remembered = false;
    if (!made && b->here[0] && strcmp(b->here, key) != 0 && !s->going_back) {
        if (b->back_count == BROWSER_HISTORY) {
            memmove(b->back_kind, b->back_kind + 1, sizeof(b->back_kind[0]) * (BROWSER_HISTORY - 1));
            memmove(b->back_path, b->back_path + 1, sizeof(b->back_path[0]) * (BROWSER_HISTORY - 1));
            b->back_count--;
        }
        int k = b->apps_view ? VIEW_APPS : b->servers_view ? VIEW_SERVERS :
                b->host_view ? VIEW_HOST : b->net_view ? VIEW_NET : VIEW_FOLDER;
        b->back_kind[b->back_count] = k;
        strlcpy(b->back_path[b->back_count], k == VIEW_HOST ? b->host_folder :
                k == VIEW_NET ? b->net_folder : b->folder, SCOUT_PATH);
        b->back_count++;
        remembered = true;
    }
    if (!made && s->icons) {          /* moved on: the folder's own view, if it has one */
        load_view(s, b, key);
        tb_list_icon_grid(b->list, b->style == STYLE_ICONS);
    }
    int err = kind == VIEW_APPS ? browse_apps(s) :
              kind == VIEW_SERVERS ? browse_servers(s) :
              kind == VIEW_HOST ? browse_host(s, where) :
              kind == VIEW_NET ? browse_net(s, where) : browse(s, where, selected);
    if (err < 0) {
        if (remembered)
            b->back_count--;
        if (made)
            dispose_browser(s, b);
        s->b = was && was != b ? was : s->b;
        return err;
    }
    strlcpy(b->here, key, sizeof(b->here));
    update_columns(s, b);
    if (show)
        tb_show_window(b->window);
    return GS_OK;
}

static int open_folder(struct scout *s, const char *path)
{
    return open_view(s, VIEW_FOLDER, path, NULL, true);
}

static void refresh_views(struct scout *s);

static const struct scout_item *selected_item(const struct scout *s)
{
    if (!s->b)
        return NULL;
    int row = tb_get_value(s->b->list);
    return row >= 0 && row < s->b->count ? &s->b->items[row] : NULL;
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
    if (err == GS_OK)
        refresh_views(s);
    return err;
}

static int restore_from_bin(struct scout *s, const struct scout_item *item)
{
    char metadata[SCOUT_PATH], source[SCOUT_PATH], target[SCOUT_PATH];
    int err = bin_metadata(s, item->info.name, metadata);
    if (err != GS_OK || !child_path(s->b->folder, item->info.name, source))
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
    err = gs_entry_info(target, &existing);
    if (err == GS_OK)
        return GS_ERR_EXISTS;
    if (err != GS_ERR_NOT_FOUND)
        return err;
    err = gs_rename(source, target);
    if (err == GS_OK) {
        gs_delete(metadata);
        refresh_views(s);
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

/* Get Info: the Toolbox's, shared with About <App Name> (names-spec,
 * "About the app"), so both show exactly the same. */
static int info_at(const char *path)
{
    return tb_get_info("Get Info", path);
}

static bool app_opens(const char *app, int count, const char *const *paths);

static int open_item(struct scout *s, const char *folder, const struct gs_file_info *entry)
{
    char path[SCOUT_PATH];
    if (!child_path(folder, entry->name, path))
        return GS_ERR_BAD_NAME;
    struct gs_file_info resolved;
    if (entry->flags & GS_FLAG_JUMPLINK) {
        int err = gs_info(path, &resolved);
        if (err)
            return err;
        entry = &resolved;
    }
    bool app = strcmp(entry->type, "APP") == 0;
    if (!app && (entry->flags & GS_FLAG_FOLDER))
        return open_folder(s, path);

    if (!gs_on_desktop()) {
        tb_alert(TB_NOTE, "Start Scout with open scout to launch apps on the desktop.", "OK");
        return GS_OK;
    }
    if (!app && strcmp(entry->type, "BIN") != 0) {
        /* A document: the app whose opens line lists its type (question 93). */
        char opener[SCOUT_PATH], message[96];
        if (gs_app_for_type(entry->type, opener, sizeof(opener)) != GS_OK) {
            if (entry->type[0])
                snprintf(message, sizeof(message), "No app opens %s files.", entry->type);
            else
                strlcpy(message, "No app opens this file.", sizeof(message));
            tb_alert(TB_NOTE, message, "OK");
            return GS_OK;
        }
        char *args[] = {opener, path, NULL};
        return gs_spawn_on_desktop(opener, 2, args);
    }
    /* A text app (GS BASIC) has no window: login runs it in GS/Term. */
    if (app && gs_app_is_text(path))
        return gs_run_in_term(path);
    char *args[] = {path, NULL};
    return gs_spawn_on_desktop(path, 1, args);
}

static int open_server(struct scout *s, const char *name);

static int open_selection(struct scout *s)
{
    const struct scout_item *item = selected_item(s);
    if (!item)
        return GS_OK;
    if (!remote(s->b))
        return open_item(s, item_folder(s, item), &item->info);
    if (!(item->info.flags & GS_FLAG_FOLDER))
        return GS_OK;
    if (s->b->servers_view)
        return open_server(s, item->info.name);
    if (s->b->net_view) {
        char path[SCOUT_PATH];
        if (!child_path(s->b->net_folder, item->info.name, path))
            return GS_ERR_BAD_NAME;
        return open_view(s, VIEW_NET, *s->b->net_folder ? path : item->info.name, NULL, true);
    }

    char path[HOST_PATH_LIMIT];
    int length = snprintf(path, sizeof(path), "%s%s%s", s->b->host_folder,
                          *s->b->host_folder ? "/" : "", item->info.name);
    if (length < 0 || (usize)length >= sizeof(path))
        return GS_ERR_BAD_NAME;
    return open_view(s, VIEW_HOST, path, NULL, true);
}

/* The folder a path is in, as a length of it. */
static usize parent_length(const char *path)
{
    usize at = (usize)(path_name(path) - path);
    return at > 1 ? at - 1 : 1;
}

/* Up a Folder opens the folder it's in; the places open theirs: in the
 * same window from a window, in a new one from the desktop. */
static int go_to(struct scout *s, int action)
{
    char path[SCOUT_PATH];
    switch (action) {
    case BACK: {
        if (!s->b || !s->b->back_count)
            return GS_OK;
        struct browser *b = s->b;
        int n = --b->back_count;
        strlcpy(path, b->back_path[n], sizeof(path));
        s->going_back = true;
        int err = open_view(s, b->back_kind[n], path, NULL, true);
        s->going_back = false;
        if (err < 0 && browser_alive(s, b))
            b->back_count++;
        return err;
    }
    case UP:
        if (!s->b || s->b->apps_view)
            return GS_OK;
        if (s->b->net_view) {
            if (!*s->b->net_folder)            /* a server's shares: the Network window */
                return open_view(s, VIEW_SERVERS, "", NULL, true);
            strlcpy(path, s->b->net_folder, sizeof(path));
            char *slash = strrchr(path, '/');
            *(slash ? slash : path) = 0;
            return open_view(s, VIEW_NET, path, NULL, true);
        }
        if (s->b->host_view) {
            if (!*s->b->host_folder)
                return GS_OK;
            strlcpy(path, s->b->host_folder, sizeof(path));
            const char *name = path_name(path);
            char *slash = name == path ? path : path + (name - path - 1);
            *slash = 0;
            return open_view(s, VIEW_HOST, path, NULL, true);
        }
        if (strcmp(s->b->folder, s->root) == 0)
            return GS_OK;
        strlcpy(path, s->b->folder, sizeof(path));
        path[parent_length(path)] = '\0';
        return open_folder(s, path);
    case APPS:
        return open_view(s, VIEW_APPS, NULL, NULL, true);
    case HOME:
    case DOCUMENTS:
    case COMMON:
    case SYSTEM:
        place_path(s, action, path);
        return path[0] ? open_folder(s, path) : GS_ERR_NOT_FOUND;
    case DISK:
        return open_folder(s, s->root);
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
        return err ? err : open_folder(s, path);
    }
    int action = DISK;
    if (control == s->desktop_drive && row == DRIVE_NETWORK)
        return open_view(s, VIEW_SERVERS, "", NULL, true);
    if (control == s->desktop_drive && row == DRIVE_HOST && s->host_shown) {
        open_host(s);
        return GS_OK;
    }
    if (control == s->desktop_icons) {
        if (row >= DESKTOP_PLACES) {
            int i = row - DESKTOP_PLACES;
            return i < s->desktop_items.count ?
                open_item(s, s->desktop_path, &s->desktop_items.items[i].info) : GS_OK;
        }
        action = desktop_places[row].action;
    }
    return go_to(s, action);
}

/* ---- Drag and drop (desktop-spec, "Drag and drop", bit 3) ----
 * Dragged: the browser's rows and the desktop's own items. The drive and
 * the Apps, Home, Common and Documents icons stay put (Paul's answer, 6
 * Dec 2026) but take drops, as does the Bin. Move or copy (question 62):
 * the same drive moves, another copies, the system key flips it; the Bin
 * always moves. A name already there asks Replace or Stop; a copy into
 * its own folder is "name copy" (Paul's answers, 6 Dec 2026). */

enum { DROP_NONE, DROP_FOLDER, DROP_BIN, DROP_APP, DROP_NET };

/* Network and Local Host files in a drag (docs/network-spec.md, "Drag
 * and drop"). They aren't GS/OS paths, so nothing can take them for one:
 * "smb://server/Share/Notes/a.txt" and "host:folder/a.txt". A folder
 * ends with "/" (files only for now, Paul 8 Dec 2026: a folder says no). */
#define NET_DRAG  "smb://"
#define HOST_DRAG "host:"

static bool far_path(const char *path)
{
    return !strncmp(path, NET_DRAG, strlen(NET_DRAG)) ||
           !strncmp(path, HOST_DRAG, strlen(HOST_DRAG));
}

static bool far_item_path(const struct scout *s, const struct browser *b,
                          const struct scout_item *item, char path[SCOUT_PATH])
{
    const char *end = item->info.flags & GS_FLAG_FOLDER ? "/" : "";
    int n;
    if (b->net_view && s->net)
        n = snprintf(path, SCOUT_PATH, NET_DRAG "%s/%s/%s%s", s->net->where.server,
                     b->net_folder, item->info.name, end);
    else if (b->host_view)
        n = snprintf(path, SCOUT_PATH, HOST_DRAG "%s%s%s%s", b->host_folder,
                     *b->host_folder ? "/" : "", item->info.name, end);
    else
        return false;
    return n > 0 && n < SCOUT_PATH;
}

/* A network file from the share Scout is signed in to: the path inside
 * the server ("Share/Notes/a.txt"); NULL if it's another server's. */
static const char *net_drag_path(const struct scout *s, const char *path)
{
    if (!s->net || strncmp(path, NET_DRAG, strlen(NET_DRAG)))
        return NULL;
    path += strlen(NET_DRAG);
    usize n = strlen(s->net->where.server);
    if (strncmp(path, s->net->where.server, n) || path[n] != '/')
        return NULL;
    return path + n + 1;
}

/* Can this network or Local Host file be copied into GS/OS? */
static bool far_file_ok(const struct scout *s, const char *path)
{
    usize n = strlen(path);
    if (!n || path[n - 1] == '/')
        return false;                       /* a folder: later */
    return !strncmp(path, HOST_DRAG, strlen(HOST_DRAG)) || net_drag_path(s, path);
}

static bool is_app(const struct gs_file_info *info)
{
    return (info->flags & GS_FLAG_FOLDER) && strcmp(info->type, "APP") == 0;
}

/* A folder takes files moved or copied into it; an app takes files to
 * open (which ones is up to app_opens). */
static bool takes_drops(const struct gs_file_info *info)
{
    return info->flags & GS_FLAG_FOLDER;
}

/* Does `type` appear in an "opens = TXT, BAS" list? Capitals don't count. */
/* Would the app open every one of these files? Its package.info says
 * which types: "opens = TXT, BAS" (Paul's answers, 6 Dec 2026: types from
 * package.info; it lights only if it opens all of them). Folders never.
 * No files known yet (another program's drag): yes, asked again at the
 * drop. */
static bool app_opens(const char *app, int count, const char *const *paths)
{
    if (!gs_app_opens_type(app, NULL))
        return false;
    for (int i = 0; i < count; i++) {
        struct gs_file_info info;
        if (gs_info(paths[i], &info) != GS_OK || (info.flags & GS_FLAG_FOLDER) ||
            !gs_app_opens_type(app, info.type))
            return false;
    }
    return true;
}

/* Where a drop at this place would go: the folder, and the row to light
 * (-1: none). */
static int drop_target(struct scout *s, const tb_event *e, char folder[SCOUT_PATH], int *light)
{
    *light = -1;
    folder[0] = '\0';
    struct browser *b = browser_of(s, e->window);
    if (b) {
        s->b = b;
        if (remote(s->b)) {
            /* Only a network folder (not Local Host, which has no "put",
             * nor the servers or the shares): there, or a folder row. */
            if (!s->b->net_view || !*s->b->net_folder || !s->net)
                return DROP_NONE;
            const char *name = NULL;
            if (e->control == s->b->list && e->item >= 0 && e->item < s->b->count &&
                takes_drops(&s->b->items[e->item].info)) {
                name = s->b->items[e->item].info.name;
                *light = e->item;
            }
            int n = name ? snprintf(folder, SCOUT_PATH, "%s/%s", s->b->net_folder, name) :
                           snprintf(folder, SCOUT_PATH, "%s", s->b->net_folder);
            return n > 0 && n < SCOUT_PATH ? DROP_NET : DROP_NONE;
        }
        if (e->control == s->b->list && e->item >= 0 && e->item < s->b->count &&
            takes_drops(&s->b->items[e->item].info)) {
            const struct scout_item *item = &s->b->items[e->item];
            if (!child_path(item_folder(s, item), item->info.name, folder))
                return DROP_NONE;
            *light = e->item;
            if (is_app(&item->info))
                return DROP_APP;
        } else if (s->b->apps_view) {
            return DROP_NONE;
        } else {
            strlcpy(folder, s->b->folder, SCOUT_PATH);
        }
    } else if (s->desktop && e->window == s->desktop) {
        if (e->control == s->desktop_bin && e->item == 0) {
            *light = 0;
            return DROP_BIN;
        }
        if (e->control == s->desktop_drive && e->item == DRIVE_DISK) {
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
            if (is_app(info))
                return DROP_APP;
        } else if (e->control == s->desktop_drive) {
            return DROP_NONE;               /* Network, Local Host: not GS/OS folders */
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
    /* Into a network folder: GS/OS files only, always a copy. Network to
     * network is for later (Paul, 8 Dec 2026). */
    if (kind == DROP_NET) {
        for (int i = 0; i < count; i++) {
            struct gs_file_info info;
            if (far_path(paths[i]) || gs_info(paths[i], &info) != GS_OK ||
                (info.flags & GS_FLAG_FOLDER))
                return TB_DRAG_NO;
        }
        return TB_DRAG_COPY;
    }
    /* Out of a network or Local Host window: copied into a GS/OS folder.
     * Not to the Bin, nor opened in an app (Paul, 8 Dec 2026: not yet). */
    if (count > 0 && far_path(paths[0])) {
        if (kind != DROP_FOLDER)
            return TB_DRAG_NO;
        for (int i = 0; i < count; i++)
            if (!far_file_ok(s, paths[i]))
                return TB_DRAG_NO;
        return TB_DRAG_COPY;
    }
    if (kind == DROP_APP)                   /* `folder` is the app */
        return app_opens(folder, count, paths) ? TB_DRAG_OPEN : TB_DRAG_NO;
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
    for (struct browser *b = s->browsers; b; b = b->next)
        if (b->list == list)
            s->b = b;
    if (!s->b && list != s->desktop_icons)
        return;
    int rows = s->b && list == s->b->list ? s->b->count : list == s->desktop_icons ?
               DESKTOP_PLACES + s->desktop_items.count : 0;
    /* From a network or Local Host window: its files, copied in at the
     * drop. Not the servers or the shares. */
    bool far = s->b && list == s->b->list && remote(s->b);
    if (!rows || (far && (s->b->servers_view || (s->b->net_view && (!*s->b->net_folder || !s->net)))))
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
        if (far) {
            if (!far_item_path(s, s->b, &s->b->items[row], buf[n]))
                continue;
            memset(ids[n], 0, 16);          /* no GS/OS file */
            paths[n] = buf[n];
            n++;
            continue;
        }
        if (s->b && list == s->b->list) {
            item = &s->b->items[row];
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
    int err = gs_entry_info(from, &info);
    if (err != GS_OK)
        return err;
    if (info.flags & GS_FLAG_JUMPLINK) {
        char target[SCOUT_PATH];
        err = gs_readlink(from, target, sizeof(target));
        return err ? err : gs_jumplink(target, to);
    }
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
    int err = gs_entry_info(path, &info);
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
        int err = gs_entry_info(path, &info);
        if (err == GS_ERR_NOT_FOUND)
            return GS_OK;
        if (err != GS_OK)
            return err;
    }
    return GS_ERR_EXISTS;
}

/* After a move or copy: every browser and the desktop, each keeping its
 * picked row. A window whose folder has gone (moved away, or deleted)
 * closes; in text the one window goes to the disk instead. */
static void refresh_views(struct scout *s)
{
    struct browser *was = s->b, *next;
    for (struct browser *b = s->browsers; b; b = next) {
        next = b->next;
        s->b = b;
        if (remote(b))
            continue;
        if (b->apps_view) {
            browse_apps(s);
            continue;
        }
        char name[sizeof(b->items[0].info.name)] = "";
        const struct scout_item *picked = selected_item(s);
        if (picked)
            strlcpy(name, picked->info.name, sizeof(name));
        if (browse(s, b->folder, name[0] ? name : NULL) == GS_OK)
            continue;
        if (s->icons) {
            if (was == b)
                was = NULL;
            dispose_browser(s, b);
        } else {
            browse(s, s->root, NULL);
        }
    }
    s->b = was ? was : s->browsers;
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
        err = gs_entry_info(dest, &there);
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

/* Files dropped on an app: start it with them, as `open APP FILES`
 * does, or hand them to its running copy if it has one (step 5, bit 5:
 * gs_spawn_on_desktop does that). */
static void open_in_app(const char *app, int count, const char *const *paths)
{
    if (!gs_on_desktop()) {
        tb_alert(TB_NOTE, "Start Scout with open scout to launch apps on the desktop.", "OK");
        return;
    }
    const char **args = malloc((usize)(count + 2) * sizeof(*args));
    if (!args)
        return;
    args[0] = app;
    for (int i = 0; i < count; i++)
        args[i + 1] = paths[i];
    args[count + 1] = NULL;
    int err = gs_spawn_on_desktop(app, count + 1, (char **)args);
    free(args);
    if (err < 0) {
        char message[SCOUT_PATH + 40];
        snprintf(message, sizeof(message), "Couldn't open \"%s\"", path_name(app));
        show_error(message, err);
    }
}

static void show_net_error(struct scout *s, const char *action);

/* A network or Local Host file dropped on a GS/OS folder: copied there.
 * A name already there asks Replace or Stop. Each copy is made beside
 * it first and replaces the old one only when it's all there. Returns
 * false to stop the rest. */
static bool fetch_one(struct scout *s, const char *folder, const char *source)
{
    char dest[SCOUT_PATH], message[SCOUT_PATH + 80];
    const char *inside = net_drag_path(s, source);
    const char *name = path_name(inside ? inside : source + strlen(HOST_DRAG));
    struct gs_file_info there;
    if (!child_path(folder, name, dest)) {
        snprintf(message, sizeof(message), "Couldn't copy \"%s\"", name);
        show_error(message, GS_ERR_BAD_NAME);
        return false;
    }
    int err = gs_entry_info(dest, &there);
    if (err == GS_OK) {
        snprintf(message, sizeof(message),
                 "\"%s\" is already in \"%s\". Replace it?", name, path_name(folder));
        if (tb_alert(TB_CAUTION, message, "Replace|Stop") != 0)
            return false;
        if (there.flags & (GS_FLAG_FOLDER | GS_FLAG_JUMPLINK))
            err = remove_item(dest);        /* a file replaces it whole */
        else
            err = GS_OK;
    } else if (err == GS_ERR_NOT_FOUND) {
        err = GS_OK;
    }
    if (err != GS_OK) {
        snprintf(message, sizeof(message), "Couldn't replace \"%s\"", name);
        show_error(message, err);
        return false;
    }
    if (inside) {
        char share[256];
        const char *in_share;
        net_split(inside, share, &in_share);
        struct smb2_context *smb2 = net_share(s->net, share);
        err = smb2 ? gs_smb_get(smb2, in_share, dest, NULL, NULL, s->net->why) : GS_ERR_IO;
        if (smb2 && err == GS_ERR_IO)
            net_drop(s->net, share);
        if (err) {
            snprintf(message, sizeof(message), "Couldn't copy \"%s\"", name);
            show_net_error(s, message);
            return false;
        }
        return true;
    }
    /* Local Host: host_get won't write over a file, so into name.part,
     * then in place of the old one (as gs_smb_get does). */
    char host_folder[HOST_PATH_LIMIT], part[SCOUT_PATH];
    strlcpy(host_folder, source + strlen(HOST_DRAG), sizeof(host_folder));
    char *slash = strrchr(host_folder, '/');
    if (slash)
        *slash = 0;
    else
        host_folder[0] = 0;
    if (snprintf(part, sizeof(part), "%s.part", dest) >= (int)sizeof(part)) {
        err = GS_ERR_BAD_NAME;
    } else {
        gs_delete(part);                    /* one left by an earlier copy */
        err = host_get(host_folder, name, part);
        if (err == GS_OK && gs_info(dest, &there) == GS_OK)
            err = gs_delete(dest);
        if (err == GS_OK)
            err = gs_rename(part, dest);
        if (err != GS_OK)
            gs_delete(part);
    }
    if (err == HOST_ERROR_REPORTED) {
        snprintf(message, sizeof(message), "Couldn't read \"%s\" on the Mac.", name);
        tb_alert(TB_STOP, message, "OK");
        return false;
    }
    if (err != GS_OK) {
        snprintf(message, sizeof(message), "Couldn't copy \"%s\"", name);
        show_error(message, err);
        return false;
    }
    return true;
}

/* GS/OS files dropped on a network folder ("Share/Notes"): copied
 * there, if the share lets you write. A name already there asks Replace
 * or Stop; the server says why if it won't take one, and the rest stop. */
static void put_on_network(struct scout *s, const char *folder, int count,
                           const char *const *paths)
{
    struct net_listing there = {0};
    if (net_list(s->net, folder, &there) != GS_OK) {
        free(there.list.items);
        show_net_error(s, "Couldn't read the network folder");
        return;
    }
    char share[256], remote[SCOUT_PATH], message[SCOUT_PATH + 80];
    const char *inside;
    net_split(folder, share, &inside);
    for (int i = 0; i < count; i++) {
        const char *name = path_name(paths[i]);
        const struct scout_item *clash = NULL;
        for (int j = 0; j < there.list.count && !clash; j++)
            if (!strcasecmp(there.list.items[j].info.name, name))   /* as most servers do */
                clash = &there.list.items[j];
        if (clash && (clash->info.flags & GS_FLAG_FOLDER)) {
            snprintf(message, sizeof(message),
                     "Couldn't copy \"%s\": there's a folder with that name there.", name);
            tb_alert(TB_STOP, message, "OK");
            break;
        }
        if (clash) {
            snprintf(message, sizeof(message),
                     "\"%s\" is already in \"%s\". Replace it?", name, path_name(folder));
            if (tb_alert(TB_CAUTION, message, "Replace|Stop") != 0)
                break;
        }
        int n = *inside ? snprintf(remote, sizeof(remote), "%s/%s", inside, name) :
                          snprintf(remote, sizeof(remote), "%s", name);
        if (n < 0 || n >= (int)sizeof(remote))
            break;
        struct smb2_context *smb2 = net_share(s->net, share);
        int err = smb2 ? gs_smb_put(smb2, paths[i], remote, NULL, NULL, s->net->why) : GS_ERR_IO;
        if (smb2 && err == GS_ERR_IO)
            net_drop(s->net, share);
        if (err) {
            snprintf(message, sizeof(message), "Couldn't copy \"%s\"", name);
            show_net_error(s, message);
            break;
        }
    }
    free(there.list.items);
    /* Every window showing that folder, or the one dropped into. */
    struct browser *was = s->b;
    for (struct browser *b = s->browsers; b; b = b->next) {
        if (!b->net_view || (strcmp(b->net_folder, folder) && b != was))
            continue;
        s->b = b;
        if (browse_net(s, b->net_folder) == NET_ERROR_REPORTED)
            show_net_error(s, "Couldn't read the network folder");
    }
    s->b = was;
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
    if (how == TB_DRAG_OPEN) {
        open_in_app(folder, count, paths);
    } else if (how != TB_DRAG_NO) {
        if (kind == DROP_FOLDER && !strcmp(folder, s->desktop_path))
            gs_create_folder(folder);       /* made when first used */
        if (kind == DROP_FOLDER && e->window == s->desktop && e->control == s->desktop_icons &&
            e->item < 0) {                  /* on the desktop itself: there */
            s->place_new = true;
            s->place_x = e->x;
            s->place_y = e->y;
        }
        if (kind == DROP_NET) {
            put_on_network(s, folder, count, paths);
        } else {
            for (int i = 0; i < count; i++)
                if (!(far_path(paths[i]) ? fetch_one(s, folder, paths[i]) :
                      drop_one(s, kind, folder, how, paths[i])))
                    break;
            refresh_views(s);
        }
    }
    free(buf);
    free(paths);
}

/* Folders named when Scout starts (login passes the ones that were open,
 * desktop-spec "Reopening windows"): each in its own window; --apps is
 * the Apps view. One that's gone is skipped. How many opened. */
static int open_args(struct scout *s, int argc, char **argv, int first)
{
    int opened = 0;
    for (int i = first; i < argc; i++) {
        bool apps = strcmp(argv[i], "--apps") == 0;
        int err = apps ? open_view(s, VIEW_APPS, NULL, NULL, true) : open_folder(s, argv[i]);
        if (err >= 0)
            opened++;
    }
    return opened;
}

/* The host drive needs admin. Rather than run all of Scout (the desktop)
 * as admin, addo asks for the password in its own box and then lets just
 * this Scout use the host until it quits (docs/addo-spec.md). */
static bool ask_for_host(struct scout *s)
{
    struct gs_user_info me;
    if (gs_get_user(&me) != GS_OK)
        return false;
    char addo[300], task[16];
    path_join(addo, sizeof(addo), s->root, "System/Commands/addo");
    snprintf(task, sizeof(task), "%d", me.task);
    char *args[] = { "addo", "--reason", "Scout wants to open the host computer.",
                     "exchange", "allow", task };
    int id = gs_spawn(addo, 6, args);
    return id >= 0 && gs_wait(id) == 0;
}

/* Is there a host computer (GS/OS in QEMU on a Mac, say)? Only "no such
 * device" says no: someone not allowed to use it yet (not an admin) gets
 * "denied" first, so it's shown and asks when opened. */
static bool host_there(void)
{
    int err = (int)gs_exchange(GS_EXCHANGE_OPEN, NULL, 0);
    if (err == GS_OK)
        gs_exchange(GS_EXCHANGE_CLOSE, NULL, 0);
    return err != GS_ERR_NOT_FOUND;
}

/* Local Host on the desktop, with its computer's drive. The kind is asked
 * of the host once it's open (asking at start-up could wait 5 seconds
 * for a helper that isn't running), and kept in Scout.ini for next time. */
static void show_host_drive(struct scout *s, bool learn_type)
{
    char type[16] = "";
    gs_settings *settings = gs_settings_open("Scout");
    if (settings)
        gs_settings_text(settings, "host type", type, sizeof(type), NULL);
    gs_settings_close(settings);
    char *asked;
    if (learn_type && host_type(&asked) == GS_OK) {
        if (strcmp(asked, type)) {
            strlcpy(type, asked, sizeof(type));
            save_setting(s, "host type", type);
        }
        gs_free_memory(asked);
    }
    const char *icon = "Drive SSD";
    if (!strcmp(type, "mac")) icon = "Drive Mac";
    else if (!strcmp(type, "linux")) icon = "Drive Linux";
    else if (!strcmp(type, "windows")) icon = "Drive Windows";
    else if (!strcmp(type, "pi")) icon = "Drive Pi";
    tb_list_set_row(s->desktop_drive, DRIVE_HOST, "Local Host");
    tb_list_set_icon(s->desktop_drive, DRIVE_HOST, standard_icon(icon));
    s->host_shown = true;
}

/* Local Host's files, asking an admin first if this person may not use
 * the host yet. Says itself what went wrong. */
static void open_host(struct scout *s)
{
    int result = open_view(s, VIEW_HOST, "", NULL, true);
    if (result == GS_ERR_DENIED) {
        if (!ask_for_host(s))
            return;                    /* Cancel: nothing more to say */
        result = open_view(s, VIEW_HOST, "", NULL, true);
    }
    if (!result && s->desktop)
        show_host_drive(s, true);
    if (result == HOST_ERROR_REPORTED)
        tb_alert(TB_STOP, "Couldn't read the Mac folder.", "OK");
    else if (result < 0)
        show_error("Couldn't connect to Host Computer", result);
}


/* A sentence's end, unless it has one: "(is File Sharing on?)" doesn't. */
static const char *full_stop(const char *text)
{
    usize n = strlen(text);
    return n && (text[n - 1] == '.' || text[n - 1] == '?' || text[n - 1] == ')') ? "" : ".";
}

/* Sign in to a server, then show its shares. `found`: a server from the
 * Network window, its address filled in. NULL: File > Connect to Server,
 * offering the server typed last (Scout.ini, hidden). The name used last
 * is offered either way. */
static int ask_for_network(struct scout *s, const struct gs_found_server *found)
{
    static tb_window *d;
    static tb_control *server_field, *user_field, *password_field;
    static char typed[256];            /* the server typed last */
    if (!d) {
        d = tb_new_dialog("Connect to Server", 5, 46);
        if (!d)
            return GS_ERR_NO_MEMORY;
        tb_new_label(d, 0, 0, 10, "Server:");
        server_field = tb_new_field(d, 0, 10, 36, "");
        tb_new_label(d, 2, 0, 10, "Name:");
        user_field = tb_new_field(d, 2, 10, 36, "");
        tb_new_label(d, 4, 0, 10, "Password:");
        password_field = tb_new_password_field(d, 4, 10, 36);
        tb_new_button(d, TB_BUTTON_ROW, 0, "Cancel", 0);
        tb_new_button(d, TB_BUTTON_ROW, 0, "Connect", TB_BUTTON_DEFAULT);
        gs_settings *settings = gs_settings_open("Scout");
        char value[256];
        if (settings && gs_settings_text(settings, "network server", value, sizeof(value), NULL))
            strlcpy(typed, value, sizeof(typed));
        struct gs_user_info me;
        if (settings && gs_settings_text(settings, "network name", value, sizeof(value), NULL))
            tb_set_text(user_field, value);
        else if (gs_get_user(&me) == GS_OK)
            tb_set_text(user_field, me.name);
        gs_settings_close(settings);
    }
    char title[GS_FIND_NAME + 16];
    snprintf(title, sizeof(title), "Connect to %s", found ? found->name : "Server");
    tb_set_title(d, title);
    tb_set_text(server_field, found ? found->address : typed);
    for (;;) {
        char filled[4];
        tb_focus(tb_get_text(server_field, filled, sizeof(filled)) ? password_field : server_field);
        if (tb_run_dialog(d) != 1) {
            tb_set_text(password_field, "");
            return GS_OK;
        }
        char server[256], user[64], text[400], why[GS_SMB_WHY];
        tb_get_text(server_field, server, sizeof(server));
        tb_get_text(user_field, user, sizeof(user));
        /* A plain name or address, or a whole //user@server. */
        snprintf(text, sizeof(text), "%s%s", strncmp(server, "//", 2) &&
                 strncmp(server, "smb://", 6) ? "//" : "", server);
        struct network *net = calloc(1, sizeof(*net));
        if (!net)
            return GS_ERR_NO_MEMORY;
        if (found && !strcmp(server, found->address))
            strlcpy(net->label, found->name, sizeof(net->label));
        if (gs_smb_parse(text, &net->where, why) != GS_OK) {
            free(net);
            char message[GS_SMB_WHY + 40];
            snprintf(message, sizeof(message), "Check the server: %s.", why);
            tb_alert(TB_STOP, message, "OK");
            continue;
        }
        if (!net->where.user[0])
            strlcpy(net->where.user, user, sizeof(net->where.user));
        net->where.share[0] = 0;
        net->where.path[0] = 0;
        tb_get_text(password_field, net->password, sizeof(net->password));
        tb_set_text(password_field, "");
        if (!net_share(net, "")) {
            char message[GS_SMB_WHY + 40];
            snprintf(message, sizeof(message), "Couldn't connect: %s%s", net->why, full_stop(net->why));
            net_close(net);
            tb_alert(TB_STOP, message, "OK");
            continue;
        }
        if (!found) {
            strlcpy(typed, server, sizeof(typed));
            save_setting(s, "network server", net->where.server);
        }
        save_setting(s, "network name", net->where.user);
        /* The last server's windows go with it. */
        for (struct browser *b = s->browsers, *next; b; b = next) {
            next = b->next;
            if (b->net_view)
                dispose_browser(s, b);
        }
        net_close(s->net);
        s->net = net;
        show_servers(s);               /* a typed-in server joins the list */
        return open_view(s, VIEW_NET, "", NULL, true);
    }
}

/* A server in the Network window, double-clicked: its shares if signed
 * in to it already, or else the sign-in dialog. */
static int open_server(struct scout *s, const char *name)
{
    if (s->net) {
        struct gs_found_server own;
        signed_in_server(s->net, &own);
        if (!strcmp(own.name, name))
            return open_view(s, VIEW_NET, "", NULL, true);
    }
    for (int i = 0; i < s->found_count; i++)
        if (!strcmp(s->found[i].name, name)) {
            struct gs_found_server server = s->found[i];   /* the list may change */
            return ask_for_network(s, &server);
        }
    return GS_ERR_NOT_FOUND;
}

/* A file in a network window, copied into Home. */
static int net_copy_to_home(struct scout *s, const struct scout_item *item)
{
    char remote[SCOUT_PATH], local[SCOUT_PATH], share[256];
    const char *inside;
    struct gs_file_info info;
    if (!s->net || !s->home[0] || !child_path(s->b->net_folder, item->info.name, remote) ||
        !child_path(s->home, item->info.name, local))
        return GS_ERR_BAD_NAME;
    if (gs_info(local, &info) == GS_OK) {
        char message[300];
        snprintf(message, sizeof(message), "Home already has \"%s\". Replace it?", item->info.name);
        if (tb_alert(TB_CAUTION, message, "Replace|Stop") != 0)
            return GS_OK;
    }
    net_split(remote, share, &inside);
    struct smb2_context *smb2 = net_share(s->net, share);
    if (!smb2)
        return NET_ERROR_REPORTED;
    int err = gs_smb_get(smb2, inside, local, NULL, NULL, s->net->why);
    if (err == GS_ERR_IO)
        net_drop(s->net, share);
    if (err)
        return NET_ERROR_REPORTED;
    refresh_views(s);
    tb_alert(TB_NOTE, "Copied to Home.", "OK");
    return GS_OK;
}

/* File > Copy a File Here: a GS/OS file, picked, into a network folder. */
static int net_copy_here(struct scout *s)
{
    char local[SCOUT_PATH], remote[SCOUT_PATH], share[256];
    const char *inside;
    if (!s->net || !*s->b->net_folder)
        return GS_OK;
    struct browser *b = s->b;
    if (!tb_open_file("Copy which file here?", NULL, local, sizeof(local)))
        return GS_OK;
    s->b = b;
    if (!child_path(b->net_folder, path_name(local), remote))
        return GS_ERR_BAD_NAME;
    for (int i = 0; i < b->count; i++) {
        if (strcmp(b->items[i].info.name, path_name(local)) == 0) {
            char message[300];
            snprintf(message, sizeof(message), "This folder already has \"%s\". Replace it?",
                     path_name(local));
            if (tb_alert(TB_CAUTION, message, "Replace|Stop") != 0)
                return GS_OK;
            break;
        }
    }
    net_split(remote, share, &inside);
    struct smb2_context *smb2 = net_share(s->net, share);
    if (!smb2)
        return NET_ERROR_REPORTED;
    int err = gs_smb_put(smb2, local, inside, NULL, NULL, s->net->why);
    if (err == GS_ERR_IO)
        net_drop(s->net, share);
    if (err)
        return NET_ERROR_REPORTED;
    return browse_net(s, b->net_folder);
}

static void show_net_error(struct scout *s, const char *action)
{
    char message[GS_SMB_WHY + 80];
    const char *why = s->net ? s->net->why : "not signed in";
    snprintf(message, sizeof(message), "%s: %s%s", action, why, full_stop(why));
    tb_alert(TB_STOP, message, "OK");
}

/* ---- Right-click menus (desktop-spec, "Right-click menus") ----
 * The menu is for what's under the pointer, which is picked first, as on
 * the Mac: an item gets Open, Get Info, Rename, Duplicate, Make JumpLink and Send to
 * Bin (Put Back in the Bin); empty space New Folder and Get Info for the
 * folder; the Bin Open and Empty Bin. */
enum { CONTEXT_NONE, CONTEXT_OPEN, CONTEXT_INFO, CONTEXT_RENAME, CONTEXT_LINK, CONTEXT_TO_BIN,
       CONTEXT_PUT_BACK, CONTEXT_FOLDER, CONTEXT_EMPTY_BIN, CONTEXT_DUPLICATE,
       CONTEXT_NEW_WINDOW, CONTEXT_CUT, CONTEXT_COPY, CONTEXT_PASTE };

/* ---- The side tree and As Columns (Paul's choices, 9 Dec 2026) ----
 * A tab on each window's left edge opens a tree beside its list: the
 * places, as on the desktop, each folder opening with a double-click (or
 * Return) to show the folders in it; a click shows that folder in the
 * window. As Columns puts the folders above this one to its left, a
 * list each, the nearest last; a click on a folder in any of them moves
 * the window into it, so its contents become the next column. */

#define TREE_COLUMNS 24
#define COLUMN_WIDTH 22

static bool tree_add(struct browser *b, int at, const char *name, const char *path,
                     int kind, int depth)
{
    if (b->node_count == b->node_room) {
        int room = b->node_room ? b->node_room * 2 : 16;
        struct tree_node *more = realloc(b->nodes, (usize)room * sizeof(*more));
        if (!more)
            return false;
        b->nodes = more;
        b->node_room = room;
    }
    memmove(&b->nodes[at + 1], &b->nodes[at], (usize)(b->node_count - at) * sizeof(b->nodes[0]));
    struct tree_node *n = &b->nodes[at];
    memset(n, 0, sizeof(*n));
    strlcpy(n->name, name, sizeof(n->name));
    strlcpy(n->path, path, sizeof(n->path));
    n->kind = kind;
    n->depth = depth;
    b->node_count++;
    return true;
}

static void tree_places(struct scout *s, struct browser *b, const char *volume)
{
    static const struct { const char *name; int action; } places[] = {
        {"Home", HOME}, {"Documents", DOCUMENTS}, {"Apps", APPS}, {"Common", COMMON},
        {"System", SYSTEM},
    };
    char path[SCOUT_PATH];
    b->node_count = 0;
    for (usize i = 0; i < sizeof(places) / sizeof(places[0]); i++) {
        if (places[i].action == APPS) {
            tree_add(b, b->node_count, "Apps", "", VIEW_APPS, 0);
            continue;
        }
        place_path(s, places[i].action, path);
        if (path[0])
            tree_add(b, b->node_count, places[i].name, path, VIEW_FOLDER, 0);
    }
    tree_add(b, b->node_count, volume, s->root, VIEW_FOLDER, 0);
    tree_add(b, b->node_count, "Network", "", VIEW_SERVERS, 0);
    if (bin_folder(s, path) == GS_OK)
        tree_add(b, b->node_count, "Bin", path, VIEW_FOLDER, 0);
}

static bool is_folder_item(const struct gs_file_info *info)
{
    return (info->flags & GS_FLAG_FOLDER) && strcmp(info->type, "APP") != 0;
}

/* Items by name, folded: the columns and tree don't take the window's sort. */
static void sort_by_name(struct listing *list)
{
    for (int i = 1; i < list->count; i++) {
        struct scout_item item = list->items[i];
        int j = i;
        while (j > 0 && folded_name(list->items[j - 1].info.name, item.info.name) > 0) {
            list->items[j] = list->items[j - 1];
            j--;
        }
        list->items[j] = item;
    }
}

static void tree_toggle(struct browser *b, int i)
{
    if (i < 0 || i >= b->node_count || b->nodes[i].kind != VIEW_FOLDER)
        return;
    int depth = b->nodes[i].depth;
    if (b->nodes[i].open) {
        int end = i + 1;
        while (end < b->node_count && b->nodes[end].depth > depth)
            end++;
        memmove(&b->nodes[i + 1], &b->nodes[end], (usize)(b->node_count - end) * sizeof(b->nodes[0]));
        b->node_count -= end - (i + 1);
        b->nodes[i].open = false;
        return;
    }
    struct listing list = {0};
    if (read_listing(&list, b->nodes[i].path, FOLDER_ENTRY) < 0) {
        free(list.items);
        return;
    }
    sort_by_name(&list);
    int at = i + 1;
    char path[SCOUT_PATH];
    for (int k = 0; k < list.count; k++)
        if (is_folder_item(&list.items[k].info) &&
            child_path(b->nodes[i].path, list.items[k].info.name, path) &&
            tree_add(b, at, list.items[k].info.name, path, VIEW_FOLDER, depth + 1))
            at++;
    free(list.items);
    b->nodes[i].open = true;
}

static void tree_fill(struct browser *b)
{
    if (!b->tree)
        return;
    int keep = tb_get_value(b->tree);
    tb_list_set_count(b->tree, 0);
    char row[400];
    for (int i = 0; i < b->node_count; i++) {
        const struct tree_node *n = &b->nodes[i];
        int indent = n->depth * 2;
        if (indent > 40)
            indent = 40;
        char name[256];
        strlcpy(name, n->name, sizeof(name));
        escape_list_name(name);
        snprintf(row, sizeof(row), "%*s%s%s", indent, "",
                 n->kind != VIEW_FOLDER ? "  " : n->open ? "\xe2\x96\xbe " : "\xe2\x96\xb8 ", name);
        tb_list_set_row(b->tree, i, row);
    }
    if (keep >= 0 && keep < b->node_count)
        tb_set_value(b->tree, keep);
}

/* Puts the tab, the tree, the columns and the list side by side. */
static void lay_out(struct scout *s, struct browser *b)
{
    if (!s->icons || !b->tab)
        return;
    int rows, cols;
    tb_content_size(b->window, &rows, &cols);
    int x = 1;
    int tab_row = (rows - 3) / 2;
    tb_place_control(b->tab, tab_row > 1 ? tab_row : 1, -1, 3, 0);
    if (b->tree) {
        tb_show_control(b->tree, b->tree_open);
        if (b->tree_open) {
            tb_place_control(b->tree, 1, x, 0, TREE_COLUMNS);
            x += TREE_COLUMNS + 1;
        }
    }
    /* As many of the columns as fit, the nearest kept, the list at least
     * a column wide. */
    int fit = (cols - x) / COLUMN_WIDTH - 1;
    if (fit < 0)
        fit = 0;
    int shown = b->col_count < fit ? b->col_count : fit;
    int first = b->col_count - shown;
    for (int i = 0; i < COLUMN_LISTS; i++) {
        if (!b->col_lists[i])
            continue;
        bool show = i >= first && i < b->col_count;
        tb_show_control(b->col_lists[i], show);
        if (show) {
            tb_place_control(b->col_lists[i], 1, x, 0, COLUMN_WIDTH - 1);
            x += COLUMN_WIDTH;
        }
    }
    tb_place_control(b->list, 1, x, 0, 0);
    /* Only when it changes: new limits go to the window server, which can
     * answer with a resize, which lays out again. */
    if (b->laid_min != x + 11) {
        b->laid_min = x + 11;
        tb_set_size_limits(b->window, 5, x + 11, 0, 0);
    }
    b->laid_rows = rows;
    b->laid_columns = cols;
}

/* The path along the top, a name for each folder on the way down. */
static int crumb_parts(const struct scout *s, const struct browser *b, char parts[][256], int room)
{
    int n = 0;
    const char *p;
    if (b->apps_view) {
        strlcpy(parts[n++], "Apps", 256);
        return n;
    }
    if (b->servers_view) {
        strlcpy(parts[n++], "Network", 256);
        return n;
    }
    if (b->host_view) {
        strlcpy(parts[n++], "Host Computer", 256);
        p = b->host_folder;
    } else if (b->net_view) {
        strlcpy(parts[n++], s->net ? s->net->where.server : "Network", 256);
        p = b->net_folder;
    } else {
        p = b->folder;
    }
    while (*p && n < room) {
        while (*p == '/')
            p++;
        if (!*p)
            break;
        const char *end = strchr(p, '/');
        usize len = end ? (usize)(end - p) : strlen(p);
        if (len > 255)
            len = 255;
        memcpy(parts[n], p, len);
        parts[n][len] = '\0';
        n++;
        p += len;
    }
    return n;
}

#define CRUMBS 32

/* The info bar: the path, each folder clickable, and the count on the
 * right. Apps and the Network window keep their own words. */
static void set_crumbs(struct scout *s, struct browser *b)
{
    if (b->apps_view || b->servers_view)
        return;
    char parts[CRUMBS][256], info[SCOUT_PATH + CRUMBS * 4 + 32] = "";
    int n = crumb_parts(s, b, parts, CRUMBS);
    for (int i = 0; i < n; i++) {
        if (i)
            strlcat(info, TB_INFO_PART, sizeof(info));
        strlcat(info, parts[i], sizeof(info));
    }
    char count[32];
    snprintf(count, sizeof(count), "\t%d item%s", b->count, b->count == 1 ? "" : "s");
    strlcat(info, count, sizeof(info));
    tb_set_info(b->window, info);
}

/* A click on part i of the path: the window goes there. */
static int crumb_go(struct scout *s, struct browser *b, int i)
{
    if (b->apps_view || b->servers_view)
        return GS_OK;
    char parts[CRUMBS][256], path[SCOUT_PATH] = "";
    int n = crumb_parts(s, b, parts, CRUMBS);
    if (i < 0 || i >= n - 1)
        return GS_OK;
    bool local = !b->host_view && !b->net_view;
    for (int k = local ? 0 : 1; k <= i; k++) {
        if (local || k > 1)
            strlcat(path, "/", sizeof(path));
        strlcat(path, parts[k], sizeof(path));
    }
    s->b = b;
    s->in_place = true;
    int err = open_view(s, b->host_view ? VIEW_HOST : b->net_view ? VIEW_NET : VIEW_FOLDER,
                        path, NULL, true);
    s->in_place = false;
    return err;
}

/* The folders above this one, for As Columns; then the layout. */
static void update_columns(struct scout *s, struct browser *b)
{
    if (!s->icons || !b->tab)
        return;
    b->col_count = 0;
    if (b->style == STYLE_COLUMNS && !b->apps_view && !remote(b) &&
        strcmp(b->folder, s->root) != 0) {
        /* The chain from the disk down, to this folder's parent. */
        char chain[COLUMN_LISTS][SCOUT_PATH];
        int n = 0;
        char at[SCOUT_PATH];
        strlcpy(at, b->folder, sizeof(at));
        while (strcmp(at, s->root) != 0 && strlen(at) > 1) {
            at[parent_length(at)] = '\0';
            if (n == COLUMN_LISTS) {
                memmove(chain[0], chain[1], sizeof(chain[0]) * (COLUMN_LISTS - 1));
                n--;
            }
            strlcpy(chain[n++], at, SCOUT_PATH);
        }
        /* chain is nearest first: put it root first */
        for (int i = 0; i < n; i++) {
            const char *folder = chain[n - 1 - i];
            const char *child = i + 1 < n ? chain[n - 2 - i] : b->folder;
            if (!b->col_lists[i]) {
                static const int widths[] = {0};
                b->col_lists[i] = tb_new_list(b->window, 1, 0, 0, COLUMN_WIDTH - 1, NULL, widths);
                if (!b->col_lists[i])
                    break;
                tb_list_icons(b->col_lists[i], true);
                tb_list_double_click(b->col_lists[i], true);
            }
            struct listing *list = &b->col_items[i];
            free(list->items);
            *list = (struct listing){0};
            if (read_listing(list, folder, FOLDER_ENTRY) < 0)
                break;
            sort_by_name(list);
            strlcpy(b->col_path[i], folder, SCOUT_PATH);
            tb_control *c = b->col_lists[i];
            tb_list_set_count(c, 0);
            int picked = -1;
            for (int k = 0; k < list->count; k++) {
                char name[256];
                strlcpy(name, list->items[k].info.name, sizeof(name));
                escape_list_name(name);
                tb_list_set_row(c, k, name);
                tb_list_set_icon(c, k, item_icon(folder, &list->items[k].info));
                if (!strcmp(list->items[k].info.name, path_name(child)))
                    picked = k;
            }
            tb_set_value(c, picked);
            b->col_count = i + 1;
        }
    }
    set_crumbs(s, b);
    lay_out(s, b);
}

/* A click on the tab, the tree or a column. True if it was one. */
static bool side_event(struct scout *s, struct browser *b, const tb_event *e)
{
    if (e->kind != TB_EVENT_INFO &&
        (!e->control || (e->kind != TB_EVENT_CONTROL && e->kind != TB_EVENT_SELECT)))
        return false;
    s->b = b;
    int result = GS_OK;
    if (e->control == b->tab) {
        if (e->kind != TB_EVENT_CONTROL)
            return true;
        b->tree_open = !b->tree_open;
        if (b->tree_open && !b->tree) {
            static const int widths[] = {0};
            b->tree = tb_new_list(b->window, 1, 1, 0, TREE_COLUMNS, NULL, widths);
            if (b->tree)
                tb_list_double_click(b->tree, true);
        }
        if (b->tree_open && !b->node_count) {
            struct gs_file_info root;
            tree_places(s, b, gs_info(s->root, &root) == GS_OK && root.name[0] ? root.name : "Disk");
        }
        tree_fill(b);
        tb_set_text(b->tab, b->tree_open ? "<" : ">");
        lay_out(s, b);
        return true;
    }
    if (e->kind == TB_EVENT_INFO) {
        result = crumb_go(s, b, e->item);
        if (result == NET_ERROR_REPORTED)
            show_net_error(s, "Couldn't open the network folder");
        else if (result == HOST_ERROR_REPORTED)
            tb_alert(TB_STOP, "Couldn't read the Mac folder.", "OK");
        else if (result < 0)
            show_error("Couldn't open the folder", result);
        return true;
    }
    if (b->tree && e->control == b->tree) {
        int i = e->item;
        if (i < 0 || i >= b->node_count)
            return true;
        if (e->kind == TB_EVENT_CONTROL) {       /* double-click, Return: open or close it */
            tree_toggle(b, i);
            tree_fill(b);
            tb_set_value(b->tree, i);
            return true;
        }
        char path[SCOUT_PATH];
        strlcpy(path, b->nodes[i].path, sizeof(path));
        s->in_place = true;
        result = open_view(s, b->nodes[i].kind, path, NULL, true);
        s->in_place = false;
    } else {
        int c = -1;
        for (int i = 0; i < b->col_count; i++)
            if (e->control == b->col_lists[i])
                c = i;
        if (c < 0) {
            /* The list itself: in columns, a click on a folder goes in. */
            if (e->control != b->list || e->kind != TB_EVENT_SELECT || b->style != STYLE_COLUMNS ||
                b->apps_view || remote(b))
                return false;
            const struct scout_item *item = selected_item(s);
            if (!item || !is_folder_item(&item->info))
                return true;
            char path[SCOUT_PATH];
            if (!child_path(b->folder, item->info.name, path))
                return true;
            s->in_place = true;
            result = open_folder(s, path);
            s->in_place = false;
        } else {
            const struct listing *list = &b->col_items[c];
            if (e->item < 0 || e->item >= list->count)
                return true;
            const struct gs_file_info *info = &list->items[e->item].info;
            char folder[SCOUT_PATH];
            strlcpy(folder, b->col_path[c], sizeof(folder));
            if (is_folder_item(info)) {
                char path[SCOUT_PATH];
                if (child_path(folder, info->name, path)) {
                    s->in_place = true;
                    result = open_folder(s, path);
                    s->in_place = false;
                }
            } else if (e->kind == TB_EVENT_CONTROL) {
                struct gs_file_info copy = *info;
                result = open_item(s, folder, &copy);
            }
        }
    }
    if (result < 0)
        show_error("Couldn't open the folder", result);
    return true;
}

#define CONTEXT_ITEMS 16
#define CONTEXT_NAMES 200                /* as the window server takes them */

/* File references in the Scrap. IDs prevent a replaced path from being moved. */
#define FILE_SCRAP "FILES"
#define FILE_SCRAP_MAGIC 0x53434631u
struct file_scrap_entry { char path[SCOUT_PATH]; u8 id[16]; };
struct file_scrap { u32 magic, cut, count; struct file_scrap_entry entries[]; };

static int scrap_selection(struct scout *s, struct browser *b, bool cut)
{
    if (b && (remote(b) || b->apps_view)) return GS_ERR_BAD_CALL;
    tb_control *list = b ? b->list : s->desktop_icons;
    int first = b ? 0 : DESKTOP_PLACES;
    int rows = b ? b->count : DESKTOP_PLACES + s->desktop_items.count;
    if (!list) return GS_ERR_BAD_CALL;
    usize bytes = sizeof(struct file_scrap) + (usize)(rows - first) * sizeof(struct file_scrap_entry);
    if (bytes > GS_SHARE_MAX - sizeof(struct gs_scrap_table)) return GS_ERR_TOO_BIG;
    struct file_scrap *f = malloc(bytes);
    if (!f) return GS_ERR_NO_MEMORY;
    f->magic = FILE_SCRAP_MAGIC; f->cut = cut; f->count = 0;
    for (int row = first; row < rows; row++) {
        if (!tb_list_picked(list, row)) continue;
        const struct scout_item *item = b ? &b->items[row] : &s->desktop_items.items[row - first];
        struct file_scrap_entry *e = &f->entries[f->count];
        if (!child_path(b ? item_folder(s, item) : s->desktop_path, item->info.name, e->path)) {
            free(f); return GS_ERR_BAD_NAME;
        }
        memcpy(e->id, item->info.id, 16);
        f->count++;
    }
    int err = GS_OK;
    if (f->count) {
        struct gs_scrap_kind k = { FILE_SCRAP, f, sizeof(*f) + f->count * sizeof(f->entries[0]) };
        err = gs_scrap_put(&k, 1);
    }
    free(f);
    return err;
}

static int paste_files(struct scout *s, const char *folder)
{
    struct gs_scrap scrap;
    int err = gs_scrap_get(FILE_SCRAP, &scrap);
    if (err) return err;
    const struct file_scrap *input = scrap.data;
    if (scrap.length < sizeof(*input) || input->magic != FILE_SCRAP_MAGIC || input->cut > 1 ||
        input->count > (scrap.length - sizeof(*input)) / sizeof(input->entries[0]) ||
        scrap.length != sizeof(*input) + (u64)input->count * sizeof(input->entries[0])) {
        gs_scrap_done(&scrap); return GS_ERR_BAD_FORMAT;
    }
    struct file_scrap *f = malloc(scrap.length);
    if (!f) { gs_scrap_done(&scrap); return GS_ERR_NO_MEMORY; }
    memcpy(f, input, scrap.length);
    gs_scrap_done(&scrap);
    u32 done = 0;
    for (; done < f->count; done++) {
        struct file_scrap_entry *e = &f->entries[done];
        struct gs_file_info info;
        if (!memchr(e->path, 0, sizeof(e->path)) || e->path[0] != '/') { err = GS_ERR_BAD_FORMAT; break; }
        err = gs_entry_info(e->path, &info);
        if (err != GS_OK) break;
        if (memcmp(info.id, e->id, 16)) { err = GS_ERR_NOT_FOUND; break; }
        if (within(folder, e->path)) { err = GS_ERR_BAD_CALL; break; }
        if (f->cut && in_folder(e->path, folder)) continue;
        if (!drop_one(s, DROP_FOLDER, folder, f->cut ? TB_DRAG_MOVE : TB_DRAG_COPY, e->path)) break;
    }
    if (f->cut && done) {
        f->count -= done;
        memmove(f->entries, f->entries + done, f->count * sizeof(f->entries[0]));
        struct gs_scrap_kind k = { FILE_SCRAP, f, sizeof(*f) + f->count * sizeof(f->entries[0]) };
        int update = f->count ? gs_scrap_put(&k, 1) : gs_scrap_put(NULL, 0);
        if (!err) err = update;
    }
    free(f);
    refresh_views(s);
    return err;
}

struct context_menu {
    int actions[CONTEXT_ITEMS], count;
    char names[CONTEXT_NAMES];
    char path[SCOUT_PATH], folder[SCOUT_PATH];   /* the item (or the folder), and where it is */
    struct browser *b;                           /* its window, or NULL: the desktop */
    tb_control *control;                         /* the list it's in */
    int row;
    int x, y;                                    /* where it was right-clicked */
};

/* A rename in place under way: the item's path, and its window. */
struct renaming {
    bool on;
    char path[SCOUT_PATH];
    struct browser *b;
};

static void context_add(struct context_menu *m, int action, const char *name, bool greyed)
{
    if (m->count >= CONTEXT_ITEMS)
        return;
    if (m->count)
        strlcat(m->names, "|", sizeof(m->names));
    if (greyed)
        strlcat(m->names, "!", sizeof(m->names));
    strlcat(m->names, action == CONTEXT_NONE ? "-" : name, sizeof(m->names));
    m->actions[m->count++] = action;
}

static bool bin_empty(const struct scout *s)
{
    char path[SCOUT_PATH];
    struct gs_file_info info;
    return !s->home[0] || !child_path(s->home, ".Bin", path) ||
           gs_info(path, &info) != GS_OK || info.items == 0;
}

static void context_at(struct scout *s, const tb_event *e, struct browser *b,
                       struct context_menu *m)
{
    memset(m, 0, sizeof(*m));
    if (b && e->control && e->control != b->list)
        return;                          /* the tree, a column: no menu yet */
    m->b = b;
    m->control = e->control;
    m->row = e->item;
    m->x = e->x;
    m->y = e->y;
    if (b && remote(b))
        return;
    char bin_path[SCOUT_PATH];
    bool in_bin = b && s->home[0] && child_path(s->home, ".Bin", bin_path) &&
                  !b->apps_view && !strcmp(b->folder, bin_path);
    const struct scout_item *item = NULL;
    const char *folder = b ? b->folder : s->desktop_path;
    if (b && e->control == b->list && e->item >= 0 && e->item < b->count) {
        item = &b->items[e->item];
        s->b = b;
        folder = item_folder(s, item);
        tb_set_value(b->list, e->item);
    } else if (!b && e->control && e->item >= 0) {
        tb_focus(e->control);
        tb_set_value(e->control, e->item);
        if (e->control == s->desktop_bin) {
            context_add(m, CONTEXT_OPEN, "Open", false);
            context_add(m, CONTEXT_NONE, NULL, false);
            context_add(m, CONTEXT_EMPTY_BIN, "Empty Bin", bin_empty(s));
            tb_context_menu(e, m->names);
            return;
        }
        int i = e->item - DESKTOP_PLACES;
        if (e->control == s->desktop_icons && i >= 0 && i < s->desktop_items.count) {
            item = &s->desktop_items.items[i];
        } else {                         /* Apps, Home, a drive: places to open */
            context_add(m, CONTEXT_OPEN, "Open", false);
            tb_context_menu(e, m->names);
            return;
        }
    }
    strlcpy(m->folder, folder, sizeof(m->folder));
    if (item) {
        if (!child_path(folder, item->info.name, m->path))
            return;
        context_add(m, CONTEXT_OPEN, "Open", false);
        if (b && s->icons && (item->info.flags & GS_FLAG_FOLDER) && strcmp(item->info.type, "APP"))
            context_add(m, CONTEXT_NEW_WINDOW, "Open in New Window", false);
        context_add(m, CONTEXT_NONE, NULL, false);
        context_add(m, CONTEXT_INFO, "Get Info", false);
        if (!in_bin && (item->info.flags & GS_FLAG_FOLDER) && !(item->info.flags & GS_FLAG_JUMPLINK) &&
            strcmp(item->info.type, "APP"))
            context_add(m, CONTEXT_PASTE, "Paste into Folder", false);
        if (in_bin) {
            context_add(m, CONTEXT_PUT_BACK, "Put Back", false);
        } else {
            bool own = !b || !b->apps_view;    /* the Apps view's apps live elsewhere */
            if (own) {
                context_add(m, CONTEXT_CUT, "Cut", false);
                context_add(m, CONTEXT_COPY, "Copy", false);
                context_add(m, CONTEXT_RENAME, "Rename", false);
                context_add(m, CONTEXT_DUPLICATE, "Duplicate", false);
            }
            context_add(m, CONTEXT_LINK, "Make JumpLink", false);
            if (own && s->home[0]) {
                context_add(m, CONTEXT_NONE, NULL, false);
                context_add(m, CONTEXT_TO_BIN, "Send to Bin", false);
            }
        }
    } else if (in_bin) {
        context_add(m, CONTEXT_EMPTY_BIN, "Empty Bin", bin_empty(s));
    } else if (!b || !b->apps_view) {
        strlcpy(m->path, folder, sizeof(m->path));
        context_add(m, CONTEXT_FOLDER, "New Folder", false);
        context_add(m, CONTEXT_PASTE, "Paste", false);
        context_add(m, CONTEXT_NONE, NULL, false);
        context_add(m, CONTEXT_INFO, "Get Info", false);
    }
    if (m->count)
        tb_context_menu(e, m->names);
}

/* The row showing `name` in a window's list, or the desktop's; -1. */
static int row_named(const struct scout *s, const struct browser *b, const char *name)
{
    if (b) {
        for (int i = 0; i < b->count; i++)
            if (!strcmp(b->items[i].info.name, name))
                return i;
        return -1;
    }
    for (int i = 0; i < s->desktop_items.count; i++)
        if (!strcmp(s->desktop_items.items[i].info.name, name))
            return DESKTOP_PLACES + i;
    return -1;
}

static bool browser_alive(const struct scout *s, const struct browser *b)
{
    for (const struct browser *k = s->browsers; k; k = k->next)
        if (k == b)
            return true;
    return false;
}

/* Starts renaming the item at `path` in place, in its window (or on the
 * desktop). */
static void start_rename(struct scout *s, struct browser *b, const char *path, struct renaming *r)
{
    if (b && !browser_alive(s, b))
        return;
    tb_control *list = b ? b->list : s->desktop_icons;
    int row = row_named(s, b, path_name(path));
    if (row < 0)
        return;
    if (!b)
        tb_focus(list);
    tb_set_value(list, row);
    if (tb_list_rename(list, row)) {
        r->on = true;
        r->b = b;
        strlcpy(r->path, path, sizeof(r->path));
    }
}

/* New Folder, as on the Mac: "untitled folder" made at once (or
 * "untitled folder 2", ...), then its name ready to type over. */
static int new_folder_here(struct scout *s, struct browser *b, const char *folder, struct renaming *r)
{
    char path[SCOUT_PATH];
    int err = GS_ERR_EXISTS;
    for (int n = 1; n <= 99 && err == GS_ERR_EXISTS; n++) {
        char name[32];
        if (n == 1)
            strlcpy(name, "untitled folder", sizeof(name));
        else
            snprintf(name, sizeof(name), "untitled folder %d", n);
        if (!child_path(folder, name, path))
            return GS_ERR_BAD_NAME;
        err = gs_create_folder(path);
    }
    if (err != GS_OK)
        return err;
    refresh_views(s);
    start_rename(s, b, path, r);
    return GS_OK;
}

/* A rename in place has ended: the new name, if it was kept and changed. */
static void finish_rename(struct scout *s, struct renaming *r, bool keep)
{
    if (!r->on)
        return;
    r->on = false;
    char name[sizeof(((struct gs_file_info *)0)->name) + 1];
    usize len = tb_list_renamed(name, sizeof(name));
    if (!keep || !strcmp(name, path_name(r->path)))
        return;
    char folder[SCOUT_PATH], to[SCOUT_PATH];
    strlcpy(folder, r->path, sizeof(folder));
    usize cut = (usize)(path_name(folder) - folder);
    folder[cut ? cut - 1 : 0] = 0;
    int err = GS_OK;
    if (!len || len >= sizeof(name) - 1 || strchr(name, '/') || !strcmp(name, ".") ||
        !strcmp(name, "..") || !child_path(folder, name, to))
        err = GS_ERR_BAD_NAME;
    else
        err = gs_rename_in_folder(r->path, name);
    refresh_views(s);
    if (err != GS_OK) {
        show_error("Couldn't rename the item", err);
        return;
    }
    tb_control *list = r->b && browser_alive(s, r->b) ? r->b->list : !r->b ? s->desktop_icons : NULL;
    int row = list ? row_named(s, r->b, name) : -1;
    if (row >= 0)
        tb_set_value(list, row);
}

/* Duplicate: a copy beside it, "name copy" (then "name copy 2", ...), as
 * a copy dropped back in its own folder; picked afterwards. */
static int duplicate_item(struct scout *s, struct browser *b, const char *path)
{
    char folder[SCOUT_PATH], copy[SCOUT_PATH];
    strlcpy(folder, path, sizeof(folder));
    folder[parent_length(folder)] = '\0';
    int err = copy_name(folder, path_name(path), copy);
    if (err == GS_OK)
        err = copy_item(path, copy);
    refresh_views(s);
    if (err != GS_OK)
        return err;
    if (b && !browser_alive(s, b))
        return GS_OK;
    tb_control *list = b ? b->list : s->desktop_icons;
    int row = row_named(s, b, path_name(copy));
    if (row >= 0)
        tb_set_value(list, row);
    return GS_OK;
}

/* Edit > Select All: every row of the front window, or every item from
 * the Desktop folder (the fixed icons, the drive and the Bin stay put). */
static void select_everything(struct scout *s, struct browser *front)
{
    tb_control *list = front ? front->list : s->desktop_icons;
    int first = front ? 0 : DESKTOP_PLACES;
    int count = front ? front->count : DESKTOP_PLACES + s->desktop_items.count;
    if (first >= count)
        return;
    if (!front)
        tb_focus(list);
    tb_set_value(list, first);
    for (int i = first + 1; i < count; i++)
        tb_list_pick(list, i, true);
}

/* The new JumpLink takes the clicked item's name. A JumpLink made from a
 * JumpLink points straight at the original, so it doesn't break when the
 * first link is binned (a broken link keeps pointing at the link). */
static int make_link(const char *target, const char *folder)
{
    char real[SCOUT_PATH];
    const char *to = gs_real_path(target, real, sizeof(real)) == GS_OK ? real : target;
    for (int n = 1; n <= 999; n++) {
        char name[sizeof(((struct gs_file_info *)0)->name)], path[SCOUT_PATH];
        int len = n == 1 ? snprintf(name, sizeof(name), "%s JumpLink", path_name(target)) :
                           snprintf(name, sizeof(name), "%s JumpLink %d", path_name(target), n);
        if (len < 0 || (usize)len >= sizeof(name) || !child_path(folder, name, path))
            return GS_ERR_BAD_NAME;
        int err = gs_jumplink(to, path);
        if (err != GS_ERR_EXISTS)
            return err;
    }
    return GS_ERR_EXISTS;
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

    s.icons = gs_on_desktop();
    s.file = tb_new_menu("File");
    s.jump = tb_new_menu("Jump");
    s.view = tb_new_menu("View");
    tb_menu *special = tb_new_menu("Special");
    if (!s.file || !s.jump || !s.view || !special) {
        tb_end();
        return 1;
    }
    tb_menu *view = s.view;
    /* Text Scout picks one row at a time; the desktop has Edit shortcuts. */
    tb_menu *edit = s.icons ? tb_new_menu("Edit") : NULL;
    s.menus[s.menu_count++] = s.file;
    if (edit)
        s.menus[s.menu_count++] = edit;
    s.menus[s.menu_count++] = view;
    s.menus[s.menu_count++] = s.jump;
    s.menus[s.menu_count++] = special;
    int select_all = -1, cut = -1, copy = -1, paste = -1;
    if (edit) {
        tb_add_item(edit, "Undo", 'Z', TB_ITEM_DISABLED);
        tb_add_separator(edit);
        cut = tb_add_item(edit, "Cut", 'X', TB_ITEM_DISABLED);
        copy = tb_add_item(edit, "Copy", 'C', TB_ITEM_DISABLED);
        paste = tb_add_item(edit, "Paste", 'V', TB_ITEM_DISABLED);
        tb_add_separator(edit);
        select_all = tb_add_item(edit, "Select All", 'A', 0);
    }

    int make_folder = tb_add_item(s.file, "New Folder", s.icons ? 'N' : 0, 0);
    int open = tb_add_item(s.file, "Open", 'O', 0);
    int info = tb_add_item(s.file, "Get Info", s.icons ? 'I' : 0, 0);
    int rename = tb_add_item(s.file, "Rename", 'R', 0);
    int duplicate = tb_add_item(s.file, "Duplicate", s.icons ? 'D' : 0, 0);
    int move_bin = tb_add_item(s.file, "Move to Bin", 0, 0);
    int restore_bin = tb_add_item(s.file, "Put Back", 0, 0);
    int host_copy = tb_add_item(s.file, "Copy to Home", 0, 0);
    int net_put = tb_add_item(s.file, "Copy a File Here...", 0, 0);
    int connect = tb_add_item(s.file, "Connect to Server...", 0, 0);
    int host_refresh = tb_add_item(s.file, "Refresh", 0, 0);
    bool login_launch = s.icons && argc >= 2 && strcmp(argv[1], "--desktop") == 0;
    /* Several windows on the desktop: Close Window always. Quit is the
     * Toolbox's, unless Scout keeps the desktop. */
    int close_window = s.icons ? tb_add_item(s.file, "Close Window", 'W', 0) : -1;
    tb_allow_quit(!login_launch);
    int back = tb_add_item(s.jump, "Back", '[', 0);
    int up = tb_add_item(s.jump, "Up a Folder", 0, 0);
    int home = tb_add_item(s.jump, "Home", 0, 0);
    int apps = tb_add_item(s.jump, "Apps", 0, 0);
    int common = tb_add_item(s.jump, "Common", 0, 0);
    int system = tb_add_item(s.jump, "System", 0, 0);
    int bin = tb_add_item(s.jump, "Bin", 0, 0);
    int empty_bin = tb_add_item(special, "Empty Bin", 0, 0);
    int restart = -1, shut_down = -1;
    if (s.icons) {
        tb_add_separator(special);
        restart = tb_add_item(special, "Restart", 0, 0);
        shut_down = tb_add_item(special, "Shut Down", 0, 0);
    }
    int disk = tb_add_item(s.jump, volume.name, 0, 0);
    /* On the desktop, Network and Local Host are icons beside the disk
     * (Paul, 8 Dec 2026). Scout in text has no desktop, so has them here. */
    int host = s.icons ? -1 : tb_add_item(s.jump, "Local Host", 0, 0);
    int network = s.icons ? -1 : tb_add_item(s.jump, "Network", 0, 0);
    int as_icons = -1, as_list = -1, as_columns = -1;
    if (s.icons) {
        as_icons = tb_add_item(view, "As Icons", 0, 0);
        as_list = tb_add_item(view, "As List", 0, TB_ITEM_TICKED);
        as_columns = tb_add_item(view, "As Columns", 0, 0);
        tb_add_separator(view);
    }
    static const char *const sort_labels[COLUMN_COUNT] = {
        "Sort by Name", "Sort by Type", "Sort by Size", "Sort by Modified",
        "Sort by Owner", "Sort by Group", "Sort by Access", "Sort by Flags"
    };
    int sort_items_menu[COLUMN_COUNT];
    for (int i = 0; i < COLUMN_COUNT; i++)
        sort_items_menu[i] = tb_add_item(view, sort_labels[i], 0, 0);
    tb_add_separator(view);
    int hidden_files = tb_add_item(view, "Show Hidden Files", 0, 0);
    {
        gs_settings *settings = gs_settings_open("Scout");
        char value[8];
        show_hidden = settings && gs_settings_text(settings, "show hidden", value, sizeof(value), NULL) &&
                      !strcmp(value, "yes");
        if (settings && gs_settings_text(settings, "view", value, sizeof(value), NULL))
            for (int i = 0; i < 3; i++)
                if (!strcmp(value, style_names[i]))
                    s.last_style = i;
        gs_settings_close(settings);
    }

    bool desktop = login_launch && start_desktop(&s, volume.name);
    if (desktop)
        tb_set_menu_bar(s.desktop, s.menus, s.menu_count);
    int opened = open_args(&s, argc, argv, login_launch ? 2 : 1);
    if (!desktop && !opened) {
        err = open_folder(&s, s.root);
        if (err < 0)
            show_error("Couldn't read the disk", err);
    }

    int refresh_timer = s.icons ? tb_set_timer(1500, true) : -1;
    struct context_menu context = {0};
    struct renaming in_place = {0};
    tb_event event;
    while (err >= 0) {
        /* The menus work on the front window: a browser, or else the
         * desktop. */
        struct browser *front = browser_of(&s, tb_front_window());
        if (front)
            s.b = front;
        bool on_desktop = s.desktop && !front;
        tb_control *focus = on_desktop ? tb_get_focus(s.desktop) : NULL;
        int row = focus ? tb_get_value(focus) : -1;
        const struct scout_item *selected = front ? selected_item(&s) : NULL;
        if (on_desktop) {
            int i = row - DESKTOP_PLACES;
            selected = focus == s.desktop_icons && i >= 0 && i < s.desktop_items.count ?
                       &s.desktop_items.items[i] : NULL;
        }
        bool host_view = front && remote(front);   /* the Mac's, or the network's */
        int selected_flags = selected ? 0 : TB_ITEM_DISABLED;
        bool host_folder_selected = host_view && selected &&
                                    (selected->info.flags & GS_FLAG_FOLDER);
        bool local_folder = on_desktop || (front && !front->apps_view && !host_view);
        char bin_path[SCOUT_PATH];
        bool in_bin = front && s.home[0] && child_path(s.home, ".Bin", bin_path) &&
                      local_folder && !strcmp(front->folder, bin_path);
        tb_set_item(s.file, make_folder, local_folder ? 0 : TB_ITEM_DISABLED);
        tb_set_item(s.file, info, host_view ? TB_ITEM_DISABLED : selected_flags);
        tb_set_item(s.file, open, on_desktop ? (row >= 0 ? 0 : TB_ITEM_DISABLED) :
                    host_view && !host_folder_selected ?
                    TB_ITEM_DISABLED : selected_flags);
        tb_set_item(s.file, rename, local_folder && !in_bin ? selected_flags : TB_ITEM_DISABLED);
        tb_set_item(s.file, duplicate, local_folder && !in_bin ? selected_flags : TB_ITEM_DISABLED);
        tb_set_item(s.file, move_bin, local_folder && !in_bin && s.home[0] ? selected_flags : TB_ITEM_DISABLED);
        tb_set_item(s.file, restore_bin, in_bin ? selected_flags : TB_ITEM_DISABLED);
        tb_set_item(s.file, host_copy, host_view && !host_folder_selected && s.home[0] ?
                    selected_flags : TB_ITEM_DISABLED);
        tb_set_item(s.file, host_refresh, host_view ? 0 : TB_ITEM_DISABLED);
        tb_set_item(s.file, net_put, front && front->net_view && *front->net_folder ?
                    0 : TB_ITEM_DISABLED);
        if (close_window >= 0)
            tb_set_item(s.file, close_window, front ? 0 : TB_ITEM_DISABLED);
        if (s.icons) {
            int style = front ? front->style : -1;
            tb_set_item(view, as_icons, !front ? TB_ITEM_DISABLED : style == STYLE_ICONS ? TB_ITEM_TICKED : 0);
            tb_set_item(view, as_list, !front ? TB_ITEM_DISABLED : style == STYLE_LIST ? TB_ITEM_TICKED : 0);
            tb_set_item(view, as_columns, !front ? TB_ITEM_DISABLED : style == STYLE_COLUMNS ? TB_ITEM_TICKED : 0);
        }
        for (int i = 0; i < COLUMN_COUNT; i++)
            tb_set_item(view, sort_items_menu[i], front ? 0 : TB_ITEM_DISABLED);
        tb_set_item(view, hidden_files, show_hidden ? TB_ITEM_TICKED : 0);
        if (edit) {
            tb_set_item(edit, cut, !in_place.on && local_folder && !in_bin && selected ? 0 : TB_ITEM_DISABLED);
            tb_set_item(edit, copy, !in_place.on && local_folder && !in_bin && selected ? 0 : TB_ITEM_DISABLED);
            tb_set_item(edit, paste, !in_place.on && local_folder && !in_bin ? 0 : TB_ITEM_DISABLED);
            tb_set_item(edit, select_all, !in_place.on && (front ? front->count > 0 :
                        on_desktop && s.desktop_items.count > 0) ? 0 : TB_ITEM_DISABLED);
        }
        if (!tb_next_event(&event, TB_FOREVER))
            break;
        if (event.kind == TB_EVENT_TIMER && s.finding && event.timer == s.finding->timer) {
            finding_tick(&s);
            continue;
        }
        if (event.kind == TB_EVENT_TIMER && event.timer == refresh_timer && !in_place.on) {
            bool changed = s.desktop && folder_changed(s.desktop_path, &s.desktop_stamp, &s.desktop_count);
            for (struct browser *b = s.browsers; b; b = b->next)
                if (!b->apps_view && !remote(b) && folder_changed(b->folder, &b->folder_stamp, &b->folder_items))
                    changed = true;
            if (changed)
                refresh_views(&s);
            continue;
        }
        /* The event's own window, if it's a browser, is the one to work on. */
        struct browser *target = browser_of(&s, event.window);
        if (target)
            s.b = target;
        int action = -1;
        if (event.kind == TB_EVENT_QUIT)
            break;
        if (event.kind == TB_EVENT_CLOSE) {
            if (target)
                dispose_browser(&s, target);
            if (!s.desktop && !s.browsers)
                break;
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
        if (event.kind == TB_EVENT_PLACED && event.control == s.desktop_icons) {
            gs_settings *settings = gs_settings_open("Scout");
            for (int row = DESKTOP_PLACES; settings && row < DESKTOP_PLACES + s.desktop_items.count; row++)
                if (tb_list_picked(s.desktop_icons, row))
                    keep_place(&s, settings, row);
            if (settings)
                save_settings(&s, settings);
            gs_settings_close(settings);
            s.just_placed = true;
            continue;
        }
        if (event.kind == TB_EVENT_OPEN) {      /* `open Scout FOLDER`, Scout already running */
            open_folder(&s, event.path);
            continue;
        }
        if (event.kind == TB_EVENT_DRAG_DONE) {
            if ((event.how == TB_DRAG_MOVE || event.how == TB_DRAG_COPY) && !s.just_placed)
                refresh_views(&s);      /* moved by another program, or by us */
            s.just_placed = false;
            continue;
        }
        bool desktop_event = s.desktop && event.window == s.desktop;
        if (event.kind == TB_EVENT_CONTEXT && (desktop_event || target)) {
            context_at(&s, &event, target, &context);
            continue;
        }
        if (event.kind == TB_EVENT_RENAME) {
            finish_rename(&s, &in_place, event.how == 1);
            continue;
        }
        if (event.kind == TB_EVENT_CONTEXT_CHOICE && event.item >= 0 && event.item < context.count) {
            int choice = context.actions[event.item];
            context.count = 0;
            struct browser *cb = context.b && browser_alive(&s, context.b) ? context.b : NULL;
            if (context.b && !cb)
                continue;                /* its window has gone */
            if (choice == CONTEXT_EMPTY_BIN) {
                event.kind = TB_EVENT_MENU;
                event.menu = special;
                event.item = empty_bin;
            } else {
                int result = GS_OK;
                const char *failure = "Couldn't do that";
                if (choice == CONTEXT_OPEN || choice == CONTEXT_NEW_WINDOW) {
                    failure = "Couldn't open the item";
                    if (cb) {
                        s.b = cb;
                        tb_set_value(cb->list, context.row);
                        s.in_place = choice == CONTEXT_OPEN;
                        result = open_selection(&s);
                        s.in_place = false;
                    } else {
                        result = open_desktop_icon(&s, context.control, context.row);
                    }
                } else if (choice == CONTEXT_INFO) {
                    failure = "Couldn't get info";
                    result = info_at(context.path);
                } else if (choice == CONTEXT_CUT || choice == CONTEXT_COPY) {
                    failure = "Couldn't put the selection in the Scrap";
                    result = scrap_selection(&s, cb, choice == CONTEXT_CUT);
                } else if (choice == CONTEXT_PASTE) {
                    failure = "Couldn't paste the items";
                    result = paste_files(&s, context.path[0] ? context.path : context.folder);
                } else if (choice == CONTEXT_RENAME) {
                    start_rename(&s, cb, context.path, &in_place);
                } else if (choice == CONTEXT_DUPLICATE) {
                    failure = "Couldn't duplicate the item";
                    result = duplicate_item(&s, cb, context.path);
                } else if (choice == CONTEXT_FOLDER) {
                    failure = "Couldn't create the folder";
                    if (!cb && context.control == s.desktop_icons && context.row < 0) {
                        s.place_new = true;  /* where the desktop was right-clicked */
                        s.place_x = context.x;
                        s.place_y = context.y;
                    }
                    result = new_folder_here(&s, cb, context.path, &in_place);
                } else if (choice == CONTEXT_TO_BIN) {
                    failure = "Couldn't move the item to the Bin";
                    result = path_to_bin(&s, context.path);
                    refresh_views(&s);
                } else if (choice == CONTEXT_PUT_BACK) {
                    failure = "Couldn't put the item back";
                    s.b = cb;
                    const struct scout_item *picked = cb ? selected_item(&s) : NULL;
                    result = picked ? restore_from_bin(&s, picked) : GS_OK;
                } else if (choice == CONTEXT_LINK) {
                    failure = "Couldn't create the JumpLink";
                    result = make_link(context.path, context.folder);
                    if (result == GS_ERR_DENIED && s.desktop_path[0] &&
                        tb_alert(TB_NOTE, "Create the JumpLink on your desktop instead?", "Create|Cancel") == 0)
                        result = make_link(context.path, s.desktop_path);
                    if (!result)
                        refresh_views(&s);
                }
                if (result == HOST_ERROR_REPORTED)
                    tb_alert(TB_STOP, "Couldn't read the Mac folder.", "OK");
                else if (result < 0)
                    show_error(failure, result);
                continue;
            }
        }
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
        if (event.kind == TB_EVENT_RESIZE && target) {
            int rows, cols;
            tb_content_size(target->window, &rows, &cols);
            if (rows != target->laid_rows || cols != target->laid_columns)
                lay_out(&s, target);
            continue;
        }
        if (target && side_event(&s, target, &event))
            continue;
        if (event.kind == TB_EVENT_COLUMN && target && event.control == target->list) {
            sort_by(&s, event.item);
            save_view(&s, target);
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
        if (desktop_event && event.menu == s.file &&
            event.item == close_window)
            continue;
        /* The desktop's File menu works on its picked item through the
         * Desktop folder's window, which it doesn't show. */
        if (desktop_event && event.menu == s.file) {
            const char *name = selected ? selected->info.name : NULL;
            int result = open_view(&s, VIEW_FOLDER, s.desktop_path, name, false);
            if (result < 0) {
                show_error("Couldn't read the Desktop folder", result);
                continue;
            }
            if (name && (!selected_item(&s) || strcmp(selected_item(&s)->info.name, name)))
                continue;
        }
        if (event.kind == TB_EVENT_MENU && edit && event.menu == edit &&
            (event.item == cut || event.item == copy || event.item == paste)) {
            int result = event.item == paste ? paste_files(&s, front ? front->folder : s.desktop_path) :
                         scrap_selection(&s, front, event.item == cut);
            if (result < 0) show_error(event.item == paste ? "Couldn't paste the items" :
                                       "Couldn't put the selection in the Scrap", result);
            continue;
        }
        if (event.kind == TB_EVENT_MENU && edit && event.menu == edit && event.item == select_all) {
            select_everything(&s, front);
            continue;
        }
        if (event.kind == TB_EVENT_MENU && event.menu == view && event.item == hidden_files) {
            show_hidden = !show_hidden;
            save_setting(&s, "show hidden", show_hidden ? "yes" : "no");
            refresh_views(&s);
            continue;
        }
        if (event.kind == TB_EVENT_MENU && event.menu == special &&
            (event.item == restart || event.item == shut_down)) {
            gs_end_session(event.item == restart ? WS_END_RESTART : WS_END_SHUT_DOWN);
            continue;
        }
        if (event.kind == TB_EVENT_MENU && event.menu == view) {
            if (!s.b || (desktop_event && !front))
                continue;
            if (s.icons && (event.item == as_icons || event.item == as_list || event.item == as_columns)) {
                s.b->style = event.item == as_icons ? STYLE_ICONS :
                             event.item == as_columns ? STYLE_COLUMNS : STYLE_LIST;
                s.last_style = s.b->style;
                tb_list_icon_grid(s.b->list, s.b->style == STYLE_ICONS);
                update_columns(&s, s.b);
                save_view(&s, s.b);
                save_setting(&s, "view", style_names[s.last_style]);
            } else {
                for (int i = 0; i < COLUMN_COUNT; i++)
                    if (event.item == sort_items_menu[i]) {
                        sort_by(&s, i);
                        save_view(&s, s.b);
                    }
            }
            continue;
        }
        if (event.kind == TB_EVENT_CONTROL && target && event.control == target->list)
            action = OPEN;
        if (event.kind == TB_EVENT_KEY && front && !desktop_event &&
            (event.key == GS_KEY_LEFT || event.key == GS_KEY_BACKSPACE))
            action = event.key == GS_KEY_BACKSPACE ? BACK : UP;
        if (event.kind == TB_EVENT_MENU && event.menu == s.file) {
            if (event.item == make_folder) action = NEW_FOLDER;
            if (event.item == open) action = OPEN;
            if (event.item == info) action = GET_INFO;
            if (event.item == rename) action = RENAME;
            if (event.item == duplicate) action = DUPLICATE;
            if (event.item == move_bin) action = MOVE_BIN;
            if (event.item == restore_bin) action = RESTORE_BIN;
            if (event.item == host_copy) action = HOST_COPY;
            if (event.item == host_refresh) action = HOST_REFRESH;
            if (event.item == net_put) action = NET_PUT;
            if (event.item == connect) action = CONNECT;
            if (event.item == close_window) action = CLOSE;
        }
        if (event.kind == TB_EVENT_MENU && event.menu == s.jump) {
            if (event.item == back) action = BACK;
            if (event.item == up) action = desktop_event ? HOME : UP;
            if (event.item == home) action = HOME;
            if (event.item == apps) action = APPS;
            if (event.item == common) action = COMMON;
            if (event.item == system) action = SYSTEM;
            if (event.item == bin) action = OPEN_BIN;
            if (event.item == disk) action = DISK;
            if (event.item == host) action = HOST;
            if (event.item == network) action = NETWORK;
        }
        if (event.kind == TB_EVENT_MENU && event.menu == special && event.item == empty_bin)
            action = EMPTY_BIN;
        if (action == CLOSE) {
            if (target)
                dispose_browser(&s, target);
            if (!s.desktop && !s.browsers)
                break;
            continue;
        }
        if (action == NETWORK) {
            int result = open_view(&s, VIEW_SERVERS, "", NULL, true);
            if (result < 0)
                show_error("Couldn't open the network", result);
            continue;
        }
        if (action == HOST_REFRESH && s.b && s.b->servers_view) {
            start_finding(&s);
            show_servers(&s);
            continue;
        }
        if (action == CONNECT || (action == HOST_REFRESH && s.b && s.b->net_view) ||
            action == NET_PUT || (action == HOST_COPY && s.b && s.b->net_view)) {
            const struct scout_item *item = selected_item(&s);
            int result = GS_OK;
            const char *failure = "Couldn't read the network folder";
            if (action == CONNECT) {
                failure = "Couldn't connect";
                result = ask_for_network(&s, NULL);
            } else if (action == HOST_REFRESH) {
                result = browse_net(&s, s.b->net_folder);
            } else if (action == NET_PUT) {
                failure = "Couldn't copy the file";
                result = net_copy_here(&s);
            } else if (item && !(item->info.flags & GS_FLAG_FOLDER)) {
                failure = "Couldn't copy the file";
                result = net_copy_to_home(&s, item);
            }
            if (result == NET_ERROR_REPORTED)
                show_net_error(&s, failure);
            else if (result < 0)
                show_error(failure, result);
            continue;
        }
        if (action == HOST) {
            open_host(&s);
            continue;
        }
        if (action == HOST_REFRESH && s.b && s.b->host_view) {
            int result = browse_host(&s, s.b->host_folder);
            if (result == HOST_ERROR_REPORTED)
                tb_alert(TB_STOP, "Couldn't read the Mac folder.", "OK");
            else if (result < 0)
                show_error("Couldn't connect to Host Computer", result);
            continue;
        }
        if (action == HOST_COPY) {
            const struct scout_item *item = selected_item(&s);
            char path[SCOUT_PATH];
            if (s.b && s.b->host_view && item && !(item->info.flags & GS_FLAG_FOLDER) &&
                s.home[0] && child_path(s.home, item->info.name, path)) {
                int result = host_get(s.b->host_folder, item->info.name, path);
                if (result == HOST_ERROR_REPORTED)
                    tb_alert(TB_STOP, "Couldn't read the selected Mac file.", "OK");
                else if (result < 0)
                    show_error("Couldn't copy the file", result);
                else {
                    refresh_views(&s);
                    tb_alert(TB_NOTE, "Copied to Home.", "OK");
                }
            }
            continue;
        }
        if (action == NEW_FOLDER && desktop_event) {
            int result = new_folder_here(&s, NULL, s.desktop_path, &in_place);
            if (result < 0)
                show_error("Couldn't create the folder", result);
            continue;
        }
        if (action == NEW_FOLDER && s.b && !s.b->apps_view && !remote(s.b)) {
            int result = new_folder_here(&s, s.b, s.b->folder, &in_place);
            if (result < 0)
                show_error("Couldn't create the folder", result);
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
            s.in_place = !desktop_event && front;
            if (result == GS_OK)
                result = open_folder(&s, path);
            s.in_place = false;
            if (result < 0)
                show_error("Couldn't open the Bin", result);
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
                refresh_views(&s);
                if (result < 0)
                    show_error("Couldn't empty the Bin", result);
            }
            continue;
        }
        if (action == RENAME && s.b && !s.b->apps_view) {
            const struct scout_item *item = selected_item(&s);
            char path[SCOUT_PATH];
            if (item && child_path(s.b->folder, item->info.name, path))
                start_rename(&s, desktop_event ? NULL : s.b, path, &in_place);
            continue;
        }
        if (action == DUPLICATE && s.b && !s.b->apps_view && !remote(s.b)) {
            const struct scout_item *item = selected_item(&s);
            char path[SCOUT_PATH];
            if (item && child_path(s.b->folder, item->info.name, path)) {
                int result = duplicate_item(&s, desktop_event ? NULL : s.b, path);
                if (result < 0)
                    show_error("Couldn't duplicate the item", result);
            }
            continue;
        }
        if (action == GET_INFO) {
            const struct scout_item *picked = selected_item(&s);
            if (!picked)
                continue;
            char path[SCOUT_PATH];
            int result = child_path(item_folder(&s, picked), picked->info.name, path) ?
                         info_at(path) : GS_ERR_BAD_NAME;
            if (result < 0)
                show_error("Couldn't get info", result);
            continue;
        }
        if (action == BACK && (desktop_event || !front))
            continue;
        s.in_place = !desktop_event && s.b && (front || target);
        int result = action == OPEN ? open_selection(&s) : go_to(&s, action);
        s.in_place = false;
        if (result == NET_ERROR_REPORTED)
            show_net_error(&s, "Couldn't open the network folder");
        else if (result == HOST_ERROR_REPORTED)
            tb_alert(TB_STOP, "Couldn't read the Mac folder.", "OK");
        else if (result < 0)
            show_error("Couldn't open the selection", result);
    }

    while (s.browsers)
        dispose_browser(&s, s.browsers);
    net_close(s.net);
    stop_finding(&s);
    free(s.desktop_items.items);
    tb_end();
    forget_icons();
    return err < 0;
}
