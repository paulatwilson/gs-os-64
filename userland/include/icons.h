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

#endif
