/* Borrowing the screen from the window server (windowserver.h). */

#include "gs.h"
#include "windowserver.h"

#define FIND_EVERY_MS  20
#define NO_SERVER_MS   5000            /* the screen free this long, and no window server */
#define LENT_WAIT_MS   60000           /* the startup screen can hold the screen a while */

int gs_borrow_screen(int box, const char *box_name, struct gs_screen_info *info)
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
        if (len < (int)sizeof(u32) || !(m.from_who & GS_WHO_SYSTEM))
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

/* Two pictures `width` by `height` dots, given to the window server
 * read-only. On failure nothing is kept. */
static int make_picture(int server, u32 width, u32 height, int *share, u32 **picture)
{
    struct gs_share_info info;
    int s = gs_share_make((u64)width * height * 4, &info);
    if (s < 0)
        return s;
    *share = s;
    *picture = (u32 *)info.address;
    return gs_share_give(s, server, GS_SHARE_READ_ONLY);
}

static int make_pair(u32 width, u32 height, int shares[2], u32 *pictures[2])
{
    int server = server_task();
    if (server < 0)
        return server;
    shares[0] = shares[1] = -1;
    int err = make_picture(server, width, height, &shares[0], &pictures[0]);
    if (!err)
        err = make_picture(server, width, height, &shares[1], &pictures[1]);
    if (err)
        for (int i = 0; i < 2; i++)
            if (shares[i] >= 0)
                gs_share_drop(shares[i]);
    return err;
}

static int make_window(struct gs_window *w, const char *box_name, u32 number, const char *title,
                       u32 width, u32 height, u32 place, i32 x, i32 y, i32 parent, u32 flags,
                       const char *keep)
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
    w->number = number;
    w->scale = screen.scale;
    w->width = width * screen.scale;
    w->height = height * screen.scale;
    if ((err = make_pair(w->width, w->height, w->shares, w->pictures)) != GS_OK) {
        memset(w, 0, sizeof(*w));
        return err;
    }
    w->is_free[0] = w->is_free[1] = true;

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
    if (keep)
        strlcpy(m.keep, keep, sizeof(m.keep));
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
    return make_window(w, box_name, number, title, width, height, place, x, y, -1, 0, NULL);
}

int gs_window_new_kept(struct gs_window *w, const char *box_name, u32 number, const char *title,
                       u32 width, u32 height, const char *keep)
{
    return make_window(w, box_name, number, title, width, height, WS_PLACE_ANY, 0, 0, -1, 0, keep);
}

int gs_window_new_desktop(struct gs_window *w, const char *box_name, u32 number,
                          u32 width, u32 height)
{
    return make_window(w, box_name, number, "", width, height, WS_PLACE_ANY, 0, 0,
                       -1, WS_WINDOW_DESKTOP, NULL);
}

int gs_window_new_dialog(struct gs_window *w, const char *box_name, u32 number, const char *title,
                         u32 width, u32 height, u32 parent)
{
    return make_window(w, box_name, number, title, width, height, WS_PLACE_CENTRE, 0, 0,
                       (i32)parent, WS_WINDOW_MODAL, NULL);
}

