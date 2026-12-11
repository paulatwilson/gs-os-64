/* Part of Beagle, the GS/OS 64 web browser: under the GNU General Public
 * License version 2 (NOTICES.md), as it is built on NetSurf.
 *
 * Beagle's window: a Toolbox window whose painter draws the page, with a
 * toolbar and scroll bar of Beagle's own (a painter's window has no
 * Toolbox controls). The address is typed into the toolbar's pill.
 *
 * Keys go to the page first (into a form's text box, say); those it
 * doesn't want scroll it. A click on a link follows it. */
#include "beagle.h"
#include "toolbox.h"
#include "gs.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <libwapcaplet/libwapcaplet.h>

#include "utils/nsurl.h"
#include "utils/messages.h"
#include "netsurf/window.h"
#include "netsurf/misc.h"
#include "netsurf/browser_window.h"
#include "netsurf/plotters.h"
#include "netsurf/keypress.h"
#include "netsurf/mouse.h"
#include "netsurf/types.h"
#include "desktop/browser_history.h"

#define BAR       12.0f      /* the scroll bar's width, in points */
#define LINE      40         /* an arrow key's scroll */

struct gui_window {
    struct browser_window *bw;
    tb_window *tb;
    int sx, sy;                  /* the page point at the window's top left */
    float width, height;         /* the page's part of the window, in points */
    float dots;                  /* dots per point, from the last paint */
    bool dragging_bar;           /* the scroll bar's thumb is held */
    bool pressed, dragged;       /* the page has the mouse button */
    int press_x, press_y;
};

static struct gui_window *only;     /* one window for now */
static int open_item, reload_item, back_item, forward_item, stop_item, quit_item;
static tb_menu *edit_menu;
static int cut_item, copy_item, paste_item, all_item;
static bool quitting;

bool beagle_quitting(void)
{
    return quitting;
}

/* ---- The toolbar ----
 *
 * A slim dark bar: round Back, Forward and Reload buttons, then the
 * address pill. Click the pill (or Cmd-L) to type an address. While a
 * page loads, Reload becomes Stop and a trail of paw prints walks along
 * the bottom of the pill: Beagle sniffing it out. Under the bar, the
 * Apple II's six colours as a hairline. */

#define TOP       46.0f      /* the toolbar's height, in points */
#define BTN_R     14.0f      /* a button's radius */
#define PILL_X    (16 + 3 * 34 + 8)
#define TEXT_SIZE 13.0f

#define C_BAR     INK_HEX(0x1c1d2b)
#define C_BTN     INK_HEX(0x2a2c3e)
#define C_ICON    INK_HEX(0xe7e5df)
#define C_DIM     INK_HEX(0x5c5e72)
#define C_PILL    INK_HEX(0x2a2c3e)
#define C_FOCUS   INK_HEX(0xf2a541)      /* beagle tan */
#define C_TEXT    INK_HEX(0xf1f0ed)
#define C_SOFT    INK_HEX(0x8f91a6)
#define C_SELECT  INK_HEX(0x5a4a2e)

enum { B_BACK, B_FORWARD, B_RELOAD, B_COUNT };

static char edit[1024];          /* the address being typed */
static int  edit_len, caret;
static int  anchor;              /* the other end of the pick: picked is between it and caret */
static bool editing;
static int caret_drawn = -1, len_drawn = -1;   /* where the cursor was last drawn: a move counts as typing */
static int  vis_from;            /* the first byte shown, as last painted */
static float pill_tx;            /* where the text starts, as last painted */
static bool pill_held;           /* a press in the pill is held: dragging picks */
static int  pill_unit;           /* 1 letters, 2 words, 3 all: what a drag keeps */
static int  pill_u0, pill_u1;
static u64  click_time;
static int  click_at, clicks;
static bool loading;
static int  anim_timer, anim_phase;
static ink_path *line_path, *shape_path;

static float button_x(int b)
{
    return 16 + BTN_R + b * 34;
}

