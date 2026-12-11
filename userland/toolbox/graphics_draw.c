/* The graphics back end's drawing calls: each thing the managers ask for
 * (tb_private.h, "Drawing calls"), drawn properly with Ink into a
 * window's picture (desktop-spec, stage 6, Paul's choice B).
 *
 * Cells still place things: a cell is 8 by 16 points. Buttons, check
 * boxes, radio buttons, drop-downs, lists, tabs and bars are drawn as shapes
 * in the look of the approved designs (docs/designs.html): rounded, on
 * the window's dark grey, in Ada.64. Text areas stay in Ada.64 Mono, one
 * letter a cell, so columns line up.
 *
 * The window server draws the frame (title bar, close, full-screen and tuck boxes), so
 * frames and the text menu bar draw nothing here. */

#include "tb_private.h"
#include "ink.h"
#include "math.h"
#include "keyboard.h"                   /* gs_utf8 */
#include "settings.h"
#include "windowserver.h"                /* CONTROLS_THEMES_FOLDER */
#include <stdio.h>
#include <strings.h>

#define CW 8.0f                       /* a cell, in points */
#define CH 16.0f
#define X(col) (ox + (float)(col) * CW)   /* a cell's place, in points */
#define Y(row) (oy + (float)(row) * CH)
#define W(cols) ((float)(cols) * CW)       /* a size in cells, in points */
#define H(rows) ((float)(rows) * CH)

/* The designs' colours. */
#define BACK        INK_HEX(0x2c2c38)   /* a window's inside */
#define TEXT        INK_HEX(0xe6e6ee)
#define SOFT_TEXT   INK_HEX(0xc8c8d4)
#define HEADING     INK_HEX(0x8a8a96)
#define DIM         INK_HEX(0x5c5c6c)
#define CONTROL     INK_HEX(0x383848)   /* buttons, drop-downs, unticked boxes */
#define CONTROL_OFF INK_HEX(0x30303c)   /* greyed out */
#define EDGE        INK_HEX(0x4a4a5c)
#define WELL        INK_HEX(0x1c1c24)   /* text fields and areas */
#define AWAY        INK_HEX(0x4a4a5c)   /* a list's highlight without the keys */
#define BLUE        INK_HEX(0x009ddc)
#define DARK_TEXT   INK_HEX(0x1c1c24)
#define WHITE       INK_HEX(0xffffff)

#define TEXT_SIZE   12.0f               /* Ada.64 */
#define SMALL_SIZE  11.0f               /* list headings */

static bool theme_tab(int row, int col, int n, const char *name, bool current, bool greyed);
static bool theme_bar(float x, float y, float w, int value);
static ink_colour theme_accent;          /* the person's colour, as the theme was given it */
static ink_canvas *cv;
static bool on_desktop_layer;
static ink_font *font, *mono;
static float mono_size;                 /* so a letter is exactly a cell wide */
static float base, mono_base;           /* the baseline, down from a cell's top */
static float ox, oy;                    /* where cells count from (origin) */
static bool caret_on;
static float caret_x, caret_y;
static ink_colour caret_colour;         /* its text's colour */
static ink_colour accent = BLUE;        /* default buttons: an alert's own colour */

static ink_colour colour_of(int tb, ink_colour fallback)
{
    switch (tb) {
    case TB_BLACK:       return DARK_TEXT;
    case TB_DARK_GREY:   return CONTROL;
    case TB_GREY:        return HEADING;
    case TB_LIGHT_GREY:  return SOFT_TEXT;
    case TB_WHITE:       return WHITE;
    case TB_GREEN:       return INK_HEX(0x61bb46);
    case TB_YELLOW:      return INK_HEX(0xfdb827);
    case TB_ORANGE:      return INK_HEX(0xf5821f);
    case TB_RED:         return INK_HEX(0xe03a3e);
    case TB_PURPLE:      return INK_HEX(0x963d97);
    case TB_BLUE:        return BLUE;
    case TB_DARKER_GREY: return CONTROL_OFF;
    case TB_DIM_GREY:    return DIM;
    default:             return fallback;
    }
}

/* ---- Fonts ---- */

static float baseline(ink_font *f, float size)
{
    float a, d;
    ink_font_metrics(f, size, &a, &d, NULL);
    return (CH - (a + d)) / 2 + a;
}

bool tbgd_open_fonts(void)
{
    struct gs_volume_info vol;
    char path[300], why[120];
    if (gs_volume(&vol) != GS_OK)
        return false;
    snprintf(path, sizeof(path), "/%s/System/Fonts/Ada.64", vol.name);
    font = ink_open_font(path, why, sizeof(why));
    snprintf(path, sizeof(path), "/%s/System/Fonts/Ada.64 Mono", vol.name);
    mono = ink_open_font(path, why, sizeof(why));
    if (!font || !mono)
        return false;
    float one = ink_text_width(mono, 1.0f, "M");
    mono_size = one > 0 ? CW / one : 13.0f;
    base = baseline(font, TEXT_SIZE);
    mono_base = baseline(mono, mono_size);
    return true;
}

/* Cells a piece of text takes in the layout (as text would). */
static int cells_of(const char *s)
{
    int w = 0;
    while (*s)
        w += tbx_char_width(tbx_utf8_next(&s));
    return w;
}

/* The cells a text call takes, as text would count them. */
static int message_cells(const char *t, int max)
{
    int n = cells_of(t ? t : "");
    return n < max ? n : max;
}

/* Trim at a character boundary. Returns the width of the fitted text. */
static float fit_words(char *text, float size, float room)
{
    usize n = strlen(text);
    float width = ink_text_width(font, size, text);
    while (n > 0 && width > room) {
        do
            n--;
        while (n > 0 && (text[n] & 0xc0) == 0x80);
        text[n] = '\0';
        width = ink_text_width(font, size, text);
    }
    return width;
}

/* Text in Ada.64 from (x, the row's baseline), cut to `max` cells' room. */
/* Words at `x`, cut to fit `width`, on a line a cell tall from `top`. */
static void words_at(float x, float top, float width, const char *text, ink_colour colour, float size)
{
    if (!text || !*text || width <= 0)
        return;
    char cut[256];
    strlcpy(cut, text, sizeof(cut));
    fit_words(cut, size, width);
    float b = size == TEXT_SIZE ? base : baseline(font, size);
    ink_text(cv, font, size, x, top + b, cut, colour);
}

static void words(float x, int row, int max, const char *text, ink_colour colour, float size)
{
    words_at(x, Y(row), W(max), text, colour, size);
}

/* Words with the letters matching tbx_match (a combo box's or search
 * box's words) in the person's colour, when `light`. */
static ink_colour theme_accent;
static ink_picture *theme;
static void lit_words(float x, int row, int max, const char *text, ink_colour colour, float size, bool light)
{
    const char *m = light && text ? tbx_find_match(text, tbx_match) : NULL;
    if (!m) {
        words(x, row, max, text, colour, size);
        return;
    }
    char part[256];
    usize a = (usize)(m - text), b = a + strlen(tbx_match);
    float room = W(max), at = x;
    for (int i = 0; i < 3 && room > 0; i++) {
        usize from = i == 0 ? 0 : i == 1 ? a : b, to = i == 0 ? a : i == 1 ? b : strlen(text);
        usize n = to - from < sizeof(part) - 1 ? to - from : sizeof(part) - 1;
        memcpy(part, text + from, n);
        part[n] = '\0';
        if (!n)
            continue;
        words_at(at, Y(row), room, part, i == 1 ? (theme ? theme_accent : BLUE) : colour, size);
        float used = ink_text_width(font, size, part);
        at += used;
        room -= used;
    }
}

/* ---- Mono letters, each drawn once and kept as coverage ---- */

#define CACHE 512
static struct { u32 code; int scale; u8 *cover; } cache[CACHE];   /* scale: dots a cell wide */

/* A cell in dots across and down, at this canvas's scale and zoom. */
static int cell_w(void) { return (int)(CW * ink_dots(cv) + 0.5f); }
static int cell_h(void) { return (int)(CH * ink_dots(cv) + 0.5f); }

static const u8 *letter(u32 code)
{
    int s = cell_w();
    u32 i = (code * 2654435761u) % CACHE;
    for (int n = 0; n < CACHE; n++, i = (i + 1) % CACHE) {
        if (cache[i].cover && cache[i].code == code && cache[i].scale == s)
            return cache[i].cover;
        if (!cache[i].cover)
            break;
    }
    if (cache[i].cover)
        return NULL;                    /* full */
    int w = cell_w(), h = cell_h();
    u32 *dots = calloc((usize)w * h, 4);
    u8 *cover = malloc((usize)w * h);
    if (!dots || !cover) {
        free(dots);
        free(cover);
        return NULL;
    }
    char text[5];
    int len = gs_utf8(code, text);
    text[len] = '\0';
    ink_canvas c;
    ink_canvas_init(&c, dots, w, h, w, cv->scale);
    c.zoom = cv->zoom;
    ink_text(&c, mono, mono_size, 0, mono_base, text, INK_HEX(0xffffff));
    for (int k = 0; k < w * h; k++)
        cover[k] = (u8)(dots[k] >> 8);  /* white on black: any channel will do */
    free(dots);
    cache[i].code = code;
    cache[i].scale = s;
    cache[i].cover = cover;
    return cover;
}

