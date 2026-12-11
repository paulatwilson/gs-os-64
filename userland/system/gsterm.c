/* GS/Term: the CLI on the screen.
 *
 * One for each person, a Toolbox program with a window for each of
 * their shells (desktop-spec, "Stage 8"); login starts it. On the
 * desktop the windows are framed; in CLI mode (`--cli`) they fill the
 * screen in our own font, Ada.64 Mono, at 26 points, as the CLI always
 * looked. A small terminal of our own (desktop-spec.md, stage 5).
 *
 *   - The kernel gives each window a copy of everything printed on its
 *     console (GS_CONSOLE_MIRROR naming it), and GS/Term tells the
 *     kernel the window's size, so the shell and the Toolbox lay
 *     themselves out for it.
 *   - It understands the escape codes GS/OS programs send, and no more:
 *     colours (16 and 256), bold, underline, reverse, moving the cursor,
 *     clearing, scrolling, the second screen (?1049) and saving the
 *     cursor. Anything else is quietly skipped.
 *   - Letters are drawn once each, the first time they're needed, and
 *     kept; after that a letter is just mixed onto the screen.
 *   - The cursor is GS/OS's own (toolbox-spec, "The text cursor"): the
 *     font's U+F814, the Apple IIe's checkerboard, lit while text
 *     arrives, then blinking in step with every other cursor
 *     (tb_cursor_typed, tb_cursor_lit). Its colour can
 *     be set with the usual ESC ] 12 ; #rrggbb ST and put back with
 *     ESC ] 112 ST (the shell's gold admin cursor, docs/addo-spec.md).
 *   - Keys come from the Toolbox as a terminal sends them (every Ctrl
 *     key the shell's, exactly as on the serial line); the shell
 *     ending closes its window.
 *   - Icons: `cat` sends ESC ] 6464 ; icon ; <fallback> ; <path> ST
 *     before a row's two leading spaces, and GS/Term draws the icon in
 *     those two cells. The serial line skips the code. See "Icons".
 *   - See "In windows" for how the windows work. */

#include "gs.h"
#include "ink.h"
#include "math.h"
#include "windowserver.h"                 /* WS_TITLE_MAX */
#include "icons.h"
#include "keyboard.h"

#define FONT_PATH   "System/Fonts/Ada.64 Mono"
#define FONT_SIZE   26.0f
#define WOZ_PATH    "System/Fonts/Woz.40"  /* GS/BASIC's 40 and 80 columns */
#define BACKGROUND  0x1c1c24u              /* as the startup screen */
#define FOREGROUND  0xdcdcdcu
#define FRAME_MS    16
#define CURSOR_CODE 0xF814                 /* GS/OS's cursor (cursor.c) */
#define MAX_ROWS    200
#define MAX_COLS    400
#define MIRROR_READ 16384                  /* as much as the kernel keeps */

/* ---- The screen and the font ---- */

static ink_canvas canvas;
static ink_font *font;
static ink_font *woz;                      /* Woz.40: 7 x 8 dots a letter; NULL if missing */
static ink_font *letter_font;              /* the font of the layout in use */
static int cw, ch, base;                   /* a cell, and its baseline, in dots */
static int left, top;                      /* where the grid starts, in dots */
static int rows, cols;
static int win_console = -1;               /* the shell in use's console; -1 none */
static void screen_show(u32 x, u32 y, u32 w, u32 h);

/* Text sizes (ESC ] 6464 ; text, docs/basic-spec.md). Full is our own
 * size. 80 x 24 has letters as big as fit; 40 x 24 has the same letters
 * twice as wide, so both fill the same box, like an Apple II screen. The
 * second screen (?1049, the task menu's) is always Full. */
struct layout {
    int cols, rows, cw, ch, base, left, top;
    int wide;                              /* 2: each letter drawn twice as wide */
    int tall;                              /* each letter row drawn this many times */
    float size;                            /* the font's size, in points */
    int id;                                /* 0 Full, 1 the other size (for the letter cache) */
    ink_font *font;                        /* Ada.64 Mono, or Woz.40 for GS/BASIC */
};
static struct layout full_layout, main_layout;
static int wide = 1, tall = 1, size_id;
static float font_size = FONT_SIZE;
static usize grid_cells;                   /* room in each grid */

static int sel_a, sel_b;                   /* picked text (see "Picking text") */

static void use_layout(const struct layout *l)
{
    sel_a = sel_b = 0;                     /* a new grid: what was picked is let go */
    cols = l->cols;
    rows = l->rows;
    cw = l->cw;
    ch = l->ch;
    base = l->base;
    left = l->left;
    top = l->top;
    wide = l->wide;
    tall = l->tall;
    font_size = l->size;
    letter_font = l->font;
    size_id = l->id;
}

/* Each letter drawn once: how much of each dot it covers (0 to 255). */
#define CACHE 1024
static struct {
    u32 code;
    u8 *cover;
    int lw, lh;                            /* kept by the size drawn, as several */
    float size;                            /* windows may have different sizes */
    ink_font *font;
} cache[CACHE];

static void forget_letters(void)
{
    for (int i = 0; i < CACHE; i++) {
        free(cache[i].cover);
        cache[i].cover = NULL;
    }
}

static const u8 *letter(u32 code)
{
    if (code != ' ' && !ink_font_has(letter_font, code))
        code = '?';
    u32 key = code | (u32)size_id << 24;   /* one letter at each size */
    int lw = cw / wide, lh = ch / tall;    /* drawn once, at the usual size */
    u32 i = ((key ^ (u32)lw << 21 ^ (u32)lh << 11) * 2654435761u) % CACHE;
    for (int n = 0; n < CACHE; n++, i = (i + 1) % CACHE) {
        if (cache[i].cover && cache[i].code == key && cache[i].lw == lw && cache[i].lh == lh &&
            cache[i].size == font_size && cache[i].font == letter_font)
            return cache[i].cover;
        if (!cache[i].cover)
            break;
    }
    if (cache[i].cover)                    /* full (it never should be) */
        return NULL;
    u32 *dots = calloc((usize)lw * lh, 4);
    u8 *cover = malloc((usize)lw * lh);
    if (!dots || !cover) {
        free(dots);
        free(cover);
        return NULL;
    }
    char text[5];
    int len = 0;                           /* UTF-8 */
    if (code < 0x80) {
        text[len++] = (char)code;
    } else if (code < 0x800) {
        text[len++] = (char)(0xc0 | code >> 6);
        text[len++] = (char)(0x80 | (code & 0x3f));
    } else if (code < 0x10000) {
        text[len++] = (char)(0xe0 | code >> 12);
        text[len++] = (char)(0x80 | ((code >> 6) & 0x3f));
        text[len++] = (char)(0x80 | (code & 0x3f));
    } else {
        text[len++] = (char)(0xf0 | code >> 18);
        text[len++] = (char)(0x80 | ((code >> 12) & 0x3f));
        text[len++] = (char)(0x80 | ((code >> 6) & 0x3f));
        text[len++] = (char)(0x80 | (code & 0x3f));
    }
    text[len] = 0;
    ink_canvas c;
    int ls = letter_font == woz ? 1 : canvas.scale;   /* Woz.40: one pixel a dot */
    ink_canvas_init(&c, dots, lw, lh, lw, ls);
    ink_text(&c, letter_font, font_size, 0, (float)(base / tall) / ls, text, INK_HEX(0xffffff));
    for (int k = 0; k < lw * lh; k++)
        cover[k] = (u8)(dots[k] >> 8);     /* white on black: any channel will do */
    free(dots);
    cache[i].code = key;
    cache[i].cover = cover;
    cache[i].lw = lw;
    cache[i].lh = lh;
    cache[i].size = font_size;
    cache[i].font = letter_font;
    return cover;
}

/* ---- Colours ---- */

static u32 palette[256];

static void make_palette(void)
{
    static const u32 basic[16] = {
        0x000000, 0xcd3131, 0x0dbc79, 0xe5e510, 0x2472c8, 0xbc3fbc, 0x11a8cd, 0xe5e5e5,
        0x666666, 0xf14c4c, 0x23d18b, 0xf5f543, 0x3b8eea, 0xd670d6, 0x29b8db, 0xffffff,
    };
    static const u8 level[6] = { 0, 95, 135, 175, 215, 255 };
    for (int i = 0; i < 16; i++)
        palette[i] = basic[i];
    for (int i = 0; i < 216; i++)
        palette[16 + i] = (u32)level[i / 36] << 16 | (u32)level[i / 6 % 6] << 8 | level[i % 6];
    for (int i = 0; i < 24; i++) {
        u32 g = (u32)(8 + 10 * i);
        palette[232 + i] = g << 16 | g << 8 | g;
    }
}

/* ---- The grid ---- */

#define BOLD      1
#define UNDERLINE 2
#define REVERSE   4

struct cell {
    u32 code, fg, bg;
    u8 attr;
    u8 part;                               /* an icon's left (0) or right (1) half, | ICON_LINK */
    u16 icon;                              /* 0, or an icon slot + 1 ("Icons") */
};

struct grid { struct cell *cells; };
static struct grid screens[2];             /* the main screen and the second (?1049) */
static int which;                          /* which one is showing */
static bool dirty[MAX_ROWS];

/* The pen: the cursor and the colours letters are drawn in. */
static struct pen {
    int row, col;
    u32 fg, bg;                            /* RGB; fg_index -1 = not a palette colour */
    int fg_index;
    u8 attr;
    bool wrap_next;                        /* at the right edge: wrap before the next letter */
} pen, saved, saved_main;
static bool wrap = true, show_cursor = true;
static u32 cursor_colour = FOREGROUND;
static int scroll_top, scroll_bottom;      /* the scrolling area, rows inclusive */

static struct cell *at(int r, int c) { return &screens[which].cells[r * cols + c]; }

static int icon_waiting, icon_half;        /* the next two letters' icon (slot + 1) */
static bool icon_link;                     /* ...with the JumpLink badge */
#define ICON_LINK 2                        /* in a cell's part: draw the badge */

/* ---- Picking text (Paul, 9 Dec 2026) ----
 * As in any modern terminal: drag to pick letters, double-click a word,
 * triple-click a line, Shift-click to stretch. Copy (the system key and
 * C, or the right-click menu) puts the picked text in the Scrap; Select
 * All picks the whole screen. Positions are between letters, counted
 * row * cols + col; the picked text is [sel_from, sel_to). It moves up
 * with the text as the screen scrolls, and is let go when the letters
 * under it change, the screen is cleared or the grid changes size. */

#define CONTINUES 0x80                     /* a row's last cell's attr: the row wrapped onto the next */
#define SELECT_BG 0x2a6fb0u                /* picked letters: white on blue */
#define SELECT_FG 0xffffffu

static int sel_unit;                       /* 1 letters, 2 words, 3 lines: clicks in a row */
static int sel_u0, sel_u1;                 /* the word or line first clicked, which a drag keeps */
static u64 click_time;
static int click_at, clicks;               /* the cell last clicked, and how many in a row */

static int sel_from(void) { return sel_a < sel_b ? sel_a : sel_b; }
static int sel_to(void)   { return sel_a < sel_b ? sel_b : sel_a; }
static bool any_picked(void) { return sel_a != sel_b; }

static void sel_dirty(int from, int to)
{
    for (int r = from / cols; to > from && r <= (to - 1) / cols && r < rows; r++)
        dirty[r] = true;
}

/* Picks from a (the anchor) to b. */
static void sel_set(int a, int b)
{
    sel_dirty(sel_from(), sel_to());
    sel_a = a;
    sel_b = b;
    sel_dirty(sel_from(), sel_to());
}