static void stroke_line(ink_canvas *c, float w, ink_colour colour)
{
    ink_clear_path(shape_path);
    ink_stroke(shape_path, line_path, w, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
    ink_fill_path(c, shape_path, colour);
}

static void draw_button(ink_canvas *c, int b, bool enabled)
{
    float cx = button_x(b), cy = TOP / 2;
    ink_colour ic = enabled ? C_ICON : C_DIM;
    ink_circle(c, cx, cy, BTN_R, C_BTN);
    ink_clear_path(line_path);
    switch (b) {
    case B_BACK:
        ink_move_to(line_path, cx + 2, cy - 5);
        ink_line_to(line_path, cx - 3, cy);
        ink_line_to(line_path, cx + 2, cy + 5);
        stroke_line(c, 2.2f, ic);
        break;
    case B_FORWARD:
        ink_move_to(line_path, cx - 2, cy - 5);
        ink_line_to(line_path, cx + 3, cy);
        ink_line_to(line_path, cx - 2, cy + 5);
        stroke_line(c, 2.2f, ic);
        break;
    case B_RELOAD:
        if (loading) {                       /* Stop: a cross */
            ink_move_to(line_path, cx - 4, cy - 4);
            ink_line_to(line_path, cx + 4, cy + 4);
            ink_move_to(line_path, cx + 4, cy - 4);
            ink_line_to(line_path, cx - 4, cy + 4);
            stroke_line(c, 2.2f, ic);
        } else {                             /* Reload: a circling arrow */
            ink_arc(line_path, cx, cy, 5.5f, -1.2f, 4.2f);
            stroke_line(c, 2.0f, ic);
            float ax = cx + 5.5f * cosf(-1.2f), ay = cy + 5.5f * sinf(-1.2f);
            ink_clear_path(line_path);
            ink_move_to(line_path, ax - 4, ay - 2);
            ink_line_to(line_path, ax + 1, ay);
            ink_line_to(line_path, ax - 1, ay + 4.5f);
            stroke_line(c, 2.0f, ic);
        }
        break;
    }
}

/* A padlock, for a secure page. */
static void draw_lock(ink_canvas *c, float x, float cy, ink_colour colour)
{
    ink_round_rect(c, x, cy - 1, 9, 7, 1.5f, colour);
    ink_clear_path(line_path);
    ink_arc(line_path, x + 4.5f, cy - 1, 3, 3.14159f, 6.28318f);
    stroke_line(c, 1.6f, colour);
}

/* One paw print, centred on x, y. */
static void draw_paw(ink_canvas *c, float x, float y, float s, ink_colour colour)
{
    ink_circle(c, x, y + 1.2f * s, 1.6f * s, colour);
    ink_circle(c, x - 1.9f * s, y - 0.9f * s, 0.75f * s, colour);
    ink_circle(c, x,            y - 1.7f * s, 0.75f * s, colour);
    ink_circle(c, x + 1.9f * s, y - 0.9f * s, 0.75f * s, colour);
}

static float text_w(const char *s, int n)
{
    char tmp[1024];
    if (n > (int)sizeof tmp - 1)
        n = sizeof tmp - 1;
    memcpy(tmp, s, n);
    tmp[n] = 0;
    return ink_text_width(beagle_ui_font(), TEXT_SIZE, tmp);
}

/* What the pill shows when not typing: the host (and a lock for https). */
static const char *shown_host(struct gui_window *g, bool *secure, char *buf, int size)
{
    *secure = false;
    nsurl *now = g->bw ? browser_window_access_url(g->bw) : NULL;
    if (!now)
        return "Search or type an address";
    lwc_string *scheme = nsurl_get_component(now, NSURL_SCHEME);
    lwc_string *host = nsurl_get_component(now, NSURL_HOST);
    if (scheme) {
        *secure = strcmp(lwc_string_data(scheme), "https") == 0;
        lwc_string_unref(scheme);
    }
    if (host) {
        const char *h = lwc_string_data(host);
        if (strncmp(h, "www.", 4) == 0)
            h += 4;
        snprintf(buf, size, "%s", h);
        lwc_string_unref(host);
        return buf;
    }
    snprintf(buf, size, "%s", nsurl_access(now));
    return buf;
}

static void paint_bar(ink_canvas *c, struct gui_window *g, float w)
{
    if (!line_path) {
        line_path = ink_new_path();
        shape_path = ink_new_path();
    }
    ink_font *f = beagle_ui_font();
    ink_rect(c, 0, 0, w, TOP, C_BAR);

    /* The Apple II hairline along the bottom. */
    static const u32 stripe[6] = { 0x61bb46, 0xfdb827, 0xf5821f, 0xe03a3e, 0x963d97, 0x009ddc };
    for (int i = 0; i < 6; i++)
        ink_rect(c, w * i / 6, TOP - 2, w / 6 + 1, 2, INK_HEX(stripe[i]));

    draw_button(c, B_BACK, g->bw && browser_window_back_available(g->bw));
    draw_button(c, B_FORWARD, g->bw && browser_window_forward_available(g->bw));
    draw_button(c, B_RELOAD, g->bw != NULL);

    /* The pill. */
    float px = PILL_X, pw = w - PILL_X - 16, ph = 30, py = (TOP - 2 - ph) / 2;
    if (pw < 60)
        pw = 60;
    int spot[1][4] = { { (int)px, (int)py, (int)pw, (int)ph } };
    tb_set_text_spots(g->tb, spot, 1);   /* the I-beam over the pill */
    if (editing)
        ink_round_rect(c, px - 2, py - 2, pw + 4, ph + 4, ph / 2 + 2, C_FOCUS);
    ink_round_rect(c, px, py, pw, ph, ph / 2, C_PILL);

    float asc, desc, gap;
    ink_font_metrics(f, TEXT_SIZE, &asc, &desc, &gap);
    float base = py + ph / 2 + (asc - desc) / 2 - 1;
    float tx = px + 16, room = pw - 32;

    if (editing) {
        /* Scroll the text so the caret shows. */
        int from = 0;
        while (from < caret && text_w(edit + from, caret - from) > room)
            from++;
        int to = from;
        while (to < edit_len && text_w(edit + from, to + 1 - from) <= room)
            to++;
        char vis[1024];
        memcpy(vis, edit + from, to - from);
        vis[to - from] = 0;
        vis_from = from;
        pill_tx = tx;
        int a = anchor < caret ? anchor : caret, b = anchor < caret ? caret : anchor;
        if (a < from) a = from;
        if (b > to) b = to;
        if (b > a) {                         /* the picked part */
            float x0 = tx + text_w(edit + from, a - from), x1 = tx + text_w(edit + from, b - from);
            ink_round_rect(c, x0 - 1, py + 6, x1 - x0 + 2, ph - 12, 3, C_SELECT);
        }
        ink_text(c, f, TEXT_SIZE, tx, base, vis, C_TEXT);
        if (anchor == caret) {
            /* GS/OS's text cursor (toolbox-spec, "The text cursor"), over
             * the letter after the caret; the Toolbox redraws it as it
             * blinks. */
            if (caret != caret_drawn || edit_len != len_drawn) {
                caret_drawn = caret;
                len_drawn = edit_len;
                tb_cursor_typed();
            }
            float cx = tx + text_w(edit + from, caret - from);
            tb_draw_cursor(c, cx, base, f, TEXT_SIZE, C_TEXT);
        }
    } else {
        bool secure;
        char buf[300];
        const char *s = shown_host(g, &secure, buf, sizeof buf);
        bool placeholder = !g->bw || !browser_window_access_url(g->bw);
        if (secure) {
            draw_lock(c, tx, py + ph / 2 - 2, C_SOFT);
            tx += 15;
        }
        float sw = ink_text_width(f, TEXT_SIZE, s);
        float x = placeholder ? tx : px + (pw - sw) / 2;    /* the host, centred */
        if (x < tx)
            x = tx;
        ink_text(c, f, TEXT_SIZE, x, base, s, placeholder ? C_SOFT : C_TEXT);
    }

    /* Loading: paw prints walk along the pill's foot, left, right, left... */
    if (loading) {
        int steps = (int)((pw - 40) / 14);
        for (int i = 0; i < 4; i++) {
            int at = anim_phase - i;
            if (at < 0)
                continue;
            at %= steps;
            float x = px + 22 + at * 14;
            float y = py + ph - 5 + ((anim_phase - i) % 2 ? -2.5f : 0);
            u32 fade[4] = { 0xf2a541, 0xb37d3a, 0x7a5834, 0x4a3a30 };
            draw_paw(c, x, y, 1.1f, INK_HEX(fade[i]));
        }
    }
}

static void redraw_bar(struct gui_window *g)
{
    tb_redraw_part(g->tb, 0, 0, (int)((g->width + BAR) * g->dots + 1), (int)(TOP * g->dots + 1));
}

static void set_loading(struct gui_window *g, bool on)
{
    if (on == loading)
        return;
    loading = on;
    if (on) {
        anim_phase = 0;
        anim_timer = tb_set_timer(140, true);
    } else if (anim_timer) {
        tb_stop_timer(anim_timer);
        anim_timer = 0;
    }
    redraw_bar(g);
}

static void start_editing(struct gui_window *g)
{
    nsurl *now = g->bw ? browser_window_access_url(g->bw) : NULL;
    snprintf(edit, sizeof edit, "%s", now ? nsurl_access(now) : "");
    edit_len = caret = (int)strlen(edit);
    anchor = 0;                          /* all of it picked, ready to type over */
    editing = true;
    redraw_bar(g);
}

static void stop_editing(struct gui_window *g)
{
    if (!editing)
        return;
    editing = false;
    redraw_bar(g);
}

/* ---- Editing the address: picking, Cut, Copy, Paste ----
 * As in any text box: Shift with the arrows, Home and End picks; a click
 * places the caret, a drag picks, a double click picks a word, a triple
 * click all of it, Shift-click stretches; the Edit menu and a right click
 * have Cut, Copy, Paste and Select All. */

static int pick_from(void) { return anchor < caret ? anchor : caret; }
static int pick_to(void)   { return anchor < caret ? caret : anchor; }

static int prev_char(int p)
{
    if (p > 0)
        p--;
    while (p > 0 && ((u8)edit[p] & 0xc0) == 0x80)
        p--;
    return p;
}

static int next_char(int p)
{
    if (p < edit_len)
        p++;
    while (p < edit_len && ((u8)edit[p] & 0xc0) == 0x80)
        p++;
    return p;
}

static void delete_picked(void)
{
    int a = pick_from(), b = pick_to();
    memmove(edit + a, edit + b, edit_len - b + 1);
    edit_len -= b - a;
    caret = anchor = a;
}

static void insert_text(const char *t, int n)
{
    delete_picked();
    int room = (int)sizeof edit - 1 - edit_len, k = 0;
    char clean[1024];
    for (int i = 0; i < n && k < room && k < (int)sizeof clean; i++)
        if ((u8)t[i] >= 32 && t[i] != 127)  /* new lines and tabs left out */
            clean[k++] = t[i];
    memmove(edit + caret + k, edit + caret, edit_len - caret + 1);
    memcpy(edit + caret, clean, k);
    edit_len += k;
    caret = anchor = caret + k;
}

static void copy_picked(void)
{
    int a = pick_from(), b = pick_to();
    if (b <= a)
        return;
    struct gs_scrap_kind k = { "TXT", edit + a, (u64)(b - a) };
    gs_scrap_put(&k, 1);
}

static void paste(void)
{
    struct gs_scrap sc;
    if (gs_scrap_get("TXT", &sc) != GS_OK)
        return;
    insert_text((const char *)sc.data, (int)sc.length);
    gs_scrap_done(&sc);
}

static bool can_paste(void)
{
    struct gs_scrap sc;
    if (gs_scrap_get("TXT", &sc) != GS_OK)
        return false;
    gs_scrap_done(&sc);
    return true;
}

/* Cut, Copy, Paste or Select All (0 to 3), from the Edit menu or a right click. */
static void edit_command(struct gui_window *g, int which)
{
    if (!editing)
        return;                          /* the page has no copying yet */
    switch (which) {
    case 0: copy_picked(); delete_picked(); break;
    case 1: copy_picked(); break;
    case 2: paste(); break;
    case 3: anchor = 0; caret = edit_len; break;
    }
    redraw_bar(g);
}

/* A key while typing an address. */
static void edit_key(struct gui_window *g, int key)
{
    int base = GS_KEY_BASE(key);
    bool shift = key & GS_KEY_SHIFT;
    if (base == GS_KEY_RETURN) {
        stop_editing(g);
        if (edit_len)
            beagle_open_url(edit);
        return;
    }
    if (base == GS_KEY_ESCAPE) {
        stop_editing(g);
        return;
    }
    bool picked = anchor != caret;
    switch (base) {
    case GS_KEY_LEFT:
        caret = picked && !shift ? pick_from() : prev_char(caret);
        break;
    case GS_KEY_RIGHT:
        caret = picked && !shift ? pick_to() : next_char(caret);
        break;
    case GS_KEY_HOME: caret = 0; break;
    case GS_KEY_END:  caret = edit_len; break;
    case GS_KEY_BACKSPACE:
        if (!picked)
            anchor = prev_char(caret);
        delete_picked();
        redraw_bar(g);
        return;
    case GS_KEY_DELETE:
        if (!picked)
            anchor = next_char(caret);
        delete_picked();
        redraw_bar(g);
        return;
    default:
        if (base >= 32 && base < 0x100 && !(key & GS_KEY_CTRL)) {
            char ch = (char)base;
            insert_text(&ch, 1);
        }
        redraw_bar(g);
        return;
    }
    if (!shift)
        anchor = caret;                  /* moving: nothing picked */
    redraw_bar(g);
}

/* The byte nearest x (points) in the pill, as last painted. */
static int pill_pos(int x)
{
    float dx = x - pill_tx;
    int p = vis_from;
    float last = 0;
    while (p < edit_len) {
        int q = next_char(p);
        float w = text_w(edit + vis_from, q - vis_from);
        if (dx < (last + w) / 2)
            return p;
        p = q;
        last = w;
    }
    return p;
}

static int kind_of(char c)
{
    if (c == ' ')
        return 0;
    if (strchr("/:.?&=#@", c))           /* an address's parts: a word stops at them */
        return 2;
    return 1;
}

/* The word (unit 2) or all (3) around byte p. */
static void unit_at(int p, int unit, int *a, int *b)
{
    if (unit >= 3 || edit_len == 0) {
        *a = 0;
        *b = edit_len;
        return;
    }
    if (p >= edit_len)
        p = edit_len - 1;
    int k = kind_of(edit[p]);
    *a = p;
    *b = p + 1;
    if (k != 2) {
        while (*a > 0 && kind_of(edit[*a - 1]) == k)
            (*a)--;
        while (*b < edit_len && kind_of(edit[*b]) == k)
            (*b)++;
    }
}

/* A press in the pill, a move while held, or letting go. */
static void pill_mouse(struct gui_window *g, const tb_event *e)
{
    if (e->how == TB_MOUSE_DOWN && !editing) {
        start_editing(g);                /* the first click picks it all, as in any browser */
        pill_held = false;
        clicks = 0;
        return;
    }
    int p = pill_pos(e->x);
    if (e->how == TB_MOUSE_DOWN) {
        pill_held = true;
        if (e->key & 1) {                /* Shift-click: stretch the pick */
            pill_unit = 1;
            pill_u0 = pill_u1 = anchor;
            caret = p;
            redraw_bar(g);
            return;
        }
        u64 now = gs_uptime();
        bool again = clicks > 0 && now - click_time <= 500 && abs(p - click_at) <= 1;
        clicks = again && clicks < 3 ? clicks + 1 : 1;
        click_time = now;
        click_at = p;
        pill_unit = clicks;
        if (clicks == 1) {
            pill_u0 = pill_u1 = p;
        } else {
            int under = pill_pos(e->x - 3);
            unit_at(under < p ? under : p, clicks, &pill_u0, &pill_u1);
        }
        anchor = pill_u0;
        caret = pill_u1;
        redraw_bar(g);
        return;
    }
    if (!pill_held)
        return;
    if (pill_unit <= 1) {
        anchor = pill_u0;
        caret = p;
    } else {
        int a, b;
        unit_at(p, pill_unit, &a, &b);
        if (a >= pill_u0) {
            anchor = pill_u0;
            caret = b > pill_u1 ? b : pill_u1;
        } else {
            anchor = pill_u1;
            caret = a;
        }
    }
    if (e->how == TB_MOUSE_UP)
        pill_held = false;
    redraw_bar(g);
}

static bool in_pill(int x, int y)
{
    return x >= PILL_X && y < TOP;
}

/* A click in the toolbar. */
static void bar_click(struct gui_window *g, int x, int y)
{
    for (int b = 0; b < B_COUNT; b++) {
        float dx = x - button_x(b), dy = y - TOP / 2;
        if (dx * dx + dy * dy > (BTN_R + 2) * (BTN_R + 2))
            continue;
        stop_editing(g);
        if (!g->bw)
            return;
        if (b == B_BACK && browser_window_back_available(g->bw))
            browser_window_history_back(g->bw, false);
        else if (b == B_FORWARD && browser_window_forward_available(g->bw))
            browser_window_history_forward(g->bw, false);
        else if (b == B_RELOAD) {
            if (loading)
                browser_window_stop(g->bw);
            else
                browser_window_reload(g->bw, false);
        }
        return;
    }
    if (x < PILL_X)
        stop_editing(g);
}

/* ---- Sizes and scrolling ---- */

static void page_size(struct gui_window *g, int *w, int *h)
{
    *w = 0;
    *h = 0;
    if (g->bw)
        browser_window_get_extents(g->bw, true, w, h);
}

static void clamp_scroll(struct gui_window *g)
{
    int w, h;
    page_size(g, &w, &h);
    int max_x = w - (int)g->width, max_y = h - (int)g->height;
    if (g->sx > max_x) g->sx = max_x;
    if (g->sy > max_y) g->sy = max_y;
    if (g->sx < 0) g->sx = 0;
    if (g->sy < 0) g->sy = 0;
}

static void scroll_to(struct gui_window *g, int x, int y)
{
    int ox = g->sx, oy = g->sy;
    g->sx = x;
    g->sy = y;
    clamp_scroll(g);
    if (g->sx != ox || g->sy != oy)
        tb_redraw_window(g->tb);
}

/* The scroll bar's thumb, in window points: top and height. */
static void thumb(struct gui_window *g, float *top, float *size)
{
    int w, h;
    page_size(g, &w, &h);
    if (h <= g->height || h <= 0) {
        *top = 0;
        *size = g->height;
        return;
    }
    *size = g->height * g->height / h;
    if (*size < 24)
        *size = 24;
    *top = (g->height - *size) * g->sy / (h - g->height);
}

/* ---- Painting ---- */

static void paint(ink_canvas *c)
{
    struct gui_window *g = only;
    if (!g)
        return;
    float w = ink_width(c), h = ink_height(c);
    g->dots = ink_dots(c);
    if (w - BAR != g->width || h - TOP != g->height) {
        g->width = w - BAR;
        g->height = h - TOP;
        if (g->bw)
            browser_window_schedule_reformat(g->bw);
    }

    /* The part being drawn, in points. */
    int px, py, pw, ph;
    tb_painting_part(&px, &py, &pw, &ph);
    struct rect clip = {
        .x0 = (int)(px / g->dots), .y0 = (int)(py / g->dots) < (int)TOP ? (int)TOP : (int)(py / g->dots),
        .x1 = (int)((px + pw) / g->dots + 1), .y1 = (int)((py + ph) / g->dots + 1),
    };
    if (clip.x1 > (int)g->width)
        clip.x1 = (int)g->width;

    beagle_plot_begin(c);
    struct redraw_context ctx = {
        .interactive = true,
        .background_images = true,
        .plot = &beagle_plotters,
    };
    if (clip.x1 > clip.x0 && clip.y1 > clip.y0) {
        if (!g->bw || !browser_window_redraw_ready(g->bw) ||
            !browser_window_redraw(g->bw, -g->sx, (int)TOP - g->sy, &clip, &ctx))
            ink_rect(c, clip.x0, clip.y0, clip.x1 - clip.x0, clip.y1 - clip.y0, INK_HEX(0xffffff));
    }
    beagle_plot_end();

    /* The scroll bar: a slim rounded thumb on a light track. */
    float top, size;
    thumb(g, &top, &size);
    ink_rect(c, g->width, TOP, BAR, h - TOP, INK_HEX(0xf4f4f7));
    ink_round_rect(c, g->width + 3, TOP + top + 3, BAR - 6, size - 6, (BAR - 6) / 2, INK_HEX(0xb4b6c4));

    if (py < (int)(TOP * g->dots) + 1)
        paint_bar(c, g, w);
}

/* ---- NetSurf's window calls ---- */

static struct gui_window *create(struct browser_window *bw, struct gui_window *existing,
                                 gui_window_create_flags flags)
{
    (void)existing;
    (void)flags;
    if (only) {
        /* One window for now: a page that asks for another opens here. */
        return NULL;
    }
    struct gui_window *g = calloc(1, sizeof *g);
    if (!g)
        return NULL;
    g->bw = bw;
    g->tb = tb_new_window("Beagle", 30, 90, TB_WINDOW_CLOSE);
    if (!g->tb) {
        free(g);
        return NULL;
    }
    g->width = 800 - BAR;
    g->height = 600;
    g->dots = 1;
    tb_menu *file = tb_new_menu("File");
    open_item = tb_add_item(file, "Open Location...", 'L', 0);
    reload_item = tb_add_item(file, "Reload", 'R', 0);
    stop_item = tb_add_item(file, "Stop", 0, 0);
    quit_item = tb_add_item(file, "Quit", 'Q', 0);
    tb_menu *go = tb_new_menu("Go");
    back_item = tb_add_item(go, "Back", '[', 0);
    forward_item = tb_add_item(go, "Forward", ']', 0);
    edit_menu = tb_new_menu("Edit");       /* the address's (the page's has no copying yet) */
    cut_item = tb_add_item(edit_menu, "Cut", 'X', 0);
    copy_item = tb_add_item(edit_menu, "Copy", 'C', 0);
    paste_item = tb_add_item(edit_menu, "Paste", 'V', 0);
    tb_add_separator(edit_menu);
    all_item = tb_add_item(edit_menu, "Select All", 'A', 0);
    tb_menu *menus[3] = { file, edit_menu, go };
    tb_set_menu_bar(g->tb, menus, 3);
    tb_set_painter(g->tb, paint);
    only = g;
    return g;
}

static void destroy(struct gui_window *g)
{
    if (g == only)
        only = NULL;
    tb_dispose_window(g->tb);
    free(g);
}

static nserror invalidate(struct gui_window *g, const struct rect *r)
{
    if (!r || g->dots <= 0) {
        tb_redraw_window(g->tb);
        return NSERROR_OK;
    }
    int x0 = (int)((r->x0 - g->sx) * g->dots), y0 = (int)((r->y0 - g->sy + TOP) * g->dots);
    int x1 = (int)((r->x1 - g->sx) * g->dots + 1), y1 = (int)((r->y1 - g->sy + TOP) * g->dots + 1);
    if (y0 < (int)(TOP * g->dots))
        y0 = (int)(TOP * g->dots);
    if (x1 > x0 && y1 > y0)
        tb_redraw_part(g->tb, x0, y0, x1 - x0, y1 - y0);
    return NSERROR_OK;
}

static bool get_scroll(struct gui_window *g, int *sx, int *sy)
{
    *sx = g->sx;
    *sy = g->sy;
    return true;
}

static nserror set_scroll(struct gui_window *g, const struct rect *r)
{
    scroll_to(g, r->x0, r->y0);
    return NSERROR_OK;
}

static nserror get_dimensions(struct gui_window *g, int *width, int *height)
{
    *width = (int)g->width;
    *height = (int)g->height;
    return NSERROR_OK;
}

static nserror event(struct gui_window *g, enum gui_window_event ev)
{
    switch (ev) {
    case GW_EVENT_UPDATE_EXTENT:
        clamp_scroll(g);
        tb_redraw_window(g->tb);
        break;
    case GW_EVENT_NEW_CONTENT:
        g->sx = 0;
        g->sy = 0;
        tb_redraw_window(g->tb);
        break;
    case GW_EVENT_START_THROBBER:
        set_loading(g, true);
        break;
    case GW_EVENT_STOP_THROBBER:
        set_loading(g, false);
        tb_set_info(g->tb, "");
        break;
    default:
        break;
    }
    return NSERROR_OK;
}

static void set_title(struct gui_window *g, const char *title)
{
    tb_set_title(g->tb, title && *title ? title : "Beagle");
}

static nserror set_url(struct gui_window *g, struct nsurl *url)
{
    (void)url;
    if (!editing)
        redraw_bar(g);
    return NSERROR_OK;
}

static void set_status(struct gui_window *g, const char *text)
{
    tb_set_info(g->tb, text ? text : "");
}

static void set_pointer(struct gui_window *g, enum gui_pointer_shape shape)
{
    (void)g;
    (void)shape;
}

static void place_caret(struct gui_window *g, int x, int y, int height, const struct rect *clip)
{
    (void)clip;
    struct rect r = { x, y, x + 2, y + height };
    invalidate(g, &r);
}

struct gui_window_table beagle_window_table = {
    .create = create,
    .destroy = destroy,
    .invalidate = invalidate,
    .get_scroll = get_scroll,
    .set_scroll = set_scroll,
    .get_dimensions = get_dimensions,
    .event = event,
    .set_title = set_title,
    .set_url = set_url,
    .set_status = set_status,
    .set_pointer = set_pointer,
    .place_caret = place_caret,
};

/* ---- NetSurf's other calls ---- */

static void quit(void)
{
    quitting = true;
}

struct gui_misc_table beagle_misc_table = {
    .schedule = beagle_schedule,
    .quit = quit,
};

/* ---- Events ---- */

void beagle_open_url(const char *text)
{
    nsurl *url;
    if (!only || !only->bw)
        return;
    if (nsurl_create(text, &url) != NSERROR_OK) {
        /* No scheme: try it as a web address. */
        char with[1100];
        snprintf(with, sizeof with, "https://%s", text);
        if (nsurl_create(with, &url) != NSERROR_OK) {
            tb_set_info(only->tb, "That isn't a web address.");
            return;
        }
    }
    browser_window_navigate(only->bw, url, NULL, BW_NAVIGATE_HISTORY, NULL, NULL, NULL);
    nsurl_unref(url);
}

static void open_location(struct gui_window *g)
{
    start_editing(g);
}

/* A key for the page, as NetSurf names it; 0 for none. */
static uint32_t ns_key(int key)
{
    int base = GS_KEY_BASE(key);
    bool ctrl = key & GS_KEY_CTRL;
    switch (base) {
    case GS_KEY_LEFT:      return ctrl ? NS_KEY_WORD_LEFT : NS_KEY_LEFT;
    case GS_KEY_RIGHT:     return ctrl ? NS_KEY_WORD_RIGHT : NS_KEY_RIGHT;
    case GS_KEY_UP:        return NS_KEY_UP;
    case GS_KEY_DOWN:      return NS_KEY_DOWN;
    case GS_KEY_HOME:      return ctrl ? NS_KEY_TEXT_START : NS_KEY_LINE_START;
    case GS_KEY_END:       return ctrl ? NS_KEY_TEXT_END : NS_KEY_LINE_END;
    case GS_KEY_PAGE_UP:   return NS_KEY_PAGE_UP;
    case GS_KEY_PAGE_DOWN: return NS_KEY_PAGE_DOWN;
    case GS_KEY_DELETE:    return NS_KEY_DELETE_RIGHT;
    case GS_KEY_BACKSPACE: return NS_KEY_DELETE_LEFT;
    case GS_KEY_TAB:       return (key & GS_KEY_SHIFT) ? NS_KEY_SHIFT_TAB : NS_KEY_TAB;
    case GS_KEY_RETURN:    return NS_KEY_CR;
    case GS_KEY_ESCAPE:    return NS_KEY_ESCAPE;
    }
    if (ctrl || base >= 0x100)
        return 0;
    return (uint32_t)base;            /* a character */
}

/* Keys the page didn't use: scrolling. */
static void scroll_key(struct gui_window *g, int key)
{
    int page = (int)g->height - LINE;
    switch (GS_KEY_BASE(key)) {
    case GS_KEY_UP:        scroll_to(g, g->sx, g->sy - LINE); break;
    case GS_KEY_DOWN:      scroll_to(g, g->sx, g->sy + LINE); break;
    case GS_KEY_LEFT:      scroll_to(g, g->sx - LINE, g->sy); break;
    case GS_KEY_RIGHT:     scroll_to(g, g->sx + LINE, g->sy); break;
    case GS_KEY_PAGE_UP:   scroll_to(g, g->sx, g->sy - page); break;
    case ' ':
        scroll_to(g, g->sx, g->sy + ((key & GS_KEY_SHIFT) ? -page : page));
        break;
    case GS_KEY_PAGE_DOWN: scroll_to(g, g->sx, g->sy + page); break;
    case GS_KEY_HOME:      scroll_to(g, 0, 0); break;
    case GS_KEY_END:       scroll_to(g, g->sx, 1 << 30); break;
    }
}

static void bar_to(struct gui_window *g, int y)
{
    int w, h;
    page_size(g, &w, &h);
    float top, size;
    thumb(g, &top, &size);
    if (g->height <= size)
        return;
    float at = (y - size / 2) / (g->height - size);
    scroll_to(g, g->sx, (int)(at * (h - g->height)));
}

static void mouse(struct gui_window *g, const tb_event *e)
{
    if ((e->how == TB_MOUSE_DOWN && in_pill(e->x, e->y)) || (e->how != TB_MOUSE_DOWN && pill_held)) {
        pill_mouse(g, e);                /* typing an address: picking its text */
        return;
    }
    if (e->how == TB_MOUSE_DOWN && e->y < TOP) {
        bar_click(g, e->x, (int)e->y);
        return;
    }
    if (e->how == TB_MOUSE_DOWN)
        stop_editing(g);
    if (e->how == TB_MOUSE_DOWN && e->x >= g->width) {
        g->dragging_bar = true;
        bar_to(g, e->y - (int)TOP);
        return;
    }
    if (g->dragging_bar) {
        bar_to(g, e->y - (int)TOP);
        if (e->how == TB_MOUSE_UP)
            g->dragging_bar = false;
        return;
    }
    if (!g->bw)
        return;
    int x = e->x + g->sx, y = e->y - (int)TOP + g->sy;
    switch (e->how) {
    case TB_MOUSE_DOWN:
        g->pressed = true;
        g->dragged = false;
        g->press_x = e->x;
        g->press_y = e->y - (int)TOP;
        browser_window_mouse_click(g->bw, BROWSER_MOUSE_PRESS_1, x, y);
        break;
    case TB_MOUSE_MOVED:
        if (!g->pressed)
            break;
        if (!g->dragged && (abs(e->x - g->press_x) > 4 || abs(e->y - (int)TOP - g->press_y) > 4)) {
            g->dragged = true;
            browser_window_mouse_click(g->bw, BROWSER_MOUSE_DRAG_1, g->press_x + g->sx, g->press_y + g->sy);
        }
        if (g->dragged)
            browser_window_mouse_track(g->bw, BROWSER_MOUSE_DRAG_ON | BROWSER_MOUSE_HOLDING_1, x, y);
        break;
    case TB_MOUSE_UP:
        if (g->pressed && !g->dragged)
            browser_window_mouse_click(g->bw, BROWSER_MOUSE_CLICK_1, x, y);
        else if (g->dragged)
            browser_window_mouse_track(g->bw, 0, x, y);
        g->pressed = false;
        break;
    }
}

bool beagle_window_event(void *p)
{
    tb_event *e = p;
    struct gui_window *g = only;
    if (!g)
        return false;
    switch (e->kind) {
    case TB_EVENT_CLOSE:
    case TB_EVENT_QUIT:
        quitting = true;
        return true;
    case TB_EVENT_MENU:
        if (e->menu == edit_menu) {
            edit_command(g, e->item == cut_item ? 0 : e->item == copy_item ? 1
                          : e->item == paste_item ? 2 : 3);
            return true;
        }
        if (e->item == quit_item)
            quitting = true;
        else if (e->item == open_item)
            open_location(g);
        else if (e->item == reload_item && g->bw)
            browser_window_reload(g->bw, false);
        else if (e->item == stop_item && g->bw)
            browser_window_stop(g->bw);
        else if (e->item == back_item && g->bw && browser_window_back_available(g->bw))
            browser_window_history_back(g->bw, false);
        else if (e->item == forward_item && g->bw && browser_window_forward_available(g->bw))
            browser_window_history_forward(g->bw, false);
        return true;
    case TB_EVENT_TIMER:
        if (e->timer != anim_timer)
            return false;
        anim_phase++;
        redraw_bar(g);
        return true;
    case TB_EVENT_KEY: {
        if (editing) {
            edit_key(g, e->key);
            return true;
        }
        uint32_t k = ns_key(e->key);
        if (!(k && g->bw && browser_window_key_press(g->bw, k)))
            scroll_key(g, e->key);
        return true;
    }
    case TB_EVENT_MOUSE:
        mouse(g, e);
        return true;
    case TB_EVENT_CONTEXT:                 /* a right click on the address */
        if (!in_pill(e->x, e->y))
            return false;
        if (!editing)
            start_editing(g);
        {
            bool picked = anchor != caret;
            char names[64];
            snprintf(names, sizeof names, "%sCut|%sCopy|%sPaste|-|Select All",
                     picked ? "" : "!", picked ? "" : "!", can_paste() ? "" : "!");
            tb_context_menu(e, names);
        }
        return true;
    case TB_EVENT_CONTEXT_CHOICE:
        if (e->item >= 0 && e->item <= 2)
            edit_command(g, e->item);
        else if (e->item == 4)
            edit_command(g, 3);
        return true;
    case TB_EVENT_RESIZE:
        tb_redraw_window(g->tb);
        return true;
    default:
        return false;
    }
}
