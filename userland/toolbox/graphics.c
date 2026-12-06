/* The Toolbox's graphics back end (desktop-spec, stage 6, piece 3).
 *
 * A program launched on the desktop (`open`, the Finder later) gets this
 * one instead of text, without knowing: tb_start picks it. Each Toolbox
 * window that's shown becomes a window on the desktop, with two pictures
 * (shares) that the window server shows; the window server draws the
 * frame, and this draws the inside, through the same drawing calls as
 * text (graphics_draw.c). A dialog or alert is a window of its own,
 * centred over the window it belongs to, and modal for this program only.
 *
 * Waiting: the program sleeps on bells (its letterbox, and a polite quit
 * request), not on keys, since it has no console. The window server's
 * keys become the same GS_KEY_ values the text back end gives, and a
 * click becomes the cell it landed in.
 *
 * Resizing (piece 3, step 4): each ordinary window tells the window server
 * its rules (whole cells of 8 by 16 points, the room round its content,
 * and its smallest size, worked out from its controls). When the window
 * server says the size changed, the content takes the new size, the
 * pictures are made again to fit at the next paint, and the program gets
 * TB_EVENT_RESIZE. */

#include "tb_private.h"
#include "ink.h"
#include "windowserver.h"
#include "keyboard.h"

#define BELL_BOX  0
#define BELL_QUIT 1

bool tbgd_open_fonts(void);
void tbgd_begin(ink_canvas *c, bool desktop_layer);
void tbgd_end(bool front);
extern const struct tbp_drawing tbp_summing;
void tbgd_sum_start(void);
u64  tbgd_sum(void);

struct tbg_window {
    struct gs_window gw;
    u32  number;                    /* our number for it, given to the window server */
    bool open;                      /* asked for, and not closed */
    char title[WS_TITLE_MAX];       /* as the window server has it */
    char info[WS_TEXT_MAX];         /* the info bar's and key bar's words, as it has them */
    char keys[WS_TEXT_MAX];
    u64  drawn;                     /* what its drawing calls added up to, last drawn */
    bool drawn_ok;                  /* `drawn` is on the screen */
    struct ws_size_rules rules;     /* as the window server has them */
};

static int box = -1;
static char box_name[GS_BOX_NAME];
static u32 next_number = 1;         /* 0 is the alert */
static tb_window *server_front;     /* the one the window server says is in front */
static struct tbg_window alert_win;
static bool stopped;                /* refused, or the window server has gone */

/* Keys and window news waiting to be handed out. */
#define KEYS 32
static int keys[KEYS], key_head, key_count;
#define NEWS 64
static struct { u32 window; struct ws_event e; } news[NEWS];
static int news_head, news_count;

static void push_key(int k)
{
    if (key_count < KEYS) {
        keys[(key_head + key_count) % KEYS] = k;
        key_count++;
    }
}

/* ---- Starting and ending ---- */

bool tbg_start(void)
{
    struct gs_user_info me;
    struct gs_screen_info screen;
    if (gs_get_user(&me) != GS_OK || gs_display_size(&screen) != GS_OK)
        return false;
    for (int i = 1; i < 100 && box < 0; i++) {
        snprintf(box_name, sizeof(box_name), "%s/toolbox.%d", me.name, i);
        int b = gs_box_open(box_name, GS_POST_SAME_USER);
        if (b >= 0)
            box = b;
        else if (b != GS_ERR_EXISTS)
            break;
    }
    if (box < 0)
        return false;
    if (!tbgd_open_fonts()) {
        gs_box_close(box);
        box = -1;
        return false;
    }
    gs_box_bell(box, BELL_BOX);
    gs_quit(GS_QUIT_BELL, BELL_QUIT);
    tbp = &tbp_graphics_drawing;
    stopped = false;
    return true;
}

static void close_window(struct tbg_window *g)
{
    if (g->open)
        gs_window_close(&g->gw);
    g->open = false;
    g->title[0] = g->info[0] = g->keys[0] = '\0';
    g->drawn_ok = false;
    memset(&g->rules, 0, sizeof(g->rules));
}