static void sel_clear(void)
{
    if (any_picked())
        sel_set(0, 0);
    sel_a = sel_b = 0;
}

/* Letters from..to (positions) are about to change: if any are picked,
 * the picked text is let go. */
static void sel_touched(int from, int to)
{
    if (any_picked() && from < sel_to() && to > sel_from())
        sel_clear();
}

static struct cell blank(void)
{
    struct cell b = { ' ', FOREGROUND, pen.bg, 0, 0, 0 };   /* cleared in the pen's background */
    return b;
}

static void clear_cells(int r, int c0, int c1)    /* c1 exclusive */
{
    struct cell b = blank();
    sel_touched(r * cols + c0, r * cols + c1);
    for (int c = c0; c < c1; c++)
        *at(r, c) = b;
    dirty[r] = true;
}

static void clear_rows(int r0, int r1)            /* r1 exclusive */
{
    for (int r = r0; r < r1; r++)
        clear_cells(r, 0, cols);
}

static void reset_pen(void)
{
    pen.fg = FOREGROUND;
    pen.bg = BACKGROUND;
    pen.fg_index = -1;
    pen.attr = 0;
}

static void reset_all(void)
{
    main_layout = full_layout;             /* both screens Full */
    use_layout(&full_layout);
    which = 0;
    reset_pen();
    pen.row = pen.col = 0;
    pen.wrap_next = false;
    saved = saved_main = pen;
    wrap = show_cursor = true;
    cursor_colour = FOREGROUND;
    scroll_top = 0;
    scroll_bottom = rows - 1;
    for (which = 1; which >= 0; which--)
        clear_rows(0, rows);
    which = 0;
}

/* Move rows r0..r1 (inclusive) up by n, blanking the bottom (n < 0: down). */
static void scroll(int r0, int r1, int n)
{
    int h = r1 - r0 + 1;
    if (any_picked()) {                    /* the picked text moves with the text */
        if (r0 != 0 || r1 != rows - 1) {
            sel_touched(r0 * cols, (r1 + 1) * cols);
        } else {
            int f = sel_from() - n * cols, t = sel_to() - n * cols, end = rows * cols;
            if (t <= 0 || f >= end) {
                sel_a = sel_b = 0;
            } else {
                bool fwd = sel_a <= sel_b;
                f = f < 0 ? 0 : f;
                t = t > end ? end : t;
                sel_a = fwd ? f : t;
                sel_b = fwd ? t : f;
                sel_u0 -= n * cols;
                sel_u1 -= n * cols;
            }
        }
    }
    if (n >= h || -n >= h) {
        clear_rows(r0, r1 + 1);
        return;
    }
    struct cell *g = screens[which].cells;
    if (n > 0) {
        memmove(&g[r0 * cols], &g[(r0 + n) * cols], (usize)(h - n) * cols * sizeof(struct cell));
        clear_rows(r1 - n + 1, r1 + 1);
    } else if (n < 0) {
        n = -n;
        memmove(&g[(r0 + n) * cols], &g[r0 * cols], (usize)(h - n) * cols * sizeof(struct cell));
        clear_rows(r0, r0 + n);
    }
    for (int r = r0; r <= r1; r++)
        dirty[r] = true;
}

static void line_feed(void)
{
    icon_waiting = 0;                      /* an icon stays on its own row */
    if (pen.row == scroll_bottom)
        scroll(scroll_top, scroll_bottom, 1);
    else if (pen.row < rows - 1)
        pen.row++;
}

static void put_letter(u32 code)
{
    if (pen.wrap_next) {
        at(pen.row, cols - 1)->attr |= CONTINUES;   /* for copying: no new line here */
        pen.col = 0;
        line_feed();
        pen.wrap_next = false;
    }
    sel_touched(pen.row * cols + pen.col, pen.row * cols + pen.col + 1);
    struct cell *k = at(pen.row, pen.col);
    k->code = code;
    k->fg = pen.fg;
    k->bg = pen.bg;
    k->attr = pen.attr;
    k->icon = (u16)icon_waiting;
    k->part = (u8)(icon_half | (icon_waiting && icon_link ? ICON_LINK : 0));
    if (icon_waiting && ++icon_half == 2)
        icon_waiting = 0;
    dirty[pen.row] = true;
    if (pen.col < cols - 1)
        pen.col++;
    else if (wrap)
        pen.wrap_next = true;
}

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void move_to(int r, int c)
{
    pen.row = clamp(r, 0, rows - 1);
    pen.col = clamp(c, 0, cols - 1);
    pen.wrap_next = false;
}

/* ---- Text sizes and pictures (ESC ] 6464, docs/basic-spec.md) ----
 * GS/BASIC keeps the real picture. We keep a copy of each console's,
 * with its text size, so it comes back when that console does. A
 * picture is a grid of colour numbers that fills the text's box, so
 * Lo-Res dots are wider than tall, as on an Apple II. Mixed mode shows
 * the bottom 4 text rows under it.
 *
 * A console has five pictures, each made when first used: Lo-Res (0),
 * the two Hi-Res pages (1 and 2), Double Lo-Res (3) and Double Hi-Res
 * (4). One shows; clear, plot and line draw on the one `draw;<n>`
 * names, so a program can draw on a page while the other shows.
 *
 * Double Hi-Res is kept as 140 x 192 colours (Lo-Res numbers), 4 dots
 * each, and shows in colour or as 560 black and white dots. Colour N
 * lights dot d of its 4 when bit (d + 1) % 4 of N is set: magenta (1)
 * is the 4th dot and dark blue (2) the 1st, as on an Apple IIe. Page 5
 * in `draw;5` is the same picture, but plot and line work on its 560
 * single dots (colour 0 off, anything else on).
 *
 * Super Hi-Res (page 6) is kept as the IIgs keeps it, bank $E1's $2000
 * to $9FFF: 200 lines of 160 bytes, a control byte for each line ($9D00)
 * and 16 palettes ($9E00). `shr;<offset>;<hex>` writes bytes there. A
 * line's control byte picks its palette and, with bit 7, 640 dots (2
 * bits each) instead of 320 (4 bits each). It shows 640 dots wide, so a
 * 320 dot is two. `draw;6` plots in 320 dots, `draw;7` in 640. */

#define CONSOLES 16
#define PAGES 7                            /* Lo-Res, Hi-Res 1 and 2, Double Lo-Res and Hi-Res, Super Hi-Res */
#define DOTS_PAGE 5                        /* draw;5: Double Hi-Res, one dot at a time */
#define SHR 6                              /* Super Hi-Res; draw;7 is it in 640 dots */
#define SHR_BYTES 0x8000
#define SHR_DOTS 32000                     /* bytes of dots; then the control bytes and palettes */
#define MOST_DOTS (640 * 200)

static int page_w(int k) { return k == 0 ? 40 : k <= 2 ? 280 : k == 3 ? 80 : k == 4 ? 140 : k == 6 ? 320 : k == 7 ? 640 : 560; }
static int page_h(int k) { return k == 0 || k == 3 ? 48 : k >= SHR ? 200 : 192; }
static int store_of(int k) { return k == DOTS_PAGE ? 4 : k == 7 ? SHR : k; }   /* the page that keeps k's dots */

/* Super Hi-Res dot x of 640 on line y, as a colour. */
static u32 shr_colour(const u8 *m, int x, int y)
{
    static const u8 group[4] = { 8, 12, 0, 4 };   /* 640 dots: which 4 of the palette */
    int scb = m[0x7d00 + y], b = m[y * 160 + x / 4], i;
    if (scb & 0x80)
        i = (b >> (6 - 2 * (x & 3)) & 3) + group[x & 3];
    else
        i = x & 2 ? b & 15 : b >> 4;
    const u8 *c = &m[0x7e00 + (scb & 15) * 32 + i * 2];
    u32 r = c[1] & 15, g = c[0] >> 4, bl = c[0] & 15;
    return 0xff000000u | r * 17 << 16 | g * 17 << 8 | bl * 17;
}
static bool dot_lit(const u8 *colours, int x, int y)   /* Double Hi-Res dot x of 560 */
{
    return colours[y * 140 + x / 4] >> ((x + 1) & 3) & 1;
}

static struct picture {
    bool on;                               /* showing, not text */
    bool mixed;
    bool mono;                             /* Double Hi-Res in black and white */
    int shown;                             /* which page shows */
    int aim;                               /* which page clear, plot and line draw on */
    int w, h;                              /* the shown page's size, in dots */
    u8 *dots;                              /* the shown page */
    u8 *changed;                           /* its dots to draw again: 1 each */
    u8 *pages[PAGES];
    int text_cols, text_rows;              /* 0 x 0: Full */
} pictures[CONSOLES], *pic = &pictures[0];

static const u32 lores_colours[16] = {     /* as jsbasic's */
    0x000000, 0xe31e60, 0x604ebd, 0xff44fd, 0x00a360, 0x9c9c9c, 0x14cffd, 0xd0c3ff,
    0x607203, 0xff6a3c, 0x9c9c9c, 0xffa0d0, 0x14f53c, 0xd0dd8d, 0x72ffd0, 0xffffff,
};

static const u32 hires_colours[8] = {      /* as jsbasic's hires.js */
    0x000000, 0x14f53c, 0xff44fd, 0xffffff, 0x000000, 0xff6a3c, 0x14cffd, 0xffffff,
};

static bool repaint_all;                   /* everything, at the next draw */
static bool pic_dirty;
static int pd_x0, pd_y0, pd_x1, pd_y1;     /* dots to draw again (x1, y1 just past) */

static void repaint(void)
{
    repaint_all = true;
    for (int r = 0; r < rows; r++)
        dirty[r] = true;
}

static bool picture_showing(void) { return which == 0 && pic->on && pic->dots; }

static int hidden_rows(void)               /* text rows under the picture */
{
    if (!picture_showing())
        return 0;
    return pic->mixed ? (rows > 4 ? rows - 4 : 0) : rows;
}

static void touch(int x0, int y0, int x1, int y1)   /* inclusive, any order */
{
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    x0 = clamp(x0, 0, pic->w - 1);
    x1 = clamp(x1, 0, pic->w - 1) + 1;
    y0 = clamp(y0, 0, pic->h - 1);
    y1 = clamp(y1, 0, pic->h - 1) + 1;
    if (!pic_dirty) {
        pd_x0 = x0, pd_y0 = y0, pd_x1 = x1, pd_y1 = y1;
        pic_dirty = true;
        return;
    }
    if (x0 < pd_x0) pd_x0 = x0;
    if (y0 < pd_y0) pd_y0 = y0;
    if (x1 > pd_x1) pd_x1 = x1;
    if (y1 > pd_y1) pd_y1 = y1;
}

/* A font size's cell. */
static void measure(struct layout *l, float size)
{
    float ascent, descent;
    ink_font_metrics(font, size, &ascent, &descent, NULL);
    int s = canvas.scale;
    l->size = size;
    l->cw = (int)floorf(ink_text_width(font, size, "M") * s + 0.5f) * l->wide;
    l->base = (int)floorf(ascent * s + 0.5f);
    l->ch = l->base + (int)floorf(descent * s + 0.5f);
}

static void place(struct layout *l)        /* in the middle of the screen */
{
    l->left = (canvas.width - l->cols * l->cw) / 2;
    l->top = (canvas.height - l->rows * l->ch) / 2;
}

