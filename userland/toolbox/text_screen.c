/* The Toolbox's text back end: the screen grid.
 *
 * Two grids of cells: `want`, what the managers have painted, and
 * `shown`, what the terminal is showing now. tbx_flush compares them and
 * sends only the differences, moving the cursor only when it has to and
 * changing colour only when it has to.
 *
 * Line wrapping is turned off while the Toolbox has the screen, so
 * writing the bottom-right cell can't scroll the screen. (The kernel
 * turns it back on when a full-screen program ends, even if it crashed.) */

#include "tb_private.h"

struct cell {
    u32 ch;                 /* a code point; 0 = the right half of a wide character */
    u8 colour, background, style;
    u8 unused;
};

static struct cell *want, *shown;
static int rows, columns;
static bool shown_valid;            /* false: the terminal must be cleared first */
static bool popup;                  /* over another program's screen (the task menu) */
static int cursor_row = -1, cursor_col;
static int shown_cursor_row = -2, shown_cursor_col;   /* -2: not known */
u32 tbx_bytes_sent;

/* ---- Sending, in big pieces ---- */

static char out[8192];
static usize out_len;

static void send_now(void)
{
    if (out_len) {
        gs_write(GS_STDOUT, out, out_len);
        tbx_bytes_sent += (u32)out_len;
        out_len = 0;
    }
}

static void send(const char *s, usize n)
{
    while (n) {
        if (out_len == sizeof(out))
            send_now();
        usize room = sizeof(out) - out_len;
        usize take = n < room ? n : room;
        memcpy(out + out_len, s, take);
        out_len += take;
        s += take;
        n -= take;
    }
}

static void send_str(const char *s) { send(s, strlen(s)); }

static void send_num(int n)
{
    char b[12];
    int i = sizeof(b);
    do {
        b[--i] = (char)('0' + n % 10);
        n /= 10;
    } while (n);
    send(b + i, sizeof(b) - (usize)i);
}

static void send_utf8(u32 c)
{
    char b[4];
    usize n;
    if (c < 0x80) {
        b[0] = (char)c; n = 1;
    } else if (c < 0x800) {
        b[0] = (char)(0xc0 | (c >> 6));
        b[1] = (char)(0x80 | (c & 0x3f)); n = 2;
    } else if (c < 0x10000) {
        b[0] = (char)(0xe0 | (c >> 12));
        b[1] = (char)(0x80 | ((c >> 6) & 0x3f));
        b[2] = (char)(0x80 | (c & 0x3f)); n = 3;
    } else {
        b[0] = (char)(0xf0 | (c >> 18));
        b[1] = (char)(0x80 | ((c >> 12) & 0x3f));
        b[2] = (char)(0x80 | ((c >> 6) & 0x3f));
        b[3] = (char)(0x80 | (c & 0x3f)); n = 4;
    }
    send(b, n);
}

static void send_move(int row, int col)
{
    send_str("\x1b[");
    send_num(row + 1);
    send_str(";");
    send_num(col + 1);
    send_str("H");
}

/* The 256-colour codes for TB_ colours: the same ones the shell and the
 * task menu use. 0 means the terminal's own colour. */
static const u8 colour_code[TB_COLOURS] = {
    [TB_DEFAULT] = 0, [TB_BLACK] = 16, [TB_DARK_GREY] = 238, [TB_GREY] = 245,
    [TB_LIGHT_GREY] = 250, [TB_WHITE] = 231, [TB_GREEN] = 70, [TB_YELLOW] = 214,
    [TB_ORANGE] = 208, [TB_RED] = 160, [TB_PURPLE] = 91, [TB_BLUE] = 38,
    [TB_DARKER_GREY] = 236, [TB_DIM_GREY] = 242,
};

static struct cell pen;             /* the colours the terminal is set to */
static bool pen_known;