void tbg_end(void)
{
    for (tb_window *w = tbw_first_made(); w; w = w->made_next) {
        if (w->gfx) {
            close_window(w->gfx);
            free(w->gfx);
            w->gfx = NULL;
        }
    }
    close_window(&alert_win);
    gs_quit(GS_QUIT_BELL, -1);
    if (box >= 0)
        gs_box_close(box);
    box = -1;
    server_front = NULL;
    tbp = &tbp_text_drawing;
}

void tbg_forget(tb_window *w)
{
    if (w->gfx) {
        close_window(w->gfx);
        free(w->gfx);
        w->gfx = NULL;
    }
    if (server_front == w)
        server_front = NULL;
}

/* ---- Painting ---- */

/* Asks for its window on the desktop, the first time it's shown. */
static bool open_window(tb_window *w)
{
    if (!w->gfx && !(w->gfx = calloc(1, sizeof(*w->gfx))))
        return false;
    struct tbg_window *g = w->gfx;
    if (g->open)
        return true;
    if (!g->number)
        g->number = next_number++;
    int rows, cols;
    tbw_surface(w, &rows, &cols);
    int err;
    if (w->flags & TBW_DESKTOP_LAYER)
        err = gs_window_new_desktop(&g->gw, box_name, g->number, (u32)cols * 8, (u32)rows * 16);
    else if (w->dialog && server_front && server_front != w && server_front->gfx &&
        server_front->gfx->open)
        err = gs_window_new_dialog(&g->gw, box_name, g->number, w->title, (u32)cols * 8,
                                   (u32)rows * 16, server_front->gfx->number);
    else
        err = gs_window_new(&g->gw, box_name, g->number, w->title, (u32)cols * 8, (u32)rows * 16,
                            w->dialog ? WS_PLACE_CENTRE : WS_PLACE_ANY, 0, 0);
    if (err != GS_OK)
        return false;
    g->open = true;
    strlcpy(g->title, w->title, sizeof(g->title));
    return true;
}

/* Draws one window's inside into its free picture and shows it. With
 * neither picture free yet, it waits: the WS_FREE that comes asks for
 * another paint. */
static void draw_calls(int rows, int cols, tb_window *w)
{
    tbx_set_size(rows, cols);
    if (w)
        tbw_paint_one(w);
    else {
        tbp->clear();
        tba_paint();
    }
}

static void paint(struct tbg_window *g, int rows, int cols, tb_window *w, bool front)
{
    /* First add up its drawing calls: if they're what's on the screen
     * already, there's nothing to draw. */
    tbp = &tbp_summing;
    tbgd_sum_start();
    draw_calls(rows, cols, w);
    tbp->cursor(front, 0);
    u64 sum = tbgd_sum();
    tbp = &tbp_graphics_drawing;
    /* The pictures fit the surface: after a resize, a new pair. */
    u32 need_w = (u32)cols * 8 * g->gw.scale, need_h = (u32)rows * 16 * g->gw.scale;
    if (need_w != g->gw.width || need_h != g->gw.height) {
        if (gs_window_resize(&g->gw, need_w, need_h) != GS_OK)
            return;                     /* no memory now: tried again at the next paint */
        g->drawn_ok = false;
    }
    if (g->drawn_ok && g->drawn == sum)
        return;
    int b = gs_window_back(&g->gw);
    if (b < 0)
        return;                         /* both busy: the WS_FREE that comes paints again */
    ink_canvas c;
    ink_canvas_init(&c, g->gw.pictures[b], (int)g->gw.width, (int)g->gw.height,
                    (int)g->gw.width, (int)g->gw.scale);
    tbgd_begin(&c, w && (w->flags & TBW_DESKTOP_LAYER));
    draw_calls(rows, cols, w);
    tbgd_end(front);
    if (gs_window_show(&g->gw, b, 0, 0, (i32)g->gw.width, (i32)g->gw.height) == GS_OK) {
        g->drawn = sum;
        g->drawn_ok = true;
    }
}

/* Its resizing rules, to the window server when they change: whole
 * cells, the room round the content as the base, its smallest and
 * largest content (tbw_limits). None for dialogs, floating windows and
 * TB_WINDOW_FIXED_SIZE. */
