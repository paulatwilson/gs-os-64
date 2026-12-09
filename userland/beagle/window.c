/* Part of Beagle, the GS/OS 64 web browser: under the GNU General Public
 * License version 2 (NOTICES.md), as it is built on NetSurf.
 *
 * Beagle's window: a Toolbox window whose painter draws the page, with a
 * scroll bar of Beagle's own down the right (a painter's window has no
 * Toolbox controls). The address is typed into the Open Location dialog.
 *
 * Keys go to the page first (into a form's text box, say); those it
 * doesn't want scroll it. A click on a link follows it. */
#include "beagle.h"
#include "toolbox.h"
#include "gs.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include "utils/nsurl.h"
#include "utils/log.h"
#include "utils/messages.h"
#include "netsurf/window.h"
#include "netsurf/misc.h"
#include "netsurf/browser_window.h"
#include "netsurf/plotters.h"
#include "netsurf/keypress.h"
#include "netsurf/mouse.h"
#include "netsurf/types.h"
#include "desktop/browser_history.h"
#include "desktop/browser_private.h"
#include <dom/dom.h>
#include <libcss/libcss.h>
#include "html/box.h"
#include "html/box_inspect.h"
#include "html/html_save.h"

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
static tb_window *dialog;
static tb_control *address;
static int open_item, reload_item, back_item, forward_item, stop_item, quit_item;
static bool quitting;

bool beagle_quitting(void)
{
    return quitting;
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

/* DEBUG */
#include <stdarg.h>
void beagle_dbg(const char *fmt, ...)
{
    static char all[60000];
    static int used;
    if (used > (int)sizeof all - 500)
        return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(all + used, 400, fmt, ap);
    va_end(ap);
    if (n > 398) n = 398;
    used += n;
    all[used++] = '\n';
    gs_create("/Main Drive/Users/tester/dbg.txt", NULL);
    int fd = gs_open("/Main Drive/Users/tester/dbg.txt", GS_OPEN_WRITE, NULL);
    if (fd >= 0) {
        gs_write(fd, all, used);
        gs_close(fd);
    }
}

/* ---- Painting ---- */

static void paint(ink_canvas *c)
{
    struct gui_window *g = only;
    if (!g)
        return;
    float w = ink_width(c), h = ink_height(c);
    g->dots = ink_dots(c);
    if (w - BAR != g->width || h != g->height) {
        g->width = w - BAR;
        g->height = h;
        if (g->bw)
            browser_window_schedule_reformat(g->bw);
    }

    /* The part being drawn, in points. */
    int px, py, pw, ph;
    tb_painting_part(&px, &py, &pw, &ph);
    struct rect clip = {
        .x0 = (int)(px / g->dots), .y0 = (int)(py / g->dots),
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
            !browser_window_redraw(g->bw, -g->sx, -g->sy, &clip, &ctx)) {
            beagle_dbg("DEBUG paint failed ready %d", g->bw ? browser_window_redraw_ready(g->bw) : -1);
            ink_rect(c, clip.x0, clip.y0, clip.x1 - clip.x0, clip.y1 - clip.y0, INK_HEX(0xffffff));
        }
    }
    { int ew = 0, eh = 0; if (g->bw) browser_window_get_extents(g->bw, false, &ew, &eh); beagle_dbg("DEBUG extents %d %d", ew, eh);
      static bool dumped;
      if (!dumped && ew > 0 && g->bw->current_content) {
        struct box *b = html_get_box_tree(g->bw->current_content);
        FILE *df = fopen("/Main Drive/Users/tester/boxes.txt", "w");
        if (df && b) { dumped = true; box_dump(df, b, 0, true); }
        if (df) fclose(df);
      } }
    beagle_dbg("DEBUG paint clip %d %d %d %d dots %f", clip.x0, clip.y0, clip.x1, clip.y1, g->dots);
    beagle_plot_end();

    /* The scroll bar. */
    float top, size;
    thumb(g, &top, &size);
    ink_rect(c, g->width, 0, BAR, h, INK_HEX(0xeeeeee));
    ink_rect(c, g->width, 0, 1, h, INK_HEX(0xcccccc));
    ink_round_rect(c, g->width + 3, top + 2, BAR - 5, size - 4, (BAR - 5) / 2, INK_HEX(0x999999));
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
    tb_menu *menus[2] = { file, go };
    tb_set_menu_bar(g->tb, menus, 2);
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
    beagle_dbg("DEBUG invalidate %d %d %d %d", r ? r->x0 : -1, r ? r->y0 : -1, r ? r->x1 : -1, r ? r->y1 : -1);
    if (!r || g->dots <= 0) {
        tb_redraw_window(g->tb);
        return NSERROR_OK;
    }
    int x0 = (int)((r->x0 - g->sx) * g->dots), y0 = (int)((r->y0 - g->sy) * g->dots);
    int x1 = (int)((r->x1 - g->sx) * g->dots + 1), y1 = (int)((r->y1 - g->sy) * g->dots + 1);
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
    beagle_dbg("DEBUG event %d", (int)ev);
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
        tb_set_info(g->tb, "Loading...");
        break;
    case GW_EVENT_STOP_THROBBER:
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
    (void)g;
    (void)url;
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
    if (!dialog) {
        dialog = tb_new_dialog("Open Location", 1, 56);
        address = tb_new_field(dialog, 0, 0, 56, "https://");
        tb_new_button(dialog, TB_BUTTON_ROW, 0, "Cancel", 0);
        tb_new_button(dialog, TB_BUTTON_ROW, 0, "Open", TB_BUTTON_DEFAULT);
    }
    nsurl *now = g->bw ? browser_window_access_url(g->bw) : NULL;
    tb_set_text(address, now ? nsurl_access(now) : "https://");
    tb_focus(address);
    if (tb_run_dialog(dialog) == 1) {
        char url[1024];
        tb_get_text(address, url, sizeof url);
        beagle_open_url(url);
    }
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
    if (e->how == TB_MOUSE_DOWN && e->x >= g->width) {
        g->dragging_bar = true;
        bar_to(g, e->y);
        return;
    }
    if (g->dragging_bar) {
        bar_to(g, e->y);
        if (e->how == TB_MOUSE_UP)
            g->dragging_bar = false;
        return;
    }
    if (!g->bw)
        return;
    int x = e->x + g->sx, y = e->y + g->sy;
    switch (e->how) {
    case TB_MOUSE_DOWN:
        g->pressed = true;
        g->dragged = false;
        g->press_x = e->x;
        g->press_y = e->y;
        browser_window_mouse_click(g->bw, BROWSER_MOUSE_PRESS_1, x, y);
        break;
    case TB_MOUSE_MOVED:
        if (!g->pressed)
            break;
        if (!g->dragged && (abs(e->x - g->press_x) > 4 || abs(e->y - g->press_y) > 4)) {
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
    case TB_EVENT_KEY: {
        uint32_t k = ns_key(e->key);
        if (!(k && g->bw && browser_window_key_press(g->bw, k)))
            scroll_key(g, e->key);
        return true;
    }
    case TB_EVENT_MOUSE:
        mouse(g, e);
        return true;
    case TB_EVENT_RESIZE:
        tb_redraw_window(g->tb);
        return true;
    default:
        return false;
    }
}
