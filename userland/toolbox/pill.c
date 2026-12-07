/* The scroll pill and the mouse (desktop-spec, "Scroll bars"; Paul's
 * choices, 7 Dec 2026).
 *
 * Every list and text area has a strip along its right edge. The window
 * server says when the pointer comes over one (WS_HOVER): its pill shows
 * and stays while the pointer is there. While the system key (or
 * Ctrl-Alt) is held over a window (WS_SYSTEM_KEY), every pill in it
 * shows, bigger and glowing in the person's colour.
 *
 * A press on the pill drags it; a press above or below it moves a page
 * that way, and holding the button keeps paging until the pill reaches
 * the pointer (question 7, as the IIgs and classic Mac OS did). Only when
 * there's more than shows: otherwise the press goes to the list or text
 * as before. Graphics only. */

#include "tb_private.h"
#include "settings.h"
#include "windowserver.h"

#define PILL_WIDTH   6.0f               /* points */
#define PILL_BIG     10.0f              /* while glowing */
#define PILL_MARGIN  2.0f
#define PILL_MIN     20.0f
#define STRIP_WIDTH  12                 /* points along the right edge that take a press */
#define PAGE_DELAY_MS  400              /* held: the first repeat */
#define PAGE_EVERY_MS  80               /* then */

bool tbc_pill_place(tb_control *c, bool big, struct tbc_pill_place *p)
{
    if (c->pill_rows < 1 || c->pill_cols < 1 || c->pill_total <= c->pill_shown)
        return false;
    float w = big ? PILL_BIG : PILL_WIDTH;
    float x0 = (float)c->pill_col * 8, y0 = (float)c->pill_row * 16;
    p->w = w;
    p->x = x0 + (float)c->pill_cols * 8 - PILL_MARGIN - w;
    p->track_y = y0 + PILL_MARGIN;
    p->track = (float)c->pill_rows * 16 - 2 * PILL_MARGIN;
    if (p->track < w)
        return false;
    float len = p->track * (float)c->pill_shown / (float)c->pill_total;
    if (len < PILL_MIN)
        len = PILL_MIN;
    if (len > p->track)
        len = p->track;
    p->len = len;
    u64 first = c->pill_first;
    u64 most = c->pill_total - c->pill_shown;
    if (first > most)
        first = most;
    p->y = p->track_y + (p->track - len) * (float)first / (float)most;
    return true;
}

/* ---- The person's colour ---- */

static const u32 colours[6] = { 0x61bb46, 0xfdb827, 0xf5821f, 0xe03a3e, 0x963d97, 0x009ddc };
static int colour = -1;

u32 tbs_glow_colour(void)
{
    if (colour < 0) {
        gs_settings *s = gs_settings_open(GS_SYSTEM_SETTINGS);
        colour = gs_settings_colour(s, GS_SET_COLOUR, 5);
        gs_settings_close(s);
        if (colour < 0 || colour > 5)
            colour = 5;
    }
    return colours[colour];
}

/* ---- Finding them ---- */

static bool has_pill(tb_control *c)
{
    if (c->hidden || c->pill_rows < 1)
        return false;
    return c->kind == TBC_LIST ||
           (c->kind == TBC_TEXT && c->te && !(tb_text_get_flags(c->te) & TB_TEXT_SINGLE_LINE));
}

/* Its numbers now (a text area counts its rows only when asked). */
static void refresh(tb_control *c)
{
    if (c->kind == TBC_TEXT && c->te)
        tbt_pill_count(c->te);
}

int tbs_strips(tb_window *w, struct ws_text_area *out, int max)
{
    int n = 0;
    for (tb_control *c = w ? w->controls : NULL; c && n < max; c = c->next) {
        if (!has_pill(c))
            continue;
        int right = (c->pill_col + c->pill_cols) * 8;
        out[n++] = (struct ws_text_area){ (u16)(right - STRIP_WIDTH), (u16)(c->pill_row * 16),
                                          (u16)STRIP_WIDTH, (u16)(c->pill_rows * 16) };
    }
    return n;
}

/* The control whose strip is at x, y (points), or NULL. */
static tb_control *strip_at(tb_window *w, int x, int y)
{
    tb_control *hit = NULL;
    for (tb_control *c = w ? w->controls : NULL; c; c = c->next) {
        if (!has_pill(c))
            continue;
        int right = (c->pill_col + c->pill_cols) * 8, top = c->pill_row * 16;
        if (x >= right - STRIP_WIDTH && x < right && y >= top && y < top + c->pill_rows * 16)
            hit = c;
    }
    return hit;
}

/* ---- Hover and the system key ---- */