static void send_rules(tb_window *w)
{
    struct ws_size_rules r;
    memset(&r, 0, sizeof(r));
    if (tbw_resizable(w)) {
        int mr, mc, min_r, min_c, max_r, max_c;
        tbw_margins(w, &mr, &mc);
        tbw_limits(w, &min_r, &min_c, &max_r, &max_c);
        r.step_w = 8;
        r.step_h = 16;
        r.base_w = (u32)mc * 8;
        r.base_h = (u32)mr * 16;
        r.min_w = (u32)(mc + min_c) * 8;
        r.min_h = (u32)(mr + min_r) * 16;
        r.max_w = max_c ? (u32)(mc + max_c) * 8 : 0;
        r.max_h = max_r ? (u32)(mr + max_r) * 16 : 0;
        r.zoom_w = w->zoom_columns ? (u32)(mc + w->zoom_columns) * 8 : 0;
        r.zoom_h = w->zoom_rows ? (u32)(mr + w->zoom_rows) * 16 : 0;
    }
    struct tbg_window *g = w->gfx;
    r.kind = WINDOWSERVER_SIZE_RULES;
    r.window = g->number;
    if (memcmp(&r, &g->rules, sizeof(r)) == 0)
        return;
    if (gs_window_size_rules(&g->gw, &r) == GS_OK)
        g->rules = r;
    else
        tbx_invalidate();               /* the window server is busy: again soon */
}

/* The menus its bar shows, to the window server: libgs sends only what
 * changed. Every shortcut is given, reserved letters too: on the desktop
 * they use the system key. */
static void send_menus(tb_window *w)
{
    tb_menu *menus[WS_MENUS_MAX];
    int n = tbm_bar_menus(w, menus, WS_MENUS_MAX);
    gs_menus *b = n > 0 ? gs_menus_new() : NULL;
    for (int m = 0; b && m < n; m++) {
        gs_menus_add_menu(b, menus[m]->title);
        for (int i = 0; i < menus[m]->count; i++) {
            struct tbm_item *it = &menus[m]->items[i];
            u32 flags = it->separator ? WS_ITEM_SEPARATOR
                      : (it->flags & TB_ITEM_DISABLED ? WS_ITEM_DISABLED : 0) |
                        (it->flags & TB_ITEM_TICKED ? WS_ITEM_TICKED : 0);
            gs_menus_add_item(b, it->text ? it->text : "", it->shortcut, flags);
        }
    }
    if (gs_window_menus(&w->gfx->gw, b) == GS_ERR_BOX_FULL)
        tbx_invalidate();            /* the window server is busy: again soon */
}

void tbg_zoom(tb_window *w)
{
    if (w && w->gfx && w->gfx->open)
        gs_window_zoom(&w->gfx->gw);
}

void tbg_open_menus(void)
{
    tb_window *w = tb_front_window();
    if (w && w->gfx && w->gfx->open)
        gs_window_open_menus(&w->gfx->gw);
}

void tbg_paint_and_send(void)
{
    if (stopped)
        return;
    /* Windows no longer shown go from the desktop. */
    for (tb_window *w = tbw_first_made(); w; w = w->made_next)
        if (w->gfx && w->gfx->open && !w->shown)
            close_window(w->gfx);

    /* The rest, back to front, so ones appearing together stack in order. */
    tb_window *front = tb_front_window();
    for (tb_window *w = tbw_back(); w; w = w->next) {
        if (!w->shown || !open_window(w))
            continue;
        struct tbg_window *g = w->gfx;
        if (strcmp(g->title, w->title) != 0) {
            strlcpy(g->title, w->title, sizeof(g->title));
            gs_window_title(&g->gw, w->title);
        }
        /* The info bar and key bar are the frame's: sent as words. */
        if (strncmp(g->info, w->info, sizeof(g->info) - 1) != 0) {
            strlcpy(g->info, w->info, sizeof(g->info));
            gs_window_text(&g->gw, WS_INFO_BAR, w->info);
        }
        if (strncmp(g->keys, w->keys, sizeof(g->keys) - 1) != 0) {
            strlcpy(g->keys, w->keys, sizeof(g->keys));
            gs_window_text(&g->gw, WS_KEY_BAR, w->keys);
        }
        send_menus(w);
        send_rules(w);
        int rows, cols;
        tbw_surface(w, &rows, &cols);
        paint(w->gfx, rows, cols, w, w == front && !tba_up());
    }

    /* The program brought a window forward itself (tb_show_window): say so. */
    if (front && !(front->flags & TBW_DESKTOP_LAYER) && front != server_front &&
        front->gfx && front->gfx->open) {
        struct ws_window m;
        memset(&m, 0, sizeof(m));
        m.kind = WINDOWSERVER_FRONT;
        m.window = front->gfx->number;
        gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
        server_front = front;
    }

    /* The alert: its own window, over the front one. */
    if (tba_up()) {
        int rows, cols;
        tba_size(&rows, &cols);
        if (!alert_win.open) {
            u32 parent = front && front->gfx ? front->gfx->number : 0;
            if (gs_window_new_alert(&alert_win.gw, box_name, 0, (u32)cols * 8, (u32)rows * 16,
                                    parent) == GS_OK)
                alert_win.open = true;
        }
        if (alert_win.open)
            paint(&alert_win, rows, cols, NULL, true);
    } else if (alert_win.open) {
        close_window(&alert_win);
    }

}