static void blit_letter(int x0, int y0, u32 code, ink_colour colour);

static void put_letter(int row, int col, u32 code, ink_colour colour)
{
    float d = ink_dots(cv);
    blit_letter((int)(ox * d + 0.5f) + col * cell_w(), (int)(oy * d + 0.5f) + row * cell_h(), code, colour);
}

/* A mono letter with its cell's top left at x, y (points). */
static void put_letter_at(float x, float y, u32 code, ink_colour colour)
{
    float d = ink_dots(cv);
    blit_letter((int)(x * d + 0.5f), (int)(y * d + 0.5f), code, colour);
}

static void blit_letter(int x0, int y0, u32 code, ink_colour colour)
{
    if (code == ' ' || !code)
        return;
    if (!ink_font_has(mono, code))
        code = '?';
    const u8 *cover = letter(code);
    if (!cover)
        return;
    int w = cell_w(), h = cell_h();
    if (cv->engine) {
        /* A canvas with no dots (the GPU's, under a game's controls): the
         * letter's cover goes to its engine, cut to the canvas. */
        int x1 = x0 < 0 ? 0 : x0, y1 = y0 < 0 ? 0 : y0;
        int x2 = x0 + w > cv->width ? cv->width : x0 + w;
        int y2 = y0 + h > cv->height ? cv->height : y0 + h;
        if (x2 > x1 && y2 > y1)
            cv->engine->cover(cv, 0, 0, 0, x1, y1, x2 - x1, y2 - y1,
                              cover + (y1 - y0) * w + (x1 - x0), w, 0xff000000u | (colour & 0xffffff));
        return;
    }
    u32 cr = (colour >> 16) & 0xff, cg = (colour >> 8) & 0xff, cb = colour & 0xff;
    for (int y = 0; y < h; y++) {
        int py = y0 + y;
        if (py < 0 || py >= cv->height)
            continue;
        u32 *line = cv->pixels + (usize)py * cv->stride;
        for (int x = 0; x < w; x++) {
            int px = x0 + x;
            u32 a = cover[y * w + x];
            if (!a || px < 0 || px >= cv->width)
                continue;
            u32 d = line[px];
            u32 r = (cr * a + ((d >> 16) & 0xff) * (255 - a)) / 255;
            u32 g = (cg * a + ((d >> 8) & 0xff) * (255 - a)) / 255;
            u32 b = (cb * a + (d & 0xff) * (255 - a)) / 255;
            line[px] = 0xff000000u | r << 16 | g << 8 | b;
        }
    }
}

/* ---- Shapes ---- */

/* A ring: the round rectangle less one `width` inside it. */
static void ring(float x, float y, float w, float h, float r, float width, ink_colour colour)
{
    ink_path *outer = ink_new_path(), *inner = ink_new_path();
    if (outer && inner) {
        ink_add_round_rect(outer, x, y, w, h, r);
        ink_add_round_rect(inner, x + width, y + width, w - 2 * width, h - 2 * width,
                           r > width ? r - width : 0);
        ink_fill_cut(cv, outer, inner, colour);
    }
    ink_dispose_path(outer);
    ink_dispose_path(inner);
}

