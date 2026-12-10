/* Icons: where the system finds them. See icons.h. */

#include "icons.h"
#include "filetypes.h"

#define GS_PATH_ICON 1024                /* a path, as long as a list shows */

void gs_standard_icon(const char *name, char *path, usize size)
{
    struct gs_volume_info vol;
    char root[300] = "/";
    if (gs_volume(&vol) == GS_OK)
        strlcpy(root + 1, vol.name, sizeof(root) - 1);
    char icons[340];
    path_join(icons, sizeof(icons), root, "System/Icons");
    path_join(path, size, icons, name);
}

void gs_app_icon(const char *package, char *path, usize size)
{
    struct gs_file_info info;
    path_join(path, size, package, "Icon");
    if (gs_info(path, &info) == GS_OK && !(info.flags & GS_FLAG_FOLDER) &&
        strcmp(info.type, "SVG") == 0 && info.size > 0 && info.size <= GS_ICON_MAX)
        return;
    gs_standard_icon("App", path, size);
}

/* An SVG file Ink might use: there, not a folder, not too big. */
static bool usable(const char *path)
{
    struct gs_file_info info;
    return gs_info(path, &info) == GS_OK && !(info.flags & GS_FLAG_FOLDER) &&
           info.size > 0 && info.size <= GS_ICON_MAX;
}

/* A standard icon if it's there: its path in `path`. */
static bool standard_there(const char *name, char *path, usize size)
{
    gs_standard_icon(name, path, size);
    return usable(path);
}

/* Folder paths can arrive with a trailing slash (for example after
 * navigating to the volume root). Treat that as the same directory when
 * assigning its standard folder icon. */
static bool same_folder(const char *a, const char *b)
{
    usize na = strlen(a), nb = strlen(b);
    while (na > 1 && a[na - 1] == '/') na--;
    while (nb > 1 && b[nb - 1] == '/') nb--;
    return na == nb && memcmp(a, b, na) == 0;
}

/* System/File Types, read the first time a file's kind is wanted. */
static struct ft_table *types;

static const struct ft_type *file_type(const char *name)
{
    if (!types) {
        types = calloc(1, sizeof(*types));
        if (!types)
            return NULL;
        struct gs_volume_info vol;
        char root[300] = "/", path[400];
        if (gs_volume(&vol) == GS_OK)
            strlcpy(root + 1, vol.name, sizeof(root) - 1);
        path_join(path, sizeof(path), root, "System/File Types");
        char *text = malloc(65536);
        int fd = text ? gs_open(path, GS_OPEN_READ, NULL) : -1;
        if (fd >= 0) {
            i64 n = gs_read(fd, text, 65536);
            gs_close(fd);
            if (n > 0)
                ft_parse(types, text, (usize)n);
        }
        free(text);
    }
    return ft_find(types, name);
}

/* A folder with its own icon: System, Apps and Common at the top of the drive,
 * System/Commands, System/Utilities/Control Panel, Apps/Games, your home, and Apps, Desktop, Documents, Games,
 * Music, Pictures, Settings and Startup in it. */
static const char *special_folder(const char *home, const char *folder, const char *name)
{
    static const char *top[] = { "System", "Apps", "Common" };
    static const char *mine[] = { "Apps", "Desktop", "Documents", "Games", "Music",
                                  "Pictures", "Settings", "Startup" };
    struct gs_volume_info vol;
    char root[300] = "/", path[GS_PATH_ICON];
    if (gs_volume(&vol) == GS_OK)
        strlcpy(root + 1, vol.name, sizeof(root) - 1);
    if (same_folder(folder, root))
        for (usize i = 0; i < sizeof(top) / sizeof(top[0]); i++)
            if (strcmp(name, top[i]) == 0)
                return top[i];
    path_join(path, sizeof(path), root, "System");
    if (same_folder(folder, path) && strcmp(name, "Commands") == 0)
        return "Commands";
    path_join(path, sizeof(path), root, "System/Utilities");
    if (same_folder(folder, path) && strcmp(name, "Control Panel") == 0)
        return "Control Panel";
    path_join(path, sizeof(path), root, "Apps");
    if (same_folder(folder, path) && strcmp(name, "Games") == 0)
        return "Games";
    if (!home || !home[0])
        return NULL;
    path_join(path, sizeof(path), folder, name);
    if (same_folder(path, home))
        return "Home";
    if (same_folder(folder, home))
        for (usize i = 0; i < sizeof(mine) / sizeof(mine[0]); i++)
            if (strcmp(name, mine[i]) == 0)
                return mine[i];
    return NULL;
}