/* ---- Keys ---- */

/* A key from the window server, as the GS_KEY_ values the text back end
 * gives (gs.h). Letters typed come as UTF-8 bytes, one key each, as they
 * do from a terminal. On the desktop, shortcuts use the system key, or
 * Ctrl-Alt where it can't be used; Ctrl alone still works, as in text. */
static void key_from(const struct ws_event *e)
{
    u32 m = e->mods;
    int bits = (m & GS_MOD_SHIFT ? GS_KEY_SHIFT : 0) | (m & GS_MOD_ALT ? GS_KEY_ALT : 0) |
               (m & GS_MOD_CTRL ? GS_KEY_CTRL : 0);
    int k = 0;
    switch (e->code) {
    case GS_USB_UP_ARROW:    k = GS_KEY_UP; break;
    case GS_USB_DOWN_ARROW:  k = GS_KEY_DOWN; break;
    case GS_USB_LEFT_ARROW:  k = GS_KEY_LEFT; break;
    case GS_USB_RIGHT_ARROW: k = GS_KEY_RIGHT; break;
    case 0x4a:               k = GS_KEY_HOME; break;
    case 0x4d:               k = GS_KEY_END; break;
    case 0x4b:               k = GS_KEY_PAGE_UP; break;
    case 0x4e:               k = GS_KEY_PAGE_DOWN; break;
    case 0x49:               k = GS_KEY_INSERT; break;
    case 0x4c:               k = GS_KEY_DELETE; break;
    case GS_USB_RETURN:
    case GS_USB_KEYPAD_ENTER: push_key(GS_KEY_RETURN); return;
    case GS_USB_ESCAPE:      push_key(GS_KEY_ESCAPE); return;
    case GS_USB_BACKSPACE:   push_key(GS_KEY_BACKSPACE); return;
    case GS_USB_TAB:         push_key(GS_KEY_TAB | (m & GS_MOD_SHIFT ? GS_KEY_SHIFT : 0)); return;
    }
    if (k) {
        push_key(k | bits);
        return;
    }
    bool command = (m & GS_MOD_SYSTEM) || ((m & GS_MOD_CTRL) && (m & GS_MOD_ALT));
    if (e->code == GS_USB_SPACE && (m & GS_MOD_CTRL)) {
        push_key(GS_KEY_CTRL_SPACE);
        return;
    }
    if (e->code >= 0x04 && e->code <= 0x1d && command) {
        push_key(TBX_COMMAND | ('A' + e->code - 0x04));   /* a shortcut on the desktop */
        return;
    }
    if (e->code >= 0x04 && e->code <= 0x1d && (m & GS_MOD_CTRL)) {
        push_key(e->code - 0x04 + 1);   /* a letter's control code: Ctrl-A is 1 */
        return;
    }
    if (m & GS_MOD_SYSTEM)
        return;                         /* other system-key presses: none yet */
    for (int i = 0; i < e->count; i++) {
        char b[4];
        int n = gs_utf8(e->chars[i], b);
        for (int j = 0; j < n; j++)
            push_key((u8)b[j]);
    }
}

/* ---- Waiting ---- */

static tb_window *window_numbered(u32 number)
{
    for (tb_window *w = tbw_first_made(); w; w = w->made_next)
        if (w->gfx && w->gfx->open && w->gfx->number == number)
            return w;
    return NULL;
}

