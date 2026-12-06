/* GS/BASIC: Applesoft BASIC for GS/OS 64 (Apps/GS BASIC). See docs/basic-spec.md.
 *
 *   gsbasic             the ] prompt; BYE leaves
 *   gsbasic hello.bas   runs the program, then goes back to the shell
 *
 * Ported from jsbasic, Joshua Bell's Applesoft BASIC in JavaScript:
 *   https://github.com/inexorabletash/jsbasic
 *   Copyright (C) 2009-2013 Joshua Bell
 *   Licensed under the Apache License, Version 2.0 (the "License"); you
 *   may not use this file except in compliance with the License. You may
 *   obtain a copy of the License at https://www.apache.org/licenses/LICENSE-2.0
 *   Unless required by applicable law or agreed to in writing, software
 *   distributed under the License is distributed on an "AS IS" BASIS,
 *   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or
 *   implied. See the License for the specific language governing
 *   permissions and limitations under the License.
 *
 * Changed for GS/OS 64 (2026): rewritten in C. jsbasic turns a whole
 * program into JavaScript; this keeps each line as tokens and runs the
 * tokens directly, so lines can be typed, listed and changed at the ]
 * prompt as on an Apple II. Numbers print as Applesoft prints them (nine
 * digits). Added: the ] prompt, LIST, NEW, DEL, CONT, LOAD, SAVE, RUN with
 * a file, CATALOG and BYE (as in ProDOS BASIC), Ctrl-C (BREAK), the three
 * text widths (PR#0, PR#3, PR#100) and our own keywords for later stages.
 *
 * Stages 1 to 3: text BASIC, Lo-Res (GR, COLOR=, PLOT, HLIN, VLIN, SCRN)
 * and Hi-Res (HGR, HGR2, HCOLOR=, HPLOT, HSCRN). Other graphics
 * statements are understood but answer ?NOT SUPPORTED ERROR until
 * GS/Term can draw them (stages 5 and 6).
 *
 * How it works:
 *   - Each line is turned into tokens when it's typed or loaded: keywords
 *     become one byte (0x80 and up), numbers and strings are stored ready
 *     to use, and variable names become a slot number. The line's text is
 *     kept too, for LIST and SAVE.
 *   - Running reads the tokens: exec_statement() for statements, expr()
 *     for expressions. Errors set `failed`; every step checks it and
 *     returns, and the run loop reports it (or goes to ONERR).
 *   - Strings made while working out an expression live in `pool`, which
 *     is emptied before each statement, so they never need freeing.
 *     Strings kept in variables are malloc'd. */

#include "gs.h"
#include "math.h"

/* ---- Errors ---- */

enum {
    E_NEXT_WITHOUT_FOR = 0, E_SYNTAX = 16, E_RETURN_WITHOUT_GOSUB = 22,
    E_OUT_OF_DATA = 42, E_ILLEGAL_QUANTITY = 53, E_OVERFLOW = 69,
    E_OUT_OF_MEMORY = 77, E_UNDEF_STATEMENT = 90, E_BAD_SUBSCRIPT = 107,
    E_REDIM = 120, E_DIVISION_BY_ZERO = 133, E_ILLEGAL_DIRECT = 149,
    E_TYPE_MISMATCH = 163, E_STRING_TOO_LONG = 176, E_TOO_COMPLEX = 191,
    E_CANT_CONTINUE = 210, E_UNDEF_FUNCTION = 224, E_NOT_SUPPORTED = 250,
    E_REENTER = 254, E_BREAK = 255,
};

static const struct { int code; const char *text; } error_texts[] = {
    { E_NEXT_WITHOUT_FOR, "NEXT WITHOUT FOR" }, { E_SYNTAX, "SYNTAX" },
    { E_RETURN_WITHOUT_GOSUB, "RETURN WITHOUT GOSUB" }, { E_OUT_OF_DATA, "OUT OF DATA" },
    { E_ILLEGAL_QUANTITY, "ILLEGAL QUANTITY" }, { E_OVERFLOW, "OVERFLOW" },
    { E_OUT_OF_MEMORY, "OUT OF MEMORY" }, { E_UNDEF_STATEMENT, "UNDEF'D STATEMENT" },
    { E_BAD_SUBSCRIPT, "BAD SUBSCRIPT" }, { E_REDIM, "REDIM'D ARRAY" },
    { E_DIVISION_BY_ZERO, "DIVISION BY ZERO" }, { E_ILLEGAL_DIRECT, "ILLEGAL DIRECT" },
    { E_TYPE_MISMATCH, "TYPE MISMATCH" }, { E_STRING_TOO_LONG, "STRING TOO LONG" },
    { E_TOO_COMPLEX, "FORMULA TOO COMPLEX" }, { E_CANT_CONTINUE, "CAN'T CONTINUE" },
    { E_UNDEF_FUNCTION, "UNDEF'D FUNCTION" }, { E_NOT_SUPPORTED, "NOT SUPPORTED" },
    { E_REENTER, "RE-ENTER" }, { E_BREAK, "BREAK" },
};

static bool failed;
static int fail_code;

static void fail(int code)
{
    if (!failed) {
        failed = true;
        fail_code = code;
    }
}

/* ---- Small helpers (no C library here) ---- */

