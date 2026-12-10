/* Reopening after a restart: every desktop program's windows, kept in
 * the person's Home/Settings/Reopen.ini as they change, so nothing has
 * to be done at logout or shutdown, and a crash or a pulled plug loses
 * nothing (Paul's design, 6 Dec 2026).
 *
 * Each running copy has its own lines, under a random tag:
 *
 *     Program 1f1d1f3a = /Main Drive/Apps/GS Edit      how it was started
 *     Program 1f1d1f3a file 1 = /Main Drive/Users/paul/notes.txt
 *     Program 1f1d1f3a task = 42                       its task id
 *
 * one "file" line for each window shown that has a file (tb_window_file),
 * in the order the windows were made. Quitting takes the lines out;
 * ending because the system asked leaves them. A program stopped from
 * outside can't take its own lines out, so whoever stops it does, by
 * its task id (tb_reopen_forget), and login's clean-up at logout or
 * shutdown takes out any program that isn't running then. At the next desktop login,
 * login opens each program again with its files, then empties the file.
 * Window places and sizes are the window server's (Windows.ini). */

#include "tb_private.h"
#include "settings.h"

#define REOPEN_FILES 32

static bool active, held;
static char program_key[GS_SETTINGS_MAX_NAME + 1];   /* "Program <tag>" */
static char *written[REOPEN_FILES];                  /* the file lines as saved */
static int written_count = -1;                       /* -1: the program line isn't there yet */

static void forget_written(void)
{
    for (int i = 0; i < written_count; i++)
        free(written[i]);
    written_count = -1;
}

static void file_key(char *out, usize size, int n)
{
    snprintf(out, size, "%s file %d", program_key, n + 1);
}

static void task_key(char *out, usize size, const char *program)
{
    snprintf(out, size, "%s task", program);
}

/* Puts this copy's lines in the file: `files` (count of them), or with
 * count -1, takes them all out. */
static void save(const char **files, int count)
{
    gs_settings *s = gs_settings_open("Reopen");
    if (!s)
        return;
    char key[GS_SETTINGS_MAX_NAME + 1];
    task_key(key, sizeof(key), program_key);
    if (count >= 0) {
        gs_settings_set_text(s, program_key, gs_argv[0]);
        struct gs_user_info me;
        if (gs_get_user(&me) == GS_OK)
            gs_settings_set_number(s, key, me.task);
    } else {
        gs_settings_remove(s, program_key);
        gs_settings_remove(s, key);
    }
    for (int i = 0; i < count; i++) {
        file_key(key, sizeof(key), i);
        gs_settings_set_text(s, key, files[i]);
    }
    for (int i = count < 0 ? 0 : count; i < written_count; i++) {
        file_key(key, sizeof(key), i);
        gs_settings_remove(s, key);
    }
    gs_settings_save(s);
    gs_settings_close(s);

    forget_written();
    if (count < 0)
        return;
    written_count = 0;
    for (int i = 0; i < count; i++) {
        char *copy = tbx_strdup(files[i]);
        if (copy)
            written[written_count++] = copy;
    }
}

void tbr_start(void)
{
    /* Only programs on the desktop: text ones belong to their shell, and
     * system programs (GS/Term's windows, the task menu) aren't launched
     * there. */
    if (active || !tbx_graphics || !gs_on_desktop() || gs_argc < 1 || !gs_argv || !gs_argv[0])
        return;
    u32 tag = 0;
    gs_random(&tag, sizeof(tag));
    snprintf(program_key, sizeof(program_key), "Program %08x", tag);
    active = true;
    held = false;
    tbr_changed();
}

void tbr_changed(void)
{
    if (!active || held)
        return;
    const char *files[REOPEN_FILES];
    int count = tbw_shown_files(files, REOPEN_FILES);
    if (count == written_count) {
        int i = 0;
        while (i < count && strcmp(files[i], written[i]) == 0)
            i++;
        if (i == count)
            return;                  /* nothing new: no disk write */
    }
    save(files, count);
}

void tbr_hold(bool hold)
{
    held = hold;
    if (!hold)
        tbr_changed();
}

void tbr_end(bool keep)
{
    if (!active)
        return;
    if (!keep)
        save(NULL, -1);
    forget_written();
    active = held = false;
}

/* Takes out the lines of the program running as task `task`, after it
 * was stopped from outside (the Task Manager's Stop), so it isn't
 * opened again at the next login. Only the caller's own Reopen.ini:
 * another person's programs aren't in it. */
void tb_reopen_forget(int task)
{
    gs_settings *s = gs_settings_open("Reopen");
    if (!s)
        return;
    char name[GS_SETTINGS_MAX_NAME + 1], key[GS_SETTINGS_MAX_NAME + 16];
    bool changed = false;
    for (int i = 0; gs_settings_name_at(s, i, name, sizeof(name)); ) {
        usize len = strlen(name);
        if (strncmp(name, "Program ", 8) != 0 || len < 5 || strcmp(name + len - 5, " task") != 0
            || gs_settings_number(s, name, -1) != task) {
            i++;
            continue;
        }
        name[len - 5] = '\0';           /* "Program <tag>" */
        gs_settings_remove(s, name);
        for (int f = 1; f <= REOPEN_FILES; f++) {
            snprintf(key, sizeof(key), "%s file %d", name, f);
            gs_settings_remove(s, key);
        }
        task_key(key, sizeof(key), name);
        gs_settings_remove(s, key);
        changed = true;
        i = 0;                           /* the names moved: look again */
    }
    if (changed)
        gs_settings_save(s);
    gs_settings_close(s);
}