/* GS/BASIC's sizes in Woz.40, as an Apple IIe: 7 x 8 dots a letter,
 * 80 columns at whole pixels a dot, 40 columns the same letters twice as
 * wide. Dots are a little wider than tall (6 x 5 pixels in 40 columns at
 * 1080p), so 40 x 24 is 280 x 192 dots, as the Hi-Res picture. Each dot
 * is drawn from one pixel of the letter, so it stays sharp. 0 if the
 * screen is too small or there is no Woz.40. */
static int woz_layout(struct layout *l, int c, int r)
{
    if (!woz)
        return 0;
    int kx = canvas.width / (80 * 7);              /* pixels a dot across, in 80 columns */
    int ky = canvas.height / (r * 8);
    int most = (kx * 10 + 3) / 6;                  /* no taller than 40 columns' 6 x 5 */
    if (ky > most)
        ky = most;
    if (kx < 1 || ky < 1)
        return 0;
    float ascent, descent;
    ink_font_metrics(woz, 8.0f, &ascent, &descent, NULL);
    l->font = woz;
    l->size = 8.0f;                                /* an em is 8 pixels: one a dot */
    l->wide = c <= 40 ? 2 * kx : kx;
    l->tall = ky;
    l->cw = 7 * l->wide;
    l->base = (int)floorf(ascent + 0.5f) * ky;
    l->ch = 8 * ky;
    return 1;
}

/* c x r letters, as big as fit; up to 40 columns, twice as wide. */
static void fit_layout(struct layout *l, int c, int r)
{
    static float last_size;
    l->cols = c;
    l->rows = r;
    l->id = 1;
    if (woz_layout(l, c, r)) {
        place(l);
        if (last_size != -1)
            forget_letters();                      /* Ada.64's letters at the old size */
        last_size = -1;
        return;
    }
    l->wide = c <= 40 ? 2 : 1;
    l->tall = 1;
    l->font = font;
    float kx = (float)canvas.width / ((float)l->wide * c * full_layout.cw);
    float ky = (float)canvas.height / ((float)r * full_layout.ch);
    float size = full_layout.size * (kx < ky ? kx : ky);
    measure(l, size);
    while (size > 4 && (l->cw * c > canvas.width || l->ch * r > canvas.height))
        measure(l, size -= 0.25f);
    place(l);
    if (size != last_size)
        forget_letters();                  /* the old size's letters */
    last_size = size;
}

/* The grid has just changed size: keep the text that still fits, in
 * place, so a program's output stays when it changes back. */
static void keep_text(int old_cols, int old_rows)
{
    struct cell *g = screens[0].cells;
    int keep_rows = old_rows < rows ? old_rows : rows;
    int keep_cols = old_cols < cols ? old_cols : cols;
    struct cell b = blank();
    for (int i = 0; i < keep_rows; i++) {
        int r = cols <= old_cols ? i : keep_rows - 1 - i;   /* never over a row still to move */
        memmove(&g[r * cols], &g[r * old_cols], (usize)keep_cols * sizeof(struct cell));
        for (int c = keep_cols; c < cols; c++)
            g[r * cols + c] = b;
    }
    for (int r = keep_rows; r < rows; r++)
        for (int c = 0; c < cols; c++)
            g[r * cols + c] = b;
}

static void set_text_size(int c, int r)
{
    if (c <= 0 || r <= 0)
        main_layout = full_layout;
    else if (c <= 80 && r <= 48 && (usize)c * r <= grid_cells)
        fit_layout(&main_layout, c, r);
    else
        return;
    pic->text_cols = c > 0 && r > 0 ? c : 0;
    pic->text_rows = c > 0 && r > 0 ? r : 0;
    if (which == 0) {
        int old_cols = cols, old_rows = rows;
        use_layout(&main_layout);
        keep_text(old_cols, old_rows);
        scroll_top = 0;
        scroll_bottom = rows - 1;
        move_to(pen.row, pen.col);
    }
    repaint();
}

/* The console in front changed: the kernel clears the screen with this,
 * then plays the console's record back (console.c, redraw). */
static const char kernel_reset[] = "\x1b[?1049l\x1b[0m\x1b[?25h\x1b[?7h\x1b[2J\x1b[H";

static void front_changed(void)
{
    int f = win_console > 0 && win_console < CONSOLES ? win_console : 0;
    pic = &pictures[f];
    set_text_size(pic->text_cols, pic->text_rows);
}

static u8 *page(int k)                     /* made when first used; k < PAGES */
{
    if (!pic->pages[k])
        pic->pages[k] = calloc(k == SHR ? SHR_BYTES : (usize)page_w(k) * page_h(k), 1);
    return pic->pages[k];
}

/* Show page k. Only a Hi-Res page flip with the same mixed setting
 * skips the full repaint: its dots are just all drawn again. */
static void show_page(int k, bool mixed, bool mono)
{
    bool flip = pic->on && (pic->shown == 1 || pic->shown == 2) && (k == 1 || k == 2) &&
                pic->mixed == mixed;
    u8 *d = page(k);
    if (!pic->changed)
        pic->changed = calloc(MOST_DOTS, 1);
    if (!d || !pic->changed) {
        pic->on = false;
        repaint();
        return;
    }
    pic->on = true;
    pic->mixed = mixed;
    pic->shown = k;
    pic->dots = d;
    pic->mono = k == 4 && mono;
    pic->w = pic->mono ? 560 : k == SHR ? 640 : page_w(k);
    pic->h = page_h(k);
    pic_dirty = false;                     /* the old page's area may not fit this one */
    memset(pic->changed, 1, (usize)pic->w * pic->h);
    touch(0, 0, pic->w - 1, pic->h - 1);
    if (!flip)
        repaint();
}

static u8 *aim_dots;                       /* the page being drawn on */
static int aim_w, aim_h;
static bool aim_shown;

static bool aim_single;                    /* draw;5: one Double Hi-Res dot at a time */
static int aim_page;                       /* as draw; named it */

/* x in the aimed page's dots, to the shown page's (which may be 140 or
 * 560 wide for the same Double Hi-Res picture). */
static int shown_x(int x) { return x * pic->w / aim_w; }

static void set_dot(int x, int y, int colour)
{
    if (x >= 0 && y >= 0 && x < aim_w && y < aim_h) {
        if (aim_page == SHR) {             /* 320 dots: 4 bits each, left one high */
            u8 *b = &aim_dots[y * 160 + x / 2];
            *b = x & 1 ? (u8)((*b & 0xf0) | (colour & 15)) : (u8)((*b & 0x0f) | (colour & 15) << 4);
        } else if (aim_page == 7) {        /* 640 dots: 2 bits each */
            u8 *b = &aim_dots[y * 160 + x / 4];
            int s = 6 - 2 * (x & 3);
            *b = (u8)((*b & ~(3 << s)) | (colour & 3) << s);
        } else if (aim_single) {
            u8 *c = &aim_dots[y * 140 + x / 4], bit = (u8)(1 << ((x + 1) & 3));
            *c = colour ? *c | bit : *c & (u8)~bit;
        } else {
            aim_dots[y * aim_w + x] = (u8)colour;
        }
        if (aim_shown) {
            int x0 = shown_x(x), x1 = shown_x(x + 1);
            do
                pic->changed[y * pic->w + x0] = 1;
            while (++x0 < x1);
        }
    }
}

/* The same dots as jsbasic's plot_to, so HSCRN in GS/BASIC matches. */
static void draw_line(int x0, int y0, int x1, int y1, int colour)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (int n = 0; n < 100000; n++) {
        set_dot(x0, y0, colour);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * err;
        if (e2 > dy) err += dy, x0 += sx;
        if (e2 < dx) err += dx, y0 += sy;
    }
}