int gs_window_new_alert(struct gs_window *w, const char *box_name, u32 number,
                        u32 width, u32 height, u32 parent)
{
    return make_window(w, box_name, number, "", width, height, WS_PLACE_CENTRE, 0, 0,
                       (i32)parent, WS_WINDOW_MODAL | WS_WINDOW_ALERT, NULL);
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

int gs_window_size_rules(struct gs_window *w, struct ws_size_rules *r)
{
    r->kind = WINDOWSERVER_SIZE_RULES;
    r->window = w->number;
    return gs_box_post(WINDOWSERVER_BOX, r, sizeof(*r));
}

int gs_window_tuck(struct gs_window *w)
{
    return post_window(WINDOWSERVER_TUCK, w, NULL);
}

int gs_window_host(struct gs_window *w, int guest, i32 x, i32 y, i32 width, i32 height, bool design)
{
    struct ws_host m = { WINDOWSERVER_HOST, w->number, guest, x, y, width, height, design ? 1u : 0u };
    return gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
}

int gs_window_host_hide(struct gs_window *w, int guest)
{
    struct ws_host m = { WINDOWSERVER_HOST, w->number, guest, 0, 0, 0, 0, 2u };
    return gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
}

int gs_window_full_screen(struct gs_window *w, bool on)
{
    struct ws_full_screen m = { WINDOWSERVER_FULL_SCREEN, w->number, on ? 1u : 0u };
    return gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
}

int gs_window_resize(struct gs_window *w, u32 width, u32 height)
{
    if (width == 0 || height == 0)
        return GS_ERR_BAD_CALL;
    if (width == w->width && height == w->height)
        return GS_OK;
    struct ws_pictures m;
    memset(&m, 0, sizeof(m));
    u32 *pictures[2];
    int err = make_pair(width, height, m.shares, pictures);
    if (err)
        return err;
    m.kind = WINDOWSERVER_PICTURES;
    m.window = w->number;
    m.width = width;
    m.height = height;
    if ((err = gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m))) != GS_OK) {
        gs_share_drop(m.shares[0]);
        gs_share_drop(m.shares[1]);
        return err;
    }
    /* The window server keeps the old pair until it shows the new one. */
    for (int i = 0; i < 2; i++) {
        if (w->shares[i] >= 0)               /* one may have been let go */
            gs_share_drop(w->shares[i]);
        w->shares[i] = m.shares[i];
        w->pictures[i] = pictures[i];
        w->is_free[i] = true;
    }
    w->showing = -1;
    w->pair++;
    w->width = width;
    w->height = height;
    return GS_OK;
}

/* ---- Spare pictures (windowserver.h) ---- */

int gs_window_drop_picture(struct gs_window *w, int which)
{
    if (which < 0 || which > 1 || w->showing < 0 || which == w->showing ||
        !w->is_free[which] || w->shares[which] < 0)
        return GS_ERR_BAD_CALL;
    struct ws_picture m = { WINDOWSERVER_DROP_PICTURE, w->number, (u32)which, w->pair, -1 };
    int err = gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
    if (err)
        return err;
    gs_share_drop(w->shares[which]);
    w->shares[which] = -1;
    w->pictures[which] = NULL;
    w->is_free[which] = false;
    return GS_OK;
}

int gs_window_new_picture(struct gs_window *w, int which)
{
    if (which < 0 || which > 1 || w->shares[which] >= 0)
        return GS_ERR_BAD_CALL;
    int server = server_task();
    if (server < 0)
        return server;
    int share = -1;
    u32 *picture = NULL;
    int err = make_picture(server, w->width, w->height, &share, &picture);
    if (!err) {
        struct ws_picture m = { WINDOWSERVER_NEW_PICTURE, w->number, (u32)which, w->pair, share };
        err = gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
    }
    if (err) {
        if (share >= 0)
            gs_share_drop(share);
        return err;
    }
    w->shares[which] = share;
    w->pictures[which] = picture;
    w->is_free[which] = true;
    return GS_OK;
}

int gs_window_title(struct gs_window *w, const char *title)
{
    return post_window(WINDOWSERVER_SET_TITLE, w, title);
}

int gs_window_file(struct gs_window *w, const char *path)
{
    struct ws_window_file m;
    memset(&m, 0, sizeof(m));
    m.kind = WINDOWSERVER_SET_FILE;
    m.window = w->number;
    if (path && strcmp(path, "--apps") == 0) {
        m.file_kind = WS_WINDOW_FILE_APPS;
    } else if (path && *path) {
        m.file_kind = WS_WINDOW_FILE_PATH;
        strlcpy(m.path, path, sizeof(m.path));
    }
    return gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
}

int gs_window_keep(struct gs_window *w, const char *key)
{
    struct ws_window_keep m;
    memset(&m, 0, sizeof(m));
    m.kind = WINDOWSERVER_SET_KEEP;
    m.window = w->number;
    if (key)
        strlcpy(m.keep, key, sizeof(m.keep));
    return gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
}