static bool is_digit(int c) { return c >= '0' && c <= '9'; }
static bool is_alpha(int c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
static bool is_alnum(int c) { return is_digit(c) || is_alpha(c); }
static int upper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

/* ---- Output ---- */

static char out_buf[4096];
static int out_len;

static void flush(void)
{
    if (out_len) {
        gs_write(GS_STDOUT, out_buf, (u64)out_len);
        out_len = 0;
    }
}

static void emit(const char *s, int n)
{
    for (int i = 0; i < n; i++) {
        if (out_len == (int)sizeof(out_buf))
            flush();
        out_buf[out_len++] = s[i];
    }
}

static void emits(const char *s) { emit(s, (int)strlen(s)); }

/* ---- The text screen ----
 * We keep track of the cursor ourselves (Applesoft's CH and CV), and
 * place it with escape codes. The screen is 40 x 24, 80 x 24 or GS/Term's
 * own size (Full); the text window (POKE 32 to 35) is a part of it. */

static int term_rows = 24, term_cols = 80;    /* the real terminal */
static int text_mode = 40;                    /* 40, 80, or 0 for Full */
static int scr_rows = 24, scr_cols = 40;
static int win_left, win_width = 40, win_top, win_bottom = 24;   /* bottom is just past */
static int col, row;
static int style = 255;                       /* POKE 50: 255 normal, 63 inverse, 127 flash */
static int speed = 255;
static bool cursor_shown = true;

static void goto_cursor(void)
{
    char b[32];
    snprintf(b, sizeof(b), "\x1b[%d;%dH", row + 1, col + 1);
    emits(b);
}

static void set_scroll(void)
{
    char b[32];
    snprintf(b, sizeof(b), "\x1b[%d;%dr", win_top + 1, win_bottom);
    emits(b);                                 /* this moves the cursor home */
    goto_cursor();
}

static void show_cursor(bool on)
{
    if (on != cursor_shown) {
        emits(on ? "\x1b[?25h" : "\x1b[?25l");
        cursor_shown = on;
    }
}

static void new_line(void)
{
    col = win_left;
    if (row < win_bottom - 1)
        row++;
    else {
        row = win_bottom - 1;
        emits("\n");                          /* at the bottom: the window scrolls */
    }
    goto_cursor();
}

static void line_feed(void)
{
    int c = col;
    new_line();
    col = c;
    goto_cursor();
}

static void clear_eol(void)
{
    for (int c = col; c < win_left + win_width; c++)
        emit(" ", 1);
    goto_cursor();
}

static void clear_eos(void)
{
    int r0 = row, c0 = col;
    clear_eol();
    for (row = r0 + 1; row < win_bottom; row++) {
        col = win_left;
        goto_cursor();
        clear_eol();
    }
    row = r0;
    col = c0;
    goto_cursor();
}

static void home(void)
{
    if (win_left == 0 && win_top == 0 && win_width == scr_cols && win_bottom == scr_rows) {
        emits("\x1b[2J");
    } else {
        for (row = win_top; row < win_bottom; row++) {
            col = win_left;
            goto_cursor();
            clear_eol();
        }
    }
    row = win_top;
    col = win_left;
    goto_cursor();
}

static void set_style(int s)
{
    style = s;
    emits(s == 63 ? "\x1b[0;7m" : s == 127 ? "\x1b[0;5;7m" : "\x1b[0m");
}

/* ---- Pictures ----
 * We keep every dot here, so SCRN can read them back, and send GS/Term
 * short codes to draw them (docs/basic-spec.md). Other terminals skip
 * the codes, so over serial you see only the text. */

#define LORES_W 40
#define LORES_H 48

#define HIRES_W 280
#define HIRES_H 192

static u8 lores[LORES_H][LORES_W];
static int lores_colour;
static u8 hires[2][HIRES_H][HIRES_W];         /* the two Hi-Res pages */
static int hires_colour = 7;                  /* as jsbasic */
static int hires_x, hires_y;                  /* the last dot HPLOT drew */
static int hires_page = 1;                    /* the page HPLOT draws on: PEEK and POKE 230 */
static bool graphics;                         /* a picture is showing */
static bool mixed = true;                     /* 4 text lines under it */
static bool lores_shown = true;               /* Lo-Res, not Hi-Res: -16298 and -16297 */
static bool page2_shown;                      /* Hi-Res page 2: -16300 and -16299 */
static int sent_aim = -1;                     /* the page GS/Term draws on, as last told */

/* When another console comes to the front and back, the kernel clears
 * GS/Term and plays back this console's last 16 KB (MIRROR in
 * console.c). A flood of dots would leave none of our text settings in
 * it, and the next text would land at the top, under the picture. So
 * every 8 KB of codes we send them again: the scroll area, the cursor,
 * and inverse or a hidden cursor if they're on. */
static int code_bytes;                        /* since the text settings were sent */

static void picture_code(const char *fmt, int a, int b, int c, int d, int e)
{
    char code[80];
    int n = snprintf(code, sizeof(code), "\x1b]6464;");
    n += snprintf(code + n, sizeof(code) - n, fmt, a, b, c, d, e);
    n += snprintf(code + n, sizeof(code) - n, "\x1b\\");
    emits(code);
    code_bytes += n;
    if (code_bytes >= 8192) {
        code_bytes = 0;
        set_scroll();
        if (style != 255)
            set_style(style);
        if (!cursor_shown)
            emits("\x1b[?25l");
    }
}

static void send_mode(void)
{
    if (graphics && lores_shown)
        picture_code("mode;gr;%d", mixed, 0, 0, 0, 0);
    else if (graphics)
        picture_code("mode;hgr%d;%d", page2_shown ? 2 : 1, mixed, 0, 0, 0);
    else
        picture_code("mode;text;0", 0, 0, 0, 0, 0);
}

/* Tells GS/Term which page the next dots go on: 0 Lo-Res, 1 and 2 the
 * Hi-Res pages. Sent only when it changes. */
static void aim(int page)
{
    if (page != sent_aim)
        picture_code("draw;%d", page, 0, 0, 0, 0);
    sent_aim = page;
}

static void hires_clear(int colour)           /* the page HPLOT draws on */
{
    memset(hires[hires_page - 1], colour, sizeof(hires[0]));
    aim(hires_page);
    picture_code("clear;%d", colour, 0, 0, 0, 0);
}

static void hplot(int x, int y)
{
    hires[hires_page - 1][y][x] = (u8)hires_colour;
    aim(hires_page);
    picture_code("plot;%d;%d;%d", x, y, hires_colour, 0, 0);
    hires_x = x;
    hires_y = y;
}

/* HPLOT TO: a line from the last dot, with the same dots as jsbasic's
 * plot_to (GS/Term draws it the same way), sent as one code. */
static void hplot_to(int x1, int y1)
{
    int x = hires_x, y = hires_y;
    int dx = x1 > x ? x1 - x : x - x1, sx = x < x1 ? 1 : -1;
    int dy = y1 > y ? y1 - y : y - y1, sy = y < y1 ? 1 : -1;
    int err = dx - dy;
    for (;;) {
        hires[hires_page - 1][y][x] = (u8)hires_colour;
        if (x == x1 && y == y1)
            break;
        int e2 = 2 * err;
        if (e2 > -dy) err -= dy, x += sx;
        if (e2 < dx) err += dx, y += sy;
    }
    aim(hires_page);
    picture_code("line;%d;%d;%d;%d;%d", hires_x, hires_y, x1, y1, hires_colour);
    hires_x = x1;
    hires_y = y1;
}

/* The whole screen for text, or the bottom 4 lines under a picture
 * (the Apple II keeps them for text even when the picture is full). */
static void text_window(void)
{
    win_left = 0;
    win_width = scr_cols;
    win_top = graphics && scr_rows > 4 ? scr_rows - 4 : 0;
    win_bottom = scr_rows;
    if (row < win_top)
        row = scr_rows - 1;
    set_scroll();
}

/* PR#0, PR#3 and PR#100: 40 columns, 80 columns, Full. GS/Term is told
 * the size (docs/basic-spec.md); other terminals skip the code. */
static void set_text_mode(int mode)
{
    char b[48];
    text_mode = mode;
    if (mode)
        snprintf(b, sizeof(b), "\x1b]6464;text;%d;24\x1b\\", mode);
    else
        snprintf(b, sizeof(b), "\x1b]6464;text;0;0\x1b\\");
    emits(b);
    scr_cols = mode ? mode : term_cols;
    scr_rows = mode ? 24 : term_rows;
    if (scr_cols > term_cols)
        scr_cols = term_cols;
    if (scr_rows > term_rows)
        scr_rows = term_rows;
    text_window();
    home();
}

static void dos_char(int c);
static bool dos_on;

static void put_char(int c)
{
    c &= 0x7f;                                /* an Apple II has 7-bit letters */
    if (dos_on) {
        dos_char(c);
        return;
    }
    if (c >= 32 && c != 127) {
        char ch = (char)c;
        emit(&ch, 1);
        if (++col >= win_left + win_width)
            new_line();
        if (speed < 255) {
            flush();
            gs_sleep((u64)((256 - speed) * (256 - speed) / 600));
        }
        return;
    }
    switch (c) {
    case 13: new_line(); break;
    case 10: line_feed(); break;
    case 7: emits("\a"); break;
    case 8:
        if (col > win_left) {
            col--;
            goto_cursor();
        }
        break;
    case 4: dos_on = true; break;          /* Ctrl-D: a ProDOS command follows */
    case 17:                               /* Ctrl-Q: leave 80 columns, as on the Apple IIe */
        if (text_mode == 80)
            set_text_mode(40);
        break;
    }
}

static void put_str(const char *s, int n)
{
    for (int i = 0; i < n; i++)
        put_char((u8)s[i]);
}

static void put_text(const char *s) { put_str(s, (int)strlen(s)); }

static void start_line(void)                 /* a new line, unless we're at the start of one */
{
    if (col != win_left)
        new_line();
}

/* Back one place and rub out the letter there (for typing). */
static void back_space(void)
{
    if (col > win_left)
        col--;
    else if (row > win_top) {
        row--;
        col = win_left + win_width - 1;
    }
    goto_cursor();
    emit(" ", 1);
    goto_cursor();
}

/* Leaving: the whole screen scrolls again, GS/Term goes back to its own
 * size, and the shell carries on below what we printed. */
static void leave(void)
{
    emits("\x1b[0m");
    if (graphics) {
        graphics = false;
        send_mode();
    }
    if (text_mode != 0)
        emits("\x1b]6464;text;0;0\x1b\\");
    emits("\x1b[r");
    goto_cursor();
    if (col != 0)
        emits("\r\n");
    show_cursor(true);
    flush();
}

__attribute__((noreturn)) static void quit_now(int code)
{
    leave();
    gs_exit(code);
}

/* ---- The keyboard ----
 * Keys are collected into a queue as the program runs, so GET and
 * PEEK(-16384) see them; Ctrl-C asks for a BREAK instead. */

static int keyq[64];
static int kq_head, kq_tail;
static int last_key;
static bool break_pending;

static bool keys_waiting(void) { return kq_head != kq_tail; }

static void push_key(int k)
{
    int next = (kq_tail + 1) % 64;
    if (next != kq_head) {
        keyq[kq_tail] = k;
        kq_tail = next;
    }
}

static int pop_key(void)
{
    int k = keyq[kq_head];
    kq_head = (kq_head + 1) % 64;
    last_key = k;
    return k;
}

/* GS/OS keys as an Apple IIe sends them: -1 for keys it hasn't got. */
static int apple_key(int k)
{
    if (k >= 0x100) {
        switch (GS_KEY_BASE(k)) {
        case GS_KEY_LEFT:   return 8;
        case GS_KEY_RIGHT:  return 21;
        case GS_KEY_UP:     return 11;
        case GS_KEY_DOWN:   return 10;
        case GS_KEY_DELETE: return 127;
        default:            return -1;
        }
    }
    return k & 0x7f;
}

static void take_key(int k)
{
    if (k < 0)
        quit_now(0);                          /* we're being stopped */
    if (k == 3)
        break_pending = true;
    else if ((k = apple_key(k)) >= 0)
        push_key(k);
}

static void poll_keys(void)
{
    flush();
    for (;;) {
        int k = gs_get_key(0);
        if (k == 0)
            break;
        take_key(k);
    }
}

/* The next key, waiting for one: -1 for Ctrl-C. */
static int wait_key(void)
{
    for (;;) {
        if (break_pending) {
            break_pending = false;
            return -1;
        }
        if (keys_waiting())
            return pop_key();
        flush();
        show_cursor(true);
        take_key(gs_get_key(GS_FOREVER));
    }
}

/* Reads a typed line, as Applesoft does: Return ends it, Delete or the
 * left arrow rubs out, Ctrl-X starts again. -1 for Ctrl-C. */
static int read_line(char *buf, int max)
{
    int len = 0;
    for (;;) {
        int k = wait_key();
        if (k < 0)
            return -1;
        if (k == 13) {
            new_line();
            buf[len] = '\0';
            show_cursor(false);
            return len;
        }
        if (k == 8 || k == 127) {
            if (len > 0) {
                len--;
                back_space();
            }
        } else if (k == 24) {
            put_char('\\');
            new_line();
            len = 0;
        } else if (k >= 32 && k < 127 && len < max - 1) {
            buf[len++] = (char)k;
            put_char(k);
        }
    }
}

/* ---- Numbers ---- */

static double p10(int n)                     /* 10 to the power n */
{
    double r = 1, b = 10;
    bool neg = n < 0;
    if (neg)
        n = -n;
    while (n) {
        if (n & 1)
            r *= b;
        b *= b;
        n >>= 1;
    }
    return neg ? 1 / r : r;
}

/* Applesoft's numbers go to about 1.7E+38; smaller than about 2.9E-39 is 0. */
static double check_num(double x)
{
    if (x != x || x > 1.70141183e38 || x < -1.70141183e38) {
        fail(E_OVERFLOW);
        return 0;
    }
    if (x < 2.9387359e-39 && x > -2.9387359e-39)
        return 0;
    return x;
}

static bool ge_pow10(double x, int k)        /* x >= 10^k, without rounding trouble */
{
    return k >= 0 ? x >= p10(k) : x * p10(-k) >= 1.0;
}

/* As Applesoft prints numbers: nine digits at most, no spaces, ".5"
 * rather than "0.5", and E form below .01 or from 1E+09. */
static int format_number(double x, char *out)
{
    char *o = out;
    if (x == 0) {
        out[0] = '0';
        return 1;
    }
    if (x < 0) {
        *o++ = '-';
        x = -x;
    }
    int e = (int)floor(log(x) / 2.302585092994046);
    while (ge_pow10(x, e + 1))
        e++;
    while (!ge_pow10(x, e))
        e--;
    double scaled = e - 8 >= 0 ? x / p10(e - 8) : x * p10(8 - e);
    double m = floor(scaled + 0.5);
    if (m >= 1e9) {                           /* 9.999999999 rounded up to 10 */
        m = 1e8;
        e++;
    }
    char d[9];
    i64 mi = (i64)m;
    for (int i = 8; i >= 0; i--) {
        d[i] = (char)('0' + mi % 10);
        mi /= 10;
    }
    int nd = 9;
    while (nd > 1 && d[nd - 1] == '0')
        nd--;
    if (e > 8 || e < -2) {
        *o++ = d[0];
        if (nd > 1) {
            *o++ = '.';
            for (int i = 1; i < nd; i++)
                *o++ = d[i];
        }
        int ae = e < 0 ? -e : e;
        *o++ = 'E';
        *o++ = e < 0 ? '-' : '+';
        *o++ = (char)('0' + ae / 10);
        *o++ = (char)('0' + ae % 10);
    } else if (e >= 0) {
        for (int i = 0; i <= e; i++)
            *o++ = i < nd ? d[i] : '0';
        if (nd > e + 1) {
            *o++ = '.';
            for (int i = e + 1; i < nd; i++)
                *o++ = d[i];
        }
    } else {
        *o++ = '.';
        for (int i = 0; i < -e - 1; i++)
            *o++ = '0';
        for (int i = 0; i < nd; i++)
            *o++ = d[i];
    }
    return (int)(o - out);
}

/* Reads a number from the start of s (n letters): spaces first, a sign,
 * digits, a point, an exponent. With `spaces`, spaces between digits
 * are skipped, as VAL and INPUT do. False if there were no digits. */
static bool parse_number(const char *s, int n, bool spaces, double *out, int *used)
{
    int i = 0, sig = 0, exp10 = 0, digits = 0;
    double mant = 0;
    bool neg = false, point = false;
    while (i < n && (s[i] == ' ' || s[i] == '\t'))
        i++;
    if (i < n && (s[i] == '+' || s[i] == '-'))
        neg = s[i++] == '-';
    for (; i < n; i++) {
        char c = s[i];
        if (is_digit(c)) {
            digits++;
            if (sig < 17 && (mant != 0 || c != '0')) {
                mant = mant * 10 + (c - '0');
                sig++;
                if (point)
                    exp10--;
            } else if (mant != 0 && !point) {
                exp10++;                      /* past 17 digits: only the size counts */
            } else if (mant == 0 && point) {
                exp10--;                      /* zeros after the point */
            }
        } else if (c == '.' && !point) {
            point = true;
        } else if (c == ' ' && spaces) {
            continue;
        } else {
            break;
        }
    }
    if (!digits)
        return false;
    /* An exponent, only if digits follow the E. */
    if (i < n && upper(s[i]) == 'E') {
        int j = i + 1, ex = 0;
        bool eneg = false;
        while (spaces && j < n && s[j] == ' ')
            j++;
        if (j < n && (s[j] == '+' || s[j] == '-'))
            eneg = s[j++] == '-';
        if (j < n && is_digit(s[j])) {
            while (j < n && (is_digit(s[j]) || (spaces && s[j] == ' '))) {
                if (is_digit(s[j]) && ex < 1000)
                    ex = ex * 10 + (s[j] - '0');
                j++;
            }
            exp10 += eneg ? -ex : ex;
            i = j;
        }
    }
    double v = mant;
    if (v != 0) {
        if (exp10 > 400)
            v = 1e300 * 1e300;               /* too big: overflows later */
        else if (exp10 < -400)
            v = 0;
        else
            v = exp10 >= 0 ? v * p10(exp10) : v / p10(-exp10);
    }
    *out = neg ? -v : v;
    *used = i;
    return true;
}

/* ---- Keywords and tokens ---- */

#define KEYWORDS(X) \
    X(END, "END") X(FOR, "FOR") X(NEXT, "NEXT") X(DATA, "DATA") X(INPUT, "INPUT") \
    X(DEL, "DEL") X(DIM, "DIM") X(READ, "READ") X(GR, "GR") X(TEXT, "TEXT") \
    X(PR, "PR#") X(IN, "IN#") X(CALL, "CALL") X(PLOT, "PLOT") X(HLIN, "HLIN") \
    X(VLIN, "VLIN") X(HGR2, "HGR2") X(HGR, "HGR") X(HCOLOR, "HCOLOR=") X(HPLOT, "HPLOT") \
    X(DRAW, "DRAW") X(XDRAW, "XDRAW") X(HTAB, "HTAB") X(HOME, "HOME") X(ROT, "ROT=") \
    X(SCALE, "SCALE=") X(SHLOAD, "SHLOAD") X(TRACE, "TRACE") X(NOTRACE, "NOTRACE") \
    X(NORMAL, "NORMAL") X(INVERSE, "INVERSE") X(FLASH, "FLASH") X(COLOR, "COLOR=") \
    X(POP, "POP") X(VTAB, "VTAB") X(HIMEM, "HIMEM:") X(LOMEM, "LOMEM:") X(ONERR, "ONERR") \
    X(RESUME, "RESUME") X(RECALL, "RECALL") X(STORE, "STORE") X(SPEED, "SPEED=") \
    X(LET, "LET") X(GOTO, "GOTO") X(RUN, "RUN") X(IF, "IF") X(RESTORE, "RESTORE") \
    X(AMP, "&") X(GOSUB, "GOSUB") X(RETURN, "RETURN") X(REM, "REM") X(STOP, "STOP") \
    X(ON, "ON") X(WAIT, "WAIT") X(LOAD, "LOAD") X(SAVE, "SAVE") X(DEF, "DEF") \
    X(POKE, "POKE") X(PRINT, "PRINT") X(CONT, "CONT") X(LIST, "LIST") X(CLEAR, "CLEAR") \
    X(GET, "GET") X(NEW, "NEW") X(TAB, "TAB") X(TO, "TO") X(FN, "FN") X(SPC, "SPC") \
    X(THEN, "THEN") X(AT, "AT") X(NOT, "NOT") X(STEP, "STEP") X(AND, "AND") X(OR, "OR") \
    /* functions, kept together: K_SGN to K_HSCRN */ \
    X(SGN, "SGN") X(INT, "INT") X(ABS, "ABS") X(USR, "USR") X(FRE, "FRE") X(SCRN, "SCRN") \
    X(PDL, "PDL") X(POS, "POS") X(SQR, "SQR") X(RND, "RND") X(LOG, "LOG") X(EXP, "EXP") \
    X(COS, "COS") X(SIN, "SIN") X(TAN, "TAN") X(ATN, "ATN") X(PEEK, "PEEK") X(LEN, "LEN") \
    X(STR, "STR$") X(VAL, "VAL") X(ASC, "ASC") X(CHR, "CHR$") X(LEFT, "LEFT$") \
    X(RIGHT, "RIGHT$") X(MID, "MID$") X(HSCRN, "HSCRN") \
    /* ours: graphics to come (docs/basic-spec.md), and ProDOS's BYE and CATALOG */ \
    X(DGR, "DGR") X(DHGR, "DHGR") X(SHGR, "SHGR") X(SHCOLOR, "SHCOLOR=") \
    X(SHPLOT, "SHPLOT") X(PALETTE, "PALETTE") X(BYE, "BYE") X(CATALOG, "CATALOG")

enum {
    K_BEFORE_FIRST = 0x7f,
#define X(name, text) K_##name,
    KEYWORDS(X)
#undef X
    K_AFTER_LAST
};

static const char *const keyword_text[] = {
#define X(name, text) text,
    KEYWORDS(X)
#undef X
};

#define KEYWORD_COUNT (K_AFTER_LAST - 0x80)

/* Tokens below 0x80, besides the letters of operators: */
enum {
    T_END = 0,      /* end of the line */
    T_NUM = 1,      /* then 8 bytes: a double */
    T_STR = 2,      /* then 2 bytes of length, then the letters */
    T_VAR = 3,      /* then 2 bytes: the variable's slot */
    T_RAW = 4,      /* then 2 bytes of length, then text: after REM and DATA */
};

static int rd16(const u8 *p) { return p[0] | p[1] << 8; }

static const u8 *tok_next(const u8 *p)
{
    switch (*p) {
    case T_NUM: return p + 9;
    case T_STR: case T_RAW: return p + 3 + rd16(p + 1);
    case T_VAR: return p + 3;
    default: return p + 1;
    }
}

/* The longest keyword at s, or 0. Spaces may come before an =, #, :
 * or $ in a keyword ("HCOLOR = 3"), as in jsbasic. */
static int match_keyword(const char *s, int *len)
{
    int best = 0, best_len = 0, best_size = 0;
    if (*s == '?') {
        *len = 1;
        return K_PRINT;
    }
    for (int k = 0; k < KEYWORD_COUNT; k++) {
        const char *kw = keyword_text[k];
        int i = 0, j = 0;
        while (kw[j]) {
            if (!is_alnum(kw[j]))
                while (s[i] == ' ' || s[i] == '\t')
                    i++;
            if (upper((u8)s[i]) != kw[j])
                break;
            i++;
            j++;
        }
        if (!kw[j] && j > best_size) {
            best = 0x80 + k;
            best_len = i;
            best_size = j;
        }
    }
    *len = best_len;
    return best;
}

/* Variables: only the first two letters of a name count, as in
 * Applesoft, plus $ (string) or % (whole number). 26 * 37 * 3 slots. */
enum { V_REAL = 0, V_INT = 1, V_STR = 2 };
#define NSLOTS (26 * 37 * 3)

static int slot_of(int c1, int c2, int type)
{
    int c2i = c2 == 0 ? 0 : is_digit(c2) ? 27 + c2 - '0' : 1 + c2 - 'A';
    return ((c1 - 'A') * 37 + c2i) * 3 + type;
}

static int slot_type(int slot) { return slot % 3; }

static void put16(u8 *o, int v)
{
    o[0] = (u8)v;
    o[1] = (u8)(v >> 8);
}

/* Turns a line's text (after its number) into tokens. out must have
 * room for 10 bytes per letter, plus 1. Returns the length. */
static int tokenise(const char *s, u8 *out)
{
    u8 *o = out;
    while (*s) {
        u8 c = (u8)*s;
        if (c == ' ' || c == '\t') {
            s++;
            continue;
        }
        if (c == '"') {
            const char *start = ++s;
            while (*s && *s != '"')
                s++;
            int n = (int)(s - start);
            *o++ = T_STR;
            put16(o, n);
            memcpy(o + 2, start, (usize)n);
            o += 2 + n;
            if (*s == '"')
                s++;
            continue;
        }
        int len, k = match_keyword(s, &len);
        if (k) {
            *o++ = (u8)k;
            s += len;
            if (k == K_REM || k == K_DATA) {
                /* REM: the rest of the line. DATA: up to a : outside quotes. */
                const char *start = s;
                bool quoted = false;
                while (*s && (k == K_REM || quoted || *s != ':')) {
                    if (*s == '"')
                        quoted = !quoted;
                    s++;
                }
                if (k == K_DATA)
                    while (*start == ' ')
                        start++;
                int n = (int)(s - start);
                if (n < 0)
                    n = 0;
                *o++ = T_RAW;
                put16(o, n);
                memcpy(o + 2, start, (usize)n);
                o += 2 + n;
            }
            continue;
        }
        if (is_alpha(c)) {
            int c1 = upper(c), c2 = 0;
            s++;
            if (is_alnum((u8)*s))
                c2 = upper((u8)*s);
            while (is_alnum((u8)*s))
                s++;
            int type = V_REAL;
            if (*s == '$')
                type = V_STR, s++;
            else if (*s == '%')
                type = V_INT, s++;
            *o++ = T_VAR;
            put16(o, slot_of(c1, c2, type));
            o += 2;
            continue;
        }
        if (is_digit(c) || (c == '.' && is_digit((u8)s[1]))) {
            double d;
            int used;
            parse_number(s, (int)strlen(s), false, &d, &used);
            *o++ = T_NUM;
            memcpy(o, &d, 8);
            o += 8;
            s += used;
            continue;
        }
        if (c == '$' && (is_digit((u8)s[1]) || (upper((u8)s[1]) >= 'A' && upper((u8)s[1]) <= 'F'))) {
            double d = 0;                     /* hex, as in jsbasic: $C000 */
            s++;
            for (;;) {
                int h = upper((u8)*s);
                if (is_digit(h))
                    d = d * 16 + (h - '0');
                else if (h >= 'A' && h <= 'F')
                    d = d * 16 + (h - 'A' + 10);
                else
                    break;
                s++;
            }
            *o++ = T_NUM;
            memcpy(o, &d, 8);
            o += 8;
            continue;
        }
        /* Anything else is kept as it is: operators, and letters that
         * aren't BASIC (a SYNTAX ERROR when the line runs). */
        *o++ = c >= 0x80 || c < 32 ? 0x7f : c;
        s++;
    }
    *o++ = T_END;
    return (int)(o - out);
}

/* ---- The program ---- */

struct line {
    int num;
    char *text;                               /* as typed, after the number */
    u8 *tok;
};

static struct line *lines;
static int nlines, lines_room;
static char program_path[256];                /* the last file loaded or saved */

static int find_line(int num)                 /* its index, or -1 */
{
    int lo = 0, hi = nlines - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (lines[mid].num == num)
            return mid;
        if (lines[mid].num < num)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return -1;
}

static int first_line_from(int num)          /* the first line numbered num or more */
{
    int i = 0;
    while (i < nlines && lines[i].num < num)
        i++;
    return i;
}

static void free_line(struct line *l)
{
    free(l->text);
    free(l->tok);
}

static void delete_line(int num)
{
    int i = find_line(num);
    if (i < 0)
        return;
    free_line(&lines[i]);
    memmove(&lines[i], &lines[i + 1], (usize)(nlines - i - 1) * sizeof(struct line));
    nlines--;
}

static bool store_line(int num, const char *text)
{
    usize n = strlen(text);
    char *t = malloc(n + 1);
    u8 *tok = malloc(10 * n + 1);
    if (!t || !tok) {
        free(t);
        free(tok);
        return false;
    }
    memcpy(t, text, n + 1);
    int used = tokenise(text, tok);
    u8 *small = realloc(tok, (usize)used);
    if (small)
        tok = small;
    int i = find_line(num);
    if (i >= 0) {
        free_line(&lines[i]);
    } else {
        if (nlines == lines_room) {
            int room = lines_room ? lines_room * 2 : 256;
            struct line *more = realloc(lines, (usize)room * sizeof(struct line));
            if (!more) {
                free(t);
                free(tok);
                return false;
            }
            lines = more;
            lines_room = room;
        }
        i = first_line_from(num);
        memmove(&lines[i + 1], &lines[i], (usize)(nlines - i) * sizeof(struct line));
        nlines++;
    }
    lines[i].num = num;
    lines[i].text = t;
    lines[i].tok = tok;
    return true;
}

/* ---- Variables, arrays and functions ---- */

struct cell {
    double n;
    char *s;                                  /* strings: malloc'd, or NULL when empty */
    int len;
};

#define MAX_DIMS 8

struct array {
    int nd;
    int dims[MAX_DIMS];                       /* sizes: DIM A(10) is 11 */
    int count;
    struct cell *cells;
};

struct fn {
    const u8 *body;                           /* the expression after = ; NULL if none */
    int param;
};

static struct cell vars[NSLOTS];
static struct array *arrays[NSLOTS];
static struct fn fns[NSLOTS];

static void set_str(struct cell *c, const char *s, int len)
{
    char *m = NULL;
    if (len > 0) {
        m = malloc((usize)len);
        if (!m) {
            fail(E_OUT_OF_MEMORY);
            return;
        }
        memcpy(m, s, (usize)len);
    }
    free(c->s);
    c->s = m;
    c->len = len;
}

static struct array *make_array(int slot, int nd, const int *sizes)
{
    i64 count = 1;
    for (int i = 0; i < nd; i++)
        count *= sizes[i];
    if (count > 4000000) {
        fail(E_OUT_OF_MEMORY);
        return NULL;
    }
    struct array *a = calloc(1, sizeof(struct array));
    struct cell *cells = calloc((usize)count, sizeof(struct cell));
    if (!a || !cells) {
        free(a);
        free(cells);
        fail(E_OUT_OF_MEMORY);
        return NULL;
    }
    a->nd = nd;
    for (int i = 0; i < nd; i++)
        a->dims[i] = sizes[i];
    a->count = (int)count;
    a->cells = cells;
    arrays[slot] = a;
    return a;
}

static struct cell *array_cell(int slot, int nd, const int *subs)
{
    struct array *a = arrays[slot];
    if (!a) {                                 /* used without DIM: 0 to 10 */
        int sizes[MAX_DIMS];
        for (int i = 0; i < nd; i++)
            sizes[i] = 11;
        if (!(a = make_array(slot, nd, sizes)))
            return NULL;
    }
    if (nd != a->nd) {
        fail(E_BAD_SUBSCRIPT);
        return NULL;
    }
    int at = 0;
    for (int i = 0; i < nd; i++) {
        if (subs[i] >= a->dims[i]) {
            fail(E_BAD_SUBSCRIPT);
            return NULL;
        }
        at = at * a->dims[i] + subs[i];
    }
    return &a->cells[at];
}

/* ---- Running: where we are ---- */

static const u8 *ip;                          /* the next token */
static int cur_line = -1;                     /* index in lines[], or -1 for a typed line */
static int cur_num = -1;                      /* its number */
static bool running, jumped, trace;
static const u8 empty_line[1] = { T_END };

static const u8 *stmt_start;                  /* the statement being run */
static int stmt_line, stmt_num;

enum { F_FOR, F_GOSUB };
struct frame {
    int kind, slot, line, num;
    const u8 *ip;
    double to, step;
};
#define MAX_STACK 256
static struct frame stack[MAX_STACK];
static int sp;

static int onerr_line = -1;                   /* ONERR GOTO's line, or -1 */
static int err_code, err_num;                 /* PEEK(222), PEEK(218) + 256 * PEEK(219) */
static bool can_resume;
static int resume_line, resume_num;
static const u8 *resume_ip;

static bool can_cont;
static int cont_line, cont_num;
static const u8 *cont_ip;

static bool error_stopped;                    /* the last run ended with an error */

/* READ's place among the DATA */
static int data_line;
static const u8 *data_scan;
static const char *data_p;
static int data_left;
static bool data_have;

static void restore_data(void)
{
    data_line = 0;
    data_scan = nlines ? lines[0].tok : NULL;
    data_have = false;
}

static void clear_vars(void)
{
    for (int i = 0; i < NSLOTS; i++) {
        free(vars[i].s);
        vars[i].s = NULL;
        vars[i].len = 0;
        vars[i].n = 0;
        if (arrays[i]) {
            for (int j = 0; j < arrays[i]->count; j++)
                free(arrays[i]->cells[j].s);
            free(arrays[i]->cells);
            free(arrays[i]);
            arrays[i] = NULL;
        }
        fns[i].body = NULL;
    }
    sp = 0;
    restore_data();
    onerr_line = -1;
    can_resume = false;
}

static void clear_program(void)
{
    for (int i = 0; i < nlines; i++)
        free_line(&lines[i]);
    nlines = 0;
    clear_vars();
    can_cont = false;
}

static void enter_line(int i)
{
    cur_line = i;
    cur_num = lines[i].num;
    ip = lines[i].tok;
    if (trace) {
        char b[16];
        snprintf(b, sizeof(b), "#%d ", cur_num);
        put_text(b);
    }
}

static void go_line(int num)
{
    int i = find_line(num);
    if (i < 0) {
        fail(E_UNDEF_STATEMENT);
        return;
    }
    enter_line(i);
    jumped = true;
}

static void jump_to(int line, int num, const u8 *to)
{
    cur_line = line;
    cur_num = num;
    ip = to;
    jumped = true;
}

/* ---- Expressions ---- */

typedef struct {
    bool is_str;
    int len;
    double n;
    char *s;                                  /* in pool */
} val;

static char pool[65536];
static int pool_used;

static char *pool_take(int n)
{
    if (pool_used + n > (int)sizeof(pool)) {
        fail(E_TOO_COMPLEX);
        return NULL;
    }
    char *p = pool + pool_used;
    pool_used += n;
    return p;
}

static val num_val(double n)
{
    val v = { false, 0, n, pool };
    return v;
}

static val str_val(const char *s, int len)
{
    val v = { true, 0, 0, pool };
    if (len > 255) {
        fail(E_STRING_TOO_LONG);
        return v;
    }
    char *p = pool_take(len);
    if (p) {
        memcpy(p, s, (usize)len);
        v.s = p;
        v.len = len;
    }
    return v;
}

static bool at_end(void) { return *ip == T_END || *ip == ':'; }

static bool expect(int c)
{
    if (*ip != c) {
        fail(E_SYNTAX);
        return false;
    }
    ip++;
    return true;
}

static int to_int(double x, int lo, int hi)
{
    double t = trunc(x);
    if (x != x || t < lo || t > hi) {
        fail(E_ILLEGAL_QUANTITY);
        return lo;
    }
    return (int)t;
}

static val expr(void);
static int peek(int addr);

static val num_expr(void)
{
    val v = expr();
    if (!failed && v.is_str)
        fail(E_TYPE_MISMATCH);
    return v;
}

static int int_expr(int lo, int hi)
{
    val v = num_expr();
    return failed ? lo : to_int(v.n, lo, hi);
}

/* A variable or array element, at ip (a T_VAR). */
static struct cell *ref(int *type)
{
    if (*ip != T_VAR) {
        fail(E_SYNTAX);
        return NULL;
    }
    int slot = rd16(ip + 1);
    ip += 3;
    *type = slot_type(slot);
    if (*ip != '(')
        return &vars[slot];
    ip++;
    int subs[MAX_DIMS], n = 0;
    do {
        if (n == MAX_DIMS) {
            fail(E_BAD_SUBSCRIPT);
            return NULL;
        }
        subs[n++] = int_expr(0, 32767);
        if (failed)
            return NULL;
    } while (*ip == ',' && ip++);
    if (!expect(')'))
        return NULL;
    return array_cell(slot, n, subs);
}

static void assign(struct cell *c, int type, const val *v)
{
    if ((type == V_STR) != v->is_str) {
        fail(E_TYPE_MISMATCH);
        return;
    }
    if (type == V_STR) {
        set_str(c, v->s, v->len);
    } else if (type == V_INT) {
        double t = trunc(v->n);
        if (t < -32767 || t > 32767)
            fail(E_ILLEGAL_QUANTITY);
        else
            c->n = t;
    } else {
        c->n = v->n;
    }
}

/* RND: xorshift. RND(-n) starts again from n; RND(0) gives the last. */
static u64 rng = 0x9E3779B97F4A7C15ULL;
static double rng_last;

static double rnd(double x)
{
    if (x < 0) {
        u64 bits;
        memcpy(&bits, &x, 8);
        rng = bits ^ 0x9E3779B97F4A7C15ULL;
        if (!rng)
            rng = 1;
    }
    if (x == 0)
        return rng_last;
    rng ^= rng >> 12;
    rng ^= rng << 25;
    rng ^= rng >> 27;
    u64 r = rng * 2685821657736338717ULL;
    rng_last = (double)(r >> 11) / 9007199254740992.0;
    return rng_last;
}

static double fre(void)
{
    i64 used = 0;
    for (int i = 0; i < NSLOTS; i++) {
        used += vars[i].len;
        if (arrays[i]) {
            used += arrays[i]->count * 5;
            for (int j = 0; j < arrays[i]->count; j++)
                used += arrays[i]->cells[j].len;
        }
    }
    i64 left = 36000 - used;
    return (double)(left < 0 ? 0 : left);
}

static double val_of(const char *s, int len)  /* VAL */
{
    double d;
    int used;
    return parse_number(s, len, true, &d, &used) ? check_num(d) : 0;
}

static val call_fn(void)
{
    val r = num_val(0);
    ip++;                                     /* FN */
    if (*ip != T_VAR) {
        fail(E_SYNTAX);
        return r;
    }
    int slot = rd16(ip + 1);
    ip += 3;
    if (!expect('('))
        return r;
    val arg = expr();
    if (failed || !expect(')'))
        return r;
    struct fn *f = &fns[slot];
    if (!f->body) {
        fail(E_UNDEF_FUNCTION);
        return r;
    }
    /* The parameter is borrowed: saved, set to the argument, put back. */
    struct cell *p = &vars[f->param];
    struct cell saved = *p;
    p->s = NULL;
    p->len = 0;
    assign(p, slot_type(f->param), &arg);
    if (!failed) {
        const u8 *back = ip;
        ip = f->body;
        r = expr();
        ip = back;
        if (!failed && r.is_str != (slot_type(slot) == V_STR))
            fail(E_TYPE_MISMATCH);
    }
    free(p->s);
    *p = saved;
    return r;
}

static val function(void)
{
    int f = *ip++;
    val r = num_val(0);
    if (!expect('('))
        return r;
    val a = expr();
    if (failed)
        return r;
    bool wants_str = f == K_LEN || f == K_VAL || f == K_ASC || f == K_LEFT || f == K_RIGHT || f == K_MID;
    if (a.is_str != wants_str) {
        fail(E_TYPE_MISMATCH);
        return r;
    }
    double x = a.n;
    switch (f) {
    case K_SGN: r.n = x > 0 ? 1 : x < 0 ? -1 : 0; break;
    case K_INT: r.n = floor(x); break;
    case K_ABS: r.n = fabs(x); break;
    case K_FRE: r.n = fre(); break;
    case K_PDL: to_int(x, 0, 3); r.n = 127; break;   /* no paddles: the middle */
    case K_POS: r.n = col - win_left; break;
    case K_SQR:
        if (x < 0)
            fail(E_ILLEGAL_QUANTITY);
        else
            r.n = sqrt(x);
        break;
    case K_RND: r.n = rnd(x); break;
    case K_LOG:
        if (x <= 0)
            fail(E_ILLEGAL_QUANTITY);
        else
            r.n = log(x);
        break;
    case K_EXP:
        if (x > 88.0296919)
            fail(E_OVERFLOW);
        else
            r.n = x < -89 ? 0 : check_num(exp(x));
        break;
    case K_COS: r.n = cos(x); break;
    case K_SIN: r.n = sin(x); break;
    case K_TAN: r.n = check_num(tan(x)); break;
    case K_ATN: r.n = atan(x); break;
    case K_PEEK: {
        int addr = to_int(x, -65535, 65535);
        if (!failed)
            r.n = peek(addr < 0 ? addr + 65536 : addr);
        break;
    }
    case K_STR: {
        char b[24];
        int n = format_number(x, b);
        r = str_val(b, n);
        break;
    }
    case K_VAL: r.n = val_of(a.s, a.len); break;
    case K_ASC:
        if (a.len == 0)
            fail(E_ILLEGAL_QUANTITY);
        else
            r.n = (u8)a.s[0];
        break;
    case K_CHR: {
        char c = (char)to_int(x, 0, 255);
        if (!failed)
            r = str_val(&c, 1);
        break;
    }
    case K_LEN: r.n = a.len; break;
    case K_LEFT:
    case K_RIGHT: {
        if (!expect(','))
            break;
        int n = int_expr(1, 255);
        if (failed)
            break;
        r = a;
        if (n < a.len) {
            r.len = n;
            if (f == K_RIGHT)
                r.s = a.s + a.len - n;
        }
        break;
    }
    case K_MID: {
        if (!expect(','))
            break;
        int n = int_expr(1, 255), m = 255;
        if (!failed && *ip == ',') {
            ip++;
            m = int_expr(0, 255);
        }
        if (failed)
            break;
        int start = n - 1 < a.len ? n - 1 : a.len;
        r = a;
        r.s = a.s + start;
        r.len = a.len - start < m ? a.len - start : m;
        break;
    }
    case K_SCRN: {                            /* a Lo-Res dot's colour */
        int sx = to_int(x, 0, LORES_W - 1);
        if (failed || !expect(','))
            break;
        int sy = int_expr(0, LORES_H - 1);
        if (!failed)
            r.n = lores[sy][sx];
        break;
    }
    case K_HSCRN: {                           /* a Hi-Res dot's colour, on the page HPLOT draws on */
        int sx = to_int(x, 0, HIRES_W - 1);
        if (failed || !expect(','))
            break;
        int sy = int_expr(0, HIRES_H - 1);
        if (!failed)
            r.n = hires[hires_page - 1][sy][sx];
        break;
    }
    default:                                  /* USR */
        fail(E_NOT_SUPPORTED);
        break;
    }
    if (!failed)
        expect(')');
    return r;
}

static val primary(void)
{
    int t = *ip;
    if (t == T_NUM) {
        double d;
        memcpy(&d, ip + 1, 8);
        ip += 9;
        return num_val(check_num(d));
    }
    if (t == T_STR) {
        int n = rd16(ip + 1);
        val v = str_val((const char *)ip + 3, n);
        ip += 3 + n;
        return v;
    }
    if (t == T_VAR) {
        int type;
        struct cell *c = ref(&type);
        if (!c)
            return num_val(0);
        return type == V_STR ? str_val(c->s, c->len) : num_val(c->n);
    }
    if (t == '(') {
        ip++;
        val v = expr();
        if (!failed)
            expect(')');
        return v;
    }
    if (t == K_FN)
        return call_fn();
    if (t >= K_SGN && t <= K_HSCRN)
        return function();
    fail(E_SYNTAX);
    return num_val(0);
}

static val unary(void)
{
    int op = *ip;
    if (op == '-' || op == '+' || op == K_NOT) {
        ip++;
        val v = unary();
        if (failed)
            return v;
        if (v.is_str) {
            fail(E_TYPE_MISMATCH);
            return v;
        }
        if (op == '-')
            v.n = -v.n;
        else if (op == K_NOT)
            v.n = v.n == 0;
        return v;
    }
    return primary();
}

static double power(double x, double y)
{
    if (y == trunc(y) && fabs(y) <= 1e9) {
        if (x == 0 && y < 0) {
            fail(E_DIVISION_BY_ZERO);
            return 0;
        }
        double r = 1, b = x;
        i64 n = (i64)fabs(y);
        while (n) {
            if (n & 1)
                r *= b;
            b *= b;
            n >>= 1;
            if (r > 1e300 || r < -1e300)
                break;
        }
        return check_num(y < 0 ? 1 / r : r);
    }
    if (x < 0) {
        fail(E_ILLEGAL_QUANTITY);
        return 0;
    }
    if (x == 0)
        return 0;
    double l = y * log(x);
    if (l > 88.0296919) {
        fail(E_OVERFLOW);
        return 0;
    }
    return l < -89 ? 0 : exp(l);
}

static val pow_expr(void)
{
    val a = unary();
    while (!failed && *ip == '^') {
        ip++;
        val b = unary();
        if (failed)
            break;
        if (a.is_str || b.is_str) {
            fail(E_TYPE_MISMATCH);
            break;
        }
        a.n = power(a.n, b.n);
    }
    return a;
}

static val mul_expr(void)
{
    val a = pow_expr();
    while (!failed && (*ip == '*' || *ip == '/')) {
        int op = *ip++;
        val b = pow_expr();
        if (failed)
            break;
        if (a.is_str || b.is_str) {
            fail(E_TYPE_MISMATCH);
            break;
        }
        if (op == '/' && b.n == 0) {
            fail(E_DIVISION_BY_ZERO);
            break;
        }
        a.n = check_num(op == '*' ? a.n * b.n : a.n / b.n);
    }
    return a;
}

static val add_expr(void)
{
    val a = mul_expr();
    while (!failed && (*ip == '+' || *ip == '-')) {
        int op = *ip++;
        val b = mul_expr();
        if (failed)
            break;
        if (op == '+' && a.is_str && b.is_str) {
            if (a.len + b.len > 255) {
                fail(E_STRING_TOO_LONG);
                break;
            }
            char *p = pool_take(a.len + b.len);
            if (!p)
                break;
            memcpy(p, a.s, (usize)a.len);
            memcpy(p + a.len, b.s, (usize)b.len);
            a.s = p;
            a.len += b.len;
            continue;
        }
        if (a.is_str || b.is_str) {
            fail(E_TYPE_MISMATCH);
            break;
        }
        a.n = check_num(op == '+' ? a.n + b.n : a.n - b.n);
    }
    return a;
}

enum { LT = 1, EQ = 2, GT = 4 };

static int rel_flag(int c) { return c == '<' ? LT : c == '=' ? EQ : GT; }

static val rel_expr(void)
{
    val a = add_expr();
    while (!failed && (*ip == '<' || *ip == '>' || *ip == '=')) {
        int c = *ip++;
        int f = rel_flag(c);
        /* <=, =<, >=, =>, <>, ><, and jsbasic's == */
        if ((*ip == '<' || *ip == '>' || *ip == '=') && (*ip != c || c == '='))
            f |= rel_flag(*ip++);
        val b = add_expr();
        if (failed)
            break;
        if (a.is_str != b.is_str) {
            fail(E_TYPE_MISMATCH);
            break;
        }
        int cmp;
        if (a.is_str) {
            int n = a.len < b.len ? a.len : b.len;
            cmp = memcmp(a.s, b.s, (usize)n);
            if (cmp == 0)
                cmp = a.len - b.len;
        } else {
            cmp = a.n < b.n ? -1 : a.n > b.n ? 1 : 0;
        }
        a = num_val((cmp < 0 && (f & LT)) || (cmp == 0 && (f & EQ)) || (cmp > 0 && (f & GT)));
    }
    return a;
}

static val and_expr(void)
{
    val a = rel_expr();
    while (!failed && *ip == K_AND) {
        ip++;
        val b = rel_expr();
        if (failed)
            break;
        if (a.is_str || b.is_str) {
            fail(E_TYPE_MISMATCH);
            break;
        }
        a = num_val(a.n != 0 && b.n != 0);
    }
    return a;
}

static val or_expr(void)
{
    val a = and_expr();
    while (!failed && *ip == K_OR) {
        ip++;
        val b = and_expr();
        if (failed)
            break;
        if (a.is_str || b.is_str) {
            fail(E_TYPE_MISMATCH);
            break;
        }
        a = num_val(a.n != 0 || b.n != 0);
    }
    return a;
}

static int depth;

static val expr(void)
{
    if (++depth > 30) {                       /* the stack is 64 KB */
        depth--;
        fail(E_TOO_COMPLEX);
        return num_val(0);
    }
    val v = or_expr();
    depth--;
    return v;
}

/* ---- PEEK, POKE and CALL: the Apple II addresses programs use most ---- */

static int random_byte(void) { return (int)(rnd(1) * 256) & 0xff; }

/* The display switches: reading or writing them flips them, as on an
 * Apple II. -16304 picture, -16303 text, -16302 full, -16301 mixed,
 * -16300 page 1, -16299 page 2, -16298 Lo-Res, -16297 Hi-Res. */
static bool soft_switch(int addr)
{
    switch (addr) {
    case 0xC050: graphics = true; break;
    case 0xC051: graphics = false; break;
    case 0xC052: mixed = false; break;
    case 0xC053: mixed = true; break;
    case 0xC054: page2_shown = false; break;
    case 0xC055: page2_shown = true; break;
    case 0xC056: lores_shown = true; break;
    case 0xC057: lores_shown = false; break;
    default: return false;
    }
    send_mode();
    return true;
}

static int peek(int addr)
{
    if (soft_switch(addr))
        return 0;
    switch (addr) {
    case 32: return win_left;
    case 33: return win_width;
    case 34: return win_top;
    case 35: return win_bottom;
    case 36: return col - win_left;           /* CH */
    case 37: return row;                      /* CV */
    case 50: return style;
    case 78: case 79: return random_byte();
    case 216: return onerr_line >= 0 ? 128 : 0;
    case 218: return err_num & 0xff;
    case 219: return (err_num >> 8) & 0xff;
    case 222: return err_code;
    case 230: return hires_page == 2 ? 64 : 32;
    case 0xC01A: return graphics ? 0 : 128;   /* the display switches, read back */
    case 0xC01B: return mixed ? 128 : 0;
    case 0xC01C: return page2_shown ? 128 : 0;
    case 0xC01D: return lores_shown ? 0 : 128;
    case 0xC000:                              /* the keyboard: bit 7 set if a key waits */
        poll_keys();
        return keys_waiting() ? keyq[kq_head] | 0x80 : last_key;
    case 0xC010:                              /* clear the keyboard strobe */
        poll_keys();
        if (keys_waiting())
            pop_key();
        return last_key;
    default: return 0;
    }
}

static void poke(int addr, int v)
{
    if (soft_switch(addr))
        return;
    switch (addr) {
    case 32: if (v < scr_cols) { win_left = v; if (win_left + win_width > scr_cols) win_width = scr_cols - v; } break;
    case 33: if (v >= 1 && win_left + v <= scr_cols) win_width = v; break;
    case 34: if (v < win_bottom) { win_top = v; if (row < v) row = v; set_scroll(); } break;
    case 35: if (v > win_top && v <= scr_rows) { win_bottom = v; if (row >= v) row = v - 1; set_scroll(); } break;
    case 36: col = win_left + (v < win_width ? v : win_width - 1); goto_cursor(); break;
    case 37: if (v < scr_rows) { row = v; goto_cursor(); } break;
    case 50: set_style(v == 63 ? 63 : v == 127 ? 127 : 255); break;
    case 216: if (v < 128) onerr_line = -1; break;
    case 230: hires_page = v == 64 ? 2 : 1; break;
    case 0xC010: poll_keys(); if (keys_waiting()) pop_key(); break;
    default: break;                           /* anything else does nothing here */
    }
}

static void call(int addr)
{
    switch (addr) {
    case 0xFC58: home(); break;               /* CALL -936 */
    case 0xFC42: clear_eos(); break;          /* CALL -958 */
    case 0xFC9C: clear_eol(); break;          /* CALL -868 */
    case 0xFC66: line_feed(); break;          /* CALL -922 */
    case 0xFC70: {                            /* CALL -912: scroll the window up */
        int r = row, c = col;
        row = win_bottom - 1;
        goto_cursor();
        emits("\n");
        row = r;
        col = c;
        goto_cursor();
        break;
    }
    case 0xFC10: if (col > win_left) col--; goto_cursor(); break;               /* left */
    case 0xFBF4: if (col < win_left + win_width - 1) col++; goto_cursor(); break; /* right */
    case 0xFC1A: if (row > win_top) row--; goto_cursor(); break;                /* up */
    case 0xFD0C:                              /* CALL -756: wait for a key */
        if (wait_key() < 0) {
            ip = stmt_start;
            fail(E_BREAK);
        }
        show_cursor(false);
        break;
    case 0xF328: break;                       /* CALL -3288: tidy after ONERR (nothing to do) */
    case 0xF3E4:                              /* CALL -3100: show Hi-Res page 1, full */
        graphics = true;
        mixed = lores_shown = page2_shown = false;
        send_mode();
        break;
    case 0xF3F2: hires_clear(0); break;       /* CALL -3086: clear Hi-Res to black */
    case 0xF3F6: hires_clear(hires_colour); break;   /* CALL -3082: to the HCOLOR */
    case 0xFF3A: case 0xFBE4: emits("\a"); break;   /* the bell */
    default: fail(E_NOT_SUPPORTED); break;
    }
}

static int address_expr(void)
{
    int a = int_expr(-65535, 65535);
    return a < 0 ? a + 65536 : a;
}

/* ---- Statements ---- */

static int line_operand(void)                 /* a line number, as in GOTO 100 */
{
    if (*ip != T_NUM) {
        fail(E_SYNTAX);
        return 0;
    }
    double d;
    memcpy(&d, ip + 1, 8);
    ip += 9;
    if (d < 0 || d > 63999 || d != trunc(d)) {
        fail(E_SYNTAX);
        return 0;
    }
    return (int)d;
}

static void skip_line(void)
{
    while (*ip != T_END)
        ip = tok_next(ip);
}

static void skip_statement(void)
{
    while (!at_end())
        ip = tok_next(ip);
}

static bool direct(void) { return cur_line < 0; }

static bool push_frame(int kind)
{
    if (sp == MAX_STACK) {
        fail(E_OUT_OF_MEMORY);
        return false;
    }
    struct frame *f = &stack[sp++];
    f->kind = kind;
    f->line = cur_line;
    f->num = cur_num;
    f->ip = ip;
    return true;
}

static void print_val(const val *v)
{
    if (v->is_str) {
        put_str(v->s, v->len);
    } else {
        char b[24];
        put_str(b, format_number(v->n, b));
    }
}

static void do_print(void)
{
    bool newline = true;
    while (!at_end() && !failed) {
        int t = *ip;
        if (t == ';') {
            ip++;
            newline = false;
        } else if (t == ',') {
            ip++;
            newline = false;
            int at = col - win_left, next = at + 16 - at % 16;
            if (next >= win_width)
                new_line();
            else
                while (col - win_left < next)
                    put_char(' ');
        } else if (t == K_TAB || t == K_SPC) {
            ip++;
            newline = false;
            if (!expect('('))
                return;
            int n = int_expr(0, 255);
            if (failed || !expect(')'))
                return;
            if (t == K_SPC) {
                while (n-- > 0)
                    put_char(' ');
            } else {
                if (n == 0)
                    n = 256;
                while (col - win_left + 1 < n)
                    put_char(' ');
            }
        } else {
            val v = expr();
            if (failed)
                return;
            print_val(&v);
            newline = true;
        }
    }
    if (newline)
        new_line();
}

/* One item from a DATA list or a typed INPUT line: quoted, or up to the
 * next comma (or colon, for INPUT). *more: a comma followed. */
static int take_item(const char **pp, int *left, char *out, bool *more, bool colon_ends)
{
    const char *p = *pp;
    int n = *left, len = 0;
    while (n && (*p == ' ' || *p == '\t'))
        p++, n--;
    if (n && *p == '"') {
        p++, n--;
        while (n && *p != '"') {
            if (len < 255)
                out[len++] = *p;
            p++, n--;
        }
        if (n)
            p++, n--;
        while (n && *p == ' ')
            p++, n--;
    } else {
        while (n && *p != ',' && !(colon_ends && *p == ':')) {
            if (len < 255)
                out[len++] = *p;
            p++, n--;
        }
    }
    *more = n && *p == ',';
    if (*more)
        p++, n--;
    *pp = p;
    *left = n;
    return len;
}

static bool item_number(const char *s, int len, double *out)
{
    int used;
    if (!parse_number(s, len, true, out, &used)) {
        for (int i = 0; i < len; i++)
            if (s[i] != ' ')
                return false;
        *out = 0;                             /* nothing typed: 0 */
        return true;
    }
    for (int i = used; i < len; i++)
        if (s[i] != ' ')
            return false;
    return *out <= 1.70141183e38 && *out >= -1.70141183e38;
}

static void do_input(void)
{
    if (direct()) {
        fail(E_ILLEGAL_DIRECT);
        return;
    }
    const char *prompt = "?";
    int plen = 1;
    if (*ip == T_STR) {
        prompt = (const char *)ip + 3;
        plen = rd16(ip + 1);
        ip = tok_next(ip);
        if (!expect(';'))
            return;
    }
    const u8 *first_var = ip;
again:
    ip = first_var;
    put_str(prompt, plen);
    char buf[256];
    int n = read_line(buf, 240);
    if (n < 0) {
        ip = stmt_start;
        fail(E_BREAK);
        return;
    }
    const char *p = buf;
    int left = n;
    bool more = true;
    for (;;) {
        int type, saved_pool = pool_used;
        struct cell *c = ref(&type);
        if (failed)
            return;
        if (!more) {                          /* not enough: ask for the rest */
            put_text("??");
            if ((n = read_line(buf, 240)) < 0) {
                ip = stmt_start;
                fail(E_BREAK);
                return;
            }
            p = buf;
            left = n;
        }
        char item[256];
        int len = take_item(&p, &left, item, &more, true);
        if (type == V_STR) {
            set_str(c, item, len);
        } else {
            double d;
            if (!item_number(item, len, &d)) {
                if (onerr_line >= 0) {
                    fail(E_REENTER);
                    return;
                }
                start_line();
                put_text("?REENTER");
                new_line();
                goto again;
            }
            val v = num_val(d);
            assign(c, type, &v);
        }
        pool_used = saved_pool;
        if (failed)
            return;
        if (*ip != ',')
            break;
        ip++;
    }
    if (more || left > 0) {
        put_text("?EXTRA IGNORED");
        new_line();
    }
}

static void do_get(void)
{
    if (direct()) {
        fail(E_ILLEGAL_DIRECT);
        return;
    }
    int type;
    struct cell *c = ref(&type);
    if (failed)
        return;
    int k = wait_key();
    show_cursor(false);
    if (k < 0) {
        ip = stmt_start;
        fail(E_BREAK);
        return;
    }
    if (type == V_STR) {
        char ch = (char)k;
        set_str(c, &ch, 1);
    } else if (is_digit(k)) {
        c->n = k - '0';
    } else {
        fail(E_SYNTAX);
    }
}

static bool find_data(void)
{
    while (!data_have) {
        if (data_line >= nlines)
            return false;
        const u8 *p = data_scan;
        while (*p != T_END && *p != K_DATA)
            p = tok_next(p);
        if (*p == K_DATA) {
            p++;
            data_left = rd16(p + 1);
            data_p = (const char *)p + 3;
            data_scan = tok_next(p);
            data_have = true;
        } else if (++data_line < nlines) {
            data_scan = lines[data_line].tok;
        }
    }
    return true;
}

static void do_read(void)
{
    for (;;) {
        int type;
        struct cell *c = ref(&type);
        if (failed)
            return;
        if (!find_data()) {
            fail(E_OUT_OF_DATA);
            return;
        }
        char item[256];
        bool more;
        int len = take_item(&data_p, &data_left, item, &more, false);
        data_have = more;
        if (type == V_STR) {
            set_str(c, item, len);
        } else {
            double d;
            if (!item_number(item, len, &d)) {
                fail(E_SYNTAX);
                return;
            }
            val v = num_val(d);
            assign(c, type, &v);
        }
        if (failed || *ip != ',')
            return;
        ip++;
    }
}

static void do_for(void)
{
    if (*ip != T_VAR || slot_type(rd16(ip + 1)) != V_REAL) {
        fail(E_SYNTAX);
        return;
    }
    int slot = rd16(ip + 1);
    ip += 3;
    if (!expect('='))
        return;
    val from = num_expr();
    if (failed)
        return;
    vars[slot].n = from.n;
    if (!expect(K_TO))
        return;
    val to = num_expr();
    double step = 1;
    if (!failed && *ip == K_STEP) {
        ip++;
        val s = num_expr();
        step = s.n;
    }
    if (failed)
        return;
    /* A loop on the same variable is replaced, with any inside it. */
    for (int i = sp - 1; i >= 0 && stack[i].kind == F_FOR; i--)
        if (stack[i].slot == slot) {
            sp = i;
            break;
        }
    if (!push_frame(F_FOR))
        return;
    stack[sp - 1].slot = slot;
    stack[sp - 1].to = to.n;
    stack[sp - 1].step = step;
}

static void do_next(void)
{
    for (;;) {
        int slot = -1;
        if (*ip == T_VAR) {
            slot = rd16(ip + 1);
            ip += 3;
        }
        int i = sp - 1;
        while (i >= 0 && stack[i].kind == F_FOR && slot >= 0 && stack[i].slot != slot)
            i--;
        if (i < 0 || stack[i].kind != F_FOR) {
            fail(E_NEXT_WITHOUT_FOR);
            return;
        }
        sp = i + 1;
        struct frame *f = &stack[i];
        double v = check_num(vars[f->slot].n + f->step);
        if (failed)
            return;
        vars[f->slot].n = v;
        bool done = f->step > 0 ? v > f->to : f->step < 0 ? v < f->to : v == f->to;
        if (!done) {
            jump_to(f->line, f->num, f->ip);
            return;
        }
        sp = i;
        if (*ip != ',')
            return;
        ip++;
    }
}

static void do_return(bool jump)
{
    while (sp > 0 && stack[sp - 1].kind != F_GOSUB)
        sp--;
    if (sp == 0) {
        fail(E_RETURN_WITHOUT_GOSUB);
        return;
    }
    struct frame *f = &stack[--sp];
    if (jump)
        jump_to(f->line, f->num, f->ip);
}

static void do_on(void)
{
    int n = int_expr(0, 255);
    if (failed)
        return;
    int kind = *ip;
    if (kind != K_GOTO && kind != K_GOSUB) {
        fail(E_SYNTAX);
        return;
    }
    ip++;
    int target = -1;
    for (int i = 1;; i++) {
        int num = line_operand();
        if (failed)
            return;
        if (i == n)
            target = num;
        if (*ip != ',')
            break;
        ip++;
    }
    if (target < 0)
        return;                               /* out of range: carry on */
    if (kind == K_GOSUB && !push_frame(F_GOSUB))
        return;
    go_line(target);
    if (failed && kind == K_GOSUB)
        sp--;
}

static void do_dim(void)
{
    do {
        if (*ip != T_VAR) {
            fail(E_SYNTAX);
            return;
        }
        int slot = rd16(ip + 1), sizes[MAX_DIMS], n = 0;
        ip += 3;
        if (*ip != '(')
            continue;                         /* DIM A: a plain variable, nothing to do */
        ip++;
        do {
            if (n == MAX_DIMS) {
                fail(E_BAD_SUBSCRIPT);
                return;
            }
            sizes[n++] = int_expr(0, 32767) + 1;
            if (failed)
                return;
        } while (*ip == ',' && ip++);
        if (!expect(')'))
            return;
        if (arrays[slot]) {
            fail(E_REDIM);
            return;
        }
        if (!make_array(slot, n, sizes))
            return;
    } while (*ip == ',' && ip++);
}

static void do_def(void)
{
    if (direct()) {
        fail(E_ILLEGAL_DIRECT);
        return;
    }
    if (!expect(K_FN) || *ip != T_VAR) {
        fail(E_SYNTAX);
        return;
    }
    int name = rd16(ip + 1);
    ip += 3;
    if (!expect('(') || *ip != T_VAR) {
        fail(E_SYNTAX);
        return;
    }
    int param = rd16(ip + 1);
    ip += 3;
    if (!expect(')') || !expect('='))
        return;
    if ((slot_type(name) == V_STR) != (slot_type(param) == V_STR)) {
        fail(E_TYPE_MISMATCH);
        return;
    }
    fns[name].body = ip;
    fns[name].param = param;
    skip_statement();
}

static void list_lines(int from, int to)
{
    for (int i = first_line_from(from); i < nlines && lines[i].num <= to; i++) {
        poll_keys();
        if (break_pending) {
            break_pending = false;
            break;
        }
        char b[16];
        snprintf(b, sizeof(b), "%d ", lines[i].num);
        start_line();
        put_text(b);
        put_text(lines[i].text);
        new_line();
    }
}

static void do_list(void)
{
    int from = 0, to = 63999;
    if (*ip == T_NUM) {
        from = to = line_operand();
        if (*ip == '-' || *ip == ',') {
            ip++;
            to = *ip == T_NUM ? line_operand() : 63999;
        }
    } else if (*ip == '-' || *ip == ',') {
        ip++;
        to = line_operand();
    }
    if (!failed)
        list_lines(from, to);
}

static void stop_here(void)                   /* the program's lines may have gone */
{
    running = false;
    jumped = true;
    ip = empty_line;
    cur_line = -1;
}

static void run_from_start(void)
{
    clear_vars();
    can_cont = false;
    if (*ip == T_NUM) {
        int num = line_operand();
        if (!failed)
            go_line(num);
    } else if (nlines) {
        enter_line(0);
        jumped = true;
    } else {
        stop_here();
    }
}

static void do_pr(void)
{
    int slot = int_expr(0, 255);
    if (failed)
        return;
    if (slot == 0 && text_mode != 40)
        set_text_mode(40);
    else if (slot == 3)
        set_text_mode(80);
    else if (slot == 100)
        set_text_mode(0);
}

static void do_wait(void)
{
    int addr = address_expr(), mask = 0, flip = 0;
    if (!failed && expect(','))
        mask = int_expr(0, 255);
    if (!failed && *ip == ',') {
        ip++;
        flip = int_expr(0, 255);
    }
    while (!failed && !((peek(addr) ^ flip) & mask)) {
        poll_keys();
        if (break_pending) {
            break_pending = false;
            ip = stmt_start;
            fail(E_BREAK);
            return;
        }
        gs_sleep(10);
    }
}

static void do_catalog(const char *folder);

static void exec_statement(void)
{
    int t = *ip;
    if (t == T_VAR)
        t = K_LET;
    else if (t < 0x80) {
        fail(E_SYNTAX);
        return;
    } else
        ip++;

    switch (t) {
    case K_LET: {
        int type;
        struct cell *c = ref(&type);
        if (failed || !expect('='))
            return;
        val v = expr();
        if (!failed)
            assign(c, type, &v);
        break;
    }
    case K_PRINT: do_print(); break;
    case K_INPUT: do_input(); break;
    case K_GET: do_get(); break;
    case K_IF: {
        val v = expr();
        if (failed)
            return;
        bool yes = v.is_str ? v.len > 0 : v.n != 0;
        if (*ip == K_GOTO || (*ip == K_THEN && ip[1] == T_NUM)) {
            ip++;
            int num = line_operand();
            if (failed)
                return;
            if (yes)
                go_line(num);
            else
                skip_line();
            return;
        }
        if (!expect(K_THEN))
            return;
        if (!yes)
            skip_line();
        else if (!at_end())
            exec_statement();
        break;
    }
    case K_GOTO: {
        int num = line_operand();
        if (!failed)
            go_line(num);
        break;
    }
    case K_GOSUB: {
        int num = line_operand();
        if (failed || !push_frame(F_GOSUB))
            return;
        go_line(num);
        if (failed)
            sp--;
        break;
    }
    case K_RETURN: do_return(true); break;
    case K_POP: do_return(false); break;
    case K_ON: do_on(); break;
    case K_FOR: do_for(); break;
    case K_NEXT: do_next(); break;
    case K_END: running = false; break;
    case K_STOP: fail(E_BREAK); break;
    case K_REM: skip_line(); break;
    case K_DATA: ip = tok_next(ip); break;
    case K_READ: do_read(); break;
    case K_RESTORE: restore_data(); break;
    case K_DIM: do_dim(); break;
    case K_DEF: do_def(); break;
    case K_CLEAR: clear_vars(); break;
    case K_NEW: clear_program(); stop_here(); break;
    case K_RUN: run_from_start(); break;
    case K_CONT:
        if (!direct() || !can_cont) {
            fail(E_CANT_CONTINUE);
            return;
        }
        can_cont = false;
        jump_to(cont_line, cont_num, cont_ip);
        break;
    case K_LIST: do_list(); break;
    case K_DEL: {
        int from = line_operand();
        if (failed || !expect(','))
            return;
        int to = line_operand();
        if (failed)
            return;
        for (int i = nlines - 1; i >= 0; i--)
            if (lines[i].num >= from && lines[i].num <= to)
                delete_line(lines[i].num);
        clear_vars();
        can_cont = false;
        stop_here();
        break;
    }
    case K_ONERR: {
        if (!expect(K_GOTO))
            return;
        int num = line_operand();
        if (failed)
            return;
        onerr_line = num;
        skip_line();                          /* as in jsbasic */
        break;
    }
    case K_RESUME:
        if (!can_resume) {
            fail(E_SYNTAX);
            return;
        }
        can_resume = false;
        jump_to(resume_line, resume_num, resume_ip);
        break;
    case K_HOME: home(); break;
    case K_HTAB: {
        int n = int_expr(1, 255);
        if (failed)
            return;
        col = win_left + (n - 1 < win_width ? n - 1 : win_width - 1);
        goto_cursor();
        break;
    }
    case K_VTAB: {
        int n = int_expr(1, 255);
        if (failed)
            return;
        if (n > scr_rows) {
            fail(E_ILLEGAL_QUANTITY);
            return;
        }
        row = n - 1;
        goto_cursor();
        break;
    }
    case K_INVERSE: set_style(63); break;
    case K_FLASH: set_style(127); break;
    case K_NORMAL: set_style(255); break;
    case K_TEXT:
        if (graphics) {
            graphics = false;
            send_mode();
        }
        row = scr_rows - 1;
        col = 0;
        text_window();
        break;
    case K_GR:                                /* Lo-Res, cleared, with 4 text lines */
        graphics = true;
        mixed = true;
        lores_shown = true;
        memset(lores, 0, sizeof(lores));
        send_mode();
        aim(0);
        picture_code("clear;0", 0, 0, 0, 0, 0);
        text_window();
        row = scr_rows - 1;
        col = 0;
        goto_cursor();
        break;
    case K_COLOR: {
        int n = int_expr(0, 255);
        if (!failed)
            lores_colour = n % 16;
        break;
    }
    case K_PLOT: {
        int x = int_expr(0, LORES_W - 1);
        if (failed || !expect(','))
            return;
        int y = int_expr(0, LORES_H - 1);
        if (failed)
            return;
        lores[y][x] = (u8)lores_colour;
        aim(0);
        picture_code("plot;%d;%d;%d", x, y, lores_colour, 0, 0);
        break;
    }
    case K_HLIN:                              /* HLIN x1, x2 AT y */
    case K_VLIN: {                            /* VLIN y1, y2 AT x */
        bool h = t == K_HLIN;
        int a = int_expr(0, (h ? LORES_W : LORES_H) - 1);
        if (failed || !expect(','))
            return;
        int b = int_expr(0, (h ? LORES_W : LORES_H) - 1);
        if (failed || !expect(K_AT))
            return;
        int at = int_expr(0, (h ? LORES_H : LORES_W) - 1);
        if (failed)
            return;
        for (int i = a < b ? a : b; i <= (a < b ? b : a); i++) {
            if (h)
                lores[at][i] = (u8)lores_colour;
            else
                lores[i][at] = (u8)lores_colour;
        }
        aim(0);
        if (h)
            picture_code("line;%d;%d;%d;%d;%d", a, at, b, at, lores_colour);
        else
            picture_code("line;%d;%d;%d;%d;%d", at, a, at, b, lores_colour);
        break;
    }
    case K_HGR:                               /* Hi-Res page 1, cleared, with 4 text lines */
    case K_HGR2:                              /* page 2, cleared, full */
        graphics = true;
        lores_shown = false;
        mixed = t == K_HGR;
        page2_shown = t == K_HGR2;
        hires_page = t == K_HGR2 ? 2 : 1;
        send_mode();
        hires_clear(0);
        text_window();
        row = scr_rows - 1;
        col = 0;
        goto_cursor();
        break;
    case K_HCOLOR: {
        int n = int_expr(0, 7);
        if (!failed)
            hires_colour = n;
        break;
    }
    case K_HPLOT: {                           /* HPLOT x,y [TO x,y ...] or HPLOT TO x,y ... */
        bool to = *ip == K_TO;
        if (to)
            ip++;
        for (;;) {
            int x = int_expr(0, HIRES_W - 1);
            if (failed || !expect(','))
                return;
            int y = int_expr(0, HIRES_H - 1);
            if (failed)
                return;
            if (to)
                hplot_to(x, y);
            else
                hplot(x, y);
            if (*ip != K_TO)
                break;
            ip++;
            to = true;
        }
        break;
    }
    case K_TRACE: trace = true; break;
    case K_NOTRACE: trace = false; break;
    case K_PR: do_pr(); break;
    case K_IN: int_expr(0, 255); break;    /* the keyboard is the only input */
    case K_POKE: {
        int addr = address_expr();
        if (failed || !expect(','))
            return;
        int v = int_expr(0, 255);
        if (!failed)
            poke(addr, v);
        break;
    }
    case K_CALL: {
        int addr = address_expr();
        if (!failed)
            call(addr);
        break;
    }
    case K_SPEED: {
        int n = int_expr(0, 255);
        if (!failed)
            speed = n;
        break;
    }
    case K_HIMEM:
    case K_LOMEM:
        num_expr();                           /* memory isn't laid out as on an Apple II */
        break;
    case K_WAIT: do_wait(); break;
    case K_BYE: quit_now(0); break;
    case K_CATALOG: do_catalog(NULL); break;
    default:
        /* Graphics (stages 5 and 6), shape tables, tape, machine code. */
        if (t == K_DRAW ||
            t == K_XDRAW || t == K_ROT || t == K_SCALE || t == K_SHLOAD || t == K_DGR ||
            t == K_DHGR || t == K_SHGR || t == K_SHCOLOR || t == K_SHPLOT || t == K_PALETTE ||
            t == K_STORE || t == K_RECALL || t == K_AMP || t == K_LOAD || t == K_SAVE)
            fail(E_NOT_SUPPORTED);
        else
            fail(E_SYNTAX);
        break;
    }
}

/* ---- The run loop ---- */

static const char *error_text(int code)
{
    for (usize i = 0; i < sizeof(error_texts) / sizeof(error_texts[0]); i++)
        if (error_texts[i].code == code)
            return error_texts[i].text;
    return "UNKNOWN";
}

static void handle_error(void)
{
    int code = fail_code;
    failed = false;
    bool in_program = stmt_line >= 0;

    if (onerr_line >= 0 && in_program && code != E_ILLEGAL_DIRECT && code != E_CANT_CONTINUE) {
        err_code = code;
        err_num = stmt_num;
        can_resume = true;
        resume_line = stmt_line;
        resume_num = stmt_num;
        resume_ip = stmt_start;
        int i = find_line(onerr_line);
        if (i >= 0) {
            enter_line(i);
            return;
        }
        code = E_UNDEF_STATEMENT;
    }
    err_code = code;
    running = false;
    start_line();
    char b[64];
    if (code == E_BREAK) {
        if (in_program) {
            can_cont = true;                  /* CONT carries on from here */
            cont_line = cur_line;
            cont_num = cur_num;
            cont_ip = ip;
            snprintf(b, sizeof(b), "BREAK IN %d", stmt_num);
        } else {
            strlcpy(b, "BREAK", sizeof(b));
        }
    } else {
        emits("\a");
        if (in_program) {
            can_cont = false;
            error_stopped = true;
            snprintf(b, sizeof(b), "?%s ERROR IN %d", error_text(code), stmt_num);
        } else {
            snprintf(b, sizeof(b), "?%s ERROR", error_text(code));
        }
    }
    put_text(b);
    new_line();
}

static void run(void)
{
    unsigned count = 0;
    running = true;
    failed = false;
    error_stopped = false;
    show_cursor(false);
    while (running) {
        if ((++count & 255) == 0)
            poll_keys();
        if (break_pending) {
            break_pending = false;
            stmt_start = ip;
            stmt_line = cur_line;
            stmt_num = cur_num;
            fail(E_BREAK);
            handle_error();
            continue;
        }
        while (*ip == ':')
            ip++;
        if (*ip == T_END) {
            if (cur_line < 0 || cur_line + 1 >= nlines)
                break;
            enter_line(cur_line + 1);
            continue;
        }
        stmt_start = ip;
        stmt_line = cur_line;
        stmt_num = cur_num;
        pool_used = 0;
        depth = 0;
        jumped = false;
        exec_statement();
        if (!failed && running && !jumped && !at_end())
            fail(E_SYNTAX);
        if (failed)
            handle_error();
    }
    running = false;
    flush();
}

/* ---- Files: LOAD, SAVE, RUN with a name, CATALOG (as in ProDOS BASIC) ---- */

enum { P_NONE, P_LOAD, P_RUN };
static int pending;
static char pending_path[256];

static void say(const char *what, const char *name, int err)
{
    char b[400];
    start_line();
    snprintf(b, sizeof(b), "%s %s: %s", what, name, gs_error_text(err));
    put_text(b);
    new_line();
}

static bool has_dot(const char *path) { return strchr(path_name(path), '.') != NULL; }

static bool load_file(const char *name)
{
    char path[256];
    struct gs_file_info info;
    strlcpy(path, name, sizeof(path));
    int err = gs_info(path, &info);
    if (err == GS_ERR_NOT_FOUND && !has_dot(name)) {
        strlcat(path, ".bas", sizeof(path));
        if (gs_info(path, &info) != GS_OK)
            strlcpy(path, name, sizeof(path));
        else
            err = GS_OK;
    }
    int fd = err < 0 ? err : gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0) {
        say("CAN'T LOAD", name, fd);
        return false;
    }
    usize size = 0, room = 16384;
    char *text = malloc(room);
    for (;;) {
        if (!text) {
            gs_close(fd);
            say("CAN'T LOAD", name, GS_ERR_NO_MEMORY);
            return false;
        }
        i64 got = gs_read(fd, text + size, room - size - 1);
        if (got <= 0)
            break;
        size += (usize)got;
        if (size + 1 == room) {
            room *= 2;
            char *more = realloc(text, room);
            if (!more)
                free(text);
            text = more;
        }
    }
    gs_close(fd);
    text[size] = '\0';

    clear_program();
    int file_line = 0, last_num = -1;
    bool ok = true;
    for (char *p = text; *p && ok;) {
        char *end = p;
        while (*end && *end != '\n')
            end++;
        char *next = *end ? end + 1 : end;
        *end = '\0';
        if (end > p && end[-1] == '\r')
            end[-1] = '\0';
        file_line++;
        for (char *q = p; *q; q++)
            if (*q == '\t')
                *q = ' ';
        while (*p == ' ')
            p++;
        if (*p == '\0') {
            /* a blank line */
        } else if (is_digit((u8)*p)) {
            int num = 0;
            while (is_digit((u8)*p) && num <= 63999)
                num = num * 10 + (*p++ - '0');
            while (*p == ' ')
                p++;
            if (num > 63999 || !store_line(num, p))
                ok = false;
            last_num = num;
        } else if (*p == ':' && last_num >= 0) {
            /* jsbasic: a line starting with : carries on the one before */
            int i = find_line(last_num);
            usize a = strlen(lines[i].text), b = strlen(p);
            char *joined = malloc(a + b + 1);
            if (!joined) {
                ok = false;
            } else {
                memcpy(joined, lines[i].text, a);
                memcpy(joined + a, p, b + 1);
                ok = store_line(last_num, joined);
                free(joined);
            }
        } else {
            ok = false;
        }
        p = next;
    }
    free(text);
    if (!ok) {
        char b[300];
        snprintf(b, sizeof(b), "CAN'T LOAD %s: LINE %d OF THE FILE ISN'T A BASIC LINE", name, file_line);
        clear_program();
        start_line();
        put_text(b);
        new_line();
        return false;
    }
    strlcpy(program_path, path, sizeof(program_path));
    restore_data();
    return true;
}

