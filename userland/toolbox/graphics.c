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
#include "settings.h"
#include <string.h>
#include <stdio.h>

#define BELL_BOX  0
#define BELL_QUIT 1

/* The window server's letterbox holds GS_BOX_HOLDS letters for every
 * program, so while it's busy drawing a post can be refused
 * (GS_ERR_BOX_FULL). Nothing else would ask for another paint then (a
 * picture never shown is never given back with WS_FREE), so a refused
 * post paints again after RETRY_MS, rather than waiting for the next key
 * or click. */
#define RETRY_MS  10
static bool ws_busy;                /* a post was refused this paint */

/* After a post to the window server: true if it went. If it was refused,
 * the next paint tries again, and soon if the box was only full. */
static bool sent(int err)
{
    if (err == GS_OK)
        return true;
    if (err == GS_ERR_BOX_FULL)
        ws_busy = true;
    tbx_invalidate();
    return false;
}

bool tbgd_open_fonts(void);
void tbgd_begin(ink_canvas *c, bool desktop_layer);
void tbgd_end(bool front);
extern const struct tbp_drawing tbp_summing;
void tbgd_sum_start(void);
u64  tbgd_sum(void);
void tbgd_badge(float x, float y, int count);

struct tbg_window {
    struct gs_window gw;
    u32  number;                    /* our number for it, given to the window server */
    bool open;                      /* asked for, and not closed */
    char title[WS_TITLE_MAX];       /* as the window server has it */
    char file[GS_PATH_MAX];         /* current file or folder identity for the switcher */
    char info[WS_TEXT_MAX];         /* the info bar's and key bar's words, as it has them */
    char keys[WS_TEXT_MAX];
    u64  drawn;                     /* what its drawing calls added up to, last drawn */
    bool drawn_ok;                  /* `drawn` is on the screen */
    struct ws_size_rules rules;     /* as the window server has them */
    u32  text_count;                /* where the pointer is an I-beam, as it has them */
    struct ws_text_area text_areas[WS_TEXT_AREAS_MAX];
    u32  strip_count;               /* its scroll strips, as it has them */
    struct ws_text_area strips[WS_TEXT_AREAS_MAX];
    int  gpu_pic[2];                /* a GPU painter's: its two pictures on the GPU (gpu.c) */
    bool ws_cpu;                    /* the window server said it draws with the CPU */
    /* tb_redraw_part: each picture drawn whole since the Toolbox's own
     * drawing (adding up to `content`) last changed, and its part that's
     * out of date since (dots: x0, y0, x1, y1). */
    bool full[2];
    int  stale[2][4];
    u64  content;
    u64  shown_at;                  /* when it last showed a picture (drop_spares) */
};

/* A picture shown: when, for drop_spares. */
static bool showed(struct tbg_window *g, int err)
{
    if (!sent(err))
        return false;
    g->shown_at = gs_uptime();
    return true;
}

struct tbx_pointer tbx_pointer;

/* ---- Text Size (tb_private.h) ---- */

float tbx_zoom = 1.0f;

/* The person's text size: normal, large or larger. */
void tbx_read_text_size(void)
{
    gs_settings *s = gs_settings_open(GS_SYSTEM_SETTINGS);
    char size[16];
    gs_settings_text(s, GS_SET_TEXT_SIZE, size, sizeof(size), "normal");
    gs_settings_close(s);
    tbx_zoom = strcasecmp(size, "larger") == 0 ? 1.5f : strcasecmp(size, "large") == 0 ? 1.25f : 1.0f;
}

float tb_window_dots(const tb_window *w)
{
    const struct tbg_window *g = w ? w->gfx : NULL;
    return g && g->gw.scale ? (float)g->gw.scale * tbx_zoom : 1.0f;
}

/* Dots from the window server as the Toolbox's own points. */
static i32 own(i32 dots, const struct tbg_window *g)
{
    return (i32)((float)dots / ((float)g->gw.scale * tbx_zoom));
}

/* The part of the canvas the painter is to draw (tb_painting_part). */
static int painting[4];
static tb_window *painting_window;
static bool in_painter;             /* a painter is drawing now (tbg_painting_window) */

/* The window whose painter is drawing now, CPU or GPU, or NULL. */
tb_window *tbg_painting_window(void)
{
    return in_painter ? painting_window : tbgpu_painting_window();
}

tb_window *tb_painting_part(int *x, int *y, int *width, int *height)
{
    *x = painting[0];
    *y = painting[1];
    *width = painting[2] - painting[0];
    *height = painting[3] - painting[1];
    return painting_window;
}

static int box = -1;
static char box_name[GS_BOX_NAME];
static u32 next_number = 1;         /* 0 is the alert */
static tb_window *server_front;     /* the one the window server says is in front */
static tb_window *asked_front;      /* one we asked to bring forward, not yet answered */
/* The next forward asking is the person's (a window shown again, files
 * handed over): it brings the window out of the switcher too. Only then:
 * a window reopened tucked at login must stay tucked. */
static bool bring_back;
static struct tbg_window alert_win;
static bool stopped;                /* refused, or the window server has gone */

/* Drag and drop: the left button held (so moves matter), the drag the
 * window server is asking about, the drop just given (open until the
 * next wait), and a copy of the files of a drag this program started. */
static bool held;
static u32 over_drag;
static struct gs_drop drop;
static bool drop_open;
static char **own_paths;
static u8 (*own_ids)[16];
static int own_count;

static void forget_own(void)
{
    for (int i = 0; i < own_count; i++)
        free(own_paths[i]);
    free(own_paths);
    free(own_ids);
    own_paths = NULL;
    own_ids = NULL;
    own_count = 0;
}

/* Files handed to this copy by `open` (step 5, bit 5): letters waiting,
 * oldest first, and how far through the first we are. */
#define HANDOVERS 8
static struct gs_handover handovers[HANDOVERS];
static int handover_head, handover_count, handover_at;

static void close_drop(void)
{
    if (drop_open)
        gs_drop_close(&drop);
    drop_open = false;
}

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

/* A terminal window's keys (TB_WINDOW_TERMINAL), as bytes: each is a
 * TBX_TYPED in the keys above, taken in the same order. */
static struct { tb_window *w; char b[16]; int n; } typed[KEYS];
static int typed_head, typed_count;
static char typed_now[16];

