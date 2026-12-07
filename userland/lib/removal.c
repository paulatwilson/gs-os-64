/* Removing a person: see removal.h. */

#include "removal.h"
#include "accounts.h"
#include "runlist.h"
#include "date.h"

static struct account list[MAX_ACCOUNTS];
static struct gs_run_list rl;
static struct gs_task_info tasks[64];

static bool admin_on(struct gs_user_info *me)
{
    gs_get_user(me);
    return (me->who & GS_WHO_ADMIN) != 0;
}

/* Every APP package on the drive whose run people include the person.
 * Each level keeps its folder open, so it stops well short of a program's
 * 16 open files. */
#define WALK_DEPTH 10

static void find_run_lists(struct gs_removal *r, const char *folder, int depth)
{
    int fd = gs_open(folder, GS_OPEN_READ, NULL);
    if (fd < 0)
        return;
    struct gs_file_info info;
    char path[GS_PATH_MAX];
    while (gs_read_folder(fd, &info) == 1) {
        if (!(info.flags & GS_FLAG_FOLDER) || info.flags & GS_FLAG_JUMPLINK)
            continue;
        path_join(path, sizeof(path), folder, info.name);
        if (strcmp(info.type, "APP") != 0) {
            if (depth < WALK_DEPTH)
                find_run_lists(r, path, depth + 1);
            continue;
        }
        if (gs_run_list_read(path, &rl) != GS_OK)
            continue;
        for (int i = 0; i < rl.people_count; i++)
            if (strcmp(rl.people[i], r->name) == 0 && r->run_lists < GS_REMOVAL_RUN_LISTS) {
                strlcpy(r->run_list[r->run_lists++], path, GS_PATH_MAX);
                break;
            }
    }
    gs_close(fd);
}

int gs_removal_survey(const char *name, struct gs_removal *r)
{
    struct gs_user_info me;
    memset(r, 0, sizeof(*r));
    if (!admin_on(&me))
        return GS_ERR_DENIED;
    int n = accounts_load(list, MAX_ACCOUNTS, NULL);
    if (n < 0)
        return n;
    int i = accounts_find(list, n, name);
    if (i < 0)
        return GS_ERR_NOT_FOUND;
    strlcpy(r->name, list[i].name, sizeof(r->name));
    r->uid = list[i].uid;

    int fd = gs_open_owned(&r->uid);
    if (fd < 0)
        return fd;
    struct gs_file_info info;
    while (gs_read_folder(fd, &info) == 1) {
        r->items++;
        r->bytes += info.size + info.resource_size;
    }
    gs_close(fd);

    struct gs_volume_info vol;
    char root[GS_PATH_MAX] = "/";
    gs_volume(&vol);
    strlcat(root, vol.name, sizeof(root));
    find_run_lists(r, root, 0);
    return GS_OK;
}

static void say(const struct gs_removal_ui *ui, const char *path, const char *why)
{
    if (ui->note)
        ui->note(ui->ctx, path, why);
}

/* Kept: it becomes the admin's, keeping its group. */
static bool give(struct gs_removal *r, const struct gs_removal_ui *ui, const gs_id *admin,
                 const char *path, const struct gs_file_info *info, const char *why)
{
    int err = gs_set_owner(path, admin, &info->group);
    if (err) {
        char text[96];
        snprintf(text, sizeof(text), "couldn't be given to you (%s)", gs_error_text(err));
        say(ui, path, text);
        return false;
    }
    r->kept++;
    say(ui, path, why);
    return true;
}