static void save_file(const char *name)
{
    char path[256];
    struct gs_file_info info;
    strlcpy(path, name, sizeof(path));
    if (!has_dot(path))
        strlcat(path, ".bas", sizeof(path));
    usize size = 1;
    for (int i = 0; i < nlines; i++)
        size += strlen(lines[i].text) + 8;
    char *text = malloc(size), *o = text;
    if (!text) {
        say("CAN'T SAVE", path, GS_ERR_NO_MEMORY);
        return;
    }
    for (int i = 0; i < nlines; i++) {
        o += snprintf(o, size - (usize)(o - text), "%d %s\n", lines[i].num, lines[i].text);
    }
    bool is_new = gs_info(path, &info) == GS_ERR_NOT_FOUND;
    int fd = gs_open(path, GS_OPEN_WRITE, is_new ? "TXT" : NULL);
    int err = fd < 0 ? fd : GS_OK;
    if (fd >= 0) {
        usize n = (usize)(o - text), done = 0;
        while (done < n) {
            i64 put = gs_write(fd, text + done, n - done);
            if (put <= 0) {
                err = put < 0 ? (int)put : GS_ERR_IO;
                break;
            }
            done += (usize)put;
        }
        int closed = gs_close(fd);
        if (err == GS_OK && closed < 0)
            err = closed;
    }
    free(text);
    if (err < 0)
        say("CAN'T SAVE", path, err);
    else
        strlcpy(program_path, path, sizeof(program_path));
}