static int hex_digit(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 :
           c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* shr;<offset>;<hex>: bytes into Super Hi-Res, from offset (0 is $2000
 * of bank $E1). A control byte or palette colour changes many dots, so
 * then the whole picture is drawn again. */
static void shr_bytes(const char *s)
{
    u8 *m = page(SHR);
    int off = 0;
    while (*s >= '0' && *s <= '9' && off < SHR_BYTES)
        off = off * 10 + (*s++ - '0');
    if (!m || *s++ != ';')
        return;
    int first = off;
    for (; off < SHR_BYTES; off++, s += 2) {
        int h = hex_digit(s[0]), l = h < 0 ? -1 : hex_digit(s[1]);
        if (l < 0)
            break;
        m[off] = (u8)(h << 4 | l);
    }
    if (!(pic->on && pic->shown == SHR && pic->dots == m) || off == first)
        return;
    if (off > SHR_DOTS) {
        memset(pic->changed, 1, (usize)pic->w * pic->h);
        touch(0, 0, pic->w - 1, pic->h - 1);
        return;
    }
    for (int i = first; i < off; i++)
        memset(&pic->changed[i / 160 * 640 + i % 160 * 4], 1, 4);
    touch(first % 160 * 4, first / 160, (off - 1) % 160 * 4 + 3, (off - 1) / 160);
    if (off / 160 != first / 160)          /* more than one line: all of them, side to side */
        touch(0, first / 160, 639, (off - 1) / 160);
}

/* ---- Icons (ESC ] 6464 ; icon ; <fallback> ; <path> ST) ----
 * The next two letters (cat's two leading spaces) show the icon instead.
 * Only icon files are drawn: those in System/Icons, or a package's Icon
 * (gs_is_icon_path), SVG and 64 KB at most. If Ink can't read one, the
 * standard icon named by <fallback> (App, Folder or Document) is drawn.
 * <fallback> ending ",link" marks a JumpLink: the icon gets the arrow badge.
 * Each icon is read once, kept by path and modified date, and drawn once
 * for each cell size and background, then copied into cells. */

#define ICON_SLOTS 64
static struct icon_slot {
    char path[320];
    u64 modified;
    ink_picture *pic;                      /* NULL: no picture (none drawn) */
    u32 *dots;                             /* drawn: dots_w x dots_h on dots_bg */
    int dots_w, dots_h;
    u32 dots_bg;
} slots[ICON_SLOTS];
static int slots_used, next_evict;

static bool icon_info(const char *path, struct gs_file_info *info)
{
    return gs_is_icon_path(path) && gs_info(path, info) == GS_OK &&
           !(info->flags & GS_FLAG_FOLDER) && !strcmp(info->type, "SVG") &&
           info->size > 0 && info->size <= GS_ICON_MAX;
}

/* A slot for this file as it is now, reading it if need be; -1: none. */
static int icon_slot(const char *path)
{
    struct gs_file_info info;
    if (strlen(path) >= sizeof(slots[0].path) || !icon_info(path, &info))
        return -1;
    int i = -1;
    for (int n = 0; n < slots_used && i < 0; n++)
        if (!strcmp(slots[n].path, path)) {
            if (slots[n].modified == info.modified)
                return slots[n].pic ? n : -1;
            i = n;                         /* changed: read it again, in its slot */
        }
    if (i < 0)
        i = slots_used < ICON_SLOTS ? slots_used++ : next_evict++ % ICON_SLOTS;
    struct icon_slot *k = &slots[i];
    if (k->pic)
        ink_dispose_picture(k->pic);
    free(k->dots);
    memset(k, 0, sizeof(*k));
    for (int g = 0; g < 2; g++)            /* cells still showing the old one forget it */
        for (usize n = 0; n < grid_cells; n++)
            if (screens[g].cells[n].icon == i + 1)
                screens[g].cells[n].icon = 0;
    strlcpy(k->path, path, sizeof(k->path));
    k->modified = info.modified;
    char why[80];
    k->pic = ink_open_picture(path, why, sizeof(why));
    return k->pic ? i : -1;
}

static void icon_code(char *s)             /* after "icon;": <fallback>;<path> */
{
    char *path = strchr(s, ';');
    if (!path)
        return;
    *path++ = 0;
    char *comma = strchr(s, ',');
    icon_link = comma && !strcmp(comma, ",link");
    if (comma)
        *comma = 0;
    int i = icon_slot(path);
    if (i < 0 && s[0] && !strchr(s, '/')) {
        char standard[400];
        gs_standard_icon(s, standard, sizeof(standard));
        i = icon_slot(standard);
    }
    icon_waiting = i + 1;                  /* none (0) still takes the two cells' place */
    icon_half = 0;
}

/* The JumpLink badge, as Scout draws it: a white square with a blue bent
 * arrow, at the bottom left of the icon's left cell (cell: its top left). */
static void link_badge(u32 *cell)
{
    int s = canvas.scale;
    float size = (float)(ch < 2 * cw ? ch : 2 * cw) / s * .42f;
    float x = 0, y = (float)ch / s - size;
    ink_canvas c;
    ink_canvas_init(&c, cell, cw, ch, canvas.stride, s);
    ink_colour white = INK_HEX(0xffffff), blue = INK_HEX(0x009ddc);
    ink_round_rect(&c, x, y, size, size, size / 5, white);
    ink_rect(&c, x + size * .18f, y + size * .35f, size * .16f, size * .45f, blue);
    ink_rect(&c, x + size * .18f, y + size * .35f, size * .5f, size * .16f, blue);
    ink_path *arrow = ink_new_path();
    if (arrow) {
        ink_move_to(arrow, x + size * .55f, y + size * .12f);
        ink_line_to(arrow, x + size * .88f, y + size * .42f);
        ink_line_to(arrow, x + size * .55f, y + size * .73f);
        ink_fill_path(&c, arrow, blue);
        ink_dispose_path(arrow);
    }
}

/* The icon drawn two cells wide and one high, on this background. */
static const u32 *icon_dots(int slot, u32 bg)
{
    struct icon_slot *k = &slots[slot];
    int w = 2 * cw, h = ch;
    if (!k->pic)
        return NULL;
    if (k->dots && k->dots_w == w && k->dots_h == h && k->dots_bg == bg)
        return k->dots;
    free(k->dots);
    k->dots = malloc((usize)w * h * 4);
    if (!k->dots)
        return NULL;
    k->dots_w = w;
    k->dots_h = h;
    k->dots_bg = bg;
    ink_canvas c;
    int s = canvas.scale;
    ink_canvas_init(&c, k->dots, w, h, w, s);
    ink_fill(&c, INK_HEX(bg & 0xffffff));
    float side = (float)(w < h ? w : h) / s;
    float margin = side / 8;               /* a little room round it, as a letter has */
    ink_draw_picture(&c, k->pic, ((float)w / s - side) / 2 + margin,
                     ((float)h / s - side) / 2 + margin, side - 2 * margin, side - 2 * margin, 1.0f);
    return k->dots;
}

/* ESC ] 12 ; #rrggbb ST sets the cursor's colour; ESC ] 112 ST puts it
 * back. Anything else is skipped. */
static void cursor_colour_code(const char *s)
{
    if (!strcmp(s, "112")) {
        cursor_colour = FOREGROUND;
        return;
    }
    if (strncmp(s, "12;#", 4) || strlen(s) != 10)
        return;
    u32 c = 0;
    for (const char *p = s + 4; *p; p++) {
        int d = *p >= '0' && *p <= '9' ? *p - '0' :
                *p >= 'a' && *p <= 'f' ? *p - 'a' + 10 :
                *p >= 'A' && *p <= 'F' ? *p - 'A' + 10 : -1;
        if (d < 0)
            return;
        c = c << 4 | (u32)d;
    }
    cursor_colour = c;
}

/* ESC ] 6464 ; <command> ; <numbers> ST */
static void picture_code(char *s)
{
    char *word[10];
    int n = 0;
    word[n++] = s;
    if (!strncmp(s, "icon;", 5)) {         /* cat's icons (see "Icons") */
        icon_code(s + 5);
        return;
    }
    if (!strncmp(s, "shr;", 4)) {          /* shr;<offset>;<hex>: Super Hi-Res bytes */
        shr_bytes(s + 4);
        return;
    }
    for (; *s && n < 10; s++)
        if (*s == ';') {
            *s = 0;
            word[n++] = s + 1;
        }
    int v[10] = { 0 };
    for (int i = 1; i < n; i++) {
        const char *p = word[i];
        bool minus = *p == '-';
        if (minus)
            p++;
        while (*p >= '0' && *p <= '9' && v[i] < 100000)
            v[i] = v[i] * 10 + (*p++ - '0');
        if (minus)
            v[i] = -v[i];
    }
    const char *cmd = word[0];
    if (!strcmp(cmd, "text") && n >= 3) {
        set_text_size(v[1], v[2]);
        return;
    }
    if (!strcmp(cmd, "mode") && n >= 2) {
        bool mixed = n >= 3 && v[2] != 0;
        if (!strcmp(word[1], "text")) {
            pic->on = false;
            pic->mixed = mixed;
            repaint();
        } else if (!strcmp(word[1], "gr")) {
            show_page(0, mixed, false);
        } else if (!strcmp(word[1], "hgr1") || !strcmp(word[1], "hgr2")) {
            show_page(word[1][3] - '0', mixed, false);
        } else if (!strcmp(word[1], "dgr")) {
            show_page(3, mixed, false);
        } else if (!strcmp(word[1], "dhgr") || !strcmp(word[1], "dhgrbw")) {
            show_page(4, mixed, word[1][4] != 0);
        } else if (!strcmp(word[1], "shr320") || !strcmp(word[1], "shr640")) {
            show_page(SHR, mixed, false);  /* each line's control byte picks 320 or 640 */
        }
        return;
    }
    if (!strcmp(cmd, "show") && n >= 2) {  /* flip Hi-Res pages */
        if (pic->on && (pic->shown == 1 || pic->shown == 2) && (v[1] == 1 || v[1] == 2))
            show_page(v[1], pic->mixed, false);
        return;
    }
    if (!strcmp(cmd, "draw") && n >= 2) {
        if (v[1] >= 0 && v[1] <= 7)
            pic->aim = v[1];
        return;
    }
    int store = store_of(pic->aim);
    aim_dots = page(store);
    if (!aim_dots)
        return;
    aim_single = pic->aim == DOTS_PAGE;
    aim_page = pic->aim;
    aim_w = page_w(pic->aim);
    aim_h = page_h(pic->aim);
    aim_shown = pic->on && pic->shown == store && pic->dots == aim_dots;
    if (!strcmp(cmd, "clear") && n >= 2) {
        int c = aim_single ? (v[1] ? 15 : 0) : v[1] & 0xff;
        if (store == SHR)
            memset(aim_dots, aim_page == 7 ? (v[1] & 3) * 0x55 : (v[1] & 15) * 0x11, SHR_DOTS);
        else
            memset(aim_dots, c, (usize)page_w(store) * aim_h);
        if (aim_shown) {
            memset(pic->changed, 1, (usize)pic->w * pic->h);
            touch(0, 0, pic->w - 1, pic->h - 1);
        }
    } else if (!strcmp(cmd, "plot") && n >= 4) {
        set_dot(v[1], v[2], v[3]);
        if (aim_shown)
            touch(shown_x(v[1]), v[2], shown_x(v[1] + 1) - 1, v[2]);
    } else if (!strcmp(cmd, "line") && n >= 6) {
        draw_line(v[1], v[2], v[3], v[4], v[5]);
        if (aim_shown) {
            int lo = v[1] < v[3] ? v[1] : v[3], hi = v[1] < v[3] ? v[3] : v[1];
            touch(shown_x(lo), v[2], shown_x(hi + 1) - 1, v[4]);
        }
    }
}

/* ---- Escape codes ---- */

enum { GROUND, ESCAPE, CSI, OSC, SKIP_ONE } state;
static int params[16], nparams;
static bool private_mode;
static char osc[400];                      /* an OSC code so far */
static int osc_len;
static u32 utf8_code;
static int utf8_left;

static int param(int i, int dflt) { return i < nparams && params[i] ? params[i] : dflt; }

static void set_colours(void)               /* SGR: ESC [ ... m */
{
    if (nparams == 0)
        nparams = 1, params[0] = 0;
    for (int i = 0; i < nparams; i++) {
        int p = params[i];
        if (p == 0)
            reset_pen();
        else if (p == 1)
            pen.attr |= BOLD;
        else if (p == 4)
            pen.attr |= UNDERLINE;
        else if (p == 7)
            pen.attr |= REVERSE;
        else if (p == 22)
            pen.attr &= (u8)~BOLD;
        else if (p == 24)
            pen.attr &= (u8)~UNDERLINE;
        else if (p == 27)
            pen.attr &= (u8)~REVERSE;
        else if (p >= 30 && p <= 37)
            pen.fg_index = p - 30, pen.fg = palette[p - 30];
        else if (p >= 90 && p <= 97)
            pen.fg_index = -1, pen.fg = palette[p - 90 + 8];
        else if (p >= 40 && p <= 47)
            pen.bg = palette[p - 40];
        else if (p >= 100 && p <= 107)
            pen.bg = palette[p - 100 + 8];
        else if (p == 39)
            pen.fg_index = -1, pen.fg = FOREGROUND;
        else if (p == 49)
            pen.bg = BACKGROUND;
        else if ((p == 38 || p == 48) && i + 2 < nparams && params[i + 1] == 5) {
            u32 colour = palette[params[i + 2] & 0xff];
            if (p == 38)
                pen.fg_index = -1, pen.fg = colour;
            else
                pen.bg = colour;
            i += 2;
        } else if ((p == 38 || p == 48) && i + 4 < nparams && params[i + 1] == 2) {
            u32 colour = (u32)(params[i + 2] & 0xff) << 16 | (u32)(params[i + 3] & 0xff) << 8 | (params[i + 4] & 0xff);
            if (p == 38)
                pen.fg_index = -1, pen.fg = colour;
            else
                pen.bg = colour;
            i += 4;
        }
    }
    /* Bold brightens the eight basic colours, as terminals do. */
    if (pen.fg_index >= 0)
        pen.fg = palette[pen.fg_index + (pen.attr & BOLD ? 8 : 0)];
}

static void set_mode(bool on)               /* ESC [ ? n h / l */
{
    if (!private_mode)
        return;
    for (int i = 0; i < nparams; i++) {
        switch (params[i]) {
        case 7:
            wrap = on;
            break;
        case 25:
            show_cursor = on;
            dirty[pen.row] = true;
            break;
        case 47: case 1047: case 1049:
            if (on == (which == 1))
                break;
            if (on) {
                saved_main = pen;
                which = 1;
                use_layout(&full_layout);
                clear_rows(0, rows);
            } else {
                which = 0;
                use_layout(&main_layout);
                pen = saved_main;
                move_to(pen.row, pen.col); /* in case the size changed meanwhile */
                if (scroll_bottom >= rows)
                    scroll_top = 0, scroll_bottom = rows - 1;
            }
            repaint();
            break;
        }
    }
}

static void csi(u8 final)
{
    int n = param(0, 1);
    switch (final) {
    case 'A': move_to(pen.row - n, pen.col); break;
    case 'B': move_to(pen.row + n, pen.col); break;
    case 'C': move_to(pen.row, pen.col + n); break;
    case 'D': move_to(pen.row, pen.col - n); break;
    case 'E': move_to(pen.row + n, 0); break;
    case 'F': move_to(pen.row - n, 0); break;
    case 'G': move_to(pen.row, n - 1); break;
    case 'd': move_to(n - 1, pen.col); break;
    case 'H': case 'f': move_to(param(0, 1) - 1, param(1, 1) - 1); break;
    case 'J': {
        int how = param(0, 0);
        if (how == 0) {
            clear_cells(pen.row, pen.col, cols);
            clear_rows(pen.row + 1, rows);
        } else if (how == 1) {
            clear_rows(0, pen.row);
            clear_cells(pen.row, 0, pen.col + 1);
        } else if (how == 2) {
            clear_rows(0, rows);
        }
        break;
    }
    case 'K': {
        int how = param(0, 0);
        clear_cells(pen.row, how == 0 ? pen.col : 0, how == 1 ? pen.col + 1 : cols);
        break;
    }
    case 'm': set_colours(); break;
    case 'h': set_mode(true); break;
    case 'l': set_mode(false); break;
    case 'r':
        scroll_top = clamp(param(0, 1) - 1, 0, rows - 1);
        scroll_bottom = clamp(param(1, rows) - 1, 0, rows - 1);
        if (scroll_bottom <= scroll_top)
            scroll_top = 0, scroll_bottom = rows - 1;
        move_to(0, 0);
        break;
    case 'S': scroll(scroll_top, scroll_bottom, n); break;
    case 'T': scroll(scroll_top, scroll_bottom, -n); break;
    case 'L':
        if (pen.row >= scroll_top && pen.row <= scroll_bottom)
            scroll(pen.row, scroll_bottom, -n);
        break;
    case 'M':
        if (pen.row >= scroll_top && pen.row <= scroll_bottom)
            scroll(pen.row, scroll_bottom, n);
        break;
    case 'P': case '@': {                  /* delete or insert letters */
        n = clamp(n, 1, cols - pen.col);
        struct cell *row = at(pen.row, 0);
        int keep = cols - pen.col - n;
        if (final == 'P') {
            memmove(&row[pen.col], &row[pen.col + n], (usize)keep * sizeof(struct cell));
            clear_cells(pen.row, cols - n, cols);
        } else {
            memmove(&row[pen.col + n], &row[pen.col], (usize)keep * sizeof(struct cell));
            clear_cells(pen.row, pen.col, pen.col + n);
        }
        break;
    }
    case 'X': clear_cells(pen.row, pen.col, clamp(pen.col + n, 0, cols)); break;
    case 's': saved = pen; break;
    case 'u': pen = saved; break;
    }
    /* 'n' (where's the cursor?) is answered by the kernel, not us. */
}

static void take(u8 b)
{
    /* Watch for the kernel's redraw: another console may be in front.
     * A string search that never looks back (Knuth-Morris-Pratt). */
    enum { RESET_LEN = sizeof(kernel_reset) - 1 };
    static int matched, fail[RESET_LEN];
    if (!fail[RESET_LEN - 1])
        for (int i = 1, k = 0; i < RESET_LEN; i++) {
            while (k && kernel_reset[i] != kernel_reset[k])
                k = fail[k - 1] < 0 ? 0 : fail[k - 1];
            if (kernel_reset[i] == kernel_reset[k])
                k++;
            fail[i] = k ? k : -1;          /* -1: worked out, and zero */
        }
    while (matched && (char)b != kernel_reset[matched])
        matched = fail[matched - 1] < 0 ? 0 : fail[matched - 1];
    if ((char)b == kernel_reset[matched] && ++matched == RESET_LEN) {
        matched = 0;
        front_changed();
    }

    switch (state) {
    case GROUND:
        if (utf8_left) {
            if ((b & 0xc0) == 0x80) {
                utf8_code = utf8_code << 6 | (b & 0x3f);
                if (--utf8_left == 0)
                    put_letter(utf8_code);
                return;
            }
            utf8_left = 0;
            put_letter('?');               /* broken UTF-8: then carry on with b */
        }
        if (b >= 0x20 && b < 0x7f) {
            put_letter(b);
        } else if (b >= 0xc0 && b < 0xf8) {
            utf8_left = b >= 0xf0 ? 3 : b >= 0xe0 ? 2 : 1;
            utf8_code = b & (0x3f >> utf8_left);
        } else if (b == 0x1b) {
            state = ESCAPE;
        } else if (b == '\r') {
            pen.col = 0;
            pen.wrap_next = false;
        } else if (b == '\n' || b == 0x0b || b == 0x0c) {
            line_feed();
            pen.wrap_next = false;
        } else if (b == '\b') {
            if (pen.col > 0)
                pen.col--;
            pen.wrap_next = false;
        } else if (b == '\t') {
            move_to(pen.row, (pen.col / 8 + 1) * 8);
        }
        return;

    case ESCAPE:
        state = GROUND;
        switch (b) {
        case '[':
            state = CSI;
            nparams = 0;
            params[0] = 0;
            private_mode = false;
            break;
        case ']': state = OSC; osc_len = 0; break;
        case '(': case ')': state = SKIP_ONE; break;
        case '7': saved = pen; break;
        case '8': pen = saved; break;
        case 'D': line_feed(); break;
        case 'E': pen.col = 0; line_feed(); break;
        case 'M':
            if (pen.row == scroll_top)
                scroll(scroll_top, scroll_bottom, -1);
            else if (pen.row > 0)
                pen.row--;
            break;
        case 'c':
            reset_all();
            pic->on = false;               /* text, at Full size */
            pic->text_cols = pic->text_rows = 0;
            repaint();
            break;
        }
        return;

    case CSI:
        if (b >= '0' && b <= '9') {
            if (nparams == 0)
                nparams = 1;
            int *p = &params[nparams - 1];
            if (*p < 10000)
                *p = *p * 10 + (b - '0');
        } else if (b == ';' || b == ':') {
            if (nparams == 0)
                nparams = 1;
            if (nparams < 16)
                params[nparams++] = 0;
        } else if (b == '?') {
            private_mode = true;
        } else if (b >= 0x40 && b <= 0x7e) {
            state = GROUND;
            csi(b);
        } else if (b == 0x1b) {
            state = ESCAPE;
        } else if (b < 0x20 || b > 0x7e) {
            state = GROUND;                /* not a code we know: drop it */
        }
        return;

    case OSC:                              /* to BEL or ESC \: ours, or skipped */
        if (b == 0x07 || b == 0x1b) {
            state = b == 0x1b ? ESCAPE : GROUND;
            if (osc_len < (int)sizeof(osc)) {
                osc[osc_len] = 0;
                if (osc_len >= 5 && !memcmp(osc, "6464;", 5))
                    picture_code(osc + 5);
                else
                    cursor_colour_code(osc);
            }
        } else if (osc_len < (int)sizeof(osc)) {
            osc[osc_len++] = (char)b;      /* too long: not ours, so skipped */
        }
        return;

    case SKIP_ONE:
        state = GROUND;
        return;
    }
}

/* ---- Drawing ---- */

static inline u32 mix(u32 bg, u32 fg, u32 a)
{
    if (a == 0)
        return 0xff000000u | bg;
    if (a == 255)
        return 0xff000000u | fg;
    u32 r = (((bg >> 16) & 0xff) * (255 - a) + ((fg >> 16) & 0xff) * a) / 255;
    u32 g = (((bg >> 8) & 0xff) * (255 - a) + ((fg >> 8) & 0xff) * a) / 255;
    u32 b = ((bg & 0xff) * (255 - a) + (fg & 0xff) * a) / 255;
    return 0xff000000u | r << 16 | g << 8 | b;
}

static bool cursor_lit;

static void draw_cell(int r, int c)
{
    struct cell *k = at(r, c);
    u32 fg = k->fg, bg = k->bg;
    if (k->attr & REVERSE) {
        u32 t = fg;
        fg = bg;
        bg = t;
    }
    if (any_picked()) {
        int i = r * cols + c;
        if (i >= sel_from() && i < sel_to()) {
            fg = SELECT_FG;
            bg = SELECT_BG;
        }
    }
    const u32 *icon = k->icon && k->icon <= slots_used ? icon_dots(k->icon - 1, bg) : NULL;
    if (icon) {
        u32 *row = canvas.pixels + (u64)(top + r * ch) * canvas.stride + left + c * cw;
        const u32 *from = icon + (k->part & 1) * cw;
        for (int y = 0; y < ch; y++, row += canvas.stride, from += 2 * cw)
            memcpy(row, from, (usize)cw * 4);
        if ((k->part & ICON_LINK) && !(k->part & 1))
            link_badge(row - (u64)ch * canvas.stride);
        return;
    }
    const u8 *cover = k->code == ' ' ? NULL : letter(k->code);
    const u8 *cursor = NULL;
    if (cursor_lit && show_cursor && r == pen.row && c == pen.col)
        cursor = letter(CURSOR_CODE);
    bool underline = k->attr & UNDERLINE;
    int line = base + canvas.scale;            /* the underline: one point below the baseline, a point thick */
    u32 *dot = canvas.pixels + (u64)(top + r * ch) * canvas.stride + left + c * cw;
    /* Each letter row is worked out once, then drawn wide times across
     * and tall times down: a screen of text is millions of dots, and a
     * flood of text redraws it every frame. */
    int lw = cw / wide;                        /* letters are kept at the usual size */
    u32 *prev = NULL;
    int prev_ly = -1;
    for (int y = 0; y < ch; y++, dot += canvas.stride) {
        int ly = y / tall;
        bool under = underline && y >= line && y < line + canvas.scale;
        if (prev && ly == prev_ly && !under) {
            memcpy(dot, prev, (usize)cw * 4);  /* the same letter row again */
            continue;
        }
        const u8 *cv = cover ? cover + ly * lw : NULL;
        const u8 *cu = cursor ? cursor + ly * lw : NULL;
        u32 *d = dot;
        for (int lx = 0; lx < lw; lx++) {
            u32 a = under ? 255 : cv ? cv[lx] : 0;
            u32 out = mix(bg, fg, a);
            if (cu && cu[lx])
                out = mix(out & 0xffffff, cursor_colour, cu[lx]);
            for (int k = 0; k < wide; k++)
                *d++ = out;
        }
        prev = under ? NULL : dot;
        prev_ly = ly;
    }
}

/* Sends a run of changed dot rows to the screen in one go: each call
 * waits on the graphics card, and Hi-Res has 192 rows. */
static int run_x0, run_x1, run_y0, run_y1 = -1;

static void show_run(void)
{
    if (run_y1 >= 0 && !repaint_all)
        screen_show((u32)run_x0, (u32)run_y0, (u32)(run_x1 - run_x0), (u32)(run_y1 - run_y0));
    run_y1 = -1;
}

/* The picture's changed dots, as blocks filling the text's box. Mixed
 * mode stops above the bottom 4 text rows. */
static void draw_picture(void)
{
    int bw = cols * cw, bh = rows * ch;
    int bottom = top + (rows - (pic->mixed ? (rows > 4 ? 4 : rows) : 0)) * ch;
    if (pd_x1 > pic->w) pd_x1 = pic->w;       /* the area may be from another console's page */
    if (pd_y1 > pic->h) pd_y1 = pic->h;
    for (int y = pd_y0; y < pd_y1; y++) {
        int y0 = top + y * bh / pic->h, y1 = top + (y + 1) * bh / pic->h;
        if (y0 >= bottom)
            break;
        if (y1 > bottom)
            y1 = bottom;
        int first = -1, last = -1;             /* this row's changed dots */
        for (int x = pd_x0; x < pd_x1; x++) {
            if (!pic->changed[y * pic->w + x])
                continue;
            pic->changed[y * pic->w + x] = 0;
            int x0 = left + x * bw / pic->w, x1 = left + (x + 1) * bw / pic->w;
            u32 colour;
            if (pic->mono) {
                colour = dot_lit(pic->dots, x, y) ? 0xffffffffu : 0xff000000u;
            } else if (pic->shown == SHR) {
                colour = shr_colour(pic->dots, x, y);
            } else {
                u8 d = pic->dots[y * pic->w + x];
                bool hi = pic->shown == 1 || pic->shown == 2;
                colour = 0xff000000u | (hi ? hires_colours[d & 7] : lores_colours[d & 15]);
            }
            u32 *p = canvas.pixels + (u64)y0 * canvas.stride;
            for (int py = y0; py < y1; py++, p += canvas.stride)   /* whole dots: no need for ink_rect */
                for (int px = x0; px < x1; px++)
                    p[px] = colour;
            if (first < 0)
                first = x0;
            last = x1;
        }
        if (first < 0) {                       /* only what changed goes to the screen */
            show_run();
        } else if (run_y1 < 0) {
            run_x0 = first, run_x1 = last, run_y0 = y0, run_y1 = y1;
        } else {
            if (first < run_x0) run_x0 = first;
            if (last > run_x1) run_x1 = last;
            run_y1 = y1;
        }
    }
    show_run();
}

static void draw(void)
{
    if (repaint_all) {
        ink_fill(&canvas, INK_HEX(BACKGROUND));
        for (int r = 0; r < rows; r++)
            dirty[r] = true;
        if (picture_showing()) {
            memset(pic->changed, 1, (usize)pic->w * pic->h);
            touch(0, 0, pic->w - 1, pic->h - 1);
        }
    }
    int hide = hidden_rows();
    int first = -1, last = -1;
    for (int r = 0; r < rows; r++) {
        if (!dirty[r])
            continue;
        dirty[r] = false;
        if (r < hide)
            continue;                          /* under the picture */
        for (int c = 0; c < cols; c++)
            draw_cell(r, c);
        if (first < 0)
            first = r;
        last = r;
    }
    if (pic_dirty && picture_showing())
        draw_picture();
    pic_dirty = false;
    if (repaint_all)
        screen_show(0, 0, (u32)canvas.width, (u32)canvas.height);
    else if (first >= 0)
        screen_show((u32)left, (u32)(top + first * ch), (u32)(cols * cw), (u32)((last - first + 1) * ch));
    repaint_all = false;
}

/* ---- Starting and ending ---- */

static void system_path(char *path, usize size, const char *in_system)
{
    struct gs_volume_info vol;
    char root[300] = "/";
    if (gs_volume(&vol) == GS_OK)
        strlcat(root, vol.name, sizeof(root));
    path_join(path, size, root, in_system);
}



/* ---- In windows (desktop-spec, "Stage 8", questions 105 to 107) ----
 *
 * On the desktop each person has one GS/Term, a Toolbox program with
 * windows for their shells (question 107). A window holds one shell or
 * several, as the serial line and CLI mode do (Paul, 8 Dec 2026): it
 * shows one of them, named in its title ("Shell 3"). Login starts it, as the person (question 89), with
 * `gsterm --window --shell=N...`, and hands it each shell after that as
 * `open` hands an app a file (gs_hand_over, question 116; gsterm.h);
 * Task Manager's Shells tab does the same to bring one forward. If it
 * ends with shells still open, login starts it again and the windows
 * come back, each with its shell's record.
 *
 *   - Each window is a Toolbox painter window of the terminal kind
 *     (TB_WINDOW_TERMINAL): every key but the system key's comes as the
 *     bytes a terminal sends, so Ctrl keys are the shell's, exactly as on
 *     the serial line (question 105). Ctrl-E asks the kernel for another
 *     shell, and GS/Term remembers the window it came from: the next
 *     shell login hands over in the next few seconds opens there. Ctrl-N
 *     shows that window's next shell. Ctrl-T (the task menu) goes to the
 *     kernel, as on serial. New Shell (system key and N), the Shells
 *     tab and `newshell` open a new window. In CLI mode each shell has a
 *     full-screen window, and Ctrl-N brings the next one forward.
 *   - The terminal code is the same as on the whole screen. Each shell
 *     keeps its own copy of the terminal's state (struct term), swapped
 *     in while it's worked on, and draws into a picture of its own; only
 *     the part that changed is copied into the window (tb_redraw_part),
 *     and only for the shell on view. Showing another draws the window
 *     afresh and switches the console (GS_CONSOLE_SWITCH).
 *   - Letters use the Toolbox's cell, 8 by 16 points, with 4 points
 *     round the grid. Resizing and zoom are the Toolbox's, by whole cells;
 *     the console's size follows, and a full-screen program on it is
 *     told to draw again.
 *   - Menus: Shell (New Shell, Close Shell) and Edit (Paste: the Scrap's
 *     text typed into the shell), with the system key's shortcuts; the
 *     Toolbox's Window menu lists the shells and zooms.
 *   - Close Shell closes the shell on view; the window shows another, or
 *     goes if it was the last. The close box closes all the window's
 *     shells, asking first if there are several ("Close 3 shells?").
 *     A shell ending (exit, logout) leaves its window the same way.
 *     With no windows left, GS/Term ends. */

#include "toolbox.h"
#include "gsterm.h"

#define WIN_PAD      4                     /* points round the grid */
#define WIN_ROWS     23                    /* content cells: with the Toolbox's */
#define WIN_COLS     77                    /* margins, 80 by 24 letters */

static u32 *offscreen;                     /* what this shell draws into: the canvas */
static int pend[4];                        /* drawn, not yet given to the Toolbox */
static float mono_size;

static void rect_add(int *r, int x0, int y0, int x1, int y1)
{
    if (x1 <= x0 || y1 <= y0)
        return;
    if (r[2] <= r[0]) {
        r[0] = x0, r[1] = y0, r[2] = x1, r[3] = y1;
        return;
    }
    if (x0 < r[0]) r[0] = x0;
    if (y0 < r[1]) r[1] = y0;
    if (x1 > r[2]) r[2] = x1;
    if (y1 > r[3]) r[3] = y1;
}

/* A part of the canvas drawn: given to the Toolbox at the next present. */
static void screen_show(u32 x, u32 y, u32 w, u32 h)
{
    rect_add(pend, (int)x, (int)y, (int)(x + w), (int)(y + h));
}

/* Everything one shell's terminal keeps, swapped in while it's worked on. */
#define TERM_STATE(X) \
    X(canvas) X(cw) X(ch) X(base) X(left) X(top) X(rows) X(cols) X(win_console) \
    X(full_layout) X(main_layout) X(wide) X(tall) X(size_id) X(font_size) X(letter_font) \
    X(grid_cells) X(screens) X(which) X(dirty) X(pen) X(saved) X(saved_main) X(wrap) \
    X(show_cursor) X(cursor_colour) X(scroll_top) X(scroll_bottom) X(icon_waiting) \
    X(icon_half) X(icon_link) X(pic) X(repaint_all) X(pic_dirty) X(pd_x0) X(pd_y0) \
    X(pd_x1) X(pd_y1) X(aim_dots) X(aim_w) X(aim_h) X(aim_shown) X(aim_single) \
    X(aim_page) X(params) X(nparams) X(private_mode) X(osc) X(osc_len) X(utf8_code) \
    X(utf8_left) X(cursor_lit) X(sel_a) X(sel_b) X(sel_unit) X(sel_u0) X(sel_u1) \
    X(click_time) X(click_at) X(clicks) X(run_x0) X(run_x1) X(run_y0) X(run_y1) X(offscreen) X(pend)

#define TERM_FIELD(v) __typeof__(v) v;
#define TERM_SAVE(v)  memcpy(&t->v, &v, sizeof(v));
#define TERM_LOAD(v)  memcpy(&v, &t->v, sizeof(v));
struct term { TERM_STATE(TERM_FIELD) };
static void term_save(struct term *t)       { TERM_STATE(TERM_SAVE) }
static void term_load(const struct term *t) { TERM_STATE(TERM_LOAD) }

struct shell {
    int console;                           /* 0: not in use */
    tb_window *w;                          /* its window: several may share one */
    bool shown;                            /* the one its window shows */
    struct term t;                         /* its terminal, while another's is in use */
    u64 drawn;
};
static struct shell shells[CONSOLES];
static struct shell *in_use;               /* whose terminal is in the globals */
static struct term pristine;               /* the terminal as it starts */
static tb_menu *shell_menu, *edit_menu;
static bool cli;                           /* CLI mode (gsterm --cli): full-screen, today's look */
static int item_new, item_close, item_copy, item_paste, item_all;
static int scale = 1;
static tb_window *asked_from;              /* Ctrl-E there: the next shell opens in it */
static u64 asked_until;
#define ASK_MS 5000                        /* ...if it comes this soon */

static void use(struct shell *s)
{
    if (in_use == s)
        return;
    if (in_use)
        term_save(&in_use->t);
    if (s)
        term_load(&s->t);
    in_use = s;
}

/* The shell window w shows. */
static struct shell *shell_of(tb_window *w)
{
    for (int c = 1; c < CONSOLES; c++)
        if (shells[c].console && shells[c].w == w && shells[c].shown)
            return &shells[c];
    return NULL;
}

static int shells_in(tb_window *w)
{
    int n = 0;
    for (int c = 1; c < CONSOLES; c++)
        n += shells[c].console && shells[c].w == w;
    return n;
}

/* s, on view in its window: its name in the title, the window drawn
 * afresh (paint copies in s's picture), and the console switched. */
static void show_shell(struct shell *s)
{
    for (int c = 1; c < CONSOLES; c++)
        if (shells[c].w == s->w)
            shells[c].shown = &shells[c] == s;
    char title[WS_TITLE_MAX];
    snprintf(title, sizeof(title), "Shell %d", s->console);
    tb_set_title(s->w, title);
    tb_redraw_window(s->w);
    gs_console(GS_CONSOLE_SWITCH, s->console);  /* the serial line and Ctrl-T follow */
}

/* The shell after s in s's window, or NULL if s is its only one. */
static struct shell *next_in_window(struct shell *s)
{
    for (int i = 1; i < CONSOLES; i++) {
        struct shell *n = &shells[(s->console + i) % CONSOLES];
        if (n->console && n != s && n->w == s->w)
            return n;
    }
    return NULL;
}

/* The grid that fits the canvas: whole 8 by 16 point cells, inside the
 * padding. */
static void window_layout(void)
{
    int s = canvas.scale;
    if (cli) {
        /* CLI mode looks as it always has (question 103): Ada.64 Mono at
         * 26 points, as many cells as fit, in the middle, so programs see
         * the same rows and columns. */
        float ascent, descent;
        ink_font_metrics(font, FONT_SIZE, &ascent, &descent, NULL);
        int cell_w = (int)floorf(ink_text_width(font, FONT_SIZE, "M") + 0.5f) * s;
        int cell_base = (int)floorf(ascent + 0.5f) * s;
        int cell_h = cell_base + (int)floorf(descent + 0.5f) * s;
        full_layout = (struct layout){ clamp(canvas.width / cell_w, 10, MAX_COLS),
                                       clamp(canvas.height / cell_h, 2, MAX_ROWS),
                                       cell_w, cell_h, cell_base, 0, 0, 1, 1, FONT_SIZE, 0, font };
        place(&full_layout);
        return;
    }
    float a, d;
    ink_font_metrics(font, mono_size, &a, &d, NULL);
    struct layout *l = &full_layout;
    l->cw = 8 * s;
    l->ch = 16 * s;
    l->base = (int)floorf(((16.0f - (a + d)) / 2 + a) * s + 0.5f);
    l->cols = clamp((canvas.width - 2 * WIN_PAD * s) / l->cw, 10, MAX_COLS);
    l->rows = clamp((canvas.height - 2 * WIN_PAD * s) / l->ch, 2, MAX_ROWS);
    l->wide = l->tall = 1;
    l->size = mono_size;
    l->id = 0;
    l->font = font;
    place(l);
}

/* The window's canvas is now w by h dots (made, resized or zoomed): a
 * new picture, a new grid, the text kept. In use: the shell's terminal. */
static void sized(struct shell *s, int w, int h)
{
    if (offscreen && w == canvas.width && h == canvas.height)
        return;
    u32 *more = malloc((usize)w * h * 4);
    if (!more)
        return;
    bool first = !offscreen;
    free(offscreen);
    offscreen = more;
    ink_canvas_init(&canvas, offscreen, w, h, w, scale);
    ink_fill(&canvas, INK_HEX(BACKGROUND));

    int mc = main_layout.cols, mr = main_layout.rows, was = which;
    window_layout();
    if (!first && pic->text_cols > 0 && pic->text_rows > 0)
        fit_layout(&main_layout, pic->text_cols, pic->text_rows);
    else
        main_layout = full_layout;
    which = 0;
    use_layout(&main_layout);
    if (!first)
        keep_text(mc, mr);
    if (was == 1) {                        /* a full-screen program: it draws again */
        use_layout(&full_layout);
        which = 1;
        clear_rows(0, rows);
    }
    scroll_top = 0;
    scroll_bottom = rows - 1;
    move_to(pen.row, pen.col);
    repaint();
    gs_console_window(s->console, full_layout.rows, full_layout.cols);
    tb_redraw_window(s->w);
}

/* The Toolbox paints a window: what changed is copied in from the shell's
 * own picture. */
static void paint(struct ink_canvas *c)
{
    int x, y, w, h;
    struct shell *s = shell_of(tb_painting_part(&x, &y, &w, &h));
    if (!s)
        return;
    use(s);
    if (c->width != canvas.width || c->height != canvas.height) {
        sized(s, c->width, c->height);     /* resized: the whole of it, drawn again */
        draw();
        x = y = 0;
        w = c->width;
        h = c->height;
    }
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x + w > canvas.width) w = canvas.width - x;
    if (y + h > canvas.height) h = canvas.height - y;
    for (int r = y; r < y + h; r++)
        memcpy(c->pixels + (u64)r * c->stride + x, offscreen + (u64)r * canvas.width + x, (usize)w * 4);
}