bool tbg_typed(const char **bytes, int *count, tb_window **w)
{
    if (!typed_count)
        return false;
    memcpy(typed_now, typed[typed_head].b, sizeof(typed_now));
    *bytes = typed_now;
    *count = typed[typed_head].n;
    *w = typed[typed_head].w;
    typed_head = (typed_head + 1) % KEYS;
    typed_count--;
    return true;
}

/* ---- Starting and ending ---- */

bool tbg_start(void)
{
    struct gs_screen_info screen;
    if (gs_display_size(&screen) != GS_OK || gs_app_box_name(box_name, NULL) != GS_OK)
        return false;
    tbx_read_text_size();
    tbx_read_theme();
    /* Named after the app, so a person has one copy of it (step 5, bit 5):
     * if the name is taken, this app is already running for them (two
     * launches raced), so it's given our files and tb_start says no. */
    int b = gs_box_open(box_name, GS_POST_SAME_USER);
    if (b == GS_ERR_EXISTS)
        gs_hand_over(box_name, gs_argc, gs_argv);
    if (b < 0)
        return false;
    box = b;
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
    tbgpu_window_gone(g->gpu_pic);
    if (g->open)
        gs_window_close(&g->gw);
    g->open = false;
    g->title[0] = g->info[0] = g->keys[0] = '\0';
    g->text_count = 0;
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
    close_drop();
    forget_own();
    held = false;
    gs_quit(GS_QUIT_BELL, -1);
    if (box >= 0)
        gs_box_close(box);
    box = -1;
    server_front = NULL;
    tbp = &tbp_text_drawing;
}

bool tbg_on_gpu(const tb_window *w)
{
    return w->gfx && !w->gfx->ws_cpu;
}

bool tbg_frame_free(const tb_window *w)
{
    return w->gfx && w->gfx->open && gs_window_back(&w->gfx->gw) >= 0;
}

