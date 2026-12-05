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
 *     ends. */

#include "gs.h"
#include "ink.h"
#include "math.h"
#include "windowserver.h"

#define FONT_PATH   "System/Fonts/Ada.64 Mono"
#define FONT_SIZE   26.0f
#define BACKGROUND  0x1c1c24u              /* as the startup screen */
#define FOREGROUND  0xdcdcdcu
#define BLINK_MS    250
#define FRAME_MS    16
#define CURSOR_CODE 0xF814
#define MAX_ROWS    200
#define MAX_COLS    400

/* ---- The screen and the font ---- */

static ink_canvas canvas;
static ink_font *font;
static int cw, ch, base;                   /* a cell, and its baseline, in dots */
static int left, top;                      /* where the grid starts, in dots */
static int rows, cols;

/* Each letter drawn once: how much of each dot it covers (0 to 255). */
#define CACHE 512
static struct { u32 code; u8 *cover; } cache[CACHE];

static const u8 *letter(u32 code)
{
    if (code != ' ' && !ink_font_has(font, code))
        code = '?';
    u32 i = (code * 2654435761u) % CACHE;
    for (int n = 0; n < CACHE; n++, i = (i + 1) % CACHE) {
        if (cache[i].cover && cache[i].code == code)
            return cache[i].cover;
        if (!cache[i].cover)
            break;
    }
    if (cache[i].cover)                    /* full (it never should be) */
        return NULL;
    u32 *dots = calloc((usize)cw * ch, 4);
    u8 *cover = malloc((usize)cw * ch);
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
    ink_canvas_init(&c, dots, cw, ch, cw, canvas.scale);
    ink_text(&c, font, FONT_SIZE, 0, (float)base / canvas.scale, text, INK_HEX(0xffffff));
    for (int k = 0; k < cw * ch; k++)
        cover[k] = (u8)(dots[k] >> 8);     /* white on black: any channel will do */
    free(dots);
    cache[i].code = code;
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

struct cell { u32 code, fg, bg; u8 attr; };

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

static struct cell blank(void)
{
    struct cell b = { ' ', FOREGROUND, pen.bg, 0 };   /* cleared in the pen's background */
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

/* ---- Escape codes ---- */

enum { GROUND, ESCAPE, CSI, OSC, SKIP_ONE } state;
static int params[16], nparams;
static bool private_mode;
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
                clear_rows(0, rows);
            } else {
                which = 0;
                pen = saved_main;
            }
            for (int r = 0; r < rows; r++)
                dirty[r] = true;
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
        case ']': state = OSC; break;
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
        case 'c': reset_all(); break;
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

    case OSC:                              /* skip to BEL or ESC \ */
        if (b == 0x07)
            state = GROUND;
        else if (b == 0x1b)
            state = ESCAPE;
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
    const u8 *cover = k->code == ' ' ? NULL : letter(k->code);
    const u8 *cursor = NULL;
    if (cursor_lit && show_cursor && r == pen.row && c == pen.col)
        cursor = letter(CURSOR_CODE);
    int line = (k->attr & UNDERLINE) ? base + canvas.scale : -1;
    u32 *dot = canvas.pixels + (u64)(top + r * ch) * canvas.stride + left + c * cw;
    for (int y = 0; y < ch; y++, dot += canvas.stride) {
        for (int x = 0; x < cw; x++) {
            u32 a = cover ? cover[y * cw + x] : 0;
            if (y >= line && y < line + canvas.scale)
                a = 255;
            u32 out = mix(bg, fg, a);
            if (cursor && cursor[y * cw + x])
                out = mix(out & 0xffffff, FOREGROUND, cursor[y * cw + x]);
            dot[x] = out;
        }
    }
}

static void draw(void)
{
    int first = -1, last = -1;
    for (int r = 0; r < rows; r++) {
        if (!dirty[r])
            continue;
        for (int c = 0; c < cols; c++)
            draw_cell(r, c);
        dirty[r] = false;
        if (first < 0)
            first = r;
        last = r;
    }
    if (first >= 0)
        gs_screen_show((u32)left, (u32)(top + first * ch), (u32)(cols * cw), (u32)((last - first + 1) * ch));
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

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    /* The startup screen may still be fading, or the window server has
     * the screen: ask it to lend it (it steps aside, and types the
     * keyboard's keys into the consoles for us), and wait. Asked each
     * time, as it may not have started when we first ask. */
    struct gs_screen_info screen;
    int err;
    for (int tries = 0; (err = gs_screen_open(&screen)) == GS_ERR_BUSY && tries < 100; tries++) {
        struct windowserver_message lend = { WINDOWSERVER_LEND_SCREEN };
        gs_box_post(WINDOWSERVER_BOX, &lend, sizeof(lend));
        gs_sleep(100);
    }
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
    left = (canvas.width - cols * cw) / 2;
    top = (canvas.height - rows * ch) / 2;

    make_palette();
    screens[0].cells = malloc((usize)rows * cols * sizeof(struct cell));
    screens[1].cells = malloc((usize)rows * cols * sizeof(struct cell));
    u8 *bytes = malloc(4096);
    if (!screens[0].cells || !screens[1].cells || !bytes) {
        printf(C_RED "  [gsterm] not enough memory" C_RESET "\n");
        gs_screen_close();
        return 1;
    }
    reset_all();
    ink_fill(&canvas, INK_HEX(BACKGROUND));
    gs_screen_show(0, 0, (u32)canvas.width, (u32)canvas.height);

    gs_console(GS_CONSOLE_SET_SIZE, rows << 16 | cols);

    u64 now = gs_uptime(), blink = now + BLINK_MS, checked = now;
    cursor_lit = true;
    for (;;) {
        int n = gs_console_mirror(bytes, 4096);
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
        draw();
        if (now >= checked + 250) {
            checked = now;
            if (!shells_open())
                break;                     /* logged out */
        }
        if (n < 4096)
            gs_sleep(FRAME_MS);
    }

    ink_fill(&canvas, INK_HEX(0x000000));
    gs_screen_show(0, 0, (u32)canvas.width, (u32)canvas.height);
    gs_console(GS_CONSOLE_SET_SIZE, 0);
    gs_screen_close();
    return 0;
}
