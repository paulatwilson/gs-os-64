/* GS/Term: the CLI on the screen.
 *
 * When someone logs in with "start in = cli", login starts GS/Term. It
 * draws the text consoles on the graphics screen in our own font,
 * Ada.64 Mono, at 26 points (16 by 32 dots a letter at 1080p, so 120
 * columns and 33 rows). A small terminal of our own (desktop-spec.md,
 * stage 5).
 *
 *   - The kernel gives GS/Term a copy of every byte sent to the screen
 *     (GS_CONSOLE_MIRROR), so it shows just what the serial terminal
 *     shows: the front console, the task menu, full-screen programs.
 *     Switching consoles redraws, as it does on serial.
 *   - GS/Term tells the kernel its size (GS_CONSOLE_SET_SIZE), so the
 *     shell and the Toolbox lay themselves out for the screen.
 *   - It understands the escape codes GS/OS programs send, and no more:
 *     colours (16 and 256), bold, underline, reverse, moving the cursor,
 *     clearing, scrolling, the second screen (?1049) and saving the
 *     cursor. Anything else is quietly skipped.
 *   - Letters are drawn once each, the first time they're needed, and
 *     kept; after that a letter is just mixed onto the screen.
 *   - The cursor is Ada.64's U+F814, the Apple IIe's checkerboard,
 *     flashing twice a second like the startup screen's.
 *   - Keys come over the serial line, and from the keyboard: the window
 *     server lends GS/Term the screen and types the keyboard's keys into
 *     the front console (stage 3).
 *   - When the last shell closes (logout), GS/Term clears the screen and
 *     ends.
 *   - Icons: `cat` sends ESC ] 6464 ; icon ; <fallback> ; <path> ST
 *     before a row's two leading spaces, and GS/Term draws the icon in
 *     those two cells. The serial line skips the code. See "Icons".
 *   - On the desktop (`gsterm --window N`, started by login for each
 *     shell) it draws shell console N in a window of its own instead. See
 *     "In a window". */

#include "gs.h"
#include "ink.h"
#include "math.h"
#include "windowserver.h"
#include "ensoniq.h"
#include "icons.h"
#include "keyboard.h"

#define FONT_PATH   "System/Fonts/Ada.64 Mono"
#define FONT_SIZE   26.0f
#define WOZ_PATH    "System/Fonts/Woz.40"  /* GS/BASIC's 40 and 80 columns */
#define BACKGROUND  0x1c1c24u              /* as the startup screen */
#define FOREGROUND  0xdcdcdcu
#define BLINK_MS    250
#define FRAME_MS    16
#define CURSOR_CODE 0xF814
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
static int win_console = -1;               /* "In a window": its console; -1 the whole screen */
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