int gs_window_close(struct gs_window *w)
{
    int err = post_window(WINDOWSERVER_CLOSE_WINDOW, w, NULL);
    gs_menus_free(w->menus_sent);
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
    if (!(m->from_who & GS_WHO_SYSTEM) || m->length < 3 * sizeof(u32))
        return -1;
    memset(&e, 0, sizeof(e));
    memcpy(&e, m->data, m->length < sizeof(e) ? m->length : sizeof(e));
    if (e.kind != WINDOWSERVER_WINDOW_EVENTS || e.count > WS_WINDOW_EVENTS_MAX ||
        m->length < 3 * sizeof(u32) + e.count * sizeof(struct ws_event))
        return -1;
    *window = e.window;
    /* The window server's "are you there?" (WS_PING): answered here, for
     * every program, and not passed on. */
    int n = 0;
    for (u32 i = 0; i < e.count; i++) {
        if (e.events[i].kind == WS_PING) {
            struct ws_window pong;
            memset(&pong, 0, sizeof(pong));
            pong.kind = WINDOWSERVER_PONG;
            pong.window = e.window;
            gs_box_post(WINDOWSERVER_BOX, &pong, sizeof(pong));
            continue;
        }
        events[n++] = e.events[i];
    }
    return n;
}

bool gs_window_note(struct gs_window *w, const struct ws_event *e)
{
    if (e->kind != WS_FREE || e->code > 1)
        return false;
    if ((u32)e->x == w->pair && w->shares[e->code] >= 0)   /* not an old pair's, nor let go */
        w->is_free[e->code] = true;
    return true;
}

/* ---- Menus (windowserver.h, "Menus") ---- */

struct gs_menus {
    int nmenus;
    struct ws_menu_entry menu[WS_MENUS_MAX];     /* title: a place in `text` */
    int nitems, room;
    struct ws_menu_entry_item *items;            /* text: a place in `text` */
    char *text;
    u32 tlen, troom;
    bool failed;                                 /* something didn't fit: never sent */
};

gs_menus *gs_menus_new(void)
{
    return calloc(1, sizeof(gs_menus));
}

void gs_menus_free(gs_menus *b)
{
    if (!b)
        return;
    free(b->items);
    free(b->text);
    free(b);
}

/* Keeps a word (cut to WS_MENU_TEXT_MAX, at a whole character); its place. */
static i64 add_text(gs_menus *b, const char *t)
{
    usize n = strlen(t ? t : "");
    if (n > WS_MENU_TEXT_MAX - 1) {
        n = WS_MENU_TEXT_MAX - 1;
        while (n && ((u8)t[n] & 0xc0) == 0x80)   /* not halfway through a letter */
            n--;
    }
    if (b->tlen + n + 1 > b->troom) {
        u32 room = b->troom ? b->troom * 2 : 512;
        while (room < b->tlen + n + 1)
            room *= 2;
        char *more = realloc(b->text, room);
        if (!more)
            return -1;
        b->text = more;
        b->troom = room;
    }
    u32 at = b->tlen;
    if (n)
        memcpy(b->text + at, t, n);
    b->text[at + n] = '\0';
    b->tlen += (u32)n + 1;
    return at;
}

int gs_menus_add_menu(gs_menus *b, const char *title)
{
    if (!b || b->failed || b->nmenus == WS_MENUS_MAX) {
        if (b)
            b->failed = true;
        return -1;
    }
    i64 at = add_text(b, title);
    if (at < 0) {
        b->failed = true;
        return -1;
    }
    struct ws_menu_entry *m = &b->menu[b->nmenus];
    m->title = (u32)at;
    m->first = (u32)b->nitems;
    m->count = 0;
    return b->nmenus++;
}

int gs_menus_add_item(gs_menus *b, const char *text, int shortcut, u32 flags)
{
    if (!b || b->failed || !b->nmenus || b->menu[b->nmenus - 1].count == WS_MENU_ITEMS_MAX) {
        if (b)
            b->failed = true;
        return -1;
    }
    if (b->nitems == b->room) {
        int room = b->room ? b->room * 2 : 32;
        struct ws_menu_entry_item *more = realloc(b->items, (usize)room * sizeof(*more));
        if (!more) {
            b->failed = true;
            return -1;
        }
        b->items = more;
        b->room = room;
    }
    if (flags & WS_ITEM_SEPARATOR)
        text = "";
    i64 at = add_text(b, text);
    if (at < 0) {
        b->failed = true;
        return -1;
    }
    if (shortcut >= 'a' && shortcut <= 'z')
        shortcut -= 'a' - 'A';
    struct ws_menu_entry_item *it = &b->items[b->nitems++];
    it->text = (u32)at;
    it->shortcut = shortcut >= 'A' && shortcut <= 'Z' ? (u8)shortcut : 0;
    it->flags = (u8)(flags & (WS_ITEM_DISABLED | WS_ITEM_TICKED | WS_ITEM_SEPARATOR));
    it->unused = 0;
    return (int)b->menu[b->nmenus - 1].count++;
}