static void do_catalog(const char *folder)
{
    char path[256];
    if (folder && *folder)
        strlcpy(path, folder, sizeof(path));
    else if (gs_get_prefix(path, sizeof(path)) < 0)
        strlcpy(path, "/", sizeof(path));
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0) {
        say("CAN'T CATALOG", path, fd);
        return;
    }
    struct gs_file_info info;
    start_line();
    while (gs_read_folder(fd, &info) == 1) {
        if (info.flags & GS_FLAG_INVISIBLE)
            continue;
        poll_keys();
        if (break_pending) {
            break_pending = false;
            break;
        }
        char b[300];
        bool is_folder = info.flags & GS_FLAG_FOLDER;
        snprintf(b, sizeof(b), "%s%s", info.name, is_folder ? "/" : "");
        put_text(b);
        int w = (int)strlen(b);
        if (!is_folder) {
            while (w++ < 24)
                put_char(' ');
            put_text(" ");
            put_text(info.type);
        }
        new_line();
    }
    gs_close(fd);
}

/* A ProDOS command: typed at the ] prompt, or printed after Ctrl-D
 * (PRINT CHR$(4);"PR#3"). True if it was one. */
static bool dos_command(const char *s)
{
    while (*s == ' ')
        s++;
    char word[16];
    int n = 0;
    while (is_alpha((u8)*s) && n < 15)
        word[n++] = (char)upper((u8)*s++);
    word[n] = '\0';
    if (is_alpha((u8)*s))
        return false;
    if (strcmp(word, "PR") == 0) {
        while (*s == ' ')
            s++;
        if (*s != '#')
            return false;
        s++;
        int slot = 0;
        while (*s == ' ')
            s++;
        while (is_digit((u8)*s))
            slot = slot * 10 + (*s++ - '0');
        if (slot == 0 && text_mode != 40)
            set_text_mode(40);
        else if (slot == 3)
            set_text_mode(80);
        else if (slot == 100)
            set_text_mode(0);
        return true;
    }
    /* The rest: a file or folder name, with or without quotes. */
    while (*s == ' ')
        s++;
    if (*s == '=')
        return false;                         /* CAT = 5 is a variable */
    char name[256];
    if (*s == '"')
        s++;
    strlcpy(name, s, sizeof(name));
    int len = (int)strlen(name);
    while (len > 0 && (name[len - 1] == ' ' || name[len - 1] == '"'))
        name[--len] = '\0';

    if (strcmp(word, "BYE") == 0 && !*name)
        quit_now(0);
    if (strcmp(word, "CATALOG") == 0 || strcmp(word, "CAT") == 0) {
        do_catalog(name);
        return true;
    }
    if (strcmp(word, "SAVE") == 0) {
        if (!*name && !program_path[0]) {
            start_line();
            put_text("SAVE WHAT? TYPE SAVE AND A NAME");
            new_line();
        } else {
            save_file(*name ? name : program_path);
        }
        return true;
    }
    if ((strcmp(word, "LOAD") == 0 || strcmp(word, "RUN") == 0) && *name && !is_digit((u8)*name)) {
        pending = word[0] == 'L' ? P_LOAD : P_RUN;
        strlcpy(pending_path, name, sizeof(pending_path));
        if (running)
            stop_here();                      /* LOAD and RUN end the program */
        return true;
    }
    return false;
}

