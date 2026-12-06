/* Asking programs to quit politely, before logout or shutdown.
 *
 * The kernel only keeps each program's state (GS_CALL_QUIT); the
 * waiting and deciding happen here, so logout and shutdown share them.
 * Programs are asked one at a time, since only one shell is on screen,
 * and the shell of the one being asked is brought to the front so its
 * "Save changes?" can be seen. */

#include "gs.h"

#define MAX_LIST   64
#define QUIET_MS   5000       /* a listener that goes quiet this long is stopped */
#define POLL_MS    50

/* Waits up to `ms` for a task to end. */
static void wait_gone(int id, u64 ms)
{
    for (u64 waited = 0; waited < ms; waited += POLL_MS) {
        if (gs_quit(GS_QUIT_STATUS, id) == GS_ERR_NO_TASK)
            return;
        gs_sleep(POLL_MS);
    }
}

static void show(int console)
{
    int s = gs_console(GS_CONSOLE_STATUS, 0);
    if (console > 0 && s >= 0 && GS_CONSOLE_FRONT(s) != console)
        gs_console(GS_CONSOLE_SWITCH, console);
}

int gs_quit_programs(bool everyone, char *who, usize max)
{
    struct gs_user_info me;
    struct gs_task_info list[MAX_LIST];
    int deaf[MAX_LIST], deaf_count = 0;
    bool switched = false;

    if (who && max)
        who[0] = '\0';
    if (gs_get_user(&me) < 0)
        return GS_ERR_DENIED;
    int status = gs_console(GS_CONSOLE_STATUS, 0);
    int mine = status >= 0 ? GS_CONSOLE_MINE(status) : -1;
    int front = status >= 0 ? GS_CONSOLE_FRONT(status) : -1;

    int n = gs_tasks(list, MAX_LIST);
    for (int i = 0; i < n; i++) {
        struct gs_task_info *t = &list[i];
        if (!t->is_program || strcmp(t->state, "Done") == 0)
            continue;
        if ((t->who & GS_WHO_SYSTEM) || t->console == mine)
            continue;                 /* the system, and those waiting for us */
        if (!everyone && !gs_id_same(&t->uid, &me.real_uid))
            continue;

        i64 r = gs_quit(GS_QUIT_ASK, t->id);
        if (r == GS_ERR_NOT_LISTENING) {
            deaf[deaf_count++] = t->id;
            continue;
        }
        if (r < 0)
            continue;                 /* ended already, or not ours to ask */

        if (t->console > 0 && t->console < GS_CONSOLES && t->console != mine) {
            show(t->console);
            switched = true;
        }
        for (;;) {
            i64 s = gs_quit(GS_QUIT_STATUS, t->id);
            if (s == GS_ERR_NO_TASK)
                break;                /* it quit */
            int state = GS_QUIT_STATE(s);
            if (state == GS_QUIT_CANCELLED) {
                if (who && max) {
                    if (t->console > 0 && t->console < GS_CONSOLES)
                        snprintf(who, max, "%s (shell %d)", t->name, t->console);
                    else
                        snprintf(who, max, "%s", t->name);
                }
                return GS_ERR_QUIT;   /* stay on its shell: the user is there */
            }
            if (state != GS_QUIT_ASKING && GS_QUIT_MS(s) >= QUIET_MS) {
                gs_stop(t->id);       /* went quiet: stop it as before */
                wait_gone(t->id, 1000);
                break;
            }
            gs_sleep(POLL_MS);
        }
    }

    /* Everyone agreed: now the ones that don't listen. */
    for (int i = 0; i < deaf_count; i++)
        gs_stop(deaf[i]);
    for (int i = 0; i < deaf_count; i++)
        wait_gone(deaf[i], 1000);

    if (switched && mine > 0)
        show(front > 0 ? front : mine);
    return GS_OK;
}
