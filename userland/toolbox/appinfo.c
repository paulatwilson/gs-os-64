/* An app's description, copyright and licences in a dialog (names-spec,
 * "About the app"). Scout's Get Info and System/about --app (About <App
 * Name> in the badge menu) both use it, so both show exactly the same.
 *
 * The details (Get Info's name, type, dates...) come first, if any; then,
 * for an app, its description and copyright. Its licences are in a
 * drop-down, and Read Licence shows the one chosen, read only. */

#include "tb_private.h"
#include "names.h"
#include "accounts.h"
#include "access_text.h"
#include "date.h"

#define LICENCE_MAX (64 * 1024)

static void show_licence(const struct gs_app_licence *l)
{
    if (!l->file[0]) {
        tb_alert(TB_NOTE, "This licence has no text in the app.", "OK");
        return;
    }
    char *text = malloc(LICENCE_MAX + 1);
    int fd = text ? gs_open(l->file, GS_OPEN_READ, NULL) : GS_ERR_NO_MEMORY;
    i64 got = fd >= 0 ? gs_read(fd, text, LICENCE_MAX) : fd;
    if (fd >= 0)
        gs_close(fd);
    if (got < 0) {
        char message[160];
        snprintf(message, sizeof(message), "The licence couldn't be read: %s",
                 gs_error_text((int)got));
        tb_alert(TB_NOTE, message, "OK");
        free(text);
        return;
    }
    text[got] = '\0';
    tb_window *d = tb_new_dialog(l->name, 22, 76);
    tb_text *t = d ? tb_new_text(d, 0, 0, 22, 76, TB_TEXT_READ_ONLY | TB_TEXT_WRAP) : NULL;
    tb_control *ok = d ? tb_new_button(d, TB_BUTTON_ROW, 0, "OK", TB_BUTTON_DEFAULT) : NULL;
    if (t && ok && tb_text_set(t, text, (usize)got)) {
        tb_focus(ok);
        tb_run_dialog(d);
    }
    if (d)
        tb_dispose_window(d);
    free(text);
}

int tb_app_info(const char *title, const char *details, const char *app)
{
    struct gs_app_about *about = NULL;
    if (app) {
        about = malloc(sizeof(*about));
        if (about && !gs_app_about(app, about)) {
            free(about);
            about = NULL;
        }
    }
    usize size = (details ? strlen(details) : 0) + 512;
    char *text = malloc(size);
    if (!text) {
        free(about);
        return GS_ERR_NO_MEMORY;
    }
    strlcpy(text, details ? details : "", size);
    if (about && about->description[0]) {
        if (text[0])
            strlcat(text, "\n\n", size);
        strlcat(text, about->description, size);
    }
    if (about && about->copyright[0]) {
        if (text[0])
            strlcat(text, "\n", size);
        strlcat(text, about->copyright, size);
    }
    int licences = about ? about->licences : 0;

    tb_window *dialog = tb_new_dialog(title, licences ? 16 : 12, 60);
    if (!dialog) {
        free(text);
        free(about);
        return GS_ERR_NO_MEMORY;
    }
    tb_text *box = tb_new_text(dialog, 0, 0, licences ? 14 : 12, 60,
                               TB_TEXT_READ_ONLY | TB_TEXT_WRAP);
    tb_control *pick = NULL, *read = NULL;
    if (licences) {
        char names[GS_APP_LICENCES_MAX * 100] = "";
        for (int i = 0; i < licences; i++) {
            if (i)
                strlcat(names, "|", sizeof(names));
            strlcat(names, about->licence[i].name, sizeof(names));
        }
        tb_new_label(dialog, 15, 0, 10, "Licences:");
        pick = tb_new_dropdown(dialog, 15, 11, 49, names);
        read = tb_new_button(dialog, TB_BUTTON_ROW, 0, "Read Licence", 0);
    }
    tb_control *done = tb_new_button(dialog, TB_BUTTON_ROW, 0, "OK", TB_BUTTON_DEFAULT);
    int err = GS_OK;
    if (!box || !done || (licences && (!pick || !read)) || !tb_text_set(box, text, strlen(text))) {
        err = GS_ERR_NO_MEMORY;
    } else {
        tb_focus(done);
        /* Read Licence is button 0 when there are licences; OK ends it. */
        while (tb_run_dialog(dialog) == 0 && licences) {
            int i = tb_get_value(pick);
            if (i >= 0 && i < licences)
                show_licence(&about->licence[i]);
        }
    }
    tb_dispose_window(dialog);
    free(text);
    free(about);
    return err;
}

/* Get Info on any item (Scout), and About <App Name> (System/about
 * --app): the item's details, then for an app its description, copyright
 * and licences. Moved here from Scout (9 Dec 2026) so both are the same. */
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

int tb_get_info(const char *title, const char *path)
{
    struct gs_file_info info;
    int err = gs_entry_info(path, &info);
    if (err != GS_OK)
        return err;

    char created[24], modified[24], size[100], owner[32];
    format_date(info.created, created, sizeof(created));
    format_date(info.modified, modified, sizeof(modified));
    user_name(&info.owner, owner, sizeof(owner));
    if (info.flags & GS_FLAG_FOLDER) {
        snprintf(size, sizeof(size), "Contains:  %lu items", info.items);
    } else {
        snprintf(size, sizeof(size), "Size:      %lu bytes\n           %lu data, %lu resource",
                 info.size + info.resource_size, info.size, info.resource_size);
    }
    char access[18];
    format_access(info.permissions, access);

    char details[GSNAMES_PATH_MAX * 2 + 640];
    snprintf(details, sizeof(details),
             "Name:      %s\nType:      %s\n%s\nCreated:   %s\nModified:  %s\n"
             "Owner:     %s\nGroup:     %s\nAccess:    %s%s%s%s",
             info.name, info.type, size, created, modified, owner, group_name(&info.group),
             access, info.permissions & GS_PERM_RUN_AS_OWNER ? "\nRuns as owner" : "",
             info.flags & GS_FLAG_LOCKED ? "\nLocked" : "",
             info.flags & GS_FLAG_INVISIBLE ? "\nHidden" : "");
    strlcat(details, "\nLocation:  ", sizeof(details));
    strlcat(details, path, sizeof(details));
    if (info.flags & GS_FLAG_JUMPLINK) {
        char target[GSNAMES_PATH_MAX];
        err = gs_readlink(path, target, sizeof(target));
        if (err)
            return err;
        strlcat(details, "\nPoints to: ", sizeof(details));
        strlcat(details, target, sizeof(details));
    }
    bool app = (info.flags & GS_FLAG_FOLDER) && strcmp(info.type, "APP") == 0;
    return tb_app_info(title, details, app ? path : NULL);
}