static void tick(float x, float y, float size, ink_colour colour)
{
    ink_path *line = ink_new_path(), *out = ink_new_path();
    if (line && out) {
        ink_move_to(line, x + size * 0.22f, y + size * 0.52f);
        ink_line_to(line, x + size * 0.42f, y + size * 0.72f);
        ink_line_to(line, x + size * 0.78f, y + size * 0.30f);
        ink_stroke(out, line, size * 0.14f, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
        ink_fill_path(cv, out, colour);
    }
    ink_dispose_path(line);
    ink_dispose_path(out);
}

static void triangle(float cx, float cy, float size, bool down, ink_colour colour)
{
    ink_path *p = ink_new_path();
    if (!p)
        return;
    float h = size * 0.5f;
    if (down) {
        ink_move_to(p, cx - size / 2, cy - h / 2);
        ink_line_to(p, cx + size / 2, cy - h / 2);
        ink_line_to(p, cx, cy + h / 2);
    } else {
        ink_move_to(p, cx - size / 2, cy + h / 2);
        ink_line_to(p, cx + size / 2, cy + h / 2);
        ink_line_to(p, cx, cy - h / 2);
    }
    ink_close(p);
    ink_fill_path(cv, p, colour);
    ink_dispose_path(p);
}

static void chevron(float cx, float cy, ink_colour colour)
{
    ink_path *line = ink_new_path(), *out = ink_new_path();
    if (line && out) {
        ink_move_to(line, cx - 3.5f, cy - 1.5f);
        ink_line_to(line, cx, cy + 2);
        ink_line_to(line, cx + 3.5f, cy - 1.5f);
        ink_stroke(out, line, 1.4f, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
        ink_fill_path(cv, out, colour);
    }
    ink_dispose_path(line);
    ink_dispose_path(out);
}

/* ---- The calls ---- */

static void clear(void)
{
    if (on_desktop_layer) {
        /* Clear, so the desktop picture shows through (the window server
         * lays the layer over it; Ink's drawing on clear dots leaves them
         * premultiplied, as it expects). */
        for (int y = 0; y < cv->height; y++)
            memset(cv->pixels + (u64)y * cv->stride, 0, (u64)cv->width * 4);
        cv->changed_x0 = cv->changed_y0 = 0;
        cv->changed_x1 = cv->width;
        cv->changed_y1 = cv->height;
    } else {
        ink_fill(cv, BACK);
    }
    caret_on = false;
    accent = BLUE;
}

static ink_colour plain_text(void);

static void cursor(int row, int col)
{
    caret_on = row >= 0;
    caret_x = X(col);
    caret_y = Y(row);
    caret_colour = plain_text();
}

/* The cursor blinks with every other cursor in GS/OS (cursor.c, the
 * person's "cursor blink"). Moving it counts as typing, so it's lit. */
static float blink_x = -1, blink_y = -1;
static bool blink_shown;        /* the front window has one */
static int  blink_was = -1;     /* lit (1) or not (0) when last drawn */

u64 tbgd_blink_wait(void)
{
    return blink_shown ? tb_cursor_wait() : TB_FOREVER;
}

/* Design: a blue frame round the picked control, and a square at its
 * corner to resize it by. */
void tbgd_design(tb_window *w)
{
    tb_control *c = tbe_design_pick();
    if (!w || !w->design || !c || c->window != w)
        return;
    ring((float)c->x - 2, (float)c->y - 2, (float)c->width + 4, (float)c->height + 4, 2, 1.5f, BLUE);
    ink_path *p = ink_new_path();
    if (p) {
        ink_add_round_rect(p, (float)(c->x + c->width) - 3, (float)(c->y + c->height) - 3, 6, 6, 1);
        ink_fill_path(cv, p, BLUE);
    }
    ink_dispose_path(p);
}

/* Is the cursor in its hidden half now? */
bool tbgd_blink_hidden(void)
{
    return blink_shown && !tb_cursor_lit();
}

void tbgd_blink_tick(void)
{
    if (blink_shown && (int)tb_cursor_lit() != blink_was)
        tbx_invalidate();
}

static void origin(float x, float y)
{
    ox = x;
    oy = y;
}

static void no_frame(int a, int b, int c, const char *d, const char *e, int f, const char *g)
{
    (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g;
}

static void no_floating_frame(int a, int b, int c, int d, int e, const char *f, const char *g,
                              int h, const char *i)
{
    (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; (void)h; (void)i;
}

/* Menus go in the desktop's bar (piece 3, step 3); none are drawn here. */
static void no_menu_bar(int row, int cols) { (void)row; (void)cols; }
static int  no_menu_title(int row, int col, int max, const char *t, bool open)
{
    (void)row; (void)col; (void)max; (void)open;
    return cells_of(t);
}
static void no_menu_box(int a, int b, int c, int d) { (void)a; (void)b; (void)c; (void)d; }
static void no_menu_separator(int a, int b, int c) { (void)a; (void)b; (void)c; }
static void no_menu_item(int a, int b, int c, const char *d, bool e, int f, bool g, bool h)
{
    (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; (void)h;
}

static void more(int row, int col, bool down, bool on_dropdown)
{
    (void)on_dropdown;
    triangle(X(col) + CW / 2, Y(row) + CH / 2, 7, down, HEADING);
}

/* An alert: the coloured strip along the top and its sign (designs.html,
 * Alerts): a blue circle with an i, a yellow triangle with !, a red
 * octagon with a cross. The sign sits where the text one does. */
static void alert_box(int top, int left, int height, int width, int kind)
{
    (void)height; (void)width;
    static const u32 colours[3] = { 0x009ddc, 0xfdb827, 0xe03a3e };
    ink_colour c = INK_HEX(colours[kind]);
    accent = c;                         /* its default button too (design-notes, Alerts) */
    ink_rect(cv, 0, 0, ink_width(cv), 4, c);
    float cx = X(left + 3) + CW / 2 + 2, cy = Y(top + 3) + CH;
    ink_path *p = ink_new_path(), *mark = ink_new_path(), *out = ink_new_path();
    if (!p || !mark || !out)
        goto done;
    if (kind == TB_NOTE) {
        ink_add_circle(p, cx, cy, 13);
        ink_fill_path(cv, p, c);
        ink_add_circle(mark, cx, cy - 6, 1.8f);
        ink_fill_path(cv, mark, DARK_TEXT);
        ink_add_round_rect(out, cx - 1.5f, cy - 2, 3, 10, 1.5f);
        ink_fill_path(cv, out, DARK_TEXT);
    } else if (kind == TB_CAUTION) {
        ink_move_to(p, cx, cy - 13);
        ink_line_to(p, cx + 14, cy + 11);
        ink_line_to(p, cx - 14, cy + 11);
        ink_close(p);
        ink_fill_path(cv, p, c);
        ink_add_round_rect(mark, cx - 1.5f, cy - 5, 3, 10, 1.5f);
        ink_fill_path(cv, mark, DARK_TEXT);
        ink_add_circle(out, cx, cy + 7.5f, 1.8f);
        ink_fill_path(cv, out, DARK_TEXT);
    } else {
        for (int i = 0; i < 8; i++) {
            float a = 3.14159265f / 8 + i * 3.14159265f / 4;
            float px = cx + 14 * cosf(a), py = cy + 14 * sinf(a);
            if (i == 0)
                ink_move_to(p, px, py);
            else
                ink_line_to(p, px, py);
        }
        ink_close(p);
        ink_fill_path(cv, p, c);
        ink_move_to(mark, cx - 5, cy - 5);
        ink_line_to(mark, cx + 5, cy + 5);
        ink_move_to(mark, cx + 5, cy - 5);
        ink_line_to(mark, cx - 5, cy + 5);
        ink_stroke(out, mark, 3, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
        ink_fill_path(cv, out, DARK_TEXT);
    }
done:
    ink_dispose_path(p);
    ink_dispose_path(mark);
    ink_dispose_path(out);
}

/* Text's width as labels are drawn (pick.c measures with it). */
float tbg_text_width(const char *text, usize bytes)
{
    char part[256];
    if (bytes >= sizeof(part))
        bytes = sizeof(part) - 1;
    memcpy(part, text, bytes);
    part[bytes] = '\0';
    if (!font)
        return (float)cells_of(part) * CW;
    return ink_text_width(font, TEXT_SIZE, part);
}

/* Picked letters of a label or message line (pick.c): blue behind them,
 * as TextEdit's picked text. */
static void picked_behind(int row, int col, int max, const char *text)
{
    if (tbx_pick_to <= tbx_pick_from || !text)
        return;
    float x0 = X(col) + tbg_text_width(text, (usize)tbx_pick_from);
    float x1 = X(col) + tbg_text_width(text, (usize)tbx_pick_to);
    if (x1 > X(col + max))
        x1 = X(col + max);
    if (x1 > x0)
        ink_rect(cv, x0, Y(row) + 1, x1 - x0, CH - 2, BLUE);
}

static int message(int row, int col, int max, const char *text)
{
    picked_behind(row, col, max, text);
    words(X(col), row, max, text, tbx_pick_to > tbx_pick_from ? WHITE : TEXT, TEXT_SIZE);
    int n = cells_of(text);
    return n < max ? n : max;
}

static int label(int row, int col, int max, const char *text, int colour, bool greyed)
{
    picked_behind(row, col, max, text);
    words(X(col), row, max, text, greyed ? DIM : colour_of(colour, TEXT), TEXT_SIZE);
    int n = cells_of(text);
    return n < max ? n : max;
}

/* A label in a box of its own (a points window): its line in the middle. */
static void label_at(float x, float y, float w, float h, const char *text, int colour, bool greyed)
{
    words_at(x, y + (h - CH) / 2, w, text, greyed ? DIM : colour_of(colour, TEXT), TEXT_SIZE);
}

/* Tabs: the current one white with a blue line under it. */
static int tab(int row, int col, int max, const char *name, bool current, bool greyed)
{
    int n = cells_of(name);
    if (n > max)
        n = max;
    if (theme_tab(row, col, n, name, current, greyed))
        return n;
    ink_colour c = greyed ? DIM : current ? WHITE : HEADING;
    words(X(col), row, max, name, c, TEXT_SIZE);
    if (current && !greyed) {
        float w = ink_text_width(font, TEXT_SIZE, name);
        if (w > W(max))
            w = W(max);
        ink_round_rect(cv, X(col), Y(row) + CH - 2, w, 2, 1, BLUE);
    }
    return n;
}

static void bar(int row, int col, int cols, int value, int colour)
{
    int width = cols - 5;
    if (width < 1)
        width = 1;
    float x = X(col), w = W(width) - 4, y = Y(row) + CH / 2 - 3;
    if (theme_bar(x, y, w, value)) {
        char percent[8];
        snprintf(percent, sizeof(percent), "%d%%", value);
        float pw = ink_text_width(font, TEXT_SIZE, percent);
        ink_text(cv, font, TEXT_SIZE, X(col + cols) - pw, Y(row) + base, percent, TEXT);
        return;
    }
    ink_round_rect(cv, x, y, w, 6, 3, CONTROL);
    if (value > 0)
        ink_round_rect(cv, x, y, w * (value > 100 ? 100 : value) / 100.0f, 6, 3,
                       colour_of(colour, BLUE));
    char percent[8];
    snprintf(percent, sizeof(percent), "%d%%", value);
    float pw = ink_text_width(font, TEXT_SIZE, percent);
    ink_text(cv, font, TEXT_SIZE, X(col + cols) - pw, Y(row) + base, percent, TEXT);
}

/* ---- The controls theme (docs/theme-format-spec.md) ----
 * The person's, from System/Themes/Controls, with their colour as
 * --accent and its light or dark colours. Drawn from its pieces where it
 * has them; anything it hasn't is drawn as built in. Buttons so far
 * (step 1 of the plan). */

static ink_picture *theme;
static char theme_read[160];            /* what it was read with: name, mode, colour */
int tbx_theme_generation;
static const u32 rainbow[6] = { 0x61bb46, 0xfdb827, 0xf5821f, 0xe03a3e, 0x963d97, 0x009ddc };

void tbx_read_theme(void)
{
    gs_settings *s = gs_settings_open(GS_SYSTEM_SETTINGS);
    char name[64], mode[16];
    gs_settings_text(s, GS_SET_CONTROLS_THEME, name, sizeof(name), GS_DEFAULT_CONTROLS_THEME);
    gs_settings_text(s, GS_SET_LIGHT_DARK, mode, sizeof(mode), "dark");
    int colour = gs_settings_colour(s, GS_SET_COLOUR, 5);
    gs_settings_close(s);
    bool light = strcasecmp(mode, "light") == 0;
    char key[160];
    snprintf(key, sizeof(key), "%s|%d|%d", name, light, colour);
    if (strcmp(key, theme_read) == 0)
        return;                         /* the same as before: each window hears the news */
    strlcpy(theme_read, key, sizeof(theme_read));
    ink_dispose_picture(theme);
    theme = NULL;
    tbx_theme_generation++;
    struct gs_volume_info vol;
    if (strcasecmp(name, GS_NONE) == 0 || gs_volume(&vol) != GS_OK)
        return;
    char path[300], why[120];
    snprintf(path, sizeof(path), "/%s/%s/%s", vol.name, CONTROLS_THEMES_FOLDER, name);
    ink_named_colour given[1] = { { "--accent", INK_HEX(rainbow[colour >= 0 && colour < 6 ? colour : 5]) } };
    theme_accent = given[0].colour;
    ink_picture_settings set = { given, 1, light };
    theme = ink_open_picture_with(path, &set, why, sizeof(why));
    if (!theme) {
        printf("[toolbox] the controls theme %s %s, so controls are drawn as built in\n", name, why);
        return;
    }
    /* Needed pieces (theme-format-spec.md, "A broken theme"). */
    if (ink_find_piece(theme, "button", NULL, 2) < 0 || ink_find_piece(theme, "default-button", NULL, 2) < 0) {
        printf("[toolbox] the controls theme %s has no button or default-button, so controls are drawn as built in\n",
               name);
        ink_dispose_picture(theme);
        theme = NULL;
    }
}

/* A piece in state (NULL normal), or the normal one if it has no such
 * state; -1 if neither. *faded: the normal one stands in for greyed. */
static int theme_piece(const char *name, const char *state, bool *faded)
{
    *faded = false;
    int k = state ? ink_find_piece(theme, name, state, cv->scale) : -1;
    if (k < 0) {
        k = ink_find_piece(theme, name, NULL, cv->scale);
        *faded = k >= 0 && state && strcmp(state, "disabled") == 0;
    }
    return k;
}

/* Words in a text sample's style (the first of the names it has),
 * centred in the box. */
static void theme_words(const char *const *samples, const char *state, float x, float y, float w, float h,
                        const char *text, float opacity)
{
    ink_text_style st;
    bool found = false;
    for (int i = 0; samples[i] && !found; i++)
        found = (state && ink_find_text_sample(theme, samples[i], state, &st)) ||
                ink_find_text_sample(theme, samples[i], NULL, &st);
    if (!found) {
        st.size = TEXT_SIZE, st.colour = TEXT, st.spacing = 0, st.upper = false;
        strlcpy(st.font, "Ada.64", sizeof(st.font));
    }
    char up[256];
    if (st.upper) {
        ink_text_upper(text, up, sizeof(up));
        text = up;
    }
    ink_font *f = strcmp(st.font, "Ada.64 Mono") == 0 && mono ? mono : font;
    char cut[256];
    strlcpy(cut, text, sizeof(cut));
    float tw = fit_words(cut, st.size, w - 4);
    u32 a = (u32)((float)(st.colour >> 24) * opacity + 0.5f);
    float ascent, descent;
    ink_font_metrics(f, st.size, &ascent, &descent, NULL);
    /* Its capitals' middle on the box's: Ada.64's capitals are about
     * 0.7 of its ascent. */
    float baseline = y + h / 2 + ascent * 0.35f;
    (void)descent;
    ink_text(cv, f, st.size, x + (w - tw) / 2, baseline, cut, (st.colour & 0x00ffffffu) | a << 24);
}

static bool theme_button(float x, float y, float w, float h, const char *name, int state)
{
    if (!theme)
        return false;
    bool greyed = state & TBP_GREYED, deflt = (state & TBP_DEFAULT) && !greyed, faded;
    const char *st = greyed ? "disabled" : (state & TBP_PRESSED) ? "pressed" : (state & TBP_HOVER) ? "hover" : NULL;
    int k = theme_piece(deflt ? "default-button" : "button", st, &faded);
    if (k < 0)
        return false;
    float opacity = faded ? 0.45f : 1;
    /* A piece taller than its row spills evenly above and below it, its
     * words still on the row's middle (Keycap's 20-point keys; Paul,
     * 10 Dec 2026). */
    float pw, ph;
    ink_piece_size(theme, k, &pw, &ph);
    if (ph > h) {
        y -= (ph - h) / 2;
        h = ph;
    }
    ink_draw_piece(cv, theme, k, x, y, w, h, opacity);
    if ((state & TBP_LIT) && !greyed) {
        bool f2;
        int focus = theme_piece(deflt ? "default-button" : "button", "focus", &f2);
        if (focus >= 0 && focus != k)
            ink_draw_piece(cv, theme, focus, x, y, w, h, 1);
        else
            ring(x - 1.5f, y - 1.5f, w + 3, h + 3, 5.5f, 1.4f, WHITE);   /* no focus piece: the built-in ring */
    }
    static const char *const plain[] = { "button-label", "label", NULL };
    static const char *const lead[] = { "default-label", "button-label", "label", NULL };
    theme_words(deflt ? lead : plain, NULL, x, y, w, h, name, opacity);
    return true;
}


/* Words in a text sample's style, from x, on a row's line (left, not centred). */
static void theme_words_left(const char *const *samples, const char *state, float x, float y, float h,
                             float room, const char *text, float opacity)
{
    ink_text_style st;
    bool found = false;
    for (int i = 0; samples[i] && !found; i++)
        found = (state && ink_find_text_sample(theme, samples[i], state, &st)) ||
                ink_find_text_sample(theme, samples[i], NULL, &st);
    if (!found) {
        st.size = TEXT_SIZE, st.colour = TEXT, st.spacing = 0, st.upper = false;
        strlcpy(st.font, "Ada.64", sizeof(st.font));
    }
    char cut[256];
    if (st.upper)
        ink_text_upper(text, cut, sizeof(cut));
    else
        strlcpy(cut, text, sizeof(cut));
    ink_font *f = strcmp(st.font, "Ada.64 Mono") == 0 && mono ? mono : font;
    fit_words(cut, st.size, room);
    float ascent, descent;
    ink_font_metrics(f, st.size, &ascent, &descent, NULL);
    u32 a = (u32)((float)(st.colour >> 24) * opacity + 0.5f);
    ink_text(cv, f, st.size, x, y + h / 2 + ascent * 0.35f, cut, (st.colour & 0x00ffffffu) | a << 24);
}

static const char *const label_names[] = { "label", NULL };

/* Tick boxes and radio choices from the theme. A radio in a strip is a
 * slot: the chosen one a key filling it, its name centred. */
static bool theme_choice(int row, int col, int cols, bool radio, bool on, const char *name, int state, int *taken)
{
    if (!theme)
        return false;
    bool greyed = state & TBP_GREYED, faded;
    int n = 4 + cells_of(name);
    if (n > cols)
        n = cols;
    *taken = n;
    float opacity = greyed ? 0.45f : 1;
    if (radio && (state & TBP_STRIP)) {
        /* A slot in its set's strip: the chosen one a key filling the row. */
        float x = X(col), w = W(n);
        if (on) {
            int k = theme_piece("radio-slot-mark", greyed ? "disabled" : NULL, &faded);
            if (k >= 0)
                ink_draw_piece(cv, theme, k, x + 1, Y(row), w - 2, CH, opacity);
        }
        if ((state & TBP_LIT) && !greyed)
            ring(x + 0.5f, Y(row) + 1, w - 1, CH - 2, 4, 1.4f, theme_accent);
        theme_words(label_names, on ? "on" : NULL, x, Y(row), w, CH, name, opacity);
        return true;
    }
    int k = radio ? theme_piece(on ? "radio-mark" : "radio", greyed ? "disabled" : NULL, &faded)
                  : theme_piece(on ? "tick-mark" : "tick", greyed ? "disabled" : NULL, &faded);
    if (k < 0)
        return false;
    float pw, ph;
    ink_piece_size(theme, k, &pw, &ph);
    float x = X(col) + 0.5f, y = Y(row) + (CH - ph) / 2;
    ink_draw_piece(cv, theme, k, x, y, pw, ph, opacity);
    if ((state & TBP_LIT) && !greyed)
        ring(x - 2, y - 2, pw + 4, ph + 4, radio ? ph / 2 + 2 : 6, 1.4f, theme_accent);
    theme_words_left(label_names, NULL, x + pw + 7, Y(row), CH, W(n) - pw - 8, name, opacity);
    return true;
}

static void list_frame(int row, int col, int rows, int cols)
{
    bool faded;
    int k = theme ? theme_piece("list", NULL, &faded) : -1;
    if (k >= 0)
        ink_draw_piece(cv, theme, k, X(col) - 4, Y(row) - 3, W(cols) + 8, H(rows) + 6, 1);
}

static bool radio_set(int row, int col, int rows, int cols, int state)
{
    if (!theme)
        return false;
    bool faded;
    int k = theme_piece("radio-set", (state & TBP_GREYED) ? "disabled" : NULL, &faded);
    if (k < 0)
        return false;
    ink_draw_piece(cv, theme, k, X(col), Y(row), W(cols), H(rows), (state & TBP_GREYED) ? 0.45f : 1);
    return true;
}

/* A closed drop-down from the theme: like a button, its choice on the left. */
static bool theme_dropdown(int row, int col, int cols, const char *name, int state)
{
    if (!theme)
        return false;
    bool greyed = state & TBP_GREYED, faded;
    int k = theme_piece("dropdown", greyed ? "disabled" : NULL, &faded);
    if (k < 0)
        return false;
    float x = X(col) + 1, y = Y(row) + 1, w = W(cols) - 2, h = CH - 2, opacity = greyed ? 0.45f : 1;
    ink_draw_piece(cv, theme, k, x, y, w, h, opacity);
    if ((state & TBP_LIT) && !greyed)
        ring(x - 1.5f, y - 1.5f, w + 3, h + 3, 5.5f, 1.4f, theme_accent);
    theme_words_left(label_names, NULL, x + 8, y, h, w - 26, name, (state & TBP_NONE) ? opacity * 0.55f : opacity);
    return true;
}

/* A small filled triangle pointing down: the drop-down mark. */
static void down_mark(float cx, float cy, ink_colour colour)
{
    ink_path *p = ink_new_path();
    if (p) {
        ink_move_to(p, cx - 3.5f, cy - 2);
        ink_line_to(p, cx + 3.5f, cy - 2);
        ink_line_to(p, cx, cy + 2);
        ink_fill_path(cv, p, colour);
    }
    ink_dispose_path(p);
}

/* A combo box's mark, a search box's glass and its clear button, where
 * the theme's piece hasn't drawn them (own: it has its own combo or
 * search piece). */
static void field_marks(float x, float y, float w, float h, int look, bool own)
{
    ink_colour accent = theme ? theme_accent : BLUE;
    bool greyed = look & TBP_AREA_GREYED;
    if ((look & TBP_COMBO) && !own)
        down_mark(x + w - 10, y + h / 2, greyed ? DIM : accent);
    if ((look & TBP_SEARCH) && !own) {
        ring(x + 4.5f, y + h / 2 - 4, 7, 7, 3.5f, 1.2f, DIM);
        ink_path *line = ink_new_path(), *out = ink_new_path();
        if (line && out) {
            ink_move_to(line, x + 10.3f, y + h / 2 + 2.3f);
            ink_line_to(line, x + 12.7f, y + h / 2 + 4.7f);
            ink_stroke(out, line, 1.3f, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
            ink_fill_path(cv, out, DIM);
        }
        ink_dispose_path(line);
        ink_dispose_path(out);
    }
    if (!(look & TBP_CLEAR) || greyed)
        return;
    bool faded;
    int k = theme ? theme_piece("search-clear", NULL, &faded) : -1;
    if (k >= 0) {
        float pw, ph;
        ink_piece_size(theme, k, &pw, &ph);
        ink_draw_piece(cv, theme, k, x + w - 6 - pw, y + (h - ph) / 2, pw, ph, 1);
        return;
    }
    float cx = x + w - 11, cy = y + h / 2;
    ink_round_rect(cv, cx - 5, cy - 5, 10, 10, 5, DIM);
    ink_path *line = ink_new_path(), *out = ink_new_path();
    if (line && out) {
        ink_move_to(line, cx - 2, cy - 2);
        ink_line_to(line, cx + 2, cy + 2);
        ink_move_to(line, cx + 2, cy - 2);
        ink_line_to(line, cx - 2, cy + 2);
        ink_stroke(out, line, 1.3f, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
        ink_fill_path(cv, out, WELL);
    }
    ink_dispose_path(line);
    ink_dispose_path(out);
}

static bool theme_field(int row, int col, int cols, int look)
{
    if (!theme)
        return false;
    bool greyed = look & TBP_AREA_GREYED, faded;
    const char *name = (look & TBP_COMBO) ? "combo" : (look & TBP_SEARCH) ? "search" : "field";
    int k = theme_piece(name, greyed ? "disabled" : NULL, &faded);
    bool own = k >= 0;
    if (k < 0)                           /* a theme without them: a field, and marks of our own */
        k = theme_piece("field", greyed ? "disabled" : NULL, &faded);
    if (k < 0)
        return false;
    float x = X(col - 1) + 2, y = Y(row), w = W(cols + 2) - 4, h = CH;
    ink_draw_piece(cv, theme, k, x, y, w, h, greyed ? 0.45f : 1);
    field_marks(x, y, w, h, look, own);
    if ((look & TBP_KEYS) && !greyed)
        ring(x - 1, y - 3, w + 2, h + 6, 6, 1.4f, theme_accent);   /* round the well, as it spills */
    return true;
}

static bool theme_tab(int row, int col, int n, const char *name, bool current, bool greyed)
{
    if (!theme)
        return false;
    bool faded;
    int k = theme_piece("tab", current ? "on" : NULL, &faded);
    if (k < 0)
        return false;
    /* A cell wider each side, so neighbours (two cells apart) join and
     * the line under them runs unbroken. The others' names are dimmer. */
    float x = X(col) - CW, w = W(n) + 2 * CW, opacity = greyed ? 0.45f : 1;
    ink_draw_piece(cv, theme, k, x, Y(row), w, CH, opacity);
    theme_words(label_names, current ? "on" : NULL, x, Y(row), w, CH, name, current ? opacity : opacity * 0.6f);
    return true;
}

static bool theme_bar(float x, float y, float w, int value)
{
    if (!theme)
        return false;
    bool faded;
    int track = theme_piece("progress", NULL, &faded), fill = theme_piece("progress-fill", NULL, &faded);
    if (track < 0 || fill < 0)
        return false;
    float pw, ph;
    ink_piece_size(theme, track, &pw, &ph);
    float top = y + 3 - ph / 2;           /* centred on the built-in bar's middle */
    ink_draw_piece(cv, theme, track, x, top, w, ph, 1);
    if (value > 0) {
        float fw = ink_piece_whole_tiles(theme, fill, w * (value > 100 ? 100 : value) / 100.0f);
        if (fw > 0)
            ink_draw_piece(cv, theme, fill, x, top, fw, ph, 1);
    }
    return true;
}

static bool theme_row(float x, float y, float w, int look)
{
    if (!theme || (look != TBP_ROW_CHOSEN && look != TBP_ROW_CHOSEN_AWAY && look != TBP_ROW_GREY_CHOSEN))
        return false;
    bool faded;
    int k = theme_piece("highlight", look == TBP_ROW_CHOSEN ? NULL : "back", &faded);
    if (k < 0)
        return false;
    float opacity = look == TBP_ROW_CHOSEN ? 1 : ink_find_piece(theme, "highlight", "back", cv->scale) >= 0 ? 1 : 0.5f;
    ink_draw_piece(cv, theme, k, x, y, w, CH, opacity);
    return true;
}

/* Buttons (designs.html, Alerts): rounded, dark grey; the default in
 * blue with a ring round it; the one with the keys with a white edge.
 * From the controls theme when there is one. */
static void button_at(float x, float y, float w, float h, const char *name, int state)
{
    bool greyed = state & TBP_GREYED, deflt = (state & TBP_DEFAULT) && !greyed;
    if (!(state & (TBP_GO | TBP_TOOL)) && theme_button(x, y, w, h, name, state))
        return;
    if (state & (TBP_GO | TBP_TOOL)) {
        /* Go: green with dark words. Toolbar: nothing behind it until the
         * pointer's over it; greyed out, only its words dim. */
        bool go = state & TBP_GO;
        if (go && !greyed)
            ink_round_rect(cv, x, y, w, h, 5, INK_HEX(0x61bb46));
        else if (go || ((state & (TBP_HOVER | TBP_PRESSED | TBP_LIT)) && !greyed))
            ink_round_rect(cv, x, y, w, h, 5, greyed ? CONTROL_OFF : EDGE);
        if ((state & TBP_PRESSED) && !greyed)
            ink_round_rect(cv, x, y, w, h, 5, 0x30ffffffu);
        if ((state & TBP_LIT) && !greyed)
            ring(x, y, w, h, 5, 1.4f, WHITE);
        float gw = ink_text_width(font, TEXT_SIZE, name);
        ink_text(cv, font, TEXT_SIZE, x + (w - gw) / 2, y + (h - CH) / 2 + base, name,
                 greyed ? INK_HEX(0x55556a) : go ? INK_HEX(0x0c1a08) : TEXT);
        return;
    }
    ink_round_rect(cv, x, y, w, h, 5, greyed ? CONTROL_OFF : deflt ? accent : CONTROL);
    if ((state & TBP_PRESSED) && !greyed)
        ink_round_rect(cv, x, y, w, h, 5, 0x40ffffffu);        /* held down: lighter */
    else if ((state & TBP_HOVER) && !greyed)
        ink_round_rect(cv, x, y, w, h, 5, 0x1cffffffu);        /* under the pointer: a touch lighter */
    if (deflt)
        ring(x - 3.5f, y - 3.5f, w + 7, h + 7, 8, 1.6f, accent);
    if ((state & TBP_LIT) && !greyed)
        ring(x, y, w, h, 5, 1.4f, WHITE);
    float tw = ink_text_width(font, TEXT_SIZE, name);
    ink_text(cv, font, TEXT_SIZE, x + (w - tw) / 2, y + (h - CH) / 2 + base, name,
             greyed ? DIM : deflt ? DARK_TEXT : TEXT);
}

static int button(int row, int col, int cols, const char *name, int state)
{
    int n = cells_of(name) + 2;
    if (n > cols)
        n = cols;
    button_at(X(col) + 1, Y(row) + 1, W(n) - 2, CH - 2, name, state);
    return n;
}

/* An edge tab: a handle against the window's left edge, rounded on its
 * inner side, with an arrow pointing out (closed) or in (open). */
static void edge_tab(int row, int col, int rows, bool open)
{
    if (rows < 1)
        rows = 1;
    float x = X(col) - CW, y = Y(row) + 2, h = H(rows) - 4;
    ink_round_rect(cv, x - 6, y, 2 * CW + 4, h, 5, CONTROL);
    ink_path *p = ink_new_path();
    if (!p)
        return;
    float cx = X(col) + 1, cy = y + h / 2, s = 3.5f;
    if (open) {
        ink_move_to(p, cx + s * 0.6f, cy - s);
        ink_line_to(p, cx - s * 0.6f, cy);
        ink_line_to(p, cx + s * 0.6f, cy + s);
    } else {
        ink_move_to(p, cx - s * 0.6f, cy - s);
        ink_line_to(p, cx + s * 0.6f, cy);
        ink_line_to(p, cx - s * 0.6f, cy + s);
    }
    ink_close(p);
    ink_fill_path(cv, p, TEXT);
    ink_dispose_path(p);
}

/* Check boxes and radio buttons: a rounded box or a circle, blue when on. */
static int choice(int row, int col, int cols, bool radio, bool on, const char *name, int state)
{
    if (cols <= 0)
        return 0;
    int taken;
    if (theme_choice(row, col, cols, radio, on, name, state, &taken))
        return taken;
    bool greyed = state & TBP_GREYED;
    float size = 12, x = X(col) + 0.5f, y = Y(row) + (CH - size) / 2;
    ink_colour fill = greyed ? CONTROL_OFF : on ? BLUE : CONTROL;
    if (radio) {
        ink_circle(cv, x + size / 2, y + size / 2, size / 2, fill);
        if (on)
            ink_circle(cv, x + size / 2, y + size / 2, 2.5f, greyed ? DIM : WHITE);
    } else {
        ink_round_rect(cv, x, y, size, size, 3, fill);
        if (on)
            tick(x, y, size, greyed ? DIM : WHITE);
    }
    if ((state & TBP_LIT) && !greyed) {
        if (radio)
            ring(x - 2, y - 2, size + 4, size + 4, size / 2 + 2, 1.4f, WHITE);
        else
            ring(x - 2, y - 2, size + 4, size + 4, 5, 1.4f, WHITE);
    }
    words(X(col + 3) - 4, row, cols - 3, name, greyed ? DIM : TEXT, TEXT_SIZE);
    int n = 4 + cells_of(name);
    return n < cols ? n : cols;
}

/* A drop-down (designs.html, Control Panel): a dark rounded box with the
 * choice and a chevron. */
static void dropdown(int row, int col, int cols, const char *name, int state)
{
    if (theme_dropdown(row, col, cols, name, state))
        return;
    bool greyed = state & TBP_GREYED;
    float x = X(col) + 1, y = Y(row) + 1, w = W(cols) - 2, h = CH - 2;
    ink_round_rect(cv, x, y, w, h, 5, greyed ? CONTROL_OFF : CONTROL);
    if ((state & TBP_LIT) && !greyed)
        ring(x, y, w, h, 5, 1.4f, WHITE);
    ink_colour c = greyed ? DIM : (state & TBP_NONE) ? HEADING : TEXT;
    words(x + 7, row, cols - 3, name, c, TEXT_SIZE);
    chevron(X(col + cols) - 10, Y(row) + CH / 2, c);
}

static void dropdown_item(int row, int left, int width, const char *name, bool ticked, bool lit)
{
    ink_rect(cv, X(left), Y(row), W(width), CH, CONTROL);
    if (lit)
        ink_round_rect(cv, X(left) + 2, Y(row), W(width) - 4, CH, 4, BLUE);
    if (ticked)
        tick(X(left) + 3, Y(row) + 2, 12, lit ? WHITE : TEXT);
    lit_words(X(left + 2) + 2, row, width - 3, name, lit ? WHITE : TEXT, TEXT_SIZE, !lit);
}

/* Lists (designs.html, Task Manager): the chosen row a blue bar (grey
 * without the keys), headings small and grey over a rule. */
static void list_row(int row, int col, int cols, int look)
{
    float x = X(col), w = W(cols);
    if (theme_row(x, Y(row), w, look))
        return;
    switch (look) {
    case TBP_ROW_CHOSEN:      ink_round_rect(cv, x, Y(row), w, CH, 4, BLUE); break;
    case TBP_ROW_CHOSEN_AWAY: ink_round_rect(cv, x, Y(row), w, CH, 4, AWAY); break;
    case TBP_ROW_GREY_CHOSEN: ink_round_rect(cv, x, Y(row), w, CH, 4, CONTROL_OFF); break;
    case TBP_ROW_TARGET:      /* a drag would drop on it (question 61) */
        ink_round_rect(cv, x, Y(row), w, CH, 4, AWAY);
        ring(x, Y(row), w, CH, 4, 1.5f, BLUE);
        break;
    case TBP_ROW_HEADING:     ink_rect(cv, x, Y(row) + CH - 1, w, 0.8f, EDGE); break;
    default: break;
    }
}

static int list_cell(int row, int col, int max, const char *text, int colour, int look)
{
    ink_colour c;
    float size = TEXT_SIZE;
    switch (look) {
    case TBP_ROW_HEADING:     c = HEADING; size = SMALL_SIZE; break;
    case TBP_ROW_CHOSEN:
    case TBP_ROW_TARGET:      c = WHITE; break;
    case TBP_ROW_CHOSEN_AWAY: c = TEXT; break;
    case TBP_ROW_GREY:
    case TBP_ROW_GREY_CHOSEN: c = DIM; break;
    default:                  c = colour_of(colour, TEXT); break;
    }
    lit_words(X(col), row, max, text, c, size,
              look != TBP_ROW_HEADING && (theme || (look != TBP_ROW_CHOSEN && look != TBP_ROW_TARGET)));
    int n = cells_of(text);
    return n < max ? n : max;
}

/* A row's icon: 16 points square, at the start of the row, two cells
 * wide. Dimmed on a greyed-out list. */
static void link_badge(float x, float y, float size)
{
    ink_round_rect(cv, x, y, size, size, 2, WHITE);
    ink_rect(cv, x + size * .18f, y + size * .35f, size * .16f, size * .45f, BLUE);
    ink_rect(cv, x + size * .18f, y + size * .35f, size * .5f, size * .16f, BLUE);
    ink_path *arrow = ink_new_path();
    if (arrow) {
        ink_move_to(arrow, x + size * .55f, y + size * .12f);
        ink_line_to(arrow, x + size * .88f, y + size * .42f);
        ink_line_to(arrow, x + size * .55f, y + size * .73f);
        ink_fill_path(cv, arrow, BLUE);
        ink_dispose_path(arrow);
    }
}

#define ICON_CELLS 2
static int list_icon(int row, int col, const struct ink_picture *icon, int look)
{
    bool link = (look & TBP_LINK_BADGE) != 0;
    look &= ~TBP_LINK_BADGE;
    if (icon && look != TBP_ROW_HEADING)
        ink_draw_picture(cv, icon, X(col), Y(row), CH, CH,
                         look == TBP_ROW_GREY || look == TBP_ROW_GREY_CHOSEN ? 0.4f : 1.0f);
    if (link)
        link_badge(X(col), Y(row) + CH - 9, 9);
    return ICON_CELLS;
}

/* A tile, its top left at `x`, `top` and `tw` wide, in points. */
static void grid_item_at(float x, float top, float tw, const char *name,
                         const struct ink_picture *icon, int look)
{
    bool link = (look & TBP_LINK_BADGE) != 0;
    look &= ~TBP_LINK_BADGE;
    float center = x + tw / 2;
    float y = top + H(TBC_TILE_ROWS - 1);
    bool dimmed = look == TBP_ROW_GREY || look == TBP_ROW_GREY_CHOSEN;
    if (look == TBP_ROW_TARGET) {       /* a drag would drop on it: lit behind the icon */
        ink_round_rect(cv, center - 30, y - 52, 60, 52, 8, AWAY);
        ring(center - 30, y - 52, 60, 52, 8, 1.5f, BLUE);
    }
    if (icon) {
        const float size = 44;
        ink_draw_picture(cv, icon, center - size / 2, y - size - 2, size, size,
                         dimmed ? 0.4f : 1.0f);
    }

    if (link)
        link_badge(center - 23, y - 18, 16);

    char label[256];
    strlcpy(label, name, sizeof(label));
    float room = tw - 14;
    float width = ink_text_width(font, TEXT_SIZE, label);
    if (width > room) {
        fit_words(label, TEXT_SIZE, room - ink_text_width(font, TEXT_SIZE, "..."));
        strlcat(label, "...", sizeof(label));
        width = ink_text_width(font, TEXT_SIZE, label);
    }
    if (look == TBP_ROW_CHOSEN || look == TBP_ROW_CHOSEN_AWAY || look == TBP_ROW_GREY_CHOSEN) {
        ink_colour fill = look == TBP_ROW_CHOSEN ? BLUE :
                          look == TBP_ROW_CHOSEN_AWAY ? AWAY : CONTROL_OFF;
        ink_round_rect(cv, center - width / 2 - 5, y, width + 10, CH - 1, 4, fill);
    } else if (on_desktop_layer) {
        /* A see-through dark tag, so the name reads over any desktop picture. */
        ink_round_rect(cv, center - width / 2 - 5, y, width + 10, CH - 1, 4,
                       (WELL & 0x00ffffffu) | 0xb0000000u);
    }
    ink_text(cv, font, TEXT_SIZE, center - width / 2, y + base, label,
             dimmed ? DIM : look == TBP_ROW_CHOSEN ? WHITE : TEXT);
}

static void grid_item(int row, int col, int cols, const char *name,
                      const struct ink_picture *icon, int look)
{
    grid_item_at(X(col), Y(row), W(cols), name, icon, look);
}

/* ---- Text areas ---- */

static int area_look;

static void text_area(int row, int col, int rows, int cols, int look)
{
    area_look = look;
    if (!(look & TBP_FIELD))
        ink_rect(cv, X(col), Y(row), W(cols), H(rows), WELL);
}

/* A field: a dark well, its edge blue while it has the keys. */
static void field_ends(int row, int col, int cols, int look)
{
    if (theme_field(row, col, cols, look))
        return;
    float x = X(col - 1) + 2, y = Y(row), w = W(cols + 2) - 4, h = CH;
    bool keys = (look & TBP_KEYS) && !(look & TBP_AREA_GREYED);
    ink_round_rect(cv, x, y, w, h, 4, keys ? BLUE : EDGE);
    ink_round_rect(cv, x + 1, y + 1, w - 2, h - 2, 3, WELL);
    field_marks(x, y, w, h, look, false);
}

/* A line's number; a paused program's line lit yellow right across,
 * a stop point a red dot in the first column (the mockup's). */
static void line_number(int row, int col, int width, const char *number, int mark, int text_cols)
{
    if (mark & TBP_MARK_LIT) {
        ink_rect(cv, X(col), Y(row), W(width + text_cols), CH, INK_HEX(0x5c4c18));
        ink_rect(cv, X(col), Y(row), 3, CH, INK_HEX(0xfdb827));    /* a yellow edge */
    }
    if (mark & TBP_MARK_STOP) {
        float r = CH * 0.3f;
        ink_circle(cv, X(col) + r + 1, Y(row) + CH / 2, r, INK_HEX(0xe03a3e));
    }
    for (int i = 0; i < width && number[i]; i++)
        put_letter(row, col + i, (u8)number[i], (mark & TBP_MARK_STOP) ? WHITE : HEADING);
}

/* A text area's plain letters: their colour, the cursor's too. */
static ink_colour plain_text(void)
{
    return (area_look & TBP_AREA_GREYED) ? DIM : TEXT;
}

static void character(int row, int col, int span, u32 ch, int look)
{
    bool keys = area_look & TBP_KEYS;
    if (look == TBP_CHAR_SELECTED)
        ink_rect(cv, X(col), Y(row), W(span), CH, keys ? BLUE : AWAY);
    ink_colour c = (area_look & TBP_AREA_GREYED) ? plain_text()
                 : look == TBP_CHAR_SELECTED ? WHITE
                 : look == TBP_CHAR_CONTROL ? HEADING
                 : look == TBP_CHAR_KEYWORD ? INK_HEX(0xc58cff)     /* the Workshop mockups' colours */
                 : look == TBP_CHAR_CALL ? INK_HEX(0x5cc8ff)
                 : look == TBP_CHAR_STRING ? INK_HEX(0x9be38a)
                 : look == TBP_CHAR_NUMBER ? INK_HEX(0xfdb827)
                 : look == TBP_CHAR_COMMENT ? INK_HEX(0x6a6a80)
                 : look == TBP_CHAR_NOTE ? INK_HEX(0xd8b860) : plain_text();
    if (ch)
        put_letter(row, col, ch, c);
}

/* A drag's count (question 60): white on a red pill, from x, y. */
void tbgd_badge(float x, float y, int count)
{
    char n[16];
    snprintf(n, sizeof(n), "%d", count);
    float tw = ink_text_width(font, TEXT_SIZE, n), h = 20;
    float w = tw + 12 > h ? tw + 12 : h;
    ink_round_rect(cv, x, y, w, h, h / 2, INK_HEX(0xe03a3e));
    ink_text(cv, font, TEXT_SIZE, x + (w - tw) / 2, y + (h - CH) / 2 + base, n, WHITE);
}

/* The scroll pill (design-notes, Windows: "slim pill over the content, no
 * arrows"), placed by pill.c: light grey, partly see-through, fading; or,
 * while the system key is held, in the person's colour with a glow round
 * it, like the windows' (Paul's choice, 7 Dec 2026). */
static void scroll_pill(float x, float y, float w, float h, int alpha, u32 glow)
{
    float r = (w < h ? w : h) / 2;           /* upright or along the bottom */
    if (!glow) {
        u32 a = (u32)alpha * 150 / 255;      /* at most about 60% */
        ink_round_rect(cv, x, y, w, h, r, (a << 24) | 0xc8c8d4u);
        return;
    }
    for (int k = 4; k >= 1; k--) {           /* the glow: soft layers, fainter outwards */
        float g = (float)k * 1.5f;
        u32 a = (u32)alpha * (u32)(70 - k * 14) / 255;
        ink_round_rect(cv, x - g, y - g, w + 2 * g, h + 2 * g, r + g, (a << 24) | glow);
    }
    ink_round_rect(cv, x, y, w, h, r, ((u32)alpha << 24) | glow);
}

/* ---- A window's picture ---- */

ink_canvas *tbgd_canvas(void)
{
    return cv;
}

void tbgd_begin(ink_canvas *c, bool desktop_layer)
{
    cv = c;
    on_desktop_layer = desktop_layer;
    caret_on = false;
    ox = oy = 0;
}

/* The text cursor: Ada.64 Mono's U+F814 checkerboard (Paul's rule), in
 * its text's colour, in the front window only (toolbox-spec, "The text
 * cursor"). */
void tbgd_end(bool front)
{
    if (front && caret_on) {
        if (caret_x != blink_x || caret_y != blink_y) {
            blink_x = caret_x;
            blink_y = caret_y;
            tb_cursor_typed();
        }
        blink_shown = true;
        blink_was = tb_cursor_lit();
        if (blink_was)
            put_letter_at(caret_x, caret_y, 0xF814, caret_colour);
    } else if (front) {
        blink_shown = false;
        blink_x = blink_y = -1;
    }
    cv = NULL;
}

const struct tbp_drawing tbp_graphics_drawing = {
    .clear = clear,
    .cursor = cursor,
    .full_frame = no_frame,
    .floating_frame = no_floating_frame,
    .menu_bar = no_menu_bar,
    .menu_title = no_menu_title,
    .menu_box = no_menu_box,
    .menu_separator = no_menu_separator,
    .menu_item = no_menu_item,
    .more = more,
    .alert_box = alert_box,
    .message = message,
    .label = label,
    .tab = tab,
    .bar = bar,
    .button = button,
    .label_at = label_at,
    .button_at = button_at,
    .origin = origin,
    .edge_tab = edge_tab,
    .choice = choice,
    .radio_set = radio_set,
    .list_frame = list_frame,
    .dropdown = dropdown,
    .dropdown_item = dropdown_item,
    .list_row = list_row,
    .list_cell = list_cell,
    .list_icon = list_icon,
    .grid_item = grid_item,
    .grid_item_at = grid_item_at,
    .text_area = text_area,
    .field_ends = field_ends,
    .line_number = line_number,
    .character = character,
    .scroll_pill = scroll_pill,
};

/* ---- Has a window changed? ----
 * The same calls, but only mixed into a number (no dots), so a window
 * whose drawing calls are all the same as last time isn't drawn again. */

static u64 sum;

static void mix(u64 v)
{
    sum = (sum ^ v) * 0x100000001b3ull;
}

static void mix_text(const char *s)
{
    if (!s) {
        mix(0);
        return;
    }
    while (*s)
        mix((u8)*s++);
    mix(0x1f);
}

#define M2(a, b)          (mix((u64)(a)), mix((u64)(b)))
static void h_clear(void) { mix(1); mix((u64)tbx_theme_generation); }
static void h_cursor(int r, int c) { mix(2); M2(r, c); }
static void h_frame(int a, int b, int c, const char *d, const char *e, int f, const char *g)
{
    (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g;
}
static void h_floating(int a, int b, int c, int d, int e, const char *f, const char *g, int h,
                       const char *i)
{
    (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; (void)h; (void)i;
}
static void h_more(int r, int c, bool d, bool p) { mix(3); M2(r, c); M2(d, p); }
static void h_alert_box(int t, int l, int h, int w, int k) { mix(4); M2(t, l); M2(h, w); mix(k); }
static int h_message(int r, int c, int m, const char *t) { mix(5); M2(r, c); mix(m); M2(tbx_pick_from, tbx_pick_to); mix_text(t); return message_cells(t, m); }
static int h_label(int r, int c, int m, const char *t, int col, bool g)
{
    mix(6); M2(r, c); M2(m, col); mix(g); M2(tbx_pick_from, tbx_pick_to); mix_text(t);
    return message_cells(t, m);
}
static int h_tab(int r, int c, int m, const char *n, bool cur, bool g)
{
    mix(7); M2(r, c); M2(m, cur); mix(g); mix_text(n);
    return message_cells(n, m);
}
static void h_bar(int r, int c, int n, int v, int col) { mix(8); M2(r, c); M2(n, v); mix(col); }
static int h_button(int r, int c, int n, const char *t, int s)
{
    mix(9); M2(r, c); M2(n, s); mix(tbx_theme_generation); mix_text(t);
    int w = cells_of(t) + 2;
    return w < n ? w : n;
}
static void h_label_at(float x, float y, float w, float h, const char *t, int col, bool g)
{
    mix(24); M2((i32)(x * 4), (i32)(y * 4)); M2((i32)(w * 4), (i32)(h * 4)); M2(col, g); mix_text(t);
}
static void h_button_at(float x, float y, float w, float h, const char *t, int s)
{
    mix(25); M2((i32)(x * 4), (i32)(y * 4)); M2((i32)(w * 4), (i32)(h * 4)); mix(s); mix(tbx_theme_generation);
    mix_text(t);
}
static void h_origin(float x, float y)
{
    mix(26); M2((i32)(x * 4), (i32)(y * 4));
}
static void h_edge_tab(int r, int c, int rows, bool open)
{
    mix(23); M2(r, c); M2(rows, open);
}
static int h_choice(int r, int c, int n, bool radio, bool on, const char *t, int s)
{
    mix(10); M2(r, c); M2(n, s); M2(radio, on); mix_text(t);
    if (n <= 0)
        return 0;
    int w = 4 + cells_of(t);
    return w < n ? w : n;
}
static void h_dropdown(int r, int c, int n, const char *t, int s) { mix(11); M2(r, c); M2(n, s); mix_text(t); }
static void h_dropdown_item(int r, int l, int w, const char *t, bool tick, bool lit)
{
    mix(12); M2(r, l); M2(w, tick); mix(lit); mix_text(t); mix_text(tbx_match);
}
static void h_list_row(int r, int c, int n, int look) { mix(13); M2(r, c); M2(n, look); }
static int h_list_cell(int r, int c, int m, const char *t, int col, int look)
{
    mix(14); M2(r, c); M2(m, col); mix(look); mix_text(t); mix_text(tbx_match);
    return message_cells(t, m);
}
static int h_list_icon(int r, int c, const struct ink_picture *icon, int look)
{
    mix(19); M2(r, c); mix((u64)(usize)icon); mix(look);
    return ICON_CELLS;
}
static void h_grid_item(int r, int c, int w, const char *name,
                        const struct ink_picture *icon, int look)
{
    mix(20); M2(r, c); M2(w, look); mix((u64)(usize)icon); mix_text(name);
}
static void h_grid_item_at(float x, float y, float w, const char *name,
                           const struct ink_picture *icon, int look)
{
    mix(22); M2((i32)(x * 4), (i32)(y * 4)); M2((i32)(w * 4), look);
    mix((u64)(usize)icon); mix_text(name);
}
static void h_text_area(int r, int c, int n, int k, int look) { mix(15); M2(r, c); M2(n, k); mix(look); }
static void h_field_ends(int r, int c, int n, int look) { mix(16); M2(r, c); M2(n, look); }
static void h_line_number(int r, int c, int w, const char *t, int mark, int tc)
{
    mix(17); M2(r, c); M2(w, mark); mix(tc); mix_text(t);
}
static void h_character(int r, int c, int s, u32 ch, int look) { mix(18); M2(r, c); M2(s, ch); mix(look); }
static void h_scroll_pill(float x, float y, float w, float h, int alpha, u32 glow)
{
    mix(21); M2((i32)(x * 4), (i32)(y * 4)); M2((i32)(w * 4), (i32)(h * 4)); M2(alpha, glow);
}

const struct tbp_drawing tbp_summing = {
    .clear = h_clear,
    .cursor = h_cursor,
    .full_frame = h_frame,
    .floating_frame = h_floating,
    .menu_bar = no_menu_bar,
    .menu_title = no_menu_title,
    .menu_box = no_menu_box,
    .menu_separator = no_menu_separator,
    .menu_item = no_menu_item,
    .more = h_more,
    .alert_box = h_alert_box,
    .message = h_message,
    .label = h_label,
    .tab = h_tab,
    .bar = h_bar,
    .button = h_button,
    .label_at = h_label_at,
    .button_at = h_button_at,
    .origin = h_origin,
    .edge_tab = h_edge_tab,
    .choice = h_choice,
    .dropdown = h_dropdown,
    .dropdown_item = h_dropdown_item,
    .list_row = h_list_row,
    .list_cell = h_list_cell,
    .list_icon = h_list_icon,
    .grid_item = h_grid_item,
    .grid_item_at = h_grid_item_at,
    .text_area = h_text_area,
    .field_ends = h_field_ends,
    .line_number = h_line_number,
    .character = h_character,
    .scroll_pill = h_scroll_pill,
};

void tbgd_sum_start(void) { sum = 0xcbf29ce484222325ull; }
u64  tbgd_sum(void) { return sum; }


/* ---- A title bar, as the window server draws one ----
 * For a picture of a window inside another (Tinker Workshop's Live
 * pane): the person's title bar theme from System/Themes/Title Bars, or
 * the built-in pinstripes with None. Sizes as the window server's. */

static ink_picture *bar_theme;
static char bar_read[160];

static void read_bar_theme(void)
{
    char name[64];
    tb_theme_name(TB_THEME_TITLE_BAR, name, sizeof(name));   /* the person's (look.c) */
    bool light = tb_look_light();
    gs_settings *s = gs_settings_open(GS_SYSTEM_SETTINGS);
    int colour = gs_settings_colour(s, GS_SET_COLOUR, 5);
    gs_settings_close(s);
    char key[160];
    snprintf(key, sizeof(key), "%s|%d|%d", name, light, colour);
    if (strcmp(key, bar_read) == 0)
        return;
    strlcpy(bar_read, key, sizeof(bar_read));
    ink_dispose_picture(bar_theme);
    bar_theme = NULL;
    struct gs_volume_info vol;
    if (strcasecmp(name, GS_NONE) == 0 || gs_volume(&vol) != GS_OK)
        return;
    char path[300], why[120];
    snprintf(path, sizeof(path), "/%s/%s/%s", vol.name, TITLE_BAR_THEMES_FOLDER, name);
    ink_named_colour given[1] = { { "--accent", INK_HEX(rainbow[colour >= 0 && colour < 6 ? colour : 5]) } };
    ink_picture_settings set = { given, 1, light };
    bar_theme = ink_open_picture_with(path, &set, why, sizeof(why));
    ink_text_style st;
    if (bar_theme && (ink_find_piece(bar_theme, "bar", NULL, 2) < 0 || ink_find_piece(bar_theme, "close", NULL, 2) < 0 ||
                      !ink_find_text_sample(bar_theme, "title", NULL, &st))) {
        ink_dispose_picture(bar_theme);
        bar_theme = NULL;
    }
}

static void bar_piece_at(ink_canvas *c, const char *name, float x, float y, float w, float h)
{
    int k = ink_find_piece(bar_theme, name, NULL, c->scale);
    if (k >= 0)
        ink_draw_piece(c, bar_theme, k, x, y, w, h, 1.0f);
}

void tb_draw_title_bar(struct ink_canvas *c, float x, float y, float w, const char *title, bool resizable)
{
    const float bar_h = 28, box = 14, box_in = 12, box_top = 8, gap = 6;
    if (!c || !font)
        return;
    read_bar_theme();
    float cx = x + box_in, zx = x + w - box_in - box, fx = zx - gap - box, by = y + box_top;
    if (bar_theme) {
        bar_piece_at(c, "bar", x, y, w, bar_h);
        ink_text_style st;
        if (title && title[0] && ink_find_text_sample(bar_theme, "title", NULL, &st)) {
            char t[200];
            if (st.upper)
                ink_text_upper(title, t, sizeof(t));
            else
                strlcpy(t, title, sizeof(t));
            float tw = ink_text_width(font, st.size, t);
            if (tw <= w - 2 * (box_in + 2 * box + gap) - 12) {
                float a, d;
                ink_font_metrics(font, st.size, &a, &d, NULL);
                ink_text(c, font, st.size, floorf(x + (w - tw) / 2), floorf(y + bar_h / 2 + a * 0.35f), t, st.colour);
            }
        }
        bar_piece_at(c, "close", cx, by, box, box);
        if (resizable) {
            bar_piece_at(c, "full", fx, by, box, box);
            bar_piece_at(c, "tuck", zx, by, box, box);
        }
        return;
    }
    /* Built in: the pinstripes either side of the title. */
    ink_round_rect(c, x, y, w, bar_h + 8, 8, CONTROL);
    ink_rect(c, x, y + bar_h, w, 8, BACK);
    float tw = title && title[0] ? ink_text_width(font, 12, title) : 0;
    float in = 36, right_in = in + (resizable ? box + gap : 0);
    if (tw > w - 2 * in - 20)
        tw = 0;
    float tx = floorf(x + (w - tw) / 2);
    if (tw > 0)
        ink_text(c, font, 12, tx, y + 19, title, WHITE);
    float le = tw > 0 ? tx - 10 : x + w - right_in, rs = tw > 0 ? tx + tw + 10 : le;
    for (int i = 0; i < 6; i++) {
        float sy = y + 6 + i * 3.5f;
        if (le > x + in)
            ink_rect(c, x + in, sy, le - (x + in), 1.5f, INK_HEX(rainbow[i]));
        if (x + w - right_in > rs)
            ink_rect(c, rs, sy, x + w - right_in - rs, 1.5f, INK_HEX(rainbow[i]));
    }
    const u32 boxes[3] = { rainbow[3], rainbow[5], rainbow[0] };
    float bx[3] = { cx, fx, zx };
    for (int i = 0; i < (resizable ? 3 : 1); i++)
    {
        ink_round_rect(c, bx[i], by, box, box, 2, INK_HEX(boxes[i]));
        ink_round_rect(c, bx[i] + 1.5f, by + 1.5f, box - 3, box - 3, 1, CONTROL);
    }
}