void tbg_forget(tb_window *w)
{
    tbgpu_forget(w);
    if (w->gfx) {
        close_window(w->gfx);
        free(w->gfx);
        w->gfx = NULL;
    }
    if (server_front == w)
        server_front = NULL;
    if (asked_front == w)
        asked_front = NULL;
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
    int width, height;
    tbw_surface(w, &width, &height);
    u32 real_w = (u32)tbx_real(width), real_h = (u32)tbx_real(height);
    int err;
    if (w->flags & TBW_DESKTOP_LAYER)
        err = gs_window_new_desktop(&g->gw, box_name, g->number, real_w, real_h);
    else if (w->dialog && server_front && server_front != w && server_front->gfx &&
        server_front->gfx->open)
        err = gs_window_new_dialog(&g->gw, box_name, g->number, w->title, real_w, real_h,
                                   server_front->gfx->number);
    else if (w->keep && !w->dialog)
        err = gs_window_new_kept(&g->gw, box_name, g->number, w->title, real_w, real_h, w->keep);
    else
        err = gs_window_new(&g->gw, box_name, g->number, w->title, real_w, real_h,
                            w->dialog ? WS_PLACE_CENTRE : WS_PLACE_ANY, 0, 0);
    if (err != GS_OK)
        return false;
    g->open = true;
    if (tbgpu_wanted(w))            /* before the first show, so the window server borrows them */
        tbgpu_window_made(&g->gw, g->gpu_pic);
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

static void paint(struct tbg_window *g, int width, int height, tb_window *w, bool front)
{
    /* The cells drawing calls use: whole ones, covering it all. */
    int rows = (height + TBX_CELL_H - 1) / TBX_CELL_H, cols = (width + TBX_CELL_W - 1) / TBX_CELL_W;
    /* First add up its drawing calls: if they're what's on the screen
     * already, there's nothing to draw. */
    tbp = &tbp_summing;
    tbgd_sum_start();
    draw_calls(rows, cols, w);
    tbp->cursor(front, 0);
    u64 content = tbgd_sum();
    u64 sum = content + (w ? w->frame : 0);
    if (front && tbgd_blink_hidden())
        sum ^= 0x9e3779b97f4a7c15ull;   /* the cursor's flash changes the picture too */
    if (w && w->design && tbe_design_pick() && tbe_design_pick()->window == w)
        sum += 0x100000001b3ull * (u64)tbe_design_pick()->made;   /* Design's picked frame */
    tbp = &tbp_graphics_drawing;
    /* The pictures fit the surface: after a resize, a new pair. */
    u32 need_w = (u32)tbx_real(width) * g->gw.scale, need_h = (u32)tbx_real(height) * g->gw.scale;
    if (need_w != g->gw.width || need_h != g->gw.height) {
        if (gs_window_resize(&g->gw, need_w, need_h) != GS_OK)
            return;                     /* no memory now: tried again at the next paint */
        g->drawn_ok = false;
        g->full[0] = g->full[1] = false;
        if (g->gpu_pic[0] || g->gpu_pic[1]) {   /* the new pair's, before its first show */
            tbgpu_window_gone(g->gpu_pic);
            tbgpu_window_made(&g->gw, g->gpu_pic);
        }
    }
    if (g->drawn_ok && g->drawn == sum)
        return;
    /* A picture let go while it sat still (drop_spares): made again, and
     * drawn whole. */
    for (int k = 0; k < 2; k++)
        if (g->gw.shares[k] < 0 && k != g->gw.showing) {
            if (!sent(gs_window_new_picture(&g->gw, k)))
                return;                 /* tried again at the next paint */
            g->full[k] = false;
        }
    int b = gs_window_back(&g->gw);
    if (b < 0)
        return;                         /* both busy: the WS_FREE that comes paints again */
    if (w && g->gpu_pic[b] > 0 && !g->ws_cpu && tbgpu_wanted(w)) {
        /* Drawn by the GPU into its own picture (gpu.c): nothing to copy. */
        tbx_set_size(rows, cols);
        if (tbgpu_paint(w, &g->gw, g->gpu_pic[b]) &&
            showed(g, gs_window_show(&g->gw, b, 0, 0, (i32)g->gw.width, (i32)g->gw.height))) {
            g->drawn = sum;
            g->drawn_ok = true;
        }
        return;
    }
    ink_canvas c;
    ink_canvas_init(&c, g->gw.pictures[b], (int)g->gw.width, (int)g->gw.height,
                    (int)g->gw.width, (int)g->gw.scale);
    c.zoom = tbx_zoom;
    int pw = (int)g->gw.width, ph = (int)g->gw.height;
    if (w && w->paint && !w->whole && g->full[b] && content == g->content) {
        /* Only the painter's changed parts (tb_redraw_part), and this
         * picture's own out-of-date part, are drawn and shown. */
        int u[4] = { 0, 0, 0, 0 };
        tbx_rect_add(u, w->part[0], w->part[1], w->part[2], w->part[3]);
        tbx_rect_add(u, g->stale[b][0], g->stale[b][1], g->stale[b][2], g->stale[b][3]);
        if (u[0] < 0) u[0] = 0;
        if (u[1] < 0) u[1] = 0;
        if (u[2] > pw) u[2] = pw;
        if (u[3] > ph) u[3] = ph;
        if (u[2] > u[0] && u[3] > u[1]) {
            memcpy(painting, u, sizeof(painting));
            painting_window = w;
            /* A part that takes in the painter's whole cursor: it says
             * again if the cursor's still there (cursor.c), so one that's
             * gone, such as Beagle's when its address is left, stops
             * being drawn again as it blinks. */
            int *cb = w->cursor_box;
            if (cb[2] > cb[0] && u[0] <= (cb[0] > 0 ? cb[0] : 0) && u[1] <= (cb[1] > 0 ? cb[1] : 0) &&
                u[2] >= (cb[2] < pw ? cb[2] : pw) && u[3] >= (cb[3] < ph ? cb[3] : ph))
                memset(cb, 0, 4 * sizeof(*cb));
            in_painter = true;
            w->paint(&c);
            in_painter = false;
            if (!showed(g, gs_window_show(&g->gw, b, u[0], u[1], u[2] - u[0], u[3] - u[1])))
                return;
            tbx_rect_add(g->stale[1 - b], w->part[0], w->part[1], w->part[2], w->part[3]);
            memset(g->stale[b], 0, sizeof(g->stale[b]));
        }
        memset(w->part, 0, sizeof(w->part));
        g->drawn = sum;
        g->drawn_ok = true;
        return;
    }
    tbgd_begin(&c, w && (w->flags & TBW_DESKTOP_LAYER));
    draw_calls(rows, cols, w);
    tbgd_design(w);
    tbgd_end(front);
    painting[0] = painting[1] = 0;
    painting[2] = pw;
    painting[3] = ph;
    painting_window = w;
    if (w && w->paint) {
        memset(w->cursor_box, 0, sizeof(w->cursor_box));   /* drawn again if it's still there (cursor.c) */
        in_painter = true;
        w->paint(&c);
        in_painter = false;
    }
    if (showed(g, gs_window_show(&g->gw, b, 0, 0, (i32)g->gw.width, (i32)g->gw.height))) {
        g->drawn = sum;
        g->drawn_ok = true;
        /* Drawn whole. The other picture, if it was whole with the same
         * drawing calls, is only out of date (all of it, to the painter);
         * otherwise it's drawn whole next time too. */
        if (g->full[1 - b] && g->content == content) {
            memset(g->stale[1 - b], 0, sizeof(g->stale[1 - b]));
            tbx_rect_add(g->stale[1 - b], 0, 0, pw, ph);
        } else {
            g->full[1 - b] = false;
        }
        g->full[b] = true;
        g->content = content;
        memset(g->stale[b], 0, sizeof(g->stale[b]));
        if (w) {
            w->whole = false;
            memset(w->part, 0, sizeof(w->part));
        }
    }
}

/* Its resizing rules (tbw_size_rules), to the window server when they
 * change. */
static void send_rules(tb_window *w)
{
    struct ws_size_rules r;
    tbw_size_rules(w, &r);
    struct tbg_window *g = w->gfx;
    r.kind = WINDOWSERVER_SIZE_RULES;
    r.window = g->number;
    if (memcmp(&r, &g->rules, sizeof(r)) == 0)
        return;
    if (sent(gs_window_size_rules(&g->gw, &r)))
        g->rules = r;
}

/* Its text areas and fields, so the window server shows the I-beam over
 * them (windowserver.h, ws_text_areas). Where they are is known only
 * once painted, so this follows the paint. */
static void send_text_areas(tb_window *w)
{
    struct ws_text_area a[WS_TEXT_AREAS_MAX];
    u32 n = 0;
    /* A drop-down's list open over the window: none, so the arrow shows
     * over the list and over any field it covers (a click there only
     * shuts the list). */
    if (tbc_dropdown_window() == w)
        goto send;
    for (tb_control *c = w->controls; c && n < WS_TEXT_AREAS_MAX; c = c->next) {
        if (c->kind != TBC_TEXT || c->hidden || c->disabled || c->at_rows <= 0 || c->at_columns <= 0)
            continue;
        int cols = c->at_columns - tbc_field_button_cells(c);   /* not a combo's mark or the clear button */
        if (cols <= 0)
            continue;
        a[n++] = (struct ws_text_area){ (u16)tbx_real(c->ox + c->at_column * TBX_CELL_W),
                                        (u16)tbx_real(c->oy + c->at_row * TBX_CELL_H),
                                        (u16)(cols * TBX_CW), (u16)(c->at_rows * TBX_CH) };
    }
    /* A terminal window is text all over (GS/Term): the I-beam over the
     * whole of it, so its text can be picked with the mouse. */
    if ((w->flags & TB_WINDOW_TERMINAL) && n < WS_TEXT_AREAS_MAX)
        a[n++] = (struct ws_text_area){ 0, 0, 0xffff, 0xffff };
    n += (u32)tbw_label_areas(w, a + n, (int)(WS_TEXT_AREAS_MAX - n));   /* labels' words (pick.c) */
    for (int i = 0; i < w->text_spot_count && n < WS_TEXT_AREAS_MAX; i++) {   /* a painter's own */
        const int *t = w->text_spots[i];
        a[n++] = (struct ws_text_area){ (u16)tbx_real(t[0]), (u16)tbx_real(t[1]),
                                        (u16)tbx_real(t[2]), (u16)tbx_real(t[3]) };
    }
send:;
    struct tbg_window *g = w->gfx;
    if (n == g->text_count && memcmp(a, g->text_areas, n * sizeof(a[0])) == 0)
        return;
    if (sent(gs_window_text_areas(&g->gw, a, n))) {
        g->text_count = n;
        memcpy(g->text_areas, a, n * sizeof(a[0]));
    }
}

/* The alert's message, so the I-beam shows over it (pick.c). */
static void send_alert_areas(void)
{
    struct ws_text_area a[WS_TEXT_AREAS_MAX];
    struct tbk_line lines[TBK_LINES];
    const char *text;
    int count = tba_lines(&text, lines, TBK_LINES);
    u32 n = (u32)tbk_areas(text, lines, count, a, WS_TEXT_AREAS_MAX);
    if (n == alert_win.text_count && memcmp(a, alert_win.text_areas, n * sizeof(a[0])) == 0)
        return;
    if (sent(gs_window_text_areas(&alert_win.gw, a, n))) {
        alert_win.text_count = n;
        memcpy(alert_win.text_areas, a, n * sizeof(a[0]));
    }
}

/* Its scroll strips (pill.c), so the window server says when the pointer
 * comes over one. Like text areas, known only once painted. */
static void send_strips(tb_window *w)
{
    struct ws_text_area a[WS_TEXT_AREAS_MAX];
    u32 n = (u32)tbs_strips(w, a, WS_TEXT_AREAS_MAX);
    for (u32 i = 0; i < n; i++)          /* own points to real ones */
        a[i] = (struct ws_text_area){ (u16)tbx_real(a[i].x), (u16)tbx_real(a[i].y),
                                      (u16)tbx_real(a[i].w), (u16)tbx_real(a[i].h) };
    struct tbg_window *g = w->gfx;
    if (n == g->strip_count && memcmp(a, g->strips, n * sizeof(a[0])) == 0)
        return;
    if (sent(gs_window_scroll_strips(&g->gw, a, n))) {
        g->strip_count = n;
        memcpy(g->strips, a, n * sizeof(a[0]));
    }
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
    int err = gs_window_menus(&w->gfx->gw, b);
    if (err == GS_ERR_BOX_FULL)
        sent(err);                   /* the window server is busy: again soon */
}

void tbg_tuck(tb_window *w)
{
    if (w && w->gfx && w->gfx->open)
        gs_window_tuck(&w->gfx->gw);
}

void tbg_full_screen(tb_window *w, bool on)
{
    if (w && w->gfx && w->gfx->open && w->gfx->rules.kind)
        gs_window_full_screen(&w->gfx->gw, on);
    else if (w)
        w->full_want = on;               /* once it's open and its rules are sent */
}

bool tbg_host(tb_window *w, int task, int x, int y, int width, int height, bool design)
{
    if (!w || !w->gfx || !w->gfx->open)
        return false;
    return gs_window_host(&w->gfx->gw, task, x, y, width, height, design) == GS_OK;
}

bool tbg_host_hide(tb_window *w, int task)
{
    if (!w || !w->gfx || !w->gfx->open)
        return false;
    return gs_window_host_hide(&w->gfx->gw, task) == GS_OK;
}

static u32 context_number;          /* the right-click menu last sent */

bool tbg_context_menu(tb_window *w, const char *names, u32 disabled)
{
    if (!w && tba_up() && alert_win.open)   /* on an alert's message (pick.c) */
        return gs_window_context_menu(&alert_win.gw, names, disabled, ++context_number) == GS_OK;
    if (!w || !w->gfx || !w->gfx->open)
        return false;
    return gs_window_context_menu(&w->gfx->gw, names, disabled, ++context_number) == GS_OK;
}

void tbg_keep(tb_window *w, const char *key)
{
    if (w && w->gfx && w->gfx->open)
        gs_window_keep(&w->gfx->gw, key);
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
    ws_busy = false;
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
        const char *file = w->file ? w->file : "";
        if (strcmp(g->file, file) != 0 && sent(gs_window_file(&g->gw, file)))
            strlcpy(g->file, file, sizeof(g->file));
        /* Each noted as the window server's only once it has gone. */
        if (strcmp(g->title, w->title) != 0 && sent(gs_window_title(&g->gw, w->title)))
            strlcpy(g->title, w->title, sizeof(g->title));
        /* The info bar and key bar are the frame's: sent as words. */
        if (strncmp(g->info, w->info, sizeof(g->info) - 1) != 0 &&
            sent(gs_window_text(&g->gw, WS_INFO_BAR, w->info)))
            strlcpy(g->info, w->info, sizeof(g->info));
        if (strncmp(g->keys, w->keys, sizeof(g->keys) - 1) != 0 &&
            sent(gs_window_text(&g->gw, WS_KEY_BAR, w->keys)))
            strlcpy(g->keys, w->keys, sizeof(g->keys));
        send_menus(w);
        send_rules(w);
        if (w->full_want >= 0 && w->gfx->rules.kind) {   /* asked for before its rules were sent */
            gs_window_full_screen(&w->gfx->gw, w->full_want == 1);
            w->full_want = -1;
        }
        int width, height;
        tbw_surface(w, &width, &height);
        paint(w->gfx, width, height, w, w == front && !tba_up());
        send_text_areas(w);
        send_strips(w);
    }

    /* The program brought a window forward itself (tb_show_window): say so. */
    if (front && !(front->flags & TBW_DESKTOP_LAYER) && front != server_front &&
        front->gfx && front->gfx->open) {
        struct ws_window m;
        memset(&m, 0, sizeof(m));
        m.kind = bring_back ? WINDOWSERVER_BRING_BACK : WINDOWSERVER_FRONT;
        m.window = front->gfx->number;
        bring_back = false;
        gs_box_post(WINDOWSERVER_BOX, &m, sizeof(m));
        server_front = asked_front = front;
    }

    /* The alert: its own window, over the front one. */
    if (tba_up()) {
        int rows, cols;
        tba_size(&rows, &cols);
        if (!alert_win.open) {
            u32 parent = front && front->gfx ? front->gfx->number : 0;
            if (gs_window_new_alert(&alert_win.gw, box_name, 0, (u32)cols * TBX_CW, (u32)rows * TBX_CH,
                                    parent) == GS_OK)
                alert_win.open = true;
        }
        if (alert_win.open) {
            paint(&alert_win, cols * TBX_CELL_W, rows * TBX_CELL_H, NULL, true);
            send_alert_areas();
        }
    } else if (alert_win.open) {
        close_window(&alert_win);
    }

}

