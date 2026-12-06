/* Icons: where the system finds them. See icons.h. */

#include "icons.h"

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