void gs_item_icon_for_home(const char *home, const char *folder,
                          const struct gs_file_info *item, char *path,
                          usize size, const char **fallback)
{
    /* Links use the icon of the item they point to. Keep this in the shared
     * resolver so Scout, the switcher and other callers agree. */
    char link[GS_PATH_MAX], target[GS_PATH_MAX];
    struct gs_file_info resolved;
    if (item->flags & GS_FLAG_JUMPLINK) {
        path_join(link, sizeof(link), folder, item->name);
        if (gs_real_path(link, target, sizeof(target)) == GS_OK &&
            gs_info(target, &resolved) == GS_OK) {
            const char *base = target;
            for (const char *c = target; *c; c++)
                if (*c == '/') base = c + 1;
            usize cut = (usize)(base - target);
            if (cut) {
                target[cut - 1] = '\0';
                folder = target;
                item = &resolved;
            }
        }
    }
    char name[64];
    if (strcmp(item->type, "APP") == 0) {
        char package[GS_PATH_ICON];
        path_join(package, sizeof(package), folder, item->name);
        *fallback = "App";
        gs_app_icon(package, path, size);
        return;
    }
    if (item->flags & GS_FLAG_FOLDER) {
        *fallback = "Folder";
        const char *special = special_folder(home, folder, item->name);
        if (special) {
            snprintf(name, sizeof(name), "Folder %s", special);
            if (standard_there(name, path, size))
                return;
        }
        gs_standard_icon("Folder", path, size);
        return;
    }
    *fallback = "Document";
    if (item->type[0]) {
        snprintf(name, sizeof(name), "Document %s", item->type);
        if (standard_there(name, path, size))
            return;
    }
    const struct ft_type *t = file_type(item->type);
    const char *kind = !t ? NULL
                     : strncmp(t->mime, "text/", 5) == 0 ? "Document Text"
                     : strncmp(t->mime, "image/", 6) == 0 ? "Document Picture"
                     : strncmp(t->mime, "audio/", 6) == 0 ? "Document Sound" : NULL;
    if (kind && standard_there(kind, path, size))
        return;
    gs_standard_icon("Document", path, size);
}

void gs_item_icon(const char *folder, const struct gs_file_info *item,
                  char *path, usize size, const char **fallback)
{
    char home[GS_PATH_MAX];
    const char *account_home = gs_get_home(home, sizeof(home)) >= 0 ? home : NULL;
    gs_item_icon_for_home(account_home, folder, item, path, size, fallback);
}

/* Full, with no "." or ".." in it, so it means just what it says. */
static bool plain_path(const char *path)
{
    if (path[0] != '/')
        return false;
    for (const char *p = path; p; p = strchr(p + 1, '/')) {
        const char *part = p + 1;
        usize len = 0;
        while (part[len] && part[len] != '/')
            len++;
        if ((len == 1 && part[0] == '.') || (len == 2 && part[0] == '.' && part[1] == '.'))
            return false;
    }
    return true;
}

bool gs_is_icon_path(const char *path)
{
    if (!plain_path(path))
        return false;
    char icons[GS_PATH_ICON];
    gs_standard_icon("", icons, sizeof(icons));
    usize n = strlen(icons);
    if (n + 1 < sizeof(icons) && (!n || icons[n - 1] != '/')) {
        icons[n++] = '/';
        icons[n] = 0;
    }
    if (strncmp(path, icons, n) == 0 && path[n] && !strchr(path + n, '/'))
        return true;
    const char *last = path_name(path);
    return last != path + 1 && strcmp(last, "Icon") == 0 && last[-1] == '/';
}