int gs_removal_run(struct gs_removal *r, const struct gs_removal_ui *ui)
{
    struct gs_user_info me;
    if (!admin_on(&me))
        return GS_ERR_DENIED;

    /* 1. Anything still running as them. */
    int n = gs_tasks(tasks, 64);
    for (int i = 0; i < n; i++)
        if (tasks[i].is_program && (gs_id_same(&tasks[i].uid, &r->uid) ||
                                    gs_id_same(&tasks[i].runs_as, &r->uid)) &&
            gs_stop(tasks[i].id) == GS_OK)
            r->stopped++;

    /* 2. Off every run list (while their name still means them). */
    for (int i = 0; i < r->run_lists; i++) {
        int err = gs_run_list_remove(r->run_list[i], true, r->name);
        if (err == GS_OK) {
            r->run_lists_changed++;
        } else if (err != GS_ERR_EXISTS) {
            char text[96];
            snprintf(text, sizeof(text), "its run list couldn't be changed (%s)", gs_error_text(err));
            say(ui, r->run_list[i], text);
        }
    }

    /* 3. What they own, a pass at a time: a folder goes once what's in it
     * has, so each pass gets further down. Until a pass changes nothing. */
    int locked_all = 0;
    struct gs_file_info info;
    char path[GS_PATH_MAX];
    for (bool progress = true; progress;) {
        progress = false;
        int fd = gs_open_owned(&r->uid);
        if (fd < 0)
            break;
        while (gs_read_folder(fd, &info) == 1) {
            if (gs_info_open(fd, &info, path) != GS_OK)
                continue;
            int err = gs_delete(path);
            if (err == GS_ERR_LOCKED) {
                int choice = locked_all ? locked_all : ui->locked(ui->ctx, path);
                if (choice == GS_REMOVAL_DELETE_ALL || choice == GS_REMOVAL_KEEP_ALL)
                    locked_all = choice == GS_REMOVAL_DELETE_ALL ? GS_REMOVAL_DELETE : GS_REMOVAL_KEEP;
                if (choice == GS_REMOVAL_KEEP || choice == GS_REMOVAL_KEEP_ALL) {
                    progress |= give(r, ui, &me.uid, path, &info, "kept, now yours: it was locked");
                    continue;
                }
                err = gs_lock(path, false);
                if (err == GS_OK) {
                    progress = true;          /* unlocked: even a full folder can go later */
                    err = gs_delete(path);
                }
            }
            while (err == GS_ERR_BUSY) {
                if (ui->claimed(ui->ctx, path, err) != GS_REMOVAL_TRY_AGAIN)
                    break;
                err = gs_delete(path);
            }
            if (err == GS_OK) {
                r->deleted++;
                progress = true;
            } else if (err == GS_ERR_BUSY) {
                progress |= give(r, ui, &me.uid, path, &info, "kept, now yours: it was in use");
            } else if (err != GS_ERR_NOT_EMPTY) {
                char text[96];
                snprintf(text, sizeof(text), "kept, now yours: %s", gs_error_text(err));
                progress |= give(r, ui, &me.uid, path, &info, text);
            }
        }
        gs_close(fd);
    }

    /* 4. Folders still holding someone else's things: the admin's now. */
    int fd = gs_open_owned(&r->uid);
    if (fd >= 0) {
        char why[96];
        snprintf(why, sizeof(why), "kept, now yours: it holds things that weren't %s's", r->name);
        while (gs_read_folder(fd, &info) == 1)
            if (gs_info_open(fd, &info, path) == GS_OK)
                give(r, ui, &me.uid, path, &info, why);
        gs_close(fd);
    }

    /* 5. A kept home is renamed, so the name is free for someone new
     * (Paul's choice, 7 Dec 2026): "bob (removed 7 Dec 2026)". */
    struct account gone;
    memset(&gone, 0, sizeof(gone));
    strlcpy(gone.name, r->name, sizeof(gone.name));
    accounts_home(&gone, path, sizeof(path));
    if (gs_info(path, &info) == GS_OK) {
        static const char *months[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                           "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
        struct date_time d;
        date_from_seconds(gs_time(), &d);
        char name[96], why[160];
        int err = GS_ERR_EXISTS;
        for (int k = 1; k < 10 && err == GS_ERR_EXISTS; k++) {
            if (k == 1)
                snprintf(name, sizeof(name), "%s (removed %d %s %d)", r->name, d.day,
                         months[d.month - 1], d.year);
            else
                snprintf(name, sizeof(name), "%s (removed %d %s %d) %d", r->name, d.day,
                         months[d.month - 1], d.year, k);
            err = gs_rename_in_folder(path, name);
        }
        if (err)
            snprintf(why, sizeof(why), "couldn't be renamed (%s)", gs_error_text(err));
        else
            snprintf(why, sizeof(why), "renamed to \"%s\"", name);
        say(ui, path, why);
    }

    /* 6. Last, the account. */
    int count = accounts_load(list, MAX_ACCOUNTS, NULL);
    if (count < 0)
        return count;
    int i = accounts_find_uid(list, count, &r->uid);
    if (i < 0)
        return GS_ERR_NOT_FOUND;
    for (int k = i; k < count - 1; k++)
        list[k] = list[k + 1];
    return accounts_save(list, count - 1);
}