/* The same menus, titles, items, words and shortcuts? (Ticks and greys
 * may differ.) */
static bool same_shape(const gs_menus *a, const gs_menus *b)
{
    if (a->nmenus != b->nmenus || a->nitems != b->nitems)
        return false;
    for (int i = 0; i < a->nmenus; i++)
        if (a->menu[i].count != b->menu[i].count ||
            strcmp(a->text + a->menu[i].title, b->text + b->menu[i].title) != 0)
            return false;
    for (int i = 0; i < a->nitems; i++) {
        const struct ws_menu_entry_item *x = &a->items[i], *y = &b->items[i];
        if (x->shortcut != y->shortcut || (x->flags & WS_ITEM_SEPARATOR) != (y->flags & WS_ITEM_SEPARATOR) ||
            strcmp(a->text + x->text, b->text + y->text) != 0)
            return false;
    }
    return true;
}

/* The whole description, in a share given to the window server. */
static int send_menus(struct gs_window *w, const gs_menus *b, u32 number)
{
    struct ws_menus m = { WINDOWSERVER_MENUS, w->number, 0, number };
    if (!b || !b->nmenus)
        return gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
    u32 words = (u32)(sizeof(struct ws_menus_head) + b->nmenus * sizeof(struct ws_menu_entry) +
                      b->nitems * sizeof(struct ws_menu_entry_item));
    u32 bytes = words + b->tlen;
    if (bytes > WS_MENUS_BYTES_MAX)
        return GS_ERR_TOO_BIG;
    int server = server_task();
    if (server < 0)
        return server;
    struct gs_share_info info;
    int s = gs_share_make(bytes, &info);
    if (s < 0)
        return s;
    u8 *p = (u8 *)info.address;
    struct ws_menus_head head = { WS_MENUS_MAGIC, bytes, (u32)b->nmenus, (u32)b->nitems };
    memcpy(p, &head, sizeof(head));
    struct ws_menu_entry *menus = (struct ws_menu_entry *)(p + sizeof(head));
    struct ws_menu_entry_item *items = (struct ws_menu_entry_item *)(menus + b->nmenus);
    for (int i = 0; i < b->nmenus; i++) {
        menus[i] = b->menu[i];
        menus[i].title += words;
    }
    for (int i = 0; i < b->nitems; i++) {
        items[i] = b->items[i];
        items[i].text += words;
    }
    memcpy(p + words, b->text, b->tlen);
    int err = gs_share_give(s, server, GS_SHARE_READ_ONLY);
    if (!err) {
        m.share = s;
        err = gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
    }
    gs_share_drop(s);                /* the window server holds it now, until it's copied it */
    return err;
}

/* More ticks and greys changed than this: send it all again (one letter
 * rather than many: a letterbox holds only GS_BOX_HOLDS). */
#define ITEM_LETTERS_MAX 4

int gs_window_menus(struct gs_window *w, gs_menus *b)
{
    if (b && (b->failed || !b->nmenus)) {
        bool failed = b->failed;
        gs_menus_free(b);
        if (failed)
            return GS_ERR_TOO_BIG;
        b = NULL;
    }
    gs_menus *old = w->menus_sent;
    if (!b && !old)
        return GS_OK;
    if (b && old && same_shape(old, b)) {
        int changed = 0;
        for (int i = 0; i < b->nitems; i++)
            if (b->items[i].flags != old->items[i].flags)
                changed++;
        if (changed == 0) {
            gs_menus_free(b);
            return GS_OK;
        }
        if (changed <= ITEM_LETTERS_MAX) {
            for (int m = 0; m < b->nmenus; m++)
                for (u32 k = 0; k < b->menu[m].count; k++) {
                    struct ws_menu_entry_item *now = &b->items[b->menu[m].first + k];
                    struct ws_menu_entry_item *was = &old->items[b->menu[m].first + k];
                    if (now->flags == was->flags)
                        continue;
                    struct ws_menu_item_flags f = { WINDOWSERVER_MENU_ITEM, w->number, (u32)m, k,
                                                    now->flags & (WS_ITEM_DISABLED | WS_ITEM_TICKED) };
                    int err = gs_box_post(WINDOWSERVER_BOX, &f, sizeof(f));
                    if (err) {
                        gs_menus_free(b);
                        return err;      /* the rest go next time: it's still different */
                    }
                    was->flags = now->flags;
                }
            gs_menus_free(b);
            return GS_OK;
        }
    }
    int err = send_menus(w, b, w->menus_number + 1);
    if (err) {
        gs_menus_free(b);
        return err;                      /* nothing changed: tried again next time */
    }
    w->menus_number++;
    gs_menus_free(old);
    w->menus_sent = b;
    return GS_OK;
}