/* What's drawn, given to the Toolbox to show. In use: the shell's terminal. */
static void present(struct shell *s)
{
    if (s->shown && pend[2] > pend[0])
        tb_redraw_part(s->w, pend[0], pend[1], pend[2] - pend[0], pend[3] - pend[1]);
    memset(pend, 0, sizeof(pend));
}

/* Console c (login handed it to us): shown in the window Ctrl-E came from
 * if it came lately, otherwise in a new window. If it's open already, it's
 * shown and its window brought forward. */
static void shell_open(int c)
{
    if (c <= 0 || c >= CONSOLES)
        return;
    struct shell *s = &shells[c];
    if (s->console) {
        show_shell(s);
        tb_show_window(s->w);
        return;
    }
    tb_window *into = !cli && asked_from && gs_uptime() < asked_until &&
                      shells_in(asked_from) ? asked_from : NULL;
    asked_from = NULL;
    use(NULL);
    term_load(&pristine);
    in_use = s;
    s->console = c;
    win_console = c;
    struct picture *p = &pictures[c];      /* a console number used before: start afresh */
    for (int k = 0; k < PAGES; k++)
        free(p->pages[k]);
    free(p->changed);
    memset(p, 0, sizeof(*p));
    screens[0].cells = malloc(grid_cells * sizeof(struct cell));
    screens[1].cells = malloc(grid_cells * sizeof(struct cell));
    char title[WS_TITLE_MAX];
    snprintf(title, sizeof(title), "Shell %d", c);
    s->w = !screens[0].cells || !screens[1].cells ? NULL : into ? into
         : tb_new_window(title, WIN_ROWS, WIN_COLS, TB_WINDOW_CLOSE | TB_WINDOW_TERMINAL |
                         (cli ? TB_WINDOW_FULL_SCREEN : 0));
    if (!s->w) {
        free(screens[0].cells);
        free(screens[1].cells);
        s->console = 0;
        in_use = NULL;
        return;
    }
    if (!into) {
        tb_menu *bar[2] = { shell_menu, edit_menu };
        tb_set_menu_bar(s->w, bar, 2);
        tb_set_size_limits(s->w, 4, 17, 0, 0); /* 20 by 5 letters at least */
        tb_set_painter(s->w, paint);
    }
    reset_all();
    front_changed();
    tb_cursor_typed();
    cursor_lit = true;
    int r, cc;
    tb_content_size(s->w, &r, &cc);            /* the canvas is its surface, margins too */
    sized(s, (cc + 4) * 8 * scale, (r + 2) * 16 * scale);
    show_shell(s);
    tb_show_window(s->w);
}

