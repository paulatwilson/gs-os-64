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

/* ---- Windows: the program's side ---- */

static int server_task(void)
{
    return gs_box_owner(WINDOWSERVER_BOX);
}

static int make_window(struct gs_window *w, const char *box_name, u32 number, const char *title,
                       u32 width, u32 height, u32 place, i32 x, i32 y, i32 parent, u32 flags)
{
    memset(w, 0, sizeof(*w));
    w->shares[0] = w->shares[1] = -1;
    w->showing = -1;
    struct gs_screen_info screen;
    int err = gs_display_size(&screen);
    if (err)
        return err;
    if (width == 0 || height == 0 || width * screen.scale > screen.width ||
        height * screen.scale > screen.height)
        return GS_ERR_TOO_BIG;
    int server = server_task();
    if (server < 0)
        return server;

    w->number = number;
    w->scale = screen.scale;
    w->width = width * screen.scale;
    w->height = height * screen.scale;
    u64 bytes = (u64)w->width * w->height * 4;
    for (int i = 0; i < 2; i++) {
        struct gs_share_info info;
        int s = gs_share_make(bytes, &info);
        if (s < 0) {
            err = s;
            goto fail;
        }
        w->shares[i] = s;
        w->pictures[i] = (u32 *)info.address;
        w->is_free[i] = true;
        if ((err = gs_share_give(s, server, GS_SHARE_READ_ONLY)) != GS_OK)
            goto fail;
    }

    struct ws_new_window m;
    memset(&m, 0, sizeof(m));
    m.kind = WINDOWSERVER_NEW_WINDOW;
    m.window = number;
    m.width = width;
    m.height = height;
    m.place = place;
    m.x = x;
    m.y = y;
    m.shares[0] = w->shares[0];
    m.shares[1] = w->shares[1];
    strlcpy(m.box, box_name, sizeof(m.box));
    strlcpy(m.title, title ? title : "", sizeof(m.title));
    m.parent = parent;
    m.flags = flags;
    if ((err = gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m))) != GS_OK)
        goto fail;
    return GS_OK;

fail:
    for (int i = 0; i < 2; i++)
        if (w->shares[i] >= 0)
            gs_share_drop(w->shares[i]);
    memset(w, 0, sizeof(*w));
    return err;
}

int gs_window_new(struct gs_window *w, const char *box_name, u32 number, const char *title,
                  u32 width, u32 height, u32 place, i32 x, i32 y)
{
    return make_window(w, box_name, number, title, width, height, place, x, y, -1, 0);
}

int gs_window_new_dialog(struct gs_window *w, const char *box_name, u32 number, const char *title,
                         u32 width, u32 height, u32 parent)
{
    return make_window(w, box_name, number, title, width, height, WS_PLACE_CENTRE, 0, 0,
                       (i32)parent, WS_WINDOW_MODAL);
}

int gs_window_new_alert(struct gs_window *w, const char *box_name, u32 number,
                        u32 width, u32 height, u32 parent)
{
    return make_window(w, box_name, number, "", width, height, WS_PLACE_CENTRE, 0, 0,
                       (i32)parent, WS_WINDOW_MODAL | WS_WINDOW_ALERT);
}

int gs_window_back(struct gs_window *w)
{
    for (int i = 0; i < 2; i++)
        if (w->is_free[i] && i != w->showing)
            return i;
    return -1;
}

int gs_window_show(struct gs_window *w, int which, i32 x, i32 y, i32 wide, i32 high)
{
    if (which < 0 || which > 1 || !w->is_free[which])
        return GS_ERR_BAD_CALL;
    struct ws_show m = { WINDOWSERVER_SHOW, w->number, (u32)which, x, y, wide, high };
    int err = gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
    if (err)
        return err;
    w->is_free[which] = false;          /* until the window server gives it back */
    w->showing = which;
    return GS_OK;
}

static int post_window(u32 kind, struct gs_window *w, const char *title)
{
    struct ws_window m;
    memset(&m, 0, sizeof(m));
    m.kind = kind;
    m.window = w->number;
    if (title)
        strlcpy(m.title, title, sizeof(m.title));
    return gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
}

int gs_window_text(struct gs_window *w, u32 which, const char *text)
{
    struct ws_window_text m;
    memset(&m, 0, sizeof(m));
    m.kind = WINDOWSERVER_SET_TEXT;
    m.window = w->number;
    m.which = which;
    strlcpy(m.text, text ? text : "", sizeof(m.text));
    return gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
}

int gs_window_title(struct gs_window *w, const char *title)
{
    return post_window(WINDOWSERVER_SET_TITLE, w, title);
}

int gs_window_close(struct gs_window *w)
{
    int err = post_window(WINDOWSERVER_CLOSE_WINDOW, w, NULL);
    for (int i = 0; i < 2; i++)
        if (w->shares[i] >= 0)
            gs_share_drop(w->shares[i]);   /* the window server lets go of its side too */
    memset(w, 0, sizeof(*w));
    w->shares[0] = w->shares[1] = -1;
    return err;
}

int gs_window_events(const struct gs_message *m, u32 *window, struct ws_event *events)
{
    struct ws_window_events e;
    if (m->from_user != GS_UID_SYSTEM || m->length < 3 * sizeof(u32))
        return -1;
    memset(&e, 0, sizeof(e));
    memcpy(&e, m->data, m->length < sizeof(e) ? m->length : sizeof(e));
    if (e.kind != WINDOWSERVER_WINDOW_EVENTS || e.count > WS_WINDOW_EVENTS_MAX ||
        m->length < 3 * sizeof(u32) + e.count * sizeof(struct ws_event))
        return -1;
    *window = e.window;
    memcpy(events, e.events, e.count * sizeof(struct ws_event));
    return (int)e.count;
}

bool gs_window_note(struct gs_window *w, const struct ws_event *e)
{
    if (e->kind != WS_FREE || e->code > 1)
        return false;
    w->is_free[e->code] = true;
    return true;
}