u32 gs_window_menu_number(const struct gs_window *w)
{
    return w->menus_number;
}

int gs_window_context_menu(struct gs_window *w, const char *names, u32 disabled, u32 number)
{
    struct ws_context_menu m;
    memset(&m, 0, sizeof(m));
    m.kind = WINDOWSERVER_CONTEXT_MENU;
    m.window = w->number;
    m.number = number;
    m.disabled = disabled;
    if (strlen(names) >= sizeof(m.names))
        return GS_ERR_TOO_BIG;
    strlcpy(m.names, names, sizeof(m.names));
    return gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
}

int gs_window_text_areas(struct gs_window *w, const struct ws_text_area *areas, u32 count)
{
    struct ws_text_areas m;
    memset(&m, 0, sizeof(m));
    m.kind = WINDOWSERVER_TEXT_AREAS;
    m.window = w->number;
    m.count = count < WS_TEXT_AREAS_MAX ? count : WS_TEXT_AREAS_MAX;
    memcpy(m.areas, areas, m.count * sizeof(*areas));
    return gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
}

int gs_window_scroll_strips(struct gs_window *w, const struct ws_text_area *strips, u32 count)
{
    struct ws_text_areas m;
    memset(&m, 0, sizeof(m));
    m.kind = WINDOWSERVER_SCROLL_STRIPS;
    m.window = w->number;
    m.count = count < WS_TEXT_AREAS_MAX ? count : WS_TEXT_AREAS_MAX;
    memcpy(m.areas, strips, m.count * sizeof(*strips));
    return gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
}

int gs_window_open_menus(struct gs_window *w)
{
    return post_window(WINDOWSERVER_OPEN_MENUS, w, NULL);
}

int gs_end_session(u32 how)
{
    struct ws_end_session m = {WINDOWSERVER_END_SESSION, how};
    return gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
}

int gs_run_in_term(const char *app)
{
    struct ws_run_in_term m;
    memset(&m, 0, sizeof(m));
    m.kind = WINDOWSERVER_RUN_IN_TERM;
    if (strlen(app) >= sizeof(m.path))
        return GS_ERR_BAD_NAME;
    strlcpy(m.path, app, sizeof(m.path));
    return gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
}

/* ---- Drag and drop (windowserver.h, "Drag and drop") ---- */

/* The drag is built straight into its share: items go up from the head,
 * paths come down from the end of the list, the picture follows. */
struct gs_drag {
    int  share;
    u8  *base;
    u32  width, height;
    i32  hot_x, hot_y;
    u32  count;
    u32  paths;                          /* where the lowest path starts */
};

gs_drag *gs_drag_new(u32 width, u32 height, i32 hot_x, i32 hot_y)
{
    if (width > WS_DRAG_PICTURE_MAX || height > WS_DRAG_PICTURE_MAX)
        return NULL;
    gs_drag *d = calloc(1, sizeof(*d));
    if (!d)
        return NULL;
    struct gs_share_info info;
    d->share = gs_share_make(WS_DRAG_LIST_BYTES + (u64)width * height * 4, &info);
    if (d->share < 0) {
        free(d);
        return NULL;
    }
    d->base = (u8 *)info.address;      /* fresh, so the picture is see-through */
    d->width = width;
    d->height = height;
    d->hot_x = hot_x;
    d->hot_y = hot_y;
    d->paths = WS_DRAG_LIST_BYTES;
    return d;
}