/* The shell has ended, or was closed (`close`: so it goes too). Its
 * window shows another of its shells, or goes if it was the last. */
static void shell_gone(struct shell *s, bool close)
{
    if (close)
        gs_console(GS_CONSOLE_CLOSE, s->console);   /* login sees it end */
    else
        gs_console_window(s->console, 0, 0);
    use(s);
    free(screens[0].cells);
    free(screens[1].cells);
    free(offscreen);
    use(NULL);
    struct shell *next = next_in_window(s);
    tb_window *w = s->w;
    s->console = 0;
    s->w = NULL;
    if (next) {
        if (s->shown)
            show_shell(next);
    } else {
        if (asked_from == w)
            asked_from = NULL;
        tb_dispose_window(w);
    }
    s->shown = false;
}

/* Closes the shells in window `w`, or every one (w NULL), asking first
 * if there are several (a default, Paul may change it). `last` (the one
 * on view, or NULL) goes last. False if the person said Cancel. */
static bool close_shells(tb_window *w, struct shell *last)
{
    int n = 0;
    for (int c = 1; c < CONSOLES; c++)
        if (shells[c].console && (!w || shells[c].w == w))
            n++;
    if (n > 1) {
        char msg[40];
        snprintf(msg, sizeof(msg), "Close %d shells?", n);
        if (tb_alert(TB_CAUTION, msg, "Close|Cancel") != 0)
            return false;
    }
    for (int c = 1; c < CONSOLES; c++)
        if (shells[c].console && (!w || shells[c].w == w) && &shells[c] != last)
            shell_gone(&shells[c], true);
    if (last)
        shell_gone(last, true);
    return true;
}