static void send_pen(const struct cell *c)
{
    if (pen_known && pen.colour == c->colour && pen.background == c->background
        && pen.style == c->style)
        return;
    send_str("\x1b[0");
    if (c->style & TB_BOLD)      send_str(";1");
    if (c->style & TB_UNDERLINE) send_str(";4");
    if (c->style & TB_REVERSE)   send_str(";7");
    if (c->colour)     { send_str(";38;5;"); send_num(colour_code[c->colour]); }
    if (c->background) { send_str(";48;5;"); send_num(colour_code[c->background]); }
    send_str("m");
    pen = *c;
    pen_known = true;
}

/* ---- Characters ---- */

u32 tbx_utf8_next(const char **sp)
{
    const u8 *s = (const u8 *)*sp;
    u32 c = s[0];
    int more = c < 0x80 ? 0 : (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2
             : (c & 0xf8) == 0xf0 ? 3 : -1;
    if (more < 0) {
        *sp += 1;
        return 0xfffd;                /* not UTF-8: the replacement character */
    }
    c &= more == 0 ? 0x7f : more == 1 ? 0x1f : more == 2 ? 0x0f : 0x07;
    for (int i = 1; i <= more; i++) {
        if ((s[i] & 0xc0) != 0x80) {
            *sp += i;
            return 0xfffd;
        }
        c = (c << 6) | (s[i] & 0x3f);
    }
    *sp += 1 + more;
    return c;
}

/* Wide characters: the East Asian scripts and most emoji. A short list
 * of ranges rather than the full Unicode tables, which is close enough
 * for now. */
int tbx_char_width(u32 c)
{
    static const u32 wide[][2] = {
        { 0x1100, 0x115f }, { 0x2e80, 0x303e }, { 0x3041, 0x33ff },
        { 0x3400, 0x4dbf }, { 0x4e00, 0x9fff }, { 0xa000, 0xa4cf },
        { 0xac00, 0xd7a3 }, { 0xf900, 0xfaff }, { 0xfe30, 0xfe4f },
        { 0xff00, 0xff60 }, { 0xffe0, 0xffe6 }, { 0x1f300, 0x1f64f },
        { 0x1f900, 0x1f9ff }, { 0x20000, 0x3fffd },
    };
    if (c < 0x1100)
        return 1;
    for (usize i = 0; i < sizeof(wide) / sizeof(wide[0]); i++)
        if (c >= wide[i][0] && c <= wide[i][1])
            return 2;
    return 1;
}

/* ---- The grid ---- */

static void blank(struct cell *c, int background)
{
    c->ch = ' ';
    c->colour = TB_DEFAULT;
    c->background = (u8)background;
    c->style = 0;
    c->unused = 0;
}

static bool make_grids(void)
{
    int r, c;
    gs_screen_size(&r, &c);
    free(want);
    free(shown);
    want = malloc((usize)r * (usize)c * sizeof(struct cell));
    shown = malloc((usize)r * (usize)c * sizeof(struct cell));
    if (!want || !shown)
        return false;
    rows = r;
    columns = c;
    tbx_clear(TB_DEFAULT);
    shown_valid = false;
    return true;
}

void tbx_size(int *r, int *c)
{
    *r = rows;
    *c = columns;
}

/* Graphics: the surface being painted (a window's inside, in cells). */
void tbx_set_size(int r, int c)
{
    rows = r;
    columns = c;
}

void tbx_clear(int background)
{
    for (int i = 0; i < rows * columns; i++)
        blank(&want[i], background);
}

/* Puts one character, keeping wide characters whole: overwriting either
 * half of one blanks the other half. */
static void put(int row, int col, u32 ch, int width, int colour, int background, int style)
{
    struct cell *line = &want[row * columns];
    if (line[col].ch == 0 && col > 0)
        blank(&line[col - 1], line[col - 1].background);
    if (col + width < columns && line[col + width].ch == 0)
        blank(&line[col + width], line[col + width].background);
    struct cell *c = &line[col];
    c->ch = ch;
    c->colour = (u8)colour;
    c->background = (u8)background;
    c->style = (u8)style;
    if (width == 2) {
        line[col + 1] = *c;
        line[col + 1].ch = 0;
    }
}

int tbx_text(int row, int col, int max, const char *text,
             int colour, int background, int style)
{
    if (row < 0 || row >= rows || col >= columns)
        return 0;
    int end = col + max;
    if (end > columns)
        end = columns;
    int start = col;
    while (*text && col < end) {
        u32 ch = tbx_utf8_next(&text);
        if (ch < 32 || ch == 127)
            ch = ' ';                   /* control characters: never sent raw */
        int w = tbx_char_width(ch);
        if (col + w > end) {            /* half a wide character won't fit */
            put(row, col, ' ', 1, colour, background, style);
            col++;
            break;
        }
        if (col >= 0)
            put(row, col, ch, w, colour, background, style);
        col += w;
    }
    return col - start;
}

void tbx_fill(int row, int col, int nrows, int ncols, u32 ch,
              int colour, int background, int style)
{
    int w = tbx_char_width(ch);
    for (int r = row; r < row + nrows; r++) {
        if (r < 0 || r >= rows)
            continue;
        for (int c = col; c + w <= col + ncols; c += w)
            if (c >= 0 && c + w <= columns)
                put(r, c, ch, w, colour, background, style);
    }
}

void tbx_cursor(int row, int col)
{
    cursor_row = row;
    cursor_col = col;
}

/* ---- Sending the changes ---- */

void tbx_flush(void)
{
    tbx_bytes_sent = 0;
    bool any = false;

    if (!shown_valid) {
        /* Clear the terminal; it then shows blank cells everywhere. */
        send_str("\x1b[?25l\x1b[0m\x1b[2J");
        pen.colour = pen.background = pen.style = 0;
        pen_known = true;
        for (int i = 0; i < rows * columns; i++)
            blank(&shown[i], TB_DEFAULT);
        shown_valid = true;
        shown_cursor_row = -2;
        any = true;
    }

    int at_row = -1, at_col = -1;       /* where the terminal's cursor is */
    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < columns; c++) {
            struct cell *w = &want[r * columns + c];
            struct cell *s = &shown[r * columns + c];
            if (w->ch == s->ch && w->colour == s->colour && w->background == s->background
                && w->style == s->style)
                continue;
            int col = c;
            if (w->ch == 0 && c > 0)    /* the right half of a wide character: */
                col = c - 1;            /* send the whole character */
            struct cell *lead = &want[r * columns + col];
            if (!any) {
                send_str("\x1b[?25l");  /* no flicker while drawing */
                any = true;
            }
            if (at_row != r || at_col != col)
                send_move(r, col);
            send_pen(lead);
            send_utf8(lead->ch ? lead->ch : ' ');
            int width = (lead->ch && tbx_char_width(lead->ch) == 2 && col + 1 < columns) ? 2 : 1;
            for (int k = 0; k < width; k++)
                shown[r * columns + col + k] = want[r * columns + col + k];
            at_row = r;
            at_col = col + width;
            if (at_col >= columns)
                at_row = -1;            /* wrapping is off: the cursor stays put */
            c = col + width - 1;
        }
    }

    /* The cursor: put it where it should be, if anything moved it. */
    if (any || cursor_row != shown_cursor_row || cursor_col != shown_cursor_col) {
        if (cursor_row >= 0 && cursor_row < rows) {
            send_move(cursor_row, cursor_col < columns ? cursor_col : columns - 1);
            send_str("\x1b[?25h");
        } else if (!any) {
            send_str("\x1b[?25l");
        }
        shown_cursor_row = cursor_row;
        shown_cursor_col = cursor_col;
    }
    send_now();
}

