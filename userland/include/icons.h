/* Icons: where the system finds them (docs/names-spec.md, Icon).
 *
 * An app's icon is the hidden SVG file Icon at the top of its package,
 * 64 KB at most. The standard icons are in System/Icons. Every program
 * that shows icons (Scout, the system menu, the Task Manager, System
 * Settings) finds them here, so they all show the same one. The files
 * are drawn with Ink (ink_load_picture), which checks them again:
 * if Ink can't read one, show the standard icon instead. */
#ifndef ICONS_H
#define ICONS_H

#include "gs.h"

#define GS_ICON_MAX (64 * 1024)          /* the biggest icon file used */

/* The icon for an app package: its own Icon, or System/Icons/App. */
void gs_app_icon(const char *package, char *path, usize size);

/* A standard icon by name ("Folder System", "Bin Full", "Document"),
 * as a full path in System/Icons. */
void gs_standard_icon(const char *name, char *path, usize size);

/* The icon for an item listed in `folder` (as gs_read_folder gives it),
 * by the order in docs/scout-spec.md: an app's own Icon; System, Apps,
 * your home and the folders in it their own folder icons; a file
 * Document <TYPE>, then Document Text, Picture or Sound by its MIME type
 * in System/File Types, then Document. `fallback` is the standard icon's
 * name to show if Ink can't read `path` ("App", "Folder" or "Document"). */
void gs_item_icon(const char *folder, const struct gs_file_info *item,
                  char *path, usize size, const char **fallback);

/* The same lookup for a service acting on behalf of a signed-in person. */
void gs_item_icon_for_home(const char *home, const char *folder,
                          const struct gs_file_info *item, char *path,
                          usize size, const char **fallback);

/* An icon file a program may ask GS/Term to draw: one in System/Icons,
 * or a package's own Icon. GS/Term draws nothing else. */
bool gs_is_icon_path(const char *path);

#endif