/* The close box: all the window's shells. */
static void close_window(struct shell *s)
{
    close_shells(s->w, s);
}

/* Ctrl-N in CLI mode: the next shell's window, in front. */
static void next_shell(struct shell *s)
{
    for (int i = 1; i < CONSOLES; i++) {
        struct shell *n = &shells[(s->console + i) % CONSOLES];
        if (n->console && n != s) {
            tb_show_window(n->w);
            gs_console(GS_CONSOLE_SWITCH, n->console);
            return;
        }
    }
}

/* Edit > Paste, the system key and V (question 91): the Scrap's text
 * typed into the shell, as if from the keyboard (desktop-spec, GS/Term's
 * menus). A new line is Return; other control keys (Ctrl-T, Ctrl-E, Esc
 * and the rest) are left out, so a paste can only ever type text. */
static void type_keys(const char *keys, u32 n)
{
    gs_console_type_into(win_console, keys, n);
}

static void paste(void)
{
    struct gs_scrap s;
    if (gs_scrap_get("TXT", &s) != GS_OK)
        return;                                    /* nothing to paste: nothing happens */
    const char *t = (const char *)s.data;
    char keys[256];
    u32 n = 0;
    for (u64 i = 0; i < s.length; i++) {
        char c = t[i];
        if (c == '\r' && i + 1 < s.length && t[i + 1] == '\n')
            continue;                              /* CR LF: one Return */
        if (c == '\n' || c == '\r')
            c = '\r';
        else if ((c >= 0 && c < 32 && c != '\t') || c == 127)
            continue;
        keys[n++] = c;
        if (n == sizeof(keys)) {
            type_keys(keys, n);
            n = 0;
        }
    }
    if (n)
        type_keys(keys, n);
    gs_scrap_done(&s);
}

/* ---- Picking text with the mouse, and copying it ("Picking text") ---- */

/* The position nearest a point (TB_EVENT_MOUSE's x, y), and in *cell
 * the letter under it. Above the grid is its start, below its end. */
static int pos_at(int x, int y, int *cell)
{
    int dx = x * canvas.scale - left, dy = y * canvas.scale - top;
    int r = dy < 0 ? 0 : dy / ch, c = dx < 0 ? 0 : dx / cw;
    if (dy < 0) {
        *cell = 0;
        return 0;
    }
    if (r >= rows) {
        *cell = rows * cols - 1;
        return rows * cols;
    }
    if (c >= cols) {
        *cell = r * cols + cols - 1;
        return r * cols + cols;                /* past the row's end */
    }
    *cell = r * cols + c;
    return r * cols + c + (dx - c * cw >= cw / 2 ? 1 : 0);
}

/* What a double click picks: a run of word letters (or of spaces); any
 * other mark alone. Brackets and quotes end a word, so a path in quotes
 * or brackets is picked without them. */
static int letter_kind(u32 code)
{
    if (code == ' ' || code == '\t' || code == 0)
        return 0;
    if (code < 128 && strchr("\"'`()[]{}<>|,;", (int)code))
        return 2;
    return 1;
}

/* The word or line (unit 2 or 3) holding cell i, as positions. A line is
 * the rows a long line wrapped onto. */
static void unit_range(int i, int unit, int *from, int *to)
{
    int r = i / cols, c = i % cols;
    if (unit >= 3) {
        int r0 = r, r1 = r;
        while (r0 > 0 && (at(r0 - 1, cols - 1)->attr & CONTINUES))
            r0--;
        while (r1 < rows - 1 && (at(r1, cols - 1)->attr & CONTINUES))
            r1++;
        *from = r0 * cols;
        *to = (r1 + 1) * cols;
        return;
    }
    int kind = letter_kind(at(r, c)->code), c0 = c, c1 = c + 1;
    if (kind != 2) {
        while (c0 > 0 && letter_kind(at(r, c0 - 1)->code) == kind)
            c0--;
        while (c1 < cols && letter_kind(at(r, c1)->code) == kind)
            c1++;
    }
    *from = r * cols + c0;
    *to = r * cols + c1;
}

/* A press, a move while it's held, or letting go (TB_EVENT_MOUSE). */
static void mouse(const tb_event *e)
{
    int cell, p = pos_at(e->x, e->y, &cell);
    if (e->how == TB_MOUSE_DOWN) {
        if (e->key & 1) {                      /* Shift-click: stretch from the anchor */
            int anchor = sel_a;
            sel_unit = 1;
            sel_u0 = sel_u1 = anchor;
            sel_set(anchor, p);
            return;
        }
        u64 now = gs_uptime();
        bool again = clicks > 0 && now - click_time <= 500 && cell / cols == click_at / cols &&
                     cell % cols - click_at % cols <= 1 && click_at % cols - cell % cols <= 1;
        clicks = again && clicks < 3 ? clicks + 1 : 1;
        click_time = now;
        click_at = cell;
        sel_unit = clicks;
        if (clicks == 1)
            sel_u0 = sel_u1 = p;
        else
            unit_range(cell, clicks, &sel_u0, &sel_u1);
        sel_set(sel_u0, sel_u1);
        return;
    }
    if (sel_unit <= 1) {
        sel_set(sel_u0, p);
        return;
    }
    int u0, u1;                                /* by whole words or lines */
    unit_range(cell, sel_unit, &u0, &u1);
    if (u0 >= sel_u0)
        sel_set(sel_u0, u1 > sel_u1 ? u1 : sel_u1);
    else
        sel_set(sel_u1, u0);
}