static void use_layout(const struct layout *l)
{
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
static struct { u32 code; u8 *cover; } cache[CACHE];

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
    u32 i = (key * 2654435761u) % CACHE;
    for (int n = 0; n < CACHE; n++, i = (i + 1) % CACHE) {
        if (cache[i].cover && cache[i].code == key)
            return cache[i].cover;
        if (!cache[i].cover)
            break;
    }
    if (cache[i].cover)                    /* full (it never should be) */
        return NULL;
    int lw = cw / wide, lh = ch / tall;    /* drawn once, at the usual size */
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
    u8 part;                               /* an icon's left (0) or right (1) half */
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
static int scroll_top, scroll_bottom;      /* the scrolling area, rows inclusive */

static struct cell *at(int r, int c) { return &screens[which].cells[r * cols + c]; }

static int icon_waiting, icon_half;        /* the next two letters' icon (slot + 1) */

static struct cell blank(void)
{
    struct cell b = { ' ', FOREGROUND, pen.bg, 0, 0, 0 };   /* cleared in the pen's background */
    return b;
}

static void clear_cells(int r, int c0, int c1)    /* c1 exclusive */
{
    struct cell b = blank();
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
        pen.col = 0;
        line_feed();
        pen.wrap_next = false;
    }
    struct cell *k = at(pen.row, pen.col);
    k->code = code;
    k->fg = pen.fg;
    k->bg = pen.bg;
    k->attr = pen.attr;
    k->icon = (u16)icon_waiting;
    k->part = (u8)icon_half;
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
    int s = gs_console(GS_CONSOLE_STATUS, 0);
    int f = win_console >= 0 ? win_console : s < 0 ? 0 : (s >> 8) & 0xff;
    pic = &pictures[f < CONSOLES ? f : 0];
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

/* ---- Sound: GS/BASIC's speaker clicks and Ensoniq chip ----
 * Only system programs may play sound, so GS/BASIC sends its sound here
 * (docs/basic-spec.md, stage 7):
 *
 *   click;<id>;<more>;<gap>x<count>,...  Apple II speaker clicks: count
 *       clicks, each gap µs after the one before; more is 1 if the burst
 *       goes on in the next code. The speaker moves one way, then the
 *       other, at each click, and drifts back to the middle in between,
 *       as a real one does.
 *   doc;<id>;<op>;<data>  the IIgs's Ensoniq chip (ensoniq.h): w (or s,
 *       which starts nothing) registers written, 4 hex digits each;
 *       m<address> memory bytes, 2 hex digits each; v the volume, 0-15.
 *       Each console has its own chip, made when first used; only the
 *       front one's plays.
 *
 * The kernel plays a console's output again when it comes back to the
 * front, so each console's last id is kept, and an id that isn't newer is
 * skipped (clicks over a second old too: the id is GS/BASIC's time in ms,
 * times 1000). The chip and the clicks are mixed in pieces of 20 ms,
 * added to the end of what's playing (gs_sound_add) so they join with no
 * gap, keeping about SOUND_AHEAD ms waiting (sound_tick). A burst of
 * clicks waits until it ends, or an eighth of a second is ready. */
#define SOUND_RATE  48000
#define SOUND_MOST  (SOUND_RATE * 10)     /* click samples that may wait: 10 s */
#define SOUND_AHEAD 120
#define SOUND_PIECE (SOUND_RATE / 50)

static struct {
    short *samples;                        /* clicks waiting: from r to n */
    u32 r, n;
    bool ended;                            /* the burst is over: play what's here */
    bool in_burst, playing;
    double t;                              /* µs since the burst started */
    u64 made;                              /* samples made since then */
    float level, in, out;                  /* the speaker: where it's pushed, and where it is */
} snd;
static u64 heard[CONSOLES];
static struct doc *docs[CONSOLES];
static u8 doc_vol[CONSOLES];
static double doc_phase;                   /* chip steps owed */
static int doc_last;                       /* its last output */
static bool no_sound_card;

static void sound_make(u64 upto)           /* samples to time upto, at the speaker's level */
{
    if (!snd.samples)
        snd.samples = malloc(SOUND_MOST * sizeof(short));
    if (snd.n == SOUND_MOST && snd.r) {
        memmove(snd.samples, snd.samples + snd.r, (snd.n - snd.r) * sizeof(short));
        snd.n -= snd.r;
        snd.r = 0;
    }
    for (; snd.made < upto; snd.made++) {
        snd.out = snd.level - snd.in + 0.995f * snd.out;   /* drifts back to the middle */
        snd.in = snd.level;
        if (snd.samples && snd.n < SOUND_MOST)
            snd.samples[snd.n++] = (short)(snd.out * 6000);
    }
}

static void sound_tick(void)
{
    int k = (int)(pic - pictures);
    struct doc *d = docs[k];
    u32 waiting = snd.n - snd.r;
    if (!snd.playing && waiting && (snd.ended || waiting >= SOUND_RATE / 8))
        snd.playing = true;
    bool chip = d && doc_running(d);
    if ((!chip && !snd.playing) || no_sound_card)
        return;
    i64 left = gs_sound_left();
    if (left < 0)
        left = 0;
    static short piece[SOUND_PIECE];
    double steps = d ? (double)doc_rate(d) / SOUND_RATE : 0;
    for (; left < SOUND_AHEAD && (chip || snd.playing); left += 1000 * SOUND_PIECE / SOUND_RATE) {
        for (int i = 0; i < SOUND_PIECE; i++) {
            int v = 0;
            if (snd.playing && snd.r < snd.n)
                v = snd.samples[snd.r++];
            if (chip) {
                for (doc_phase += steps; doc_phase >= 1; doc_phase--)
                    doc_last = doc_step(d);
                v += doc_last * doc_vol[k] / 15 / 4;
            }
            piece[i] = (short)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
        if (snd.r >= snd.n) {
            snd.r = snd.n = 0;
            snd.playing = false;
        }
        int err = gs_sound_add(piece, sizeof(piece), SOUND_RATE, 1);
        if (err == GS_ERR_NOT_FOUND || err == GS_ERR_DENIED)
            no_sound_card = true;
        if (err)
            break;
        chip = d && doc_running(d);
    }
}

/* The code's id, and whether it's new for the console in front. */
static bool sound_id(char **s, u64 *id)
{
    *id = 0;
    while (**s >= '0' && **s <= '9')
        *id = *id * 10 + (u64)(*(*s)++ - '0');
    int k = (int)(pic - pictures);
    bool fresh = *id > heard[k];
    if (fresh)
        heard[k] = *id;
    if (**s != ';')
        return false;
    (*s)++;
    return fresh;
}

static void click_code(char *s)            /* after "click;" */
{
    u64 id;
    if (!sound_id(&s, &id) || id / 1000 + 1000 < gs_uptime())
        return;
    bool more = *s == '1';
    if (*s)
        s++;
    if (*s == ';')
        s++;
    if (!snd.in_burst) {
        snd.in_burst = true;
        snd.ended = false;
        snd.t = 0;
        snd.made = 0;
        snd.level = 1;
        snd.in = snd.out = 0;
    }
    while (*s >= '0' && *s <= '9') {
        u32 gap = 0, count = 0;
        while (*s >= '0' && *s <= '9')
            gap = gap * 10 + (u32)(*s++ - '0');
        if (*s++ != 'x')
            break;
        while (*s >= '0' && *s <= '9')
            count = count * 10 + (u32)(*s++ - '0');
        if (*s == ',')
            s++;
        for (u32 i = 0; i < count && snd.n < SOUND_MOST; i++) {
            snd.t += gap;
            sound_make((u64)(snd.t * SOUND_RATE / 1e6));
            snd.level = -snd.level;
        }
    }
    if (!more) {
        sound_make(snd.made + SOUND_RATE / 50);   /* let the speaker settle */
        snd.in_burst = false;
        snd.ended = true;
    }
    sound_tick();
}

static void doc_code(char *s)              /* after "doc;" */
{
    u64 id;
    if (!sound_id(&s, &id))
        return;
    int k = (int)(pic - pictures);
    if (!docs[k]) {
        docs[k] = malloc(sizeof(struct doc));
        if (!docs[k])
            return;
        doc_reset(docs[k]);
        doc_vol[k] = 15;
    }
    struct doc *d = docs[k];
    char op = *s++;
    if (op == 'v') {
        int v = 0;
        for (s++; *s >= '0' && *s <= '9'; s++)
            v = v * 10 + (*s - '0');
        doc_vol[k] = (u8)(v & 15);
    } else if (op == 'm') {
        u32 at = 0;
        while (*s >= '0' && *s <= '9')
            at = at * 10 + (u32)(*s++ - '0');
        if (*s++ != ';')
            return;
        for (; hex_digit(s[0]) >= 0 && hex_digit(s[1]) >= 0; s += 2)
            d->ram[at++ & 0xffff] = (u8)(hex_digit(s[0]) << 4 | hex_digit(s[1]));
    } else if (op == 'w' || op == 's') {
        if (*s++ != ';')
            return;
        for (; hex_digit(s[0]) >= 0 && hex_digit(s[1]) >= 0 && hex_digit(s[2]) >= 0 &&
               hex_digit(s[3]) >= 0; s += 4)
            doc_write(d, hex_digit(s[0]) << 4 | hex_digit(s[1]),
                      (u8)(hex_digit(s[2]) << 4 | hex_digit(s[3])), op == 'w');
    }
    sound_tick();
}

/* ---- Icons (ESC ] 6464 ; icon ; <fallback> ; <path> ST) ----
 * The next two letters (cat's two leading spaces) show the icon instead.
 * Only icon files are drawn: those in System/Icons, or a package's Icon
 * (gs_is_icon_path), SVG and 64 KB at most. If Ink can't read one, the
 * standard icon named by <fallback> (App, Folder or Document) is drawn.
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
    int i = icon_slot(path);
    if (i < 0 && s[0] && !strchr(s, '/')) {
        char standard[400];
        gs_standard_icon(s, standard, sizeof(standard));
        i = icon_slot(standard);
    }
    icon_waiting = i + 1;                  /* none (0) still takes the two cells' place */
    icon_half = 0;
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

/* ESC ] 6464 ; <command> ; <numbers> ST */
static void picture_code(char *s)
{
    char *word[10];
    int n = 0;
    word[n++] = s;
    if (!strncmp(s, "click;", 6)) {        /* GS/BASIC's speaker (see "Sound") */
        click_code(s + 6);
        return;
    }
    if (!strncmp(s, "doc;", 4)) {          /* GS/BASIC's Ensoniq chip (see "Sound") */
        doc_code(s + 4);
        return;
    }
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
            if (osc_len < (int)sizeof(osc) && osc_len >= 5 && !memcmp(osc, "6464;", 5)) {
                osc[osc_len] = 0;
                picture_code(osc + 5);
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
    const u32 *icon = k->icon && k->icon <= slots_used ? icon_dots(k->icon - 1, bg) : NULL;
    if (icon) {
        u32 *row = canvas.pixels + (u64)(top + r * ch) * canvas.stride + left + c * cw;
        const u32 *from = icon + k->part * cw;
        for (int y = 0; y < ch; y++, row += canvas.stride, from += 2 * cw)
            memcpy(row, from, (usize)cw * 4);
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
                out = mix(out & 0xffffff, FOREGROUND, cu[lx]);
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

/* Are any shells still open? (Console 0 is the system's.) */
static bool shells_open(void)
{
    int s = gs_console(GS_CONSOLE_STATUS, 0);
    return s < 0 || (GS_CONSOLE_OPEN(s) & 0xfe) != 0;
}


/* ---- In a window (desktop-spec, piece 4 step 7) ----
 *
 * On the desktop, login starts `gsterm --window N` for each shell, as the
 * system. It asks the window server for an ordinary window and draws
 * console N into it, with the same terminal code as on the whole screen
 * (Paul's choices, 6 Dec 2026: one window per shell; GS/Term keeps its
 * own drawing). Its letters use the Toolbox's cell, 8 by 16 points.
 *
 *   - The kernel gives console N a window of its own (gs_console_window):
 *     its own size and its own copy of what's printed on it, so every
 *     window keeps up, in front or not.
 *   - It draws into a picture of its own, then copies what changed into
 *     whichever of the window's two pictures is free, and shows it.
 *   - Resizing goes by whole cells; the console's size follows, and a
 *     full-screen program on it is told to draw again.
 *   - Keys typed into the window are typed into console N.
 *   - Menus: Shell (New Shell, Close Shell) and Edit (Paste, greyed until
 *     the Scrap exists). The close box, Close Shell and the shell ending
 *     all close the window; login then closes the console. */

#define WIN_PAD      4                     /* points round the grid */
#define WIN_COLS     80
#define WIN_ROWS     24
#define WIN_BELL_BOX 0

static struct gs_window win;
static u32 *offscreen;                     /* what we draw into: the canvas */
static int pend[4];                        /* drawn, not yet shown: x0, y0, x1, y1 */
static int stale[2][4];                    /* each picture's part that's out of date */
static float mono_size;

enum { MENU_SHELL, MENU_EDIT };
enum { ITEM_NEW, ITEM_CLOSE };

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

static void screen_show(u32 x, u32 y, u32 w, u32 h)
{
    if (win_console < 0)
        gs_screen_show(x, y, w, h);
    else
        rect_add(pend, (int)x, (int)y, (int)(x + w), (int)(y + h));
}

/* What's drawn, into a free picture, on to the screen. If neither
 * picture is free yet it waits (a WS_FREE comes), keeping what's owed. */
static void present(void)
{
    if (pend[2] <= pend[0])
        return;
    int b = gs_window_back(&win);
    if (b < 0)
        return;
    int u[4] = { pend[0], pend[1], pend[2], pend[3] };
    rect_add(u, stale[b][0], stale[b][1], stale[b][2], stale[b][3]);
    int w = (int)win.width, h = (int)win.height;
    if (u[0] < 0) u[0] = 0;
    if (u[1] < 0) u[1] = 0;
    if (u[2] > w) u[2] = w;
    if (u[3] > h) u[3] = h;
    for (int y = u[1]; y < u[3]; y++)
        memcpy(win.pictures[b] + (u64)y * w + u[0], offscreen + (u64)y * w + u[0],
               (usize)(u[2] - u[0]) * 4);
    gs_window_show(&win, b, pend[0], pend[1], pend[2] - pend[0], pend[3] - pend[1]);
    rect_add(stale[1 - b], pend[0], pend[1], pend[2], pend[3]);
    memset(stale[b], 0, sizeof(stale[b]));
    memset(pend, 0, sizeof(pend));
}

/* The grid that fits the window: whole 8 by 16 point cells, inside the
 * padding (the window's steps make the leftover exactly that). */
static void window_layout(void)
{
    int s = canvas.scale;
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

/* After a WS_RESIZED: new pictures, a new grid, the text kept. */
static void window_resized(u32 w, u32 h)
{
    if (w == win.width && h == win.height)
        return;
    u32 *more = malloc((usize)w * h * 4);
    if (!more)
        return;
    if (gs_window_resize(&win, w, h)) {
        free(more);
        return;
    }
    free(offscreen);
    offscreen = more;
    ink_canvas_init(&canvas, offscreen, (int)w, (int)h, (int)w, (int)win.scale);

    int mc = main_layout.cols, mr = main_layout.rows, was = which;
    window_layout();
    if (pic->text_cols > 0 && pic->text_rows > 0)
        fit_layout(&main_layout, pic->text_cols, pic->text_rows);
    else
        main_layout = full_layout;
    which = 0;
    use_layout(&main_layout);
    keep_text(mc, mr);
    if (was == 1) {                        /* a full-screen program: it draws again */
        use_layout(&full_layout);
        which = 1;
        clear_rows(0, rows);
    }
    scroll_top = 0;
    scroll_bottom = rows - 1;
    move_to(pen.row, pen.col);
    memset(pend, 0, sizeof(pend));
    for (int i = 0; i < 2; i++) {          /* both new pictures start empty */
        memset(stale[i], 0, sizeof(stale[i]));
        rect_add(stale[i], 0, 0, (int)w, (int)h);
    }
    repaint();
    gs_console_window(win_console, full_layout.rows, full_layout.cols);
}

static void window_menus(void)
{
    gs_menus *b = gs_menus_new();
    if (!b)
        return;
    gs_menus_add_menu(b, "Shell");
    gs_menus_add_item(b, "New Shell", 'N', 0);
    gs_menus_add_item(b, "Close Shell", 'W', 0);
    gs_menus_add_menu(b, "Edit");
    gs_menus_add_item(b, "Paste", 'V', WS_ITEM_DISABLED);   /* until the Scrap exists */
    gs_window_menus(&win, b);              /* it keeps b */
}

/* A menu choice, or its shortcut. Returns false to close the window. */
static bool window_command(int menu, int item)
{
    if (menu == MENU_SHELL && item == ITEM_NEW)
        gs_console(GS_CONSOLE_REQUEST, 0);         /* login opens it, with its window */
    else if (menu == MENU_SHELL && item == ITEM_CLOSE)
        return false;
    return true;
}

/* One event from the window server. Returns false to close the window. */
static bool window_event(const struct ws_event *e)
{
    if (gs_window_note(&win, e))
        return true;                               /* a picture is free */
    switch (e->kind) {
    case WS_CLOSE:
        return false;
    case WS_REFUSED:
        return false;
    case WS_RESIZED:
        window_resized((u32)e->x, (u32)e->y);
        return true;
    case WS_FRONT:
        gs_console(GS_CONSOLE_SWITCH, win_console);   /* the serial line and Ctrl-T follow */
        return true;
    case WS_MENU:
        if ((u32)e->y == gs_window_menu_number(&win))
            return window_command(e->code, e->x);
        return true;
    case WS_KEY: {
        bool command = (e->mods & GS_MOD_SYSTEM) ||
                       ((e->mods & GS_MOD_CTRL) && (e->mods & GS_MOD_ALT));
        if (command && e->code >= 0x04 && e->code <= 0x1d) {   /* a shortcut */
            char k = (char)('A' + e->code - 0x04);
            if (k == 'N')
                return window_command(MENU_SHELL, ITEM_NEW);
            if (k == 'W')
                return window_command(MENU_SHELL, ITEM_CLOSE);
            if (k == 'M')
                gs_window_zoom(&win);
            return true;
        }
        char b[16];
        int n = gs_key_terminal(e->code, e->mods, e->chars, e->count, b);
        if (n == 1 && b[0] == GS_KEY_NEXT_SHELL)
            return true;                           /* one window per shell: nothing to switch */
        if (n > 0)
            gs_console_type_into(win_console, b, (u32)n);
        return true;
    }
    }
    return true;
}

static int window_main(int console)
{
    if (console <= 0 || console >= CONSOLES)
        return 1;
    win_console = console;
    char box_name[GS_BOX_NAME];
    snprintf(box_name, sizeof(box_name), "gsterm/%d", console);
    int box = gs_box_open(box_name, GS_POST_SYSTEM);
    if (box < 0) {
        printf(C_RED "  [gsterm] can't open its letterbox: %s" C_RESET "\n", gs_error_text(box));
        return 1;
    }
    gs_box_bell(box, WIN_BELL_BOX);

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

    char title[WS_TITLE_MAX];
    snprintf(title, sizeof(title), "Shell %d", console);
    u32 iw = 2 * WIN_PAD + WIN_COLS * 8, ih = 2 * WIN_PAD + WIN_ROWS * 16;
    int err = gs_window_new(&win, box_name, 0, title, iw, ih, WS_PLACE_ANY, 0, 0);
    if (err) {
        printf(C_RED "  [gsterm] can't open a window: %s" C_RESET "\n", gs_error_text(err));
        return 1;
    }
    offscreen = malloc((usize)win.width * win.height * 4);

    /* Room for the biggest grid the screen could hold. */
    struct gs_screen_info screen;
    grid_cells = 80 * 48;
    if (gs_display_size(&screen) == GS_OK) {
        usize most = (usize)(screen.width / (8 * screen.scale) + 1) * (screen.height / (16 * screen.scale) + 1);
        if (most > grid_cells)
            grid_cells = most;
    }
    screens[0].cells = malloc(grid_cells * sizeof(struct cell));
    screens[1].cells = malloc(grid_cells * sizeof(struct cell));
    u8 *bytes = malloc(MIRROR_READ);
    if (!offscreen || !screens[0].cells || !screens[1].cells || !bytes) {
        printf(C_RED "  [gsterm] not enough memory" C_RESET "\n");
        gs_window_close(&win);
        return 1;
    }
    ink_canvas_init(&canvas, offscreen, (int)win.width, (int)win.height, (int)win.width, (int)win.scale);
    window_layout();
    make_palette();
    reset_all();
    front_changed();
    ink_fill(&canvas, INK_HEX(BACKGROUND));
    rect_add(pend, 0, 0, (int)win.width, (int)win.height);

    struct ws_size_rules r;
    memset(&r, 0, sizeof(r));
    r.step_w = 8;
    r.step_h = 16;
    r.base_w = r.base_h = 2 * WIN_PAD;
    r.min_w = 2 * WIN_PAD + 20 * 8;
    r.min_h = 2 * WIN_PAD + 5 * 16;
    gs_window_size_rules(&win, &r);
    window_menus();

    err = gs_console_window(console, rows, cols);
    if (err) {
        printf(C_RED "  [gsterm] shell %d: %s" C_RESET "\n", console, gs_error_text(err));
        gs_window_close(&win);
        return 1;
    }
    present();

    u64 now = gs_uptime(), blink = now + BLINK_MS, drawn = 0;
    cursor_lit = true;
    bool open = true;
    while (open) {
        struct gs_message m;
        while (open && gs_box_collect(box, &m, 0) >= 0) {
            u32 number;
            struct ws_event ev[WS_WINDOW_EVENTS_MAX];
            int n = gs_window_events(&m, &number, ev);
            for (int k = 0; k < n && open; k++)
                open = window_event(&ev[k]);
        }
        if (!open)
            break;
        int n = gs_console_window_read(console, bytes, MIRROR_READ);
        if (n < 0)
            break;                         /* the shell has closed */
        now = gs_uptime();
        if (n > 0) {
            int was_row = pen.row;
            for (int i = 0; i < n; i++)
                take(bytes[i]);
            dirty[was_row] = dirty[pen.row] = true;
            cursor_lit = true;
            blink = now + BLINK_MS;
        } else if (now >= blink) {
            cursor_lit = !cursor_lit;
            dirty[pen.row] = true;
            blink = now + BLINK_MS;
        }
        if (n == 0 || now >= drawn + FRAME_MS) {
            draw();
            present();
            drawn = now;
        }
        sound_tick();
        if (n == 0)
            gs_bell_wait(GS_BELL(WIN_BELL_BOX), FRAME_MS);
        else if (n < MIRROR_READ)
            gs_sleep(2);
    }

    gs_console_window(console, 0, 0);
    gs_window_close(&win);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--window") == 0)
    {
        int n = 0;
        for (const char *d = argv[2]; *d >= '0' && *d <= '9'; d++)
            n = n * 10 + (*d - '0');
        return window_main(n);
    }

    /* Borrow the screen from the window server (windowserver.h): it
     * steps aside, and types the keyboard's keys into the consoles for
     * us. Our letterbox is only for its answer. */
    struct gs_screen_info screen;
    int box = gs_box_open("gsterm", GS_POST_SYSTEM);
    int err = box < 0 ? box : gs_borrow_screen(box, "gsterm", WINDOWSERVER_TYPE_KEYS, &screen);
    if (err == GS_ERR_NOT_FOUND)
        return 0;                          /* no screen: the serial line is all there is */
    if (err) {
        printf(C_RED "  [gsterm] can't use the screen: %s" C_RESET "\n", gs_error_text(err));
        return 1;
    }
    ink_canvas_init(&canvas, (u32 *)screen.pixels, (int)screen.width, (int)screen.height,
                    (int)(screen.row_bytes / 4), (int)screen.scale);

    char path[512], why[80];
    system_path(path, sizeof(path), FONT_PATH);
    font = ink_open_font(path, why, sizeof(why));
    if (!font) {
        printf(C_RED "  [gsterm] %s %s" C_RESET "\n", FONT_PATH, why);
        gs_screen_close();
        return 1;
    }
    float ascent, descent;
    ink_font_metrics(font, FONT_SIZE, &ascent, &descent, NULL);
    int s = canvas.scale;
    cw = (int)floorf(ink_text_width(font, FONT_SIZE, "M") + 0.5f) * s;
    base = (int)floorf(ascent + 0.5f) * s;
    ch = base + (int)floorf(descent + 0.5f) * s;
    cols = clamp(canvas.width / cw, 10, MAX_COLS);
    rows = clamp(canvas.height / ch, 2, MAX_ROWS);
    full_layout = (struct layout){ cols, rows, cw, ch, base, 0, 0, 1, 1, FONT_SIZE, 0, font };
    letter_font = font;
    system_path(path, sizeof(path), WOZ_PATH);
    woz = ink_open_font(path, why, sizeof(why));   /* missing: Ada.64 Mono, stretched */
    place(&full_layout);

    make_palette();
    grid_cells = (usize)rows * cols;
    if (grid_cells < 80 * 48)
        grid_cells = 80 * 48;              /* room for GS/BASIC's 80 x 24 too */
    screens[0].cells = malloc(grid_cells * sizeof(struct cell));
    screens[1].cells = malloc(grid_cells * sizeof(struct cell));
    u8 *bytes = malloc(MIRROR_READ);
    if (!screens[0].cells || !screens[1].cells || !bytes) {
        printf(C_RED "  [gsterm] not enough memory" C_RESET "\n");
        gs_screen_close();
        return 1;
    }
    reset_all();
    front_changed();
    ink_fill(&canvas, INK_HEX(BACKGROUND));
    gs_screen_show(0, 0, (u32)canvas.width, (u32)canvas.height);

    gs_console(GS_CONSOLE_SET_SIZE, rows << 16 | cols);

    u64 now = gs_uptime(), blink = now + BLINK_MS, checked = now, drawn = 0;
    cursor_lit = true;
    for (;;) {
        int n = gs_console_mirror(bytes, MIRROR_READ);
        if (n == GS_ERR_BUSY) {
            printf(C_GREY "  [gsterm] already running" C_RESET "\n");
            break;
        }
        now = gs_uptime();
        if (n > 0) {
            int was_row = pen.row;
            for (int i = 0; i < n; i++)
                take(bytes[i]);
            dirty[was_row] = dirty[pen.row] = true;
            cursor_lit = true;             /* steady while text arrives */
            blink = now + BLINK_MS;
        } else if (now >= blink) {
            cursor_lit = !cursor_lit;
            dirty[pen.row] = true;
            blink = now + BLINK_MS;
        }
        if (n == 0 || now >= drawn + FRAME_MS) {
            draw();                        /* at most once a frame while bytes pour in */
            drawn = now;
        }
        sound_tick();                      /* a piece of GS/BASIC's sound waiting to play */
        if (now >= checked + 250) {
            checked = now;
            if (!shells_open())
                break;                     /* logged out */
        }
        if (n == 0)
            gs_sleep(FRAME_MS);
        else if (n < MIRROR_READ)
            gs_sleep(2);                   /* busy (a picture, say): keep up, or the kernel redraws */
    }

    ink_fill(&canvas, INK_HEX(0x000000));
    gs_screen_show(0, 0, (u32)canvas.width, (u32)canvas.height);
    gs_console(GS_CONSOLE_SET_SIZE, 0);
    gs_screen_close();
    return 0;
}