static void hover(tb_window *w, tb_control *over)
{
    for (tb_control *c = w ? w->controls : NULL; c; c = c->next) {
        bool on = c == over;
        if (c->pill_hover != on) {
            c->pill_hover = on;
            c->pill_at = gs_uptime();       /* leaving: it stays a second, then fades */
            tbx_invalidate();
        }
    }
}

static void glow(tb_window *w, bool on)
{
    if (!w || w->pills_glow == on)
        return;
    w->pills_glow = on;
    if (on)
        colour = -1;                        /* read the person's colour again */
    u64 now = gs_uptime();
    for (tb_control *c = w->controls; c; c = c->next)
        c->pill_at = now;
    tbx_invalidate();
}

/* ---- Pressing, dragging and paging ---- */

static struct {
    tb_control *c;              /* the list or text area held, or NULL */
    tb_window *w;
    bool dragging;              /* on the pill; otherwise paging */
    float grab;                 /* dragging: where on the pill it was taken, in points */
    int dir;                    /* paging: -1 up, 1 down */
    int y;                      /* the pointer, in points */
    u64 next;                   /* paging: when to page again */
} held;

/* Row `n` at the top. */
static void set_first(tb_control *c, u64 n)
{
    if (c->kind == TBC_LIST)
        tbc_list_top_line(c, n);
    else if (c->te)
        tbt_top_row(c->te, n);
    c->pill_first = n;
    c->pill_at = gs_uptime();
}

static void drag_to(int y)
{
    tb_control *c = held.c;
    refresh(c);
    struct tbc_pill_place p;
    if (!tbc_pill_place(c, held.w->pills_glow, &p) || p.track <= p.len)
        return;
    float top = (float)y - held.grab - p.track_y;
    if (top < 0)
        top = 0;
    if (top > p.track - p.len)
        top = p.track - p.len;
    u64 most = c->pill_total - c->pill_shown;
    set_first(c, (u64)(top / (p.track - p.len) * (float)most + 0.5f));
}

/* One page towards the pointer; false once the pill has reached it. */
static bool page(void)
{
    tb_control *c = held.c;
    refresh(c);
    struct tbc_pill_place p;
    if (!tbc_pill_place(c, held.w->pills_glow, &p))
        return false;
    if ((held.dir < 0 && held.y >= p.y) || (held.dir > 0 && held.y < p.y + p.len))
        return false;
    u64 step = c->pill_shown > 1 ? c->pill_shown - 1 : 1;    /* a line kept in sight */
    u64 first = c->pill_first;
    first = held.dir < 0 ? (first > step ? first - step : 0) : first + step;
    set_first(c, first);
    return true;
}

bool tbs_input(struct tbx_input *in)
{
    if (!tbx_graphics)
        return false;
    switch (in->kind) {
    case TBX_HOVER:
        hover(in->window, in->key ? strip_at(in->window, in->x, in->y) : NULL);
        return true;
    case TBX_SYSTEM_KEY:
        glow(in->window, in->key != 0);
        return true;
    case TBX_CLICK: {
        tb_control *c = strip_at(in->window, in->x, in->y);
        if (!c)
            return false;
        refresh(c);
        struct tbc_pill_place p;
        if (!tbc_pill_place(c, in->window->pills_glow, &p))
            return false;               /* nothing to scroll: the list or text has it */
        tbw_cancel_click();
        held.c = c;
        held.w = in->window;
        held.y = in->y;
        c->pill_hover = true;           /* it shows while held */
        if (in->y >= p.y && in->y < p.y + p.len) {
            held.dragging = true;
            held.grab = (float)in->y - p.y;
        } else {
            held.dragging = false;
            held.dir = in->y < p.y ? -1 : 1;
            page();
            held.next = gs_uptime() + PAGE_DELAY_MS;
        }
        tbx_invalidate();
        return true;
    }
    case TBX_MOVED:
        if (!held.c)
            return false;
        held.y = in->y;
        if (held.dragging)
            drag_to(in->y);
        return true;
    case TBX_LET_GO:
        if (!held.c)
            return false;
        held.c->pill_hover = false;     /* the window server says again if it's still over */
        held.c->pill_at = gs_uptime();
        held.c = NULL;
        tbx_invalidate();
        return true;
    default:
        return false;
    }
}

u64 tbs_wait(void)
{
    if (!held.c || held.dragging)
        return TB_FOREVER;
    u64 now = gs_uptime();
    return held.next > now ? held.next - now : 0;
}

void tbs_tick(void)
{
    if (!held.c || held.dragging || gs_uptime() < held.next)
        return;
    held.next = gs_uptime() + PAGE_EVERY_MS;
    if (!page())
        held.next = gs_uptime() + PAGE_EVERY_MS;   /* reached: wait, the pointer may move on */
}

/* A control or window going away. */
void tbs_forget(tb_control *c, tb_window *w)
{
    if (held.c && (held.c == c || held.w == w))
        held.c = NULL;
}