static usize put_utf8(char *out, u32 code)
{
    if (code < 0x80) {
        out[0] = (char)code;
        return 1;
    }
    if (code < 0x800) {
        out[0] = (char)(0xc0 | code >> 6);
        out[1] = (char)(0x80 | (code & 0x3f));
        return 2;
    }
    if (code < 0x10000) {
        out[0] = (char)(0xe0 | code >> 12);
        out[1] = (char)(0x80 | ((code >> 6) & 0x3f));
        out[2] = (char)(0x80 | (code & 0x3f));
        return 3;
    }
    out[0] = (char)(0xf0 | code >> 18);
    out[1] = (char)(0x80 | ((code >> 12) & 0x3f));
    out[2] = (char)(0x80 | ((code >> 6) & 0x3f));
    out[3] = (char)(0x80 | (code & 0x3f));
    return 4;
}

/* Edit > Copy: the picked text into the Scrap. Spaces at the ends of
 * rows are left off, and a new line goes between rows, except where a
 * long line wrapped (so it pastes back as one line). */
static void copy_picked(void)
{
    int from = sel_from(), to = sel_to();
    if (from >= to)
        return;
    int r0 = from / cols, r1 = (to - 1) / cols;
    char *out = malloc((usize)(to - from) * 4 + (usize)(r1 - r0 + 2));
    if (!out)
        return;
    usize n = 0;
    for (int r = r0; r <= r1; r++) {
        int c0 = r == r0 ? from % cols : 0;
        int c1 = r == r1 ? (to - 1) % cols + 1 : cols;
        int len = cols;                        /* the row without its spaces at the end */
        while (len > 0 && at(r, len - 1)->code == ' ')
            len--;
        for (int c = c0; c < c1 && c < len; c++)
            n += put_utf8(out + n, at(r, c)->code ? at(r, c)->code : ' ');
        bool wrapped = at(r, cols - 1)->attr & CONTINUES;
        if (!wrapped && (r < r1 || c1 == cols))
            out[n++] = '\n';
    }
    struct gs_scrap_kind k = { "TXT", out, n };
    int err = gs_scrap_put(&k, 1);
    free(out);
    if (err == GS_ERR_TOO_BIG)
        tb_alert(TB_NOTE, "Too big to copy.", "OK");
}

static void select_all(void)
{
    sel_unit = 1;
    sel_u0 = sel_u1 = 0;
    sel_set(0, rows * cols);
}

static bool can_paste(void)
{
    struct gs_scrap s;
    if (gs_scrap_get("TXT", &s) != GS_OK)
        return false;
    gs_scrap_done(&s);
    return true;
}

/* Copy is greyed unless the front window's shell has text picked. */
static void update_edit_menu(void)
{
    struct shell *s = shell_of(tb_front_window());
    bool picked = false;
    if (s) {
        use(s);
        picked = any_picked();
    }
    tb_set_item(edit_menu, item_copy, picked ? 0 : TB_ITEM_DISABLED);
}

/* One of our words, from argv or handed over (gsterm.h): --shell=N
 * opens console N's window, or brings it forward. Others are ignored. */
static void take_word(const char *word)
{
    usize n = strlen(GSTERM_SHELL);
    if (strncmp(word, GSTERM_SHELL, n) != 0)
        return;
    int c = 0;
    for (const char *d = word + n; *d >= '0' && *d <= '9'; d++)
        c = c * 10 + (*d - '0');
    shell_open(c);
}

/* One event from the Toolbox. */
static void window_event(const tb_event *e)
{
    struct shell *s = e->window ? shell_of(e->window) : NULL;
    switch (e->kind) {
    case TB_EVENT_TYPED:
        if (!s)
            return;
        if (e->count == 1 && e->bytes[0] == GS_KEY_NEXT_SHELL) {
            if (cli)
                next_shell(s);                     /* one window per shell */
            else if (next_in_window(s))
                show_shell(next_in_window(s));
            return;
        }
        for (int i = 0; !cli && i < e->count; i++)
            if (e->bytes[i] == GS_KEY_NEW_SHELL) {
                asked_from = s->w;                 /* the kernel asks login; it opens here */
                asked_until = gs_uptime() + ASK_MS;
            }
        gs_console_type_into(s->console, e->bytes, (u32)e->count);
        return;
    case TB_EVENT_MENU:
        if (e->menu == shell_menu && e->item == item_new) {
            asked_from = NULL;                     /* a new window */
            gs_console(GS_CONSOLE_REQUEST, 0);     /* login opens it, and hands it to us */
        }
        else if (e->menu == shell_menu && e->item == item_close && s)
            shell_gone(s, true);
        else if (e->menu == edit_menu && e->item == item_paste && s) {
            use(s);
            paste();
        } else if (e->menu == edit_menu && e->item == item_copy && s) {
            use(s);
            copy_picked();
        } else if (e->menu == edit_menu && e->item == item_all && s) {
            use(s);
            select_all();
        }
        return;
    case TB_EVENT_MOUSE:
        if (s) {
            use(s);
            mouse(e);
        }
        return;
    case TB_EVENT_CONTEXT: {                       /* a right click: Copy, Paste, Select All */
        if (!s)
            return;
        use(s);
        char names[64];
        snprintf(names, sizeof(names), "%sCopy|%sPaste|-|Select All",
                 any_picked() ? "" : "!", can_paste() ? "" : "!");
        tb_context_menu(e, names);
        return;
    }
    case TB_EVENT_CONTEXT_CHOICE:
        if (!s)
            return;
        use(s);
        if (e->item == 0)
            copy_picked();
        else if (e->item == 1)
            paste();
        else if (e->item == 3)
            select_all();
        return;
    case TB_EVENT_CLOSE:
        if (s)
            close_window(s);
        return;
    case TB_EVENT_QUIT:
        /* Quit (the system key and Q; Ctrl-Q goes to the shell, as every
         * Ctrl key does): every shell closes, so login doesn't start
         * GS/Term again; Cancel keeps them. A logout ends them anyway. */
        if (e->how == TB_QUIT_PERSON && !close_shells(NULL, NULL))
            tb_cancel_quit();
        return;
    case TB_EVENT_FRONT:
        if (s)
            gs_console(GS_CONSOLE_SWITCH, s->console);
        return;
    case TB_EVENT_RESIZE:
        for (int c = 1; s && c < CONSOLES; c++)   /* each of its shells: their consoles follow */
            if (shells[c].console && shells[c].w == e->window) {
                use(&shells[c]);
                sized(&shells[c], (e->columns + 4) * 8 * scale, (e->rows + 2) * 16 * scale);
            }
        return;
    case TB_EVENT_OPTION:
        take_word(e->path);                        /* --shell=N, from login or Task Manager */
        return;
    }
}

static bool any_open(void)
{
    for (int c = 1; c < CONSOLES; c++)
        if (shells[c].console)
            return true;
    return false;
}

static int window_main(int argc, char **argv, bool cli_mode)
{
    cli = cli_mode;
    term_save(&pristine);
    if (!tb_start())
        return 0;                          /* running already: login hands it the shells */
    struct gs_screen_info screen;
    if (gs_display_size(&screen) == GS_OK)
        scale = (int)screen.scale;
    char path[512], why[80];
    system_path(path, sizeof(path), FONT_PATH);
    font = ink_open_font(path, why, sizeof(why));
    if (!font) {
        printf(C_RED "  [gsterm] %s %s" C_RESET "\n", FONT_PATH, why);
        return 1;
    }
    float one = ink_text_width(font, 1.0f, "M");
    mono_size = one > 0 ? 8.0f / one : 13.0f;      /* 8 points across, as the Toolbox's */
    letter_font = font;
    system_path(path, sizeof(path), WOZ_PATH);
    woz = ink_open_font(path, why, sizeof(why));
    make_palette();

    /* Room for the biggest grid the screen could hold. */
    grid_cells = 80 * 48;
    usize most = (usize)(screen.width / (8 * scale) + 1) * (screen.height / (16 * scale) + 1);
    if (most > grid_cells)
        grid_cells = most;
    term_save(&pristine);                  /* each shell starts from this */

    shell_menu = tb_new_menu("Shell");
    item_new = tb_add_item(shell_menu, "New Shell", 'N', 0);
    item_close = tb_add_item(shell_menu, "Close Shell", 'W', 0);
    edit_menu = tb_new_menu("Edit");
    item_copy = tb_add_item(edit_menu, "Copy", 'C', TB_ITEM_DISABLED);
    item_paste = tb_add_item(edit_menu, "Paste", 'V', 0);
    tb_add_separator(edit_menu);
    item_all = tb_add_item(edit_menu, "Select All", 'A', 0);

    for (int i = 0; i < argc; i++)
        take_word(argv[i]);
    u8 *bytes = malloc(MIRROR_READ);
    if (!bytes)
        return 1;

    bool busy = false;
    for (;;) {
        tb_event e;
        if (!tb_next_event(&e, busy ? 2 : FRAME_MS))
            break;                             /* stopped */
        if (e.kind != TB_EVENT_NONE) {
            window_event(&e);
            if (e.kind == TB_EVENT_MOUSE || e.kind == TB_EVENT_MENU || e.kind == TB_EVENT_FRONT ||
                e.kind == TB_EVENT_CONTEXT_CHOICE)
                update_edit_menu();
        }
        busy = false;
        u64 now = gs_uptime();
        for (int c = 1; c < CONSOLES; c++) {
            struct shell *s = &shells[c];
            if (!s->console)
                continue;
            use(s);
            int n = gs_console_window_read(c, bytes, MIRROR_READ);
            if (n < 0) {                       /* the shell has closed */
                shell_gone(s, false);
                continue;
            }
            if (n > 0) {
                int was_row = pen.row;
                for (int i = 0; i < n; i++)
                    take(bytes[i]);
                dirty[was_row] = dirty[pen.row] = true;
                tb_cursor_typed();       /* text arrived: lit */
                cursor_lit = true;
                busy = true;
            } else if (tb_cursor_lit() != cursor_lit) {
                cursor_lit = !cursor_lit;
                dirty[pen.row] = true;
            }
            if (n == 0 || now >= s->drawn + FRAME_MS) {
                draw();
                present(s);
                s->drawn = now;
            }
        }
        if (!any_open())
            break;
    }
    use(NULL);
    for (int c = 1; c < CONSOLES; c++)
        if (shells[c].console)
            gs_console_window(c, 0, 0);
    tb_end();
    return 0;
}

/* gsterm --window --shell=N... on the desktop, gsterm --cli --shell=N...
 * in CLI mode (login starts it; gsterm.h). */
int main(int argc, char **argv)
{
    bool cli_mode = argc >= 2 && strcmp(argv[1], "--cli") == 0;
    if (argc >= 2 && (cli_mode || strcmp(argv[1], "--window") == 0))
        argc--, argv++;
    return window_main(argc - 1, argv + 1, cli_mode);
}