static char dos_buf[256];
static int dos_len;

static void dos_char(int c)
{
    if (c == 13) {
        dos_on = false;
        dos_buf[dos_len] = '\0';
        dos_len = 0;
        dos_command(dos_buf);
    } else if (dos_len < (int)sizeof(dos_buf) - 1) {
        dos_buf[dos_len++] = (char)c;
    }
}

/* ---- The ] prompt ---- */

static u8 direct_tok[10 * 256 + 16];

static void start_program(void)
{
    clear_vars();
    can_cont = false;
    if (!nlines)
        return;
    enter_line(0);
    run();
}

static void do_pending(void)
{
    while (pending != P_NONE) {
        int what = pending;
        pending = P_NONE;
        if (load_file(pending_path) && what == P_RUN)
            start_program();
    }
}

static void type_line(const char *s)
{
    while (*s == ' ')
        s++;
    if (!*s)
        return;
    if (is_digit((u8)*s)) {                   /* a program line: add, change or delete */
        int num = 0;
        while (is_digit((u8)*s) && num <= 63999)
            num = num * 10 + (*s++ - '0');
        if (num > 63999) {
            start_line();
            emits("\a");
            put_text("?SYNTAX ERROR");
            new_line();
            return;
        }
        while (*s == ' ')
            s++;
        if (*s)
            store_line(num, s);
        else
            delete_line(num);
        clear_vars();                         /* as Applesoft does */
        can_cont = false;
        return;
    }
    if (dos_command(s))
        return;
    tokenise(s, direct_tok);
    cur_line = -1;
    cur_num = -1;
    ip = direct_tok;
    run();
}

int main(int argc, char **argv)
{
    int rows = 0, cols = 0;
    gs_screen_size(&rows, &cols);
    if (rows > 0 && cols > 0) {
        term_rows = rows;
        term_cols = cols;
    }
    gs_random(&rng, sizeof(rng));
    if (!rng)
        rng = 1;
    set_text_mode(40);

    if (argc > 1) {                           /* gsbasic hello.bas */
        if (!load_file(argv[1]))
            quit_now(1);
        start_program();
        do_pending();
        quit_now(error_stopped ? 1 : 0);
    }

    put_text("GS/BASIC. TYPE BYE TO LEAVE.");
    new_line();
    for (;;) {
        start_line();
        put_char(']');
        char buf[256];
        int n = read_line(buf, 240);
        if (n < 0) {
            new_line();
            continue;
        }
        type_line(buf);
        do_pending();
    }
}
