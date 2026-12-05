/* Borrowing the screen from the window server (windowserver.h). */

#include "gs.h"
#include "windowserver.h"

#define FIND_EVERY_MS  20
#define NO_SERVER_MS   5000            /* the screen free this long, and no window server */
#define LENT_WAIT_MS   60000           /* the startup screen can hold the screen a while */

int gs_borrow_screen(int box, const char *box_name, u32 how, struct gs_screen_info *info)
{
    /* Is there a screen at all? If nobody has it, this opens it: give it
     * straight back, so the window server stays the one who decides. */
    int err = gs_screen_open(info);
    if (err == GS_ERR_NOT_FOUND)
        return err;
    if (err == GS_OK)
        gs_screen_close();

    struct windowserver_message ask;
    memset(&ask, 0, sizeof(ask));
    ask.kind = WINDOWSERVER_LEND_SCREEN;
    ask.how = how;
    strlcpy(ask.box, box_name, sizeof(ask.box));

    /* At start-up the window server isn't there yet: init starts it once
     * the startup screen has finished with the screen. Until then, look
     * again every 20 ms while someone (the startup screen) has the
     * screen. If the screen is free and still no window server comes
     * within 5 s (it gave up, or was stopped), take the screen directly. */
    u64 free_since = 0;
    while ((err = gs_box_post(WINDOWSERVER_BOX, &ask, sizeof(ask))) == GS_ERR_NOT_FOUND) {
        err = gs_screen_open(info);
        if (err == GS_OK) {
            u64 now = gs_uptime();
            if (!free_since)
                free_since = now;
            if (now - free_since >= NO_SERVER_MS)
                return GS_OK;                  /* keep it: there's nobody to ask */
            gs_screen_close();
        } else if (err == GS_ERR_BUSY) {
            free_since = 0;
        } else {
            return err;
        }
        gs_sleep(FIND_EVERY_MS);
    }
    if (err)
        return err;

    /* Wait to be told it's ours. */
    for (;;) {
        struct gs_message m;
        int len = gs_box_collect(box, &m, LENT_WAIT_MS);
        if (len == GS_ERR_NO_MESSAGE)
            return GS_ERR_BUSY;
        if (len < 0)
            return len;
        struct windowserver_message w;
        if (len < (int)sizeof(u32) || m.from_user != GS_UID_SYSTEM)
            continue;
        memcpy(&w, m.data, sizeof(u32));
        if (w.kind == WINDOWSERVER_LENT)
            break;
    }
    return gs_screen_open(info);
}