u32 *gs_drag_picture(gs_drag *d)
{
    return d ? (u32 *)(d->base + WS_DRAG_LIST_BYTES) : NULL;
}

int gs_drag_add_file(gs_drag *d, const char *path, const u8 id[16])
{
    if (!d || !path)
        return GS_ERR_BAD_CALL;
    u32 len = (u32)strlen(path) + 1;
    u32 items_end = (u32)(sizeof(struct ws_drag_head) + (d->count + 1) * sizeof(struct ws_drag_item));
    if (len > d->paths || d->paths - len < items_end)
        return GS_ERR_TOO_BIG;
    d->paths -= len;
    memcpy(d->base + d->paths, path, len);
    struct ws_drag_item it;
    memset(&it, 0, sizeof(it));
    if (id)
        memcpy(it.id, id, sizeof(it.id));
    it.path = d->paths;
    memcpy(d->base + sizeof(struct ws_drag_head) + d->count * sizeof(it), &it, sizeof(it));
    d->count++;
    return GS_OK;
}

void gs_drag_free(gs_drag *d)
{
    if (!d)
        return;
    gs_share_drop(d->share);
    free(d);
}

int gs_window_drag(struct gs_window *w, gs_drag *d)
{
    if (!d)
        return GS_ERR_BAD_CALL;
    struct ws_drag_head head = {
        WS_DRAG_MAGIC, (u32)(WS_DRAG_LIST_BYTES + (u64)d->width * d->height * 4), WS_DRAG_FILES,
        d->count, WS_DRAG_LIST_BYTES, d->width, d->height, d->hot_x, d->hot_y,
    };
    memcpy(d->base, &head, sizeof(head));
    int server = server_task();
    int err = server < 0 ? server : gs_share_give(d->share, server, GS_SHARE_READ_ONLY);
    if (!err) {
        struct ws_drag m = { WINDOWSERVER_DRAG, w->number, d->share };
        err = gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
    }
    gs_drag_free(d);                   /* the window server holds it now, until the drag ends */
    return err;
}

int gs_window_drag_answer(struct gs_window *w, u32 drag, u32 answer)
{
    struct ws_drag_answer m = { WINDOWSERVER_DRAG_ANSWER, w->number, drag, answer };
    return gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
}

int gs_drop_open(const struct ws_event *e, struct gs_drop *d)
{
    memset(d, 0, sizeof(*d));
    if (!e || e->kind != WS_DROP || e->count < 2)
        return GS_ERR_BAD_CALL;
    struct gs_share_info info;
    int share = (int)e->chars[0];
    int err = gs_share_open(share, &info);
    if (err)
        return err;
    struct ws_drag_head head;
    if (info.bytes < sizeof(head)) {
        gs_share_drop(share);
        return GS_ERR_BAD_FORMAT;
    }
    memcpy(&head, (const void *)info.address, sizeof(head));
    if (head.magic != WS_DRAG_MAGIC || head.kind != WS_DRAG_FILES || head.bytes > info.bytes ||
        head.count > (head.bytes - sizeof(head)) / sizeof(struct ws_drag_item)) {
        gs_share_drop(share);
        return GS_ERR_BAD_FORMAT;
    }
    d->share = share;
    d->base = (const u8 *)info.address;
    d->bytes = head.bytes;
    d->count = head.count;
    d->how = e->chars[1] == WS_DRAG_COPY || e->chars[1] == WS_DRAG_OPEN ? e->chars[1] : WS_DRAG_MOVE;
    return GS_OK;
}

const char *gs_drop_file(const struct gs_drop *d, u32 i, u8 id[16])
{
    if (!d || !d->base || i >= d->count)
        return NULL;
    struct ws_drag_item it;
    memcpy(&it, d->base + sizeof(struct ws_drag_head) + i * sizeof(it), sizeof(it));
    if (it.path >= d->bytes)
        return NULL;
    u32 end = it.path;
    while (end < d->bytes && d->base[end])
        end++;
    if (end == d->bytes)
        return NULL;                   /* not ended inside the list: skipped */
    if (id)
        memcpy(id, it.id, sizeof(it.id));
    return (const char *)(d->base + it.path);
}

void gs_drop_close(struct gs_drop *d)
{
    if (d && d->base)
        gs_share_drop(d->share);
    if (d)
        memset(d, 0, sizeof(*d));
}