static void collect(void)
{
    struct gs_message m;
    while (box >= 0 && gs_box_collect(box, &m, 0) >= 0) {
        u32 number;
        struct ws_event ev[WS_WINDOW_EVENTS_MAX];
        int n = gs_window_events(&m, &number, ev);
        for (int i = 0; i < n && news_count < NEWS; i++) {
            int at = (news_head + news_count) % NEWS;
            news[at].window = number;
            news[at].e = ev[i];
            news_count++;
        }
    }
}

/* One piece of the window server's news: true if it gave `in`. */
static bool take_news(struct tbx_input *in)
{
    u32 number = news[news_head].window;
    struct ws_event e = news[news_head].e;
    news_head = (news_head + 1) % NEWS;
    news_count--;

    bool is_alert = number == 0;
    tb_window *w = is_alert ? NULL : window_numbered(number);
    struct tbg_window *g = is_alert ? &alert_win : w ? w->gfx : NULL;
    if (!g || !g->open)
        return false;                   /* closed since */
    if (gs_window_note(&g->gw, &e)) {   /* a picture is free again */
        tbx_invalidate();
        return false;
    }
    switch (e.kind) {
    case WS_KEY:
        key_from(&e);
        return false;
    case WS_BUTTON_DOWN:
    case WS_FOCUS_CLICK:
        if (e.code != 1)
            return false;
        in->kind = e.kind == WS_FOCUS_CLICK ? TBX_FOCUS_CLICK : TBX_CLICK;
        in->window = w;
        in->row = e.y / (16 * (i32)g->gw.scale);
        in->col = e.x / (8 * (i32)g->gw.scale);
        return true;
    case WS_CLOSE:
        in->kind = TBX_CLOSE;
        in->window = w;
        return true;
    case WS_FRONT:
        if (!w)
            return false;
        tbw_cancel_click();
        server_front = w;
        if (w == tb_front_window())
            return false;
        tbw_to_front(w);
        in->kind = TBX_FRONT;
        in->window = w;
        return true;
    case WS_BACK:
        tbw_cancel_click();
        tbx_invalidate();               /* its text cursor goes */
        return false;
    case WS_RESIZED: {
        /* Its new size, in dots, less the room round the content, in
         * cells. The pictures follow at the next paint. */
        if (!w)
            return false;
        int mr, mc;
        tbw_margins(w, &mr, &mc);
        tbw_set_desktop_size(w, e.y / (16 * (i32)g->gw.scale) - mr, e.x / (8 * (i32)g->gw.scale) - mc);
        in->kind = TBX_RESIZE;
        in->window = w;
        return true;
    }
    case WS_MENU:
        /* From the description the window server has now? (Not one
         * replaced since, whose items may be numbered differently.) */
        if (!w || (u32)e.y != gs_window_menu_number(&g->gw))
            return false;
        in->kind = TBX_MENU;
        in->window = w;
        in->row = e.code;
        in->col = e.x;
        return true;
    case WS_REFUSED:
        stopped = true;                 /* no desktop for it: it can't show anything */
        in->kind = TBX_STOPPING;
        return true;
    }
    return false;
}

void tbg_wait(u64 wait, struct tbx_input *in)
{
    bool forever = wait == TB_FOREVER;
    u64 until = forever ? 0 : gs_uptime() + wait;
    for (;;) {
        if (stopped) {
            in->kind = TBX_STOPPING;
            return;
        }
        if (key_count) {
            in->kind = TBX_KEY;
            in->key = keys[key_head];
            key_head = (key_head + 1) % KEYS;
            key_count--;
            return;
        }
        if (news_count) {
            if (take_news(in))
                return;
            continue;
        }
        if (GS_QUIT_STATE(gs_quit(GS_QUIT_STATUS, 0)) == GS_QUIT_ASKED) {
            in->kind = TBX_QUIT;
            return;
        }
        collect();
        if (news_count)
            continue;
        /* A picture came free: paint before sleeping. */
        tbx_paint_and_send();
        u64 now = gs_uptime();
        if (!forever && now >= until) {
            in->kind = TBX_NOTHING;
            return;
        }
        if (!gs_bell_wait(GS_BELL(BELL_BOX) | GS_BELL(BELL_QUIT), forever ? GS_FOREVER : until - now)
            && !forever) {
            in->kind = TBX_NOTHING;
            return;
        }
    }
}