/* ---- Keys ---- */

/* A key from the window server, as the GS_KEY_ values the text back end
 * gives (gs.h). Letters typed come as UTF-8 bytes, one key each, as they
 * do from a terminal. On the desktop, shortcuts use the system key, or
 * Ctrl-Alt where it can't be used. Ctrl alone is the terminal's: it never
 * works the GUI here (TBX_PLAIN_CTRL). */
/* Keys held down, by USB number, for tb_key_held. */
static u32 keys_held[8];

bool tb_key_held(int usb)
{
    return usb >= 0 && usb < 256 && (keys_held[usb / 32] >> (usb % 32) & 1);
}

static void key_from(const struct ws_event *e, tb_window *w)
{
    u32 m = e->mods;
    if (w && w->design)
        return;                         /* frozen in Tinker Workshop's Design: keys don't reach it */
    bool command = (m & GS_MOD_SYSTEM) || ((m & GS_MOD_CTRL) && (m & GS_MOD_ALT));
    if (w && (w->flags & TB_WINDOW_TERMINAL) &&
        !(command && e->code >= 0x04 && e->code <= 0x1d)) {
        /* A terminal: every key but the system key's shortcuts, as bytes. */
        if (key_count == KEYS)
            return;
        int at = (typed_head + typed_count) % KEYS;
        typed[at].n = gs_key_terminal(e->code, m, e->chars, e->count, typed[at].b);
        if (typed[at].n <= 0 || (m & GS_MOD_SYSTEM))
            return;
        typed[at].w = w;
        typed_count++;
        push_key(TBX_TYPED);
        return;
    }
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
    if (e->code >= 0x04 && e->code <= 0x1d && command) {
        push_key(TBX_COMMAND | ('A' + e->code - 0x04));   /* a shortcut on the desktop */
        return;
    }
    /* Ctrl alone is the terminal's, never the GUI's: it doesn't open the
     * bar (the system key and Space does, in the window server) or work
     * shortcuts; the program gets its control code (Ctrl-A is 1). */
    if (e->code == GS_USB_SPACE && (m & GS_MOD_CTRL))
        return;
    if (e->code >= 0x04 && e->code <= 0x1d && (m & GS_MOD_CTRL)) {
        push_key(TBX_PLAIN_CTRL | (e->code - 0x04 + 1));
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
        struct gs_handover h;
        if (m.length == sizeof(h) && memcmp(m.data, &(u32){GS_HANDOVER_MAGIC}, 4) == 0) {
            memcpy(&h, m.data, sizeof(h));
            server_front = NULL;            /* come forward, whatever the app does with it */
            bring_back = true;              /* the person opened it again: out of the switcher too */
            tbx_invalidate();
            if (h.kind != GS_HANDOVER_FRONT && handover_count < HANDOVERS) {
                handovers[(handover_head + handover_count) % HANDOVERS] = h;
                handover_count++;
            }
            continue;
        }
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

int tbg_next_open(char path[GS_PATH_MAX])
{
    while (handover_count) {
        struct gs_handover *h = &handovers[handover_head];
        bool given = false;
        if (h->kind == GS_HANDOVER_WORDS) {
            /* The options, one at a time (question 116); handover_at is
             * how far through the words we are. */
            h->path[sizeof(h->path) - 1] = '\0';
            const char *word = h->path + handover_at;
            bool last = handover_at >= (int)sizeof(h->path) - 1 || !*word;
            if (!last) {
                strlcpy(path, word, GS_PATH_MAX);
                handover_at += (int)strlen(word) + 1;
            }
            if (last || handover_at >= (int)sizeof(h->path) - 1 || !h->path[handover_at]) {
                handover_head = (handover_head + 1) % HANDOVERS;
                handover_count--;
                handover_at = 0;
            }
            if (!last)
                return TB_EVENT_OPTION;
            continue;
        }
        if (h->kind == GS_HANDOVER_PATH) {
            h->path[sizeof(h->path) - 1] = '\0';
            strlcpy(path, h->path, GS_PATH_MAX);
            given = true;
            handover_at = 1;
        } else if (handover_at < (int)h->count && handover_at < GS_HANDOVER_MAX_IDS) {
            /* By id, so it's found wherever it went since (question 67). */
            int fd = gs_open_id(h->ids[handover_at++], GS_OPEN_READ);
            struct gs_file_info info;
            int err = fd < 0 ? fd : gs_info_open(fd, &info, path);
            if (fd >= 0)
                gs_close(fd);
            if (err == GS_OK) {
                given = true;
            } else {
                char m[200];
                snprintf(m, sizeof(m), "A file given to this program can't be opened: %s.",
                         gs_error_text(err));
                tb_alert(TB_NOTE, m, "OK");
            }
        }
        if (h->kind == GS_HANDOVER_PATH || handover_at >= (int)h->count ||
            handover_at >= GS_HANDOVER_MAX_IDS) {
            handover_head = (handover_head + 1) % HANDOVERS;
            handover_count--;
            handover_at = 0;
        }
        if (given)
            return TB_EVENT_OPEN;
    }
    return 0;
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
    if (e.kind == WS_DRAG_DONE) {       /* our drag has ended, wherever it came from */
        forget_own();
        in->kind = TBX_DRAG_DONE;
        in->how = e.x == WS_DRAG_COPY ? TB_DRAG_COPY : e.x == WS_DRAG_MOVE ? TB_DRAG_MOVE
                : e.x == WS_DRAG_OPEN ? TB_DRAG_OPEN : TB_DRAG_NO;
        return true;
    }
    if (!g || !g->open || !w) {
        if (e.kind == WS_DROP) {        /* a share given to a window since closed: let it go */
            struct gs_drop d;
            if (gs_drop_open(&e, &d) == GS_OK)
                gs_drop_close(&d);
        }
        if (!g || !g->open)
            return false;               /* closed since */
    }
    if (e.kind == WS_FREE)              /* and how the window server draws (WS_FREE_GPU) */
        g->ws_cpu = !(e.y & WS_FREE_GPU);
    if (gs_window_note(&g->gw, &e)) {   /* a picture is free again */
        tbx_invalidate();
        if (w && w->want_frames) {      /* tb_want_frames: back to tb_next_event for its next frame */
            w->frame_due = true;
            in->kind = TBX_NOTHING;
            return true;
        }
        return false;
    }
    switch (e.kind) {
    case WS_KEY:
        if (e.code < 256)
            keys_held[e.code / 32] |= 1u << (e.code % 32);
        key_from(&e, w);
        return false;
    case WS_KEY_UP:
        if (e.code < 256)
            keys_held[e.code / 32] &= ~(1u << (e.code % 32));
        return false;
    case WS_BUTTON_DOWN:
    case WS_FOCUS_CLICK:
        if (e.code != 1 && e.code != 2)
            return false;
        in->kind = e.code == 2 ? TBX_CONTEXT : e.kind == WS_FOCUS_CLICK ? TBX_FOCUS_CLICK : TBX_CLICK;
        in->window = w;
        in->row = e.y / (TBX_CH * (i32)g->gw.scale);
        in->col = e.x / (TBX_CW * (i32)g->gw.scale);
        in->x = own(e.x, g);
        in->y = own(e.y, g);
        in->mods = (int)e.mods;
        held = e.code == 1;                 /* an alert's too: picking its message */
        return true;
    case WS_BUTTON_UP:
        if (e.code != 1 || !held)
            return false;
        held = false;
        in->kind = TBX_LET_GO;
        in->window = w;
        in->x = own(e.x, g);                /* where it was let go */
        in->y = own(e.y, g);
        return true;
    case WS_POINTER:
        /* Where the pointer is, for buttons that light up under it. */
        tbx_pointer.on = e.code == 0;
        tbx_pointer.alert = is_alert;
        tbx_pointer.window = w;
        tbx_pointer.x = own(e.x, g);
        tbx_pointer.y = own(e.y, g);
        tbx_invalidate();
        return false;
    case WS_HOVER:
    case WS_SYSTEM_KEY:
        if (is_alert || !w)
            return false;
        in->kind = e.kind == WS_HOVER ? TBX_HOVER : TBX_SYSTEM_KEY;
        in->window = w;
        in->key = e.code;
        in->x = own(e.x, g);
        in->y = own(e.y, g);
        return true;
    case WS_WHEEL:
        if (is_alert || !w)
            return false;
        in->kind = TBX_WHEEL;
        in->window = w;
        in->row = e.y / (TBX_CH * (i32)g->gw.scale);
        in->col = e.x / (TBX_CW * (i32)g->gw.scale);
        in->x = own(e.x, g);
        in->y = own(e.y, g);
        in->wheel_x = (i32)e.chars[0];
        in->wheel_y = (i32)e.chars[1];
        if ((e.mods & GS_MOD_SHIFT) && !in->wheel_x) {   /* Shift and the wheel: across */
            in->wheel_x = in->wheel_y;
            in->wheel_y = 0;
        }
        return true;
    case WS_MOVED:
        if (!held)
            return false;
        in->kind = TBX_MOVED;
        in->window = w;
        in->x = own(e.x, g);
        in->y = own(e.y, g);
        return true;
    case WS_DRAG_OVER:
    case WS_DROP:
        if (!w)
            return false;               /* not over an alert: the window server says so */
        in->window = w;
        in->row = e.y / (TBX_CH * (i32)g->gw.scale);
        in->col = e.x / (TBX_CW * (i32)g->gw.scale);
        in->x = own(e.x, g);
        in->y = own(e.y, g);
        in->mods = (int)e.mods;
        if (e.kind == WS_DRAG_OVER) {
            over_drag = e.code;
            in->kind = TBX_DRAG_OVER;
            return true;
        }
        close_drop();
        if (gs_drop_open(&e, &drop) != GS_OK)
            return false;               /* a list that doesn't check out: nothing dropped */
        drop_open = true;
        in->kind = TBX_DROP;
        in->how = drop.how == WS_DRAG_COPY ? TB_DRAG_COPY : drop.how == WS_DRAG_OPEN ? TB_DRAG_OPEN
                : TB_DRAG_MOVE;
        return true;
    case WS_DRAG_LEFT:
        in->kind = TBX_DRAG_LEFT;
        in->window = w;
        return true;
    case WS_LOOK_CHANGED:
        /* Each of the app's windows hears it: the theme is read again
         * only if it's changed since (tbx_read_theme compares). */
        tbx_read_theme();
        tbcur_reread();                  /* the cursor's blink, too */
        tbx_invalidate();
        return false;
    case WS_CLOSE:
        in->kind = TBX_CLOSE;
        in->window = w;
        return true;
    case WS_INFO_CLICK:
        if (!w)
            return false;
        in->kind = TBX_INFO;
        in->window = w;
        in->row = e.code;
        return true;
    case WS_FRONT:
        if (!w)
            return false;
        tbw_cancel_click();
        w->background = false;
        server_front = w;
        if (e.code == WS_FRONT_ASKED) {
            asked_front = NULL;
        } else if (asked_front && asked_front != w) {
            /* The window server's own news, from before our asking came to
             * it (another program's window closing, say), come after we
             * asked (desktop-spec, question 116): don't follow it; ask
             * again, so ours stays in front. Once only, in case ours was
             * refused. */
            asked_front = NULL;
            tbx_invalidate();
            return false;
        }
        if (w == tb_front_window())
            return false;
        if (e.code == WS_FRONT_ASKED) {
            /* Our own asking, come back late: we've since put another in
             * front, so say that one again rather than follow this. */
            tbx_invalidate();
            return false;
        }
        tbw_to_front(w);
        in->kind = TBX_FRONT;
        in->window = w;
        return true;
    case WS_BACK:
        if (w) w->background = true;
        memset(keys_held, 0, sizeof keys_held);   /* its keys go to another window now */
        tbw_cancel_click();
        tbx_invalidate();               /* its text cursor goes */
        return false;
    case WS_HOSTED:
        if (w) {
            w->hosted = e.code != 0;
            w->design = e.code == 2;
            tbx_invalidate();               /* the picked control's frame comes or goes */
        }
        return false;
    case WS_FULL_SCREEN:
        if (w) {
            w->full_screen = e.code == 1;
            tbx_invalidate();               /* the Window menu's tick */
        }
        return false;
    case WS_RESIZED: {
        /* Its new size, in dots, as real points (tbw_set_desktop_size).
         * The pictures follow at the next paint. */
        if (!w)
            return false;
        tbw_set_desktop_size(w, e.x / (i32)g->gw.scale, e.y / (i32)g->gw.scale);
        in->kind = TBX_RESIZE;
        in->window = w;
        return true;
    }
    case WS_MENU:
        if (e.code == WS_CONTEXT_MENU) {    /* from the right-click menu last sent */
            if ((!w && !is_alert) || (u32)e.y != context_number)
                return false;
            in->kind = TBX_CONTEXT_CHOICE;
            in->window = w;
            in->col = e.x;
            return true;
        }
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

/* ---- Spare pictures (windowserver.h) ----
 * A window that's shown nothing new for SPARE_MS lets its other picture
 * go; paint makes it again before drawing. Not a GPU painter's, nor one
 * that wants frames: they draw all the time. TB_WINDOW_STILL's go after
 * STILL_MS. Returns how long until the next is due, or GS_FOREVER. */

#define SPARE_MS 5000
#define STILL_MS 1000

static u64 drop_spares(u64 now)
{
    u64 next = GS_FOREVER;
    for (tb_window *w = tbw_first_made(); w; w = w->made_next) {
        struct tbg_window *g = w->gfx;
        if (!g || !g->open || g->gpu_pic[0] > 0 || g->gpu_pic[1] > 0 || w->want_frames)
            continue;
        int k = 1 - g->gw.showing;
        if (g->gw.showing < 0 || g->gw.shares[k] < 0 || !g->gw.is_free[k])
            continue;                   /* nothing shown, let go already, or its WS_FREE to come */
        u64 after = (w->flags & TB_WINDOW_STILL) ? STILL_MS : SPARE_MS;
        if (now - g->shown_at >= after) {
            if (gs_window_drop_picture(&g->gw, k) == GS_OK)
                g->full[k] = false;
            continue;
        }
        u64 left = g->shown_at + after - now;
        if (left < next)
            next = left;
    }
    return next;
}

void tbg_wait(u64 wait, struct tbx_input *in)
{
    close_drop();                       /* good until the next event only */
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
        if (handover_count) {           /* files from `open`: tb_next_event hands them out */
            in->kind = TBX_NOTHING;
            return;
        }
        /* A picture came free: paint before sleeping. */
        tbx_paint_and_send();
        u64 now = gs_uptime();
        u64 spare = drop_spares(now);
        if (!forever && now >= until) {
            in->kind = TBX_NOTHING;
            return;
        }
        /* A post the window server refused: back soon to paint again. */
        u64 sleep = forever ? GS_FOREVER : until - now;
        bool retry = ws_busy && sleep > RETRY_MS;
        if (retry)
            sleep = RETRY_MS;
        bool spare_due = spare < sleep;  /* a still window's picture to let go */
        if (spare_due)
            sleep = spare;
        if (!gs_bell_wait(GS_BELL(BELL_BOX) | GS_BELL(BELL_QUIT), sleep) && !forever && !retry &&
            !spare_due) {
            in->kind = TBX_NOTHING;
            return;
        }
    }
}

/* ---- Drag and drop ---- */

/* The first column's words of a row. */
static void first_cell(const char *cells, char *out, usize max)
{
    usize n = 0;
    while (cells && cells[n] && cells[n] != '|' && n + 1 < max)
        n++;
    if (cells)
        memcpy(out, cells, n);
    out[n] = '\0';
}

static int cells_in(const char *s)
{
    int n = 0;
    while (*s)
        n += tbx_char_width(tbx_utf8_next(&s));
    return n;
}

/* The picture (question 60): the picked rows or tiles that show, where
 * they are in the window, picked-looking and faded, and a count when
 * there are several. It's held where the press was. Worked out in
 * points; each row and tile is drawn from where it shows in the window,
 * so it looks as it does there. */
#define DRAG_SHOWN 64                   /* rows or tiles drawn, at most */
#define FADE 0xb0                       /* how much shows, of 255 */
static int down_to(int v, int size)     /* to a whole cell, below or left */
{
    return v >= 0 ? v / size * size : -((size - 1 - v) / size) * size;
}

bool tbg_start_drag(tb_control *l, int px, int py, int count, const char *const *paths,
                    const u8 (*ids)[16])
{
    tb_window *w = l->window;
    struct tbg_window *g = w ? w->gfx : NULL;
    if (!g || !g->open || stopped || !g->gw.scale)
        return false;
    int s = (int)g->gw.scale;
    float ds = (float)s * tbx_zoom;          /* dots for one of the Toolbox's own points */
    struct shown { int n, x, y, w; } it[DRAG_SHOWN];   /* in points */
    int k = 0, tiles = tbc_grid_columns(l);
    char name[256];
    if (tiles && tbc_free_places(l)) {
        for (int n = 0; n < l->count && k < DRAG_SHOWN; n++)
            if (tbc_row_picked(l, n)) {
                int x, y;
                tbc_tile_at(l, n, &x, &y);
                it[k++] = (struct shown){ n, x, y, TBC_TILE_W };
            }
    } else if (tiles) {
        int lines = l->at_rows / TBC_TILE_ROWS;
        for (int dy = 0; dy < lines; dy++)
            for (int dx = 0; dx < tiles && k < DRAG_SHOWN; dx++) {
                int n = l->top + dy * tiles + dx;
                if (n < l->count && tbc_row_picked(l, n))
                    it[k++] = (struct shown){ n, l->ox + (l->at_column + dx * TBC_TILE_COLUMNS) * 8,
                                               l->oy + (l->at_row + dy * TBC_TILE_ROWS) * 16, TBC_TILE_W };
            }
    } else {
        int first = l->at_row + (l->headings ? 1 : 0);
        int rows = l->at_rows - (l->headings ? 1 : 0);
        for (int i = 0; i < rows && k < DRAG_SHOWN; i++) {
            int n = l->top + i;
            if (n >= l->count)
                break;
            if (!tbc_row_picked(l, n))
                continue;
            first_cell(l->items[n].text, name, sizeof(name));
            int cols = 1 + (l->icons ? 2 : 0) + cells_in(name) + 2;
            if (cols > l->at_columns)
                cols = l->at_columns;
            it[k++] = (struct shown){ n, l->ox + l->at_column * 8, l->oy + (first + i) * 16, cols * 8 };
        }
    }
    /* The count's badge: at the top right of the first row's pill or
     * tile's icon, or by the pointer if none show. */
    int bx = px + 8, by = py - 26;
    if (k && tiles) {
        bx = it[0].x + 62;
        by = it[0].y - 2;
    } else if (k) {
        bx = it[0].x + it[0].w - 16;
        by = it[0].y - 10;
    }
    bool badge = count > 1 || k == 0;
    /* What it covers: the rows and tiles, the press, and the badge. */
    int x0 = px, y0 = py, x1 = px + 8, y1 = py + 16;
    if (badge) {
        if (bx < x0) x0 = bx;
        if (by < y0) y0 = by;
        if (bx + 40 > x1) x1 = bx + 40;
        if (by + 20 > y1) y1 = by + 20;
    }
    for (int i = 0; i < k; i++) {
        int h = tiles ? TBC_TILE_H : 16;
        if (it[i].x < x0) x0 = it[i].x;
        if (it[i].y < y0) y0 = it[i].y;
        if (it[i].x + it[i].w > x1) x1 = it[i].x + it[i].w;
        if (it[i].y + h > y1) y1 = it[i].y + h;
    }
    x0 = down_to(x0, 8);
    y0 = down_to(y0, 16);
    x1 = -down_to(-x1, 8);
    y1 = -down_to(-y1, 16);
    int max = (int)((float)WS_DRAG_PICTURE_MAX / ds);
    if (y1 - y0 > max) {
        y0 = down_to(py - max / 2 > y0 ? py - max / 2 : y0, 16);
        y1 = y0 + max / 16 * 16;
    }
    if (x1 - x0 > max) {
        x0 = down_to(px - max / 2 > x0 ? px - max / 2 : x0, 8);
        x1 = x0 + max / 8 * 8;
    }
    u32 pw = (u32)((float)(x1 - x0) * ds + 0.5f), ph = (u32)((float)(y1 - y0) * ds + 0.5f);
    gs_drag *d = gs_drag_new(pw, ph, (i32)((float)(px - x0) * ds), (i32)((float)(py - y0) * ds));
    if (!d)
        return false;
    u32 *pic = gs_drag_picture(d);
    ink_canvas c;
    ink_canvas_init(&c, pic, (int)pw, (int)ph, (int)pw, s);
    c.zoom = tbx_zoom;
    const struct tbp_drawing *dr = &tbp_graphics_drawing;
    tbgd_begin(&c, false);
    for (int i = 0; i < k; i++) {
        const struct list_row *item = &l->items[it[i].n];
        first_cell(item->text, name, sizeof(name));
        int x = it[i].x - x0, y = it[i].y - y0;
        if (tiles) {
            dr->grid_item_at((float)x, (float)y, (float)it[i].w, name, item->icon, TBP_ROW_CHOSEN);
        } else {
            int cols = it[i].w / 8;
            dr->origin((float)x, (float)y);  /* the row's cells count from where it shows */
            dr->list_row(0, 0, cols, TBP_ROW_CHOSEN);
            int used = l->icons ? dr->list_icon(0, 1, item->icon, TBP_ROW_CHOSEN) : 0;
            dr->list_cell(0, 1 + used, cols - 2 - used, name, 0, TBP_ROW_CHOSEN);
            dr->origin(0, 0);
        }
    }
    for (u32 i = 0; i < pw * ph; i++) {  /* faded: premultiplied, so every part */
        u32 v = pic[i], out = 0;
        for (int shift = 0; shift < 32; shift += 8)
            out |= (((v >> shift) & 0xff) * FADE / 255) << shift;
        pic[i] = out;
    }
    if (badge)
        tbgd_badge((float)(bx - x0), (float)(by - y0), count);
    tbgd_end(false);

    /* The files, and a copy kept to answer tb_drag_file while it's over us. */
    forget_own();
    own_paths = calloc((usize)count, sizeof(*own_paths));
    own_ids = calloc((usize)count, sizeof(*own_ids));
    bool ok = own_paths && own_ids;
    for (int i = 0; ok && i < count; i++) {
        own_paths[i] = tbx_strdup(paths[i]);
        ok = own_paths[i] && gs_drag_add_file(d, paths[i], ids ? ids[i] : NULL) == GS_OK;
        if (ids)
            memcpy(own_ids[i], ids[i], 16);
        own_count = i + 1;
    }
    if (!ok) {
        gs_drag_free(d);
        forget_own();
        return false;
    }
    if (gs_window_drag(&g->gw, d) != GS_OK) {
        forget_own();
        return false;
    }
    return true;
}

void tbg_drag_answer(tb_window *w, int how)
{
    if (w && w->gfx && w->gfx->open)
        gs_window_drag_answer(&w->gfx->gw, over_drag,
                              how == TB_DRAG_COPY ? WS_DRAG_COPY : how == TB_DRAG_MOVE ? WS_DRAG_MOVE
                              : how == TB_DRAG_OPEN ? WS_DRAG_OPEN : WS_DRAG_NO);
}

int tbg_drop_count(void)
{
    return drop_open ? (int)drop.count : own_count;
}

const char *tbg_drop_file(int i, u8 id[16])
{
    if (i < 0)
        return NULL;
    if (drop_open)
        return gs_drop_file(&drop, (u32)i, id);
    if (i >= own_count)
        return NULL;
    if (id)
        memcpy(id, own_ids[i], 16);
    return own_paths[i];
}

void tb_set_text_spots(tb_window *w, const int (*spots)[4], int count)
{
    if (!w)
        return;
    if (count < 0)
        count = 0;
    if (count > 8)
        count = 8;
    if (count == w->text_spot_count && memcmp(w->text_spots, spots, (usize)count * sizeof(spots[0])) == 0)
        return;
    memcpy(w->text_spots, spots, (usize)count * sizeof(spots[0]));
    w->text_spot_count = count;
    if (w->gfx && w->gfx->open)
        send_text_areas(w);
}

/* tb_show_window on a window already on the desktop: the program showing
 * it again, as Scout does for a folder that's opened again. Asked for
 * even if it's already the front one, since it may be tucked away. */
void tbg_bring_back(tb_window *w)
{
    if (!w->gfx || !w->gfx->open)
        return;                         /* not made yet: it opens as it was */
    bring_back = true;
    if (server_front == w)
        server_front = NULL;
}