bool tbx_screen_redraw(void)
{
    if (tbx_graphics)
        return false;               /* each window is drawn whole anyway */
    int r, c;
    gs_screen_size(&r, &c);
    bool changed = r != rows || c != columns;
    if (changed)
        make_grids();
    shown_valid = false;
    pen_known = false;
    return changed;
}

/* Full-screen: the kernel keeps this shell's screen and puts it back
 * afterwards. Pop-up: grab the screen from whoever has it, and draw on
 * the terminal's second screen, which the terminal swaps back after. */
bool tbx_graphics;

bool tbx_screen_start(bool as_popup)
{
    /* Launched on the desktop: real windows (a pop-up is always text). */
    if (!as_popup && gs_on_desktop()) {
        tbx_graphics = tbg_start();
        return tbx_graphics;
    }
    int err;
    if (as_popup) {
        err = gs_console(GS_CONSOLE_GRAB, 0);
        if (err != GS_OK)
            return false;
        send_str("\x1b[?1049h");
    } else {
        err = gs_full_screen(true);
        if (err == GS_ERR_DENIED) {
            eprintf("Another program already has the screen in this shell.\n"
                    "Open another shell with Ctrl-E to run this one.\n");
            return false;
        }
        if (err < 0) {
            eprintf("Can't take over the screen: %s\n", gs_error_text(err));
            return false;
        }
    }
    popup = as_popup;
    send_str("\x1b[?7l");               /* no line wrapping */
    pen_known = false;
    shown_cursor_row = -2;
    if (!make_grids()) {
        tbx_screen_end();
        return false;
    }
    return true;
}

