/* The text cursor (toolbox-spec, "The text cursor", 11 Dec 2026): one for
 * all of GS/OS, as macOS has. The Apple IIe's checkerboard, U+F814, in
 * the text's own font and size; lit while typing, then blinking, every
 * cursor in every program keeping time with GS/OS's uptime so they all
 * blink together; the blink from System Settings ("cursor blink", ms).
 *
 * The program says where, in which font and colour; the Toolbox owns the
 * look, the blink, and drawing it again when it blinks: each window
 * remembers the box its painter's last cursor took (tb_window's
 * cursor_box), and tbcur_tick asks for it again when the blink turns.
 * The Toolbox's own text controls use the same clock (graphics_draw.c). */

#include "tb_private.h"
#include "ink.h"
#include "settings.h"
#include <stdio.h>

#define CURSOR_CODE 0xF814
static const char cursor_utf8[] = "\xEF\xA0\x94";   /* U+F814 */

static i64  blink_ms = -1;               /* -1 until read */
static u64  typed_at;                    /* when text was last typed, or 0 */
static bool typed_ever;
static int  last_lit = -1;               /* tbcur_tick's last look: -1 none, 0 dark, 1 lit */
static ink_font *ada;                    /* for a font without U+F814 */
static bool ada_tried;

static i64 blink(void)
{
    if (blink_ms < 0) {
        gs_settings *s = gs_settings_open(GS_SYSTEM_SETTINGS);
        blink_ms = gs_settings_number(s, GS_SET_CURSOR_BLINK, GS_DEFAULT_CURSOR_BLINK);
        gs_settings_close(s);
        if (blink_ms < 0)
            blink_ms = GS_DEFAULT_CURSOR_BLINK;
    }
    return blink_ms;
}

/* Lit at `now`? */
static bool lit_at(u64 now)
{
    i64 b = blink();
    if (b == 0)
        return true;                     /* never blinks */
    if (typed_ever && now - typed_at < (u64)b)
        return true;                     /* typing: lit */
    return (now / (u64)b) % 2 == 0;      /* in step with every other cursor */
}

bool tb_cursor_lit(void)
{
    return lit_at(gs_uptime());
}

void tb_cursor_typed(void)
{
    typed_at = gs_uptime();
    typed_ever = true;
}

u64 tb_cursor_wait(void)
{
    i64 b = blink();
    if (b == 0)
        return TB_FOREVER;
    u64 now = gs_uptime();
    bool lit = lit_at(now);
    /* It can only turn at a blink's edge, or when typing's lit time ends. */
    u64 edge = (now / (u64)b + 1) * (u64)b;
    u64 typing_ends = typed_ever ? typed_at + (u64)b : 0;
    for (int i = 0; i < 4; i++) {
        u64 at = edge;
        if (typing_ends > now && typing_ends < at)
            at = typing_ends;
        if (lit_at(at) != lit)
            return at - now;
        if (at == typing_ends)
            typing_ends = 0;
        else
            edge += (u64)b;
        now = at;                        /* look on from there */
    }
    return (u64)b;                       /* not reached: lit and dark take turns */
}

/* U+F814 in this font, or Ada.64's. */
static ink_font *cursor_font(ink_font *font)
{
    if (font && ink_font_has(font, CURSOR_CODE))
        return font;
    if (!ada_tried) {
        ada_tried = true;
        struct gs_volume_info vol;
        char path[300], why[120];
        if (gs_volume(&vol) == GS_OK) {
            snprintf(path, sizeof(path), "/%s/System/Fonts/Ada.64", vol.name);
            ada = ink_open_font(path, why, sizeof(why));
        }
    }
    return ada;
}

float tb_cursor_width(struct ink_font *font, float size)
{
    ink_font *f = cursor_font(font);
    return f ? ink_text_width(f, size, cursor_utf8) : 0;
}

float tb_draw_cursor(struct ink_canvas *c, float x, float y, struct ink_font *font, float size, u32 colour)
{
    ink_font *f = cursor_font(font);
    if (!f)
        return 0;
    float w = ink_text_width(f, size, cursor_utf8);
    if (!c)
        return w;                        /* text: the terminal shows its own */
    /* Remember where it is, so it's drawn again as it blinks. */
    tb_window *win = tbg_painting_window();
    if (win) {
        float ascent, descent, gap, d = ink_dots(c);
        ink_font_metrics(f, size, &ascent, &descent, &gap);
        if (descent < 0)
            descent = -descent;
        int x0 = (int)(x * d) - 1, y0 = (int)((y - ascent) * d) - 1;
        int x1 = (int)((x + w) * d) + 2, y1 = (int)((y + descent) * d) + 2;
        tbx_rect_add(win->cursor_box, x0, y0, x1, y1);
    }
    if (tb_cursor_lit())
        ink_text(c, f, size, x, y, cursor_utf8, colour);
    return w;
}

/* Appearance saved (WS_LOOK_CHANGED): the blink is read again, so a
 * change shows at once in every program, as a theme's does. */
void tbcur_reread(void)
{
    blink_ms = -1;
}

/* ---- For the event loop (event.c) ---- */

u64 tbcur_wait(void)
{
    for (tb_window *w = tbw_first_made(); w; w = w->made_next)
        if (w->cursor_box[2] > w->cursor_box[0])
            return tb_cursor_wait();
    return TB_FOREVER;
}

/* The blink has turned: each painter's cursor is drawn again. */
void tbcur_tick(void)
{
    int lit = tb_cursor_lit();
    if (lit == last_lit)
        return;
    last_lit = lit;
    for (tb_window *w = tbw_first_made(); w; w = w->made_next) {
        int *b = w->cursor_box;
        if (b[2] <= b[0])
            continue;
        if (w->controls || w->gpu_paint)
            tb_redraw_window(w);
        else
            tb_redraw_part(w, b[0], b[1], b[2] - b[0], b[3] - b[1]);
    }
}