void tbx_screen_end(void)
{
    if (tbx_graphics) {
        tbg_end();
        tbx_graphics = false;
        return;
    }
    send_str("\x1b[0m\x1b[?7h\x1b[?25h");
    if (popup) {
        send_str("\x1b[?1049l");
        send_now();
        gs_console(GS_CONSOLE_RELEASE, 0);
    } else {
        send_now();
        gs_full_screen(false);          /* the shell's screen comes back */
    }
    free(want);
    free(shown);
    want = shown = NULL;
    rows = columns = 0;
}

/* ---- Waiting for input ---- */

void tbx_wait(u64 wait, struct tbx_input *in)
{
    memset(in, 0, sizeof(*in));
    if (tbx_graphics) {
        tbg_wait(wait, in);
        return;
    }
    int key = gs_get_key(wait);
    if (key == GS_ERR_QUIT)
        in->kind = TBX_QUIT;            /* the system asks politely */
    else if (key < 0)
        in->kind = TBX_STOPPING;        /* the system is stopping the program */
    else if (key == GS_KEY_REDRAW)
        in->kind = TBX_REDRAW;
    else if (key > 0) {
        in->kind = TBX_KEY;
        in->key = key;
    }
}

char *tbx_strdup(const char *s)
{
    usize n = strlen(s ? s : "") + 1;
    char *d = malloc(n);
    if (d)
        memcpy(d, s ? s : "", n);
    return d;
}

/* A white frame of box-drawing characters. */
void tbx_box(int row, int col, int nrows, int ncols, int colour)
{
    if (nrows < 2 || ncols < 2)
        return;
    tbx_fill(row, col, 1, 1, 0x250c, colour, TB_DEFAULT, 0);
    tbx_fill(row, col + 1, 1, ncols - 2, 0x2500, colour, TB_DEFAULT, 0);
    tbx_fill(row, col + ncols - 1, 1, 1, 0x2510, colour, TB_DEFAULT, 0);
    tbx_fill(row + 1, col, nrows - 2, 1, 0x2502, colour, TB_DEFAULT, 0);
    tbx_fill(row + 1, col + ncols - 1, nrows - 2, 1, 0x2502, colour, TB_DEFAULT, 0);
    tbx_fill(row + nrows - 1, col, 1, 1, 0x2514, colour, TB_DEFAULT, 0);
    tbx_fill(row + nrows - 1, col + 1, 1, ncols - 2, 0x2500, colour, TB_DEFAULT, 0);
    tbx_fill(row + nrows - 1, col + ncols - 1, 1, 1, 0x2518, colour, TB_DEFAULT, 0);
}
