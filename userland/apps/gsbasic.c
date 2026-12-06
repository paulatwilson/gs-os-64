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
 * Stages 1 to 6: text BASIC, Lo-Res (GR, COLOR=, PLOT, HLIN, VLIN, SCRN),
 * Hi-Res (HGR, HGR2, HCOLOR=, HPLOT, HSCRN), ProDOS BASIC's file
 * commands (data files, BSAVE and BLOAD, CHAIN and more), Double
 * Lo-Res and Hi-Res (DGR, DHGR, DHGRBW, with the IIe's aux memory), and
 * Super Hi-Res (SHGR, SHCOLOR=, SHPLOT, PALETTE, with the IIgs's bank
 * $E1). Stage 7: shape tables (DRAW, XDRAW, ROT=, SCALE=, SHLOAD).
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
#include "ensoniq.h"

/* ---- Errors ---- */

/* 2 to 21 (but 16) are ProDOS BASIC's file errors, printed as ProDOS
 * prints them: no ? and no ERROR. */
enum {
    E_RANGE = 2, E_WRITE_PROTECTED = 4, E_END_OF_DATA = 5, E_PATH_NOT_FOUND = 6,
    E_IO = 8, E_DISK_FULL = 9, E_FILE_LOCKED = 10, E_INVALID_PARAM = 11,
    E_NO_BUFFERS = 12, E_FILE_TYPE = 13, E_NOT_DIRECT = 15, E_DIR_FULL = 17,
    E_FILE_NOT_OPEN = 18, E_DUPLICATE = 19, E_FILE_BUSY = 20,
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
    { E_RANGE, "RANGE ERROR" }, { E_WRITE_PROTECTED, "WRITE PROTECTED" },
    { E_END_OF_DATA, "END OF DATA" }, { E_PATH_NOT_FOUND, "PATH NOT FOUND" },
    { E_IO, "I/O ERROR" }, { E_DISK_FULL, "DISK FULL" }, { E_FILE_LOCKED, "FILE LOCKED" },
    { E_INVALID_PARAM, "INVALID PARAMETER" }, { E_NO_BUFFERS, "NO BUFFERS AVAILABLE" },
    { E_FILE_TYPE, "FILE TYPE MISMATCH" }, { E_NOT_DIRECT, "NOT DIRECT COMMAND" },
    { E_DIR_FULL, "DIRECTORY FULL" }, { E_FILE_NOT_OPEN, "FILE NOT OPEN" },
    { E_DUPLICATE, "DUPLICATE FILE NAME" }, { E_FILE_BUSY, "FILE BUSY" },
};

static bool file_error(int code) { return code >= 2 && code <= 21 && code != E_SYNTAX; }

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
static u64 emitted, text_mark;                /* bytes sent; and when the text was last sent whole */

static void flush(void)
{
    if (out_len) {
        gs_write(GS_STDOUT, out_buf, (u64)out_len);
        out_len = 0;
    }
}

static void emit(const char *s, int n)
{
    emitted += (u64)n;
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

/* A copy of the text on screen: a letter and a style (as `style`) for
 * each place. It's sent again with the pictures (see code_sent), so a
 * console switch never loses text. */
static u8 *sh_text, *sh_style;
static int sh_rows, sh_cols;

static void sh_clear(void)
{
    if (sh_text) {
        memset(sh_text, ' ', (usize)sh_rows * sh_cols);
        memset(sh_style, 255, (usize)sh_rows * sh_cols);
    }
}

static void sh_put(int r, int c, int ch)
{
    if (sh_text && r >= 0 && c >= 0 && r < sh_rows && c < sh_cols) {
        sh_text[r * sh_cols + c] = (u8)ch;
        sh_style[r * sh_cols + c] = (u8)style;
    }
}

static void sh_scroll(int top, int bottom)    /* rows top to bottom - 1 up one, side to side */
{
    if (!sh_text || top < 0 || bottom > sh_rows || bottom - top < 1)
        return;
    usize w = (usize)sh_cols;
    memmove(sh_text + top * w, sh_text + (top + 1) * w, (usize)(bottom - top - 1) * w);
    memmove(sh_style + top * w, sh_style + (top + 1) * w, (usize)(bottom - top - 1) * w);
    memset(sh_text + (bottom - 1) * w, ' ', w);
    memset(sh_style + (bottom - 1) * w, 255, w);
}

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

/* Where output goes: the screen, or a file after WRITE (Ctrl-D
 * commands, below), or the clock after PR#4. */
static int io_mode;                           /* 0, or 'r' or 'w': READ or WRITE picked a file */
static int fcol;                              /* the column in that file, for PRINT's commas */
static int out_slot, in_slot;                 /* 4 after PR#4 or IN#4: the clock */
enum { MON_C = 1, MON_I = 2, MON_O = 4 };
static int monico;                            /* MON C, I, O: show commands, file input, file output */
static void file_put(int c);
static void clock_char(int c);
static bool mousetext;                        /* PEEK(49182); we've no MouseText pictures */
static bool dos_on;                           /* after Ctrl-D: a ProDOS command, up to Return */
static char dos_buf[256];
static int dos_len;
static void dos_char(int c);

static void send_text(void);

static void screen_new_line(void)
{
    col = win_left;
    if (row < win_bottom - 1)
        row++;
    else {
        row = win_bottom - 1;
        emits("\n");                          /* at the bottom: the window scrolls */
        sh_scroll(win_top, win_bottom);
    }
    goto_cursor();
    /* The kernel replays only a console's last 16 KB after a redraw, so
     * a flood of text can push the scroll area out of it; then lines
     * stop scrolling. Send the whole text again every 8 KB, as with
     * the pictures (code_sent). */
    if (emitted - text_mark >= 8192)
        send_text();
}

static void new_line(void)
{
    if (dos_on) {                             /* PRINT CHR$(4);"CATALOG" ends here */
        dos_char(13);
        return;
    }
    if (io_mode == 'w') {
        file_put('\n');
        if (!(monico & MON_O))
            return;
    } else if (out_slot == 4) {
        clock_char(13);
        return;
    }
    screen_new_line();
}

static void line_feed(void)
{
    int c = col;
    screen_new_line();
    col = c;
    goto_cursor();
}

static void clear_eol(void)
{
    for (int c = col; c < win_left + win_width; c++) {
        emit(" ", 1);
        sh_put(row, c, ' ');
    }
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
        sh_clear();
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
 * the codes, so over serial you see only the text.
 *
 * GS/Term keeps five pictures, as pages: 0 Lo-Res, 1 and 2 the Hi-Res
 * pages, 3 Double Lo-Res, 4 Double Hi-Res (and 5, the same picture
 * drawn one of its 560 dots at a time). */

#define LORES_W 40
#define LORES_H 48

#define HIRES_W 280
#define HIRES_H 192

#define DHIRES_W 140                          /* in colour; 560 dots in black and white */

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

/* The double modes, as on an Apple IIe: half their dots are in aux
 * memory (see "Picture memory"). Double Lo-Res's odd columns are the
 * Lo-Res picture, and Double Hi-Res's main half is Hi-Res page 1. */
static bool double_shown;                     /* -16290 on, -16289 off (AN3); DGR and DHGR */
static bool mono;                             /* Double Hi-Res in black and white: 49185 bit 7 */
static bool store80;                          /* 49153 on, 49152 off: page 2 then means aux */
static u8 aux_lores[LORES_H][LORES_W];        /* Double Lo-Res's even columns: colours */
static u8 aux_hires[0x2000];                  /* Double Hi-Res's aux half: Apple II bytes */
static u8 stale = 1 << 6;                     /* GS/Term's copies to send again: a bit per page */

/* Super Hi-Res, as on a IIgs: bank $E1's $2000 to $9FFF. 200 lines of
 * 160 bytes ($2000), a control byte per line ($9D00: bit 7 for 640
 * dots, the low 4 bits the palette) and 16 palettes of 16 colours
 * ($9E00: 2 bytes each, $0RGB). GS/Term gets every change as it's made
 * (`shr;<offset>;<hex>`), so it's stale only before it's first sent. */
#define SHR_DOTS 32000
#define SHR_SCB 0x7d00
#define SHR_PALETTES 0x7e00
static u8 shr[0x8000];
static bool shr_on;                           /* 49193 bit 7: Super Hi-Res shows */
static bool shr640;                           /* SHGR 640: SHPLOT uses 640 dots */
static int shr_colour;
static int shr_x, shr_y;                      /* the last dot SHPLOT drew */

/* When another console comes to the front and back, the kernel clears
 * GS/Term and plays back this console's record: its last 16 KB, from
 * the last clear screen on (HISTORY in console.c). A flood of dots would
 * push our text and text settings out of it. So every 8 KB of codes we
 * clear the screen's text, which starts the record afresh, and send the
 * text again from our copy, with the scroll area, the style and a
 * hidden cursor. GS/Term keeps each console's pictures and text size
 * itself, so they needn't be in the record. */
static int code_bytes;                        /* since the text was sent */

static void code_sent(int n);
static void send_text(void);

static void picture_code(const char *fmt, int a, int b, int c, int d, int e)
{
    char code[80];
    int n = snprintf(code, sizeof(code), "\x1b]6464;");
    n += snprintf(code + n, sizeof(code) - n, fmt, a, b, c, d, e);
    n += snprintf(code + n, sizeof(code) - n, "\x1b\\");
    emits(code);
    code_sent(n);
}

static void code_sent(int n)
{
    code_bytes += n;
    if (code_bytes >= 8192) {
        code_bytes = 0;
        send_text();
    }
}

static void send_text(void)
{
    text_mark = emitted;
    if (!sh_text) {                           /* no copy: just the settings */
        set_scroll();
        if (style != 255)
            set_style(style);
        if (!cursor_shown)
            emits("\x1b[?25l");
        return;
    }
    emits("\x1b[0m\x1b[2J");
    int now = 255;
    for (int r = 0; r < sh_rows; r++) {
        const u8 *t = sh_text + r * sh_cols, *st = sh_style + r * sh_cols;
        int end = sh_cols;
        while (end > 0 && t[end - 1] == ' ' && st[end - 1] == 255)
            end--;
        if (!end)
            continue;
        char b[32];
        snprintf(b, sizeof(b), "\x1b[%d;1H", r + 1);
        emits(b);
        for (int c = 0; c < end; c++) {
            if (st[c] != now) {
                now = st[c];
                emits(now == 63 ? "\x1b[0;7m" : now == 127 ? "\x1b[0;5;7m" : "\x1b[0m");
            }
            emit((const char *)&t[c], 1);
        }
    }
    if (now != 255)
        emits("\x1b[0m");
    set_scroll();
    if (style != 255)
        set_style(style);
    if (!cursor_shown)
        emits("\x1b[?25l");
}

/* ---- Sound: the Apple II's speaker ----
 * On an Apple II, each PEEK or POKE of $C030 (-16336) clicks the
 * speaker, and a program makes a note by clicking fast enough. We run
 * far faster than an Apple II, so clicks are timed by a pretend Apple II
 * clock instead (vclock): each statement takes 1 ms of it, as Applesoft
 * takes about that, and a second click in one statement 0.2 ms more.
 * So a click loop gives about the note it gave on an Apple II.
 *
 * Clicks close together make a burst. It's sent to GS/Term, which makes
 * the sound (only system programs may play sound), as
 * `click;<id>;<more>;<gap>x<count>,...`: count clicks, each gap µs after
 * the one before. more is 1 if the burst goes on in the next code. A
 * burst ends after 0.1 s of the clock with no click, or when the program
 * waits for a key or ends. While clicking, the program isn't let run
 * more than 0.3 s ahead of the sound.
 *
 * The id goes up with every code (it's the time in ms, times 1000), so
 * GS/Term can skip codes it has heard: the kernel plays a console's
 * output again when it comes back to the front. */
static u64 vclock;                            /* µs of pretend Apple II time */
static bool clicking;                         /* in a burst */
static u64 burst_v0, burst_ms0, last_click, sound_id;
static u32 run_gap, run_n;                    /* clicks not yet in click_text */
static char click_text[320];
static int click_len;

static u64 next_sound_id(void)
{
    u64 id = gs_uptime() * 1000;
    sound_id = id > sound_id ? id : sound_id + 1;
    return sound_id;
}

static void click_send(bool more)
{
    if (!click_len && more)
        return;
    char head[64];
    int n = snprintf(head, sizeof(head), "\x1b]6464;click;%lu;%d;", (unsigned long)next_sound_id(), more);
    emit(head, n);
    emit(click_text, click_len);
    emits("\x1b\\");
    code_sent(n + click_len + 2);
    click_len = 0;
}

static void click_run(void)                   /* run_n clicks into click_text */
{
    if (!run_n)
        return;
    if (click_len > (int)sizeof(click_text) - 24)
        click_send(true);
    click_len += snprintf(click_text + click_len, sizeof(click_text) - (usize)click_len,
                          "%ux%u,", (unsigned)run_gap, (unsigned)run_n);
    run_n = 0;
}

static void sound_end(void)                   /* the burst is over */
{
    if (!clicking)
        return;
    click_run();
    click_send(false);
    clicking = false;
}

static void speaker_click(void)
{
    if (clicking && vclock - last_click > 100000)
        sound_end();
    if (!clicking) {
        clicking = true;
        burst_v0 = last_click = vclock;
        burst_ms0 = gs_uptime();
        run_n = 0;
        click_len = 0;
    }
    u32 gap = (u32)(vclock - last_click);
    if (run_n && gap != run_gap)
        click_run();
    run_gap = gap;
    run_n++;
    last_click = vclock;
    vclock += 200;
    i64 ahead = (i64)((vclock - burst_v0) / 1000) - (i64)(gs_uptime() - burst_ms0);
    if (ahead > 300) {                        /* don't run far ahead of the sound */
        click_run();
        click_send(true);
        flush();
        gs_sleep((u64)(ahead - 150));
    }
}

/* ---- Sound: the IIgs's Ensoniq chip ----
 * A IIgs program reaches the chip (ensoniq.h) through the Sound GLU:
 *   49212 ($C03C)  control: bit 6 the chip's memory (else its registers),
 *                  bit 5 the address goes up by one after each byte,
 *                  bits 0-3 the volume
 *   49213 ($C03D)  data. Reading gives the byte fetched by the last read
 *                  (so the first read after setting the address is spare)
 *   49214, 49215   the address, low and high
 * We keep a copy of the chip, brought up to time (by the clock) before
 * it's read or written, so a program can see a voice stop. GS/Term makes
 * the sound from its own copy, sent as `doc;<id>;<op>;<data>`:
 *   w  registers written: 4 hex digits each, register then value
 *   s  the same, but only set (nothing starts): to bring GS/Term's copy
 *      up to date
 *   m<address>  memory bytes, 2 hex digits each
 *   v  the volume, 0 to 15
 * Registers go at the end of each statement; memory waits until a
 * register goes (it makes no sound alone), and goes first. GS/Term only
 * sees the console in front, so while ours isn't, nothing is sent; when
 * it comes back, the registers and the changed memory are sent again. */
static struct doc *doc;                       /* made when first used */
static u8 glu_ctrl = 15, glu_data;
static u16 glu_addr;
static u64 doc_ms;                            /* our copy's time */
static char doc_regs[320];                    /* registers written, not yet sent */
static int doc_regs_len;
static u8 doc_mem[128];                       /* memory written, from doc_mem_at */
static int doc_mem_len, doc_mem_at;
static bool in_front = true, doc_behind;
#define WAVES_AT 0xEC00                       /* our commands' waves, to the top (see WAVE) */
static u8 waves_made;                         /* which of them are in the chip's memory */      /* GS/Term's copy is out of date */
static u8 doc_pages[256];                     /* memory pages written while behind */

static bool doc_make(void)
{
    if (!doc) {
        doc = malloc(sizeof(*doc));
        if (!doc)
            return false;
        doc_reset(doc);
        doc_ms = gs_uptime();
    }
    return true;
}

static void doc_catch_up(void)                /* run our copy to now */
{
    u64 now = gs_uptime();
    if (doc_running(doc)) {
        u64 ms = now - doc_ms;
        if (ms > 60000)
            ms = 60000;
        for (u64 n = ms * doc_rate(doc) / 1000; n > 0 && doc_running(doc); n--)
            doc_step(doc);
    }
    doc_ms = now;
}

static void doc_code(const char *op, const char *data, int len)
{
    char head[64];
    int n = snprintf(head, sizeof(head), "\x1b]6464;doc;%lu;%s;", (unsigned long)next_sound_id(), op);
    emit(head, n);
    emit(data, len);
    emits("\x1b\\");
    code_sent(n + len + 2);
}

static const char hex_digits[] = "0123456789ABCDEF";

static int put_hex4(char *t, int r, int v)    /* register and value: 4 hex digits */
{
    t[0] = hex_digits[r >> 4 & 15];
    t[1] = hex_digits[r & 15];
    t[2] = hex_digits[v >> 4 & 15];
    t[3] = hex_digits[v & 15];
    return 4;
}

static void doc_send_mem(int at, const u8 *b, int n)
{
    const char *hex = hex_digits;
    char t[260], op[8];
    for (int i = 0; i < n; i++) {
        t[2 * i] = hex[b[i] >> 4];
        t[2 * i + 1] = hex[b[i] & 15];
    }
    snprintf(op, sizeof(op), "m%d", at);
    doc_code(op, t, 2 * n);
}

static void doc_flush(void)                   /* what's waiting, to GS/Term */
{
    if (doc_mem_len) {
        doc_send_mem(doc_mem_at, doc_mem, doc_mem_len);
        doc_mem_len = 0;
    }
    if (doc_regs_len) {
        doc_code("w", doc_regs, doc_regs_len);
        doc_regs_len = 0;
    }
}

static void doc_mem_write(int at, u8 v)
{
    doc->ram[at] = v;
    if (!in_front) {
        doc_pages[at >> 8] = 1;
        doc_behind = true;
        return;
    }
    if (doc_mem_len && (at != doc_mem_at + doc_mem_len || doc_mem_len == (int)sizeof(doc_mem))) {
        doc_send_mem(doc_mem_at, doc_mem, doc_mem_len);
        doc_mem_len = 0;
    }
    if (!doc_mem_len)
        doc_mem_at = at;
    doc_mem[doc_mem_len++] = v;
}

static void doc_reg_write(int r, u8 v)
{
    doc_catch_up();
    doc_write(doc, r, v, true);
    if (!in_front) {
        doc_behind = true;
        return;
    }
    if (doc_regs_len > (int)sizeof(doc_regs) - 4)
        doc_flush();
    doc_regs_len += put_hex4(doc_regs + doc_regs_len, r & 0xff, v);
}

static void doc_volume(void)
{
    if (!in_front) {
        doc_behind = true;
        return;
    }
    char v[4];
    doc_code("v", v, snprintf(v, sizeof(v), "%d", glu_ctrl & 15));
}

/* Our console came back to the front: GS/Term's copy again. */
static void doc_resend(void)
{
    doc_behind = false;
    doc_catch_up();
    for (int p = 0; p < 256; p++)
        if (doc_pages[p]) {
            doc_pages[p] = 0;
            doc_send_mem(p << 8, doc->ram + (p << 8), 128);
            doc_send_mem((p << 8) + 128, doc->ram + (p << 8) + 128, 128);
        }
    char t[320];
    int n = 0;
    for (int r = 0; r < 0xE2; r++) {
        if (r == 0xE0)
            continue;
        n += put_hex4(t + n, r, doc->reg[r]);
        if (n > (int)sizeof(t) - 5) {
            doc_code("s", t, n);
            n = 0;
        }
    }
    if (n)
        doc_code("s", t, n);
    doc_volume();
}

static void check_front(void)                 /* is our console in front? */
{
    int s = gs_console(GS_CONSOLE_STATUS, 0);
    if (s < 0)
        return;
    in_front = (s >> 8 & 0xff) == (s >> 16 & 0xff);
    if (in_front && doc_behind && doc)
        doc_resend();
}

static int glu_peek(int addr)
{
    if (!doc_make())
        return 0;
    switch (addr) {
    case 0xC03C: return glu_ctrl;             /* bit 7 clear: never busy */
    case 0xC03E: return glu_addr & 0xff;
    case 0xC03F: return glu_addr >> 8;
    }
    int v = glu_data;                         /* fetched by the last read */
    if (glu_ctrl & 0x40) {
        glu_data = doc->ram[glu_addr];
    } else {
        doc_catch_up();
        glu_data = doc_read(doc, glu_addr);
    }
    if (glu_ctrl & 0x20)
        glu_addr++;
    return v;
}

static void glu_poke(int addr, int v)
{
    if (!doc_make())
        return;
    switch (addr) {
    case 0xC03C:
        if ((v & 15) != (glu_ctrl & 15)) {
            glu_ctrl = (u8)(v & 0x7f);
            doc_volume();
        }
        glu_ctrl = (u8)(v & 0x7f);
        return;
    case 0xC03E: glu_addr = (u16)((glu_addr & 0xff00) | v); return;
    case 0xC03F: glu_addr = (u16)((glu_addr & 0xff) | v << 8); return;
    }
    if (glu_ctrl & 0x40) {
        if (glu_addr >= WAVES_AT)
            waves_made = 0;                   /* our waves written over: make them again when used */
        doc_mem_write(glu_addr, (u8)v);
    } else {
        doc_reg_write(glu_addr & 0xff, (u8)v);
    }
    if (glu_ctrl & 0x20)
        glu_addr++;
}

/* ---- Sound: our own commands, on the same chip ----
 *   WAVE v,"SINE"      voice v (1 to 32) plays SINE, SQUARE, SAW,
 *                      TRIANGLE or NOISE from the next NOTE on
 *   WAVE v,addr[,size] or a wave of your own in the chip's memory
 *                      (size 256 to 32768 bytes; addr a whole number
 *                      of sizes)
 *   VOLUME v,n         0 to 15, at once (12 to start with)
 *   NOTE v,pitch[,len] pitch a note name ("A4", "C#5", "Bb3", or "EB4")
 *                      or Hz; 0 stops the voice. len in hundredths of a
 *                      second; left out or 0, it plays on. The program
 *                      doesn't wait
 *   PAUSE n            waits n hundredths of a second
 * Voices 1 to 32 are the chip's 0 to 31, so POKE can change them too.
 * Our waves sit at the top of the chip's memory ($EC00 up), written when
 * first used: SINE, SQUARE, SAW and TRIANGLE 256 bytes each, NOISE 4 KB.
 * Notes are stopped on time by the statements, by PAUSE, and while
 * keys are waited for. */
enum { WAVE_SINE, WAVE_SQUARE, WAVE_SAW, WAVE_TRIANGLE, WAVE_NOISE };
static const char *const wave_names[] = { "SINE", "SQUARE", "SAW", "TRIANGLE", "NOISE" };
static struct {
    u8 page, size;                            /* table start (register $80) and size (256 << size) */
    bool noise, set;                          /* set: WAVE was used */
    u8 volume;                                /* 0 to 15 */
    u64 end;                                  /* ms the note stops, or 0 */
} voice[32];
static u64 notes_next;                        /* the first note's end, or 0 */

static void make_wave(int w)
{
    if (waves_made & 1 << w)
        return;
    waves_made |= (u8)(1 << w);
    if (w == WAVE_NOISE) {
        u32 r = 0x2545F491;
        for (int i = 0; i < 4096; i++) {
            r ^= r << 13;
            r ^= r >> 17;
            r ^= r << 5;
            doc_mem_write(0xF000 + i, (u8)(1 + r % 255));   /* never 0: that stops the voice */
        }
        return;
    }
    for (int i = 0; i < 256; i++) {
        int b;
        switch (w) {
        case WAVE_SINE:   b = 128 + (int)floor(127 * sin(i * 3.14159265358979 / 128) + 0.5); break;
        case WAVE_SQUARE: b = i < 128 ? 224 : 32; break;
        case WAVE_SAW:    b = 1 + i * 254 / 255; break;
        default:          b = i < 128 ? 1 + i * 2 : 255 - (i - 128) * 2; break;
        }
        doc_mem_write(WAVES_AT + w * 256 + i, (u8)b);
    }
}

static void set_wave(int o, int w)
{
    voice[o].noise = w == WAVE_NOISE;
    voice[o].page = (u8)(w == WAVE_NOISE ? 0xF0 : (WAVES_AT >> 8) + w);
    voice[o].size = w == WAVE_NOISE ? 4 : 0;
    voice[o].set = true;
}

static void voice_stop(int o)
{
    doc_catch_up();
    doc_reg_write(0xA0 + o, doc->reg[0xA0 + o] | 1);
    voice[o].end = 0;
}

static void voice_play(int o, double hz)      /* starts voice o at hz, until stopped */
{
    if (!voice[o].set)
        set_wave(o, WAVE_SINE);
    if (!voice[o].volume)
        voice[o].volume = 13;                 /* 12, plus 1 */
    if (voice[o].page >= WAVES_AT >> 8)
        make_wave(voice[o].noise ? WAVE_NOISE : voice[o].page - (WAVES_AT >> 8));
    /* The whole table goes round rate * f / 2^(17 + resolution) times a
     * second, whatever its size. NOISE goes 16 times slower, so it has
     * 256 bytes a cycle, as the other waves do. */
    doc_catch_up();
    double f = hz * 131072 / doc_rate(doc) / (voice[o].noise ? 16 : 1);
    int res = 0;
    while (res < 7 && f * 2 < 65535.5) {
        f *= 2;
        res++;
    }
    u32 fr = f > 65535 ? 65535 : (u32)(f + 0.5);
    if (!fr)
        fr = 1;
    doc_reg_write(0x80 + o, voice[o].page);
    doc_reg_write(0xC0 + o, (u8)(voice[o].size << 3 | res));
    doc_reg_write(0x40 + o, (u8)((voice[o].volume - 1) * 17));
    doc_reg_write(0x00 + o, (u8)fr);
    doc_reg_write(0x20 + o, (u8)(fr >> 8));
    doc_reg_write(0xA0 + o, 0);               /* free-run, from the start if it was stopped */
    voice[o].end = 0;
}

static void note_end(int o, u64 ms)           /* voice o stops at ms */
{
    voice[o].end = ms;
    if (!notes_next || ms < notes_next)
        notes_next = ms;
}

/* PLAY v,"tune": music letters, as in GW-BASIC and QBasic's PLAY:
 *   A to G   a note, then # or + (sharp) or - (flat), then its length
 *            (1 a whole note, 4 a quarter, up to 64), then dots (each
 *            adds half)
 *   N n      note n (1 to 84, C0 up; 0 a rest), as long as L says
 *   R n, P n a rest       L n  the length from now on (4 to start with)
 *   O n      the octave, 0 to 8 (4 to start with: O4 C is middle C,
 *            "C4" in NOTE)       > <  an octave up or down
 *   T n      quarter notes a minute, 32 to 255 (120 to start with)
 *   MN ML MS notes 7/8 of their length (normal), all of it (legato),
 *            or 3/4 (staccato).  MF and MB are allowed and do nothing.
 * Spaces don't count. The tune plays while the program goes on; a PLAY
 * on a voice still playing one waits its turn. Octave, length, tempo
 * and style carry on from one PLAY to the next on a voice. */
static struct tune {
    char *s;                                  /* the tunes waiting, joined */
    int len, pos, size;
    u8 octave, length, style, tempo_set;      /* style: eighths of a note that sound */
    int tempo;
    u64 next;                                 /* ms of the next note, or 0: none playing */
    bool legato_on;                           /* a legato note sounds, with no end */
} tunes[32];

static void tune_reset(struct tune *t)
{
    if (!t->tempo_set) {
        t->octave = 4;
        t->length = 4;
        t->style = 7;
        t->tempo = 120;
        t->tempo_set = 1;
    }
}

static void tune_drop(int o)                  /* stops voice o's tune */
{
    free(tunes[o].s);
    tunes[o].s = NULL;
    tunes[o].len = tunes[o].pos = tunes[o].size = 0;
    tunes[o].next = 0;
    tunes[o].legato_on = false;
}

static int tune_num(struct tune *t, int none)
{
    if (t->pos >= t->len || !is_digit(t->s[t->pos]))
        return none;
    int n = 0;
    while (t->pos < t->len && is_digit(t->s[t->pos]) && n < 100000)
        n = n * 10 + t->s[t->pos++] - '0';
    return n;
}

/* The next note or rest of a tune: 1, with *midi (-1 a rest) and *ms;
 * 0 at its end; -1 if it's wrong. Changes t's octave and the like. */
static int tune_step(struct tune *t, int *midi, double *ms)
{
    static const int semis[7] = { 9, 11, 0, 2, 4, 5, 7 };
    for (;;) {
        while (t->pos < t->len && t->s[t->pos] == ' ')
            t->pos++;
        if (t->pos >= t->len)
            return 0;
        int c = upper((u8)t->s[t->pos++]), n, len = t->length;
        switch (c) {
        case 'A': case 'B': case 'C': case 'D': case 'E': case 'F': case 'G':
            n = semis[c - 'A'];
            while (t->pos < t->len && (t->s[t->pos] == '#' || t->s[t->pos] == '+' || t->s[t->pos] == '-'))
                n += t->s[t->pos++] == '-' ? -1 : 1;
            *midi = 12 * (t->octave + 1) + n;
            len = tune_num(t, t->length);
            break;
        case 'N':
            n = tune_num(t, -1);
            if (n < 0 || n > 84)
                return -1;
            *midi = n ? n + 11 : -1;
            break;
        case 'R': case 'P':
            *midi = -1;
            len = tune_num(t, t->length);
            break;
        case 'O':
            n = tune_num(t, -1);
            if (n < 0 || n > 8)
                return -1;
            t->octave = (u8)n;
            continue;
        case '>': if (t->octave < 8) t->octave++; continue;
        case '<': if (t->octave > 0) t->octave--; continue;
        case 'L':
            n = tune_num(t, -1);
            if (n < 1 || n > 64)
                return -1;
            t->length = (u8)n;
            continue;
        case 'T':
            n = tune_num(t, -1);
            if (n < 32 || n > 255)
                return -1;
            t->tempo = n;
            continue;
        case 'M':
            c = t->pos < t->len ? upper((u8)t->s[t->pos++]) : 0;
            if (c == 'N' || c == 'L' || c == 'S')
                t->style = c == 'N' ? 7 : c == 'L' ? 8 : 6;
            else if (c != 'F' && c != 'B')
                return -1;
            continue;
        default:
            return -1;
        }
        if (len < 1 || len > 64)
            return -1;
        *ms = 240000.0 / ((double)len * t->tempo);
        while (t->pos < t->len && t->s[t->pos] == '.') {
            t->pos++;
            *ms *= 1.5;
        }
        return 1;
    }
}

/* Plays the tunes' notes that are due. */
static void tunes_due(u64 now)
{
    for (int o = 0; o < 32; o++) {
        struct tune *t = &tunes[o];
        if (!t->s)
            continue;
        if (now > t->next + 1000)
            t->next = now;                    /* far behind (the console was away): catch up */
        while (t->s && t->next <= now) {
            int midi;
            double ms;
            int r = tune_step(t, &midi, &ms);
            if (r <= 0) {                     /* its end (it was checked by PLAY) */
                if (t->legato_on)
                    voice_stop(o);
                tune_drop(o);
                break;
            }
            u64 at = t->next;
            t->next = at + (u64)(ms + 0.5);
            if (midi < 0) {
                if (t->legato_on)
                    voice_stop(o);
                t->legato_on = false;
                continue;
            }
            voice_play(o, 440 * pow(2, (midi - 69) / 12.0));
            t->legato_on = t->style == 8;
            if (!t->legato_on)
                note_end(o, at + (u64)(ms * t->style / 8 + 0.5));
        }
        if (t->s && (!notes_next || t->next < notes_next))
            notes_next = t->next;
    }
}

static void sound_quiet(void)                 /* Ctrl-C: the tunes and timed notes stop */
{
    for (int o = 0; o < 32; o++)
        if (tunes[o].s || voice[o].end) {
            tune_drop(o);
            voice_stop(o);
        }
    notes_next = 0;
    if (doc)
        doc_flush();
}

static void notes_due(void)                   /* stops the notes whose time is up, and plays tunes */
{
    if (!notes_next)
        return;
    u64 now = gs_uptime();
    if (now < notes_next)
        return;
    notes_next = 0;
    for (int o = 0; o < 32; o++) {
        if (voice[o].end && voice[o].end <= now)
            voice_stop(o);
        if (voice[o].end && (!notes_next || voice[o].end < notes_next))
            notes_next = voice[o].end;
    }
    tunes_due(now);
    doc_flush();
    flush();
}


static void statement_time(void)              /* after each statement */
{
    static u8 n;
    if (notes_next && !(++n & 7))
        notes_due();
    if (doc_regs_len)
        doc_flush();
    vclock += 1000;
    if (clicking && vclock - last_click > 100000)
        sound_end();
}

/* The bell (Ctrl-G): 1,000 Hz for 0.1 s, as an Apple II's. */
static void bell(void)
{
    sound_end();
    u64 v = vclock;
    vclock = last_click + 200000;             /* a burst of its own */
    for (int i = 0; i < 200; i++) {
        speaker_click();
        vclock += 300;                        /* 500 µs between clicks, with the 200 */
    }
    sound_end();
    vclock = v > vclock ? v : vclock;
    emits("\a");
}

/* Tells GS/Term which page the next dots go on. Sent only when it
 * changes. */
static void aim(int page)
{
    if (page != sent_aim)
        picture_code("draw;%d", page, 0, 0, 0, 0);
    sent_aim = page;
}

/* Super Hi-Res bytes off to off + n, to GS/Term: a line (160) a code. */
static void shr_send(int off, int n)
{
    static const char hex[] = "0123456789ABCDEF";
    while (n > 0) {
        int k = n < 160 ? n : 160;
        char code[360];
        int len = snprintf(code, sizeof(code), "\x1b]6464;shr;%d;", off);
        for (int i = 0; i < k; i++) {
            code[len++] = hex[shr[off + i] >> 4];
            code[len++] = hex[shr[off + i] & 15];
        }
        code[len++] = '\x1b';
        code[len++] = '\\';
        emit(code, len);
        code_sent(len);
        off += k;
        n -= k;
    }
}

static void shr_load(int off, const u8 *data, usize n)   /* off from $E1/2000 */
{
    if (off < 0 || off >= (int)sizeof(shr))
        return;
    if (n > sizeof(shr) - (usize)off)
        n = sizeof(shr) - (usize)off;
    memcpy(shr + off, data, n);
    shr_send(off, (int)n);
}

/* One SHPLOT dot, in 320 or 640 dots. No code sent. */
static void shr_dot(int x, int y)
{
    if (shr640) {
        u8 *b = &shr[y * 160 + x / 4];
        int s = 6 - 2 * (x & 3);
        *b = (u8)((*b & ~(3 << s)) | (shr_colour & 3) << s);
    } else {
        u8 *b = &shr[y * 160 + x / 2];
        *b = x & 1 ? (u8)((*b & 0xf0) | shr_colour) : (u8)((*b & 0x0f) | shr_colour << 4);
    }
}

static int shown_page(void)                   /* -1 for text */
{
    if (shr_on)
        return 6;
    if (!graphics)
        return -1;
    if (lores_shown)
        return double_shown ? 3 : 0;
    if (double_shown)
        return 4;
    return page2_shown && !store80 ? 2 : 1;
}

static bool aux_bank(void) { return store80 && page2_shown; }   /* PEEK and POKE reach aux */

static int dgr_dot(int x, int y) { return x & 1 ? lores[y][x / 2] : aux_lores[y][x / 2]; }

/* Double Hi-Res: 80 bytes a row, aux and main in turn, 7 dots each.
 * Colour N lights dot d of its 4 when bit (d + 1) % 4 of N is set:
 * magenta (1) is the 4th dot and dark blue (2) the 1st, as on an Apple
 * IIe, so the colours are Lo-Res's. */
static int hires_row_start(int y) { return y % 8 * 0x400 + y / 8 % 8 * 0x80 + y / 64 * 0x28; }
static int hires_byte(int page, int y, int bx);
static void hires_decode_row(const u8 *bytes, u8 *out);

static void dhgr_row(int y, u8 *b)            /* the row's 80 bytes */
{
    for (int i = 0; i < 40; i++) {
        b[2 * i] = aux_hires[hires_row_start(y) + i];
        b[2 * i + 1] = (u8)hires_byte(0, y, i);
    }
}

static bool row_lit(const u8 *b, int d) { return b[d / 7] >> (d % 7) & 1; }

static void row_set(u8 *b, int d, bool lit)
{
    if (lit)
        b[d / 7] |= (u8)(1 << (d % 7));
    else
        b[d / 7] &= (u8)~(1 << (d % 7));
}

static int row_colour(const u8 *b, int x)     /* colour x of 140 */
{
    int n = 0;
    for (int i = 0; i < 4; i++)
        if (row_lit(b, 4 * x + i))
            n |= 1 << ((i + 1) & 3);
    return n;
}

static void row_paint(u8 *b, int x, int colour)
{
    for (int i = 0; i < 4; i++)
        row_set(b, 4 * x + i, colour >> ((i + 1) & 3) & 1);
}

/* Writes a row back. Main bytes are Hi-Res page 1's: only the dots of
 * the bytes that changed are worked out again. */
static void dhgr_put_row(int y, const u8 *b)
{
    u8 main_bytes[40], dots[HIRES_W];
    bool changed = false;
    for (int i = 0; i < 40; i++) {
        aux_hires[hires_row_start(y) + i] = b[2 * i] & 0x7f;
        main_bytes[i] = (u8)hires_byte(0, y, i);
        if ((main_bytes[i] & 0x7f) != (b[2 * i + 1] & 0x7f)) {
            main_bytes[i] = (main_bytes[i] & 0x80) | (b[2 * i + 1] & 0x7f);
            changed = true;
        }
    }
    if (!changed)
        return;
    hires_decode_row(main_bytes, dots);
    for (int i = 0; i < 40; i++)
        if (main_bytes[i] != hires_byte(0, y, i))
            memcpy(&hires[0][y][i * 7], &dots[i * 7], 7);
    stale |= 1 << 1;                          /* GS/Term's Hi-Res page 1 */
}

static int dhgr_colour(int x, int y)
{
    u8 b[80];
    dhgr_row(y, b);
    return row_colour(b, x);
}

static void dhgr_clear(int colour)            /* also Hi-Res page 1, as on a IIe */
{
    u8 b[80] = { 0 };
    for (int x = 0; x < DHIRES_W; x++)
        row_paint(b, x, colour);
    for (int y = 0; y < HIRES_H; y++)
        dhgr_put_row(y, b);
    if (!colour)
        memset(hires[0], 0, sizeof(hires[0]));   /* as HGR leaves it */
    aim(4);
    picture_code("clear;%d", colour, 0, 0, 0, 0);
    stale = (u8)((stale | 1 << 1) & ~(1 << 4));
}

static void send_picture(int page);

static void send_mode(void)
{
    int p = shown_page();
    if (p >= 0 && stale >> p & 1)
        send_picture(p);
    if (p == 0 || p == 3)
        picture_code(p ? "mode;dgr;%d" : "mode;gr;%d", mixed, 0, 0, 0, 0);
    else if (p == 4)
        picture_code(mono ? "mode;dhgrbw;%d" : "mode;dhgr;%d", mixed, 0, 0, 0, 0);
    else if (p == 6)
        picture_code(shr640 ? "mode;shr640;%d" : "mode;shr320;%d", mixed, 0, 0, 0, 0);
    else if (p > 0)
        picture_code("mode;hgr%d;%d", p, mixed, 0, 0, 0);
    else
        picture_code("mode;text;0", 0, 0, 0, 0, 0);
}

static void hires_clear(int colour)           /* the page HPLOT draws on */
{
    if (double_shown) {
        dhgr_clear(mono ? (colour ? 15 : 0) : colour);
        return;
    }
    colour &= 7;
    memset(hires[hires_page - 1], colour, sizeof(hires[0]));
    aim(hires_page);
    picture_code("clear;%d", colour, 0, 0, 0, 0);
    if (hires_page == 1)
        stale |= 1 << 4;                      /* Double Hi-Res's main half */
}

/* One HPLOT dot, on the picture showing: Hi-Res, or Double Hi-Res in
 * colour (x up to 139) or black and white (up to 559). No code sent. */
static void hires_dot(int x, int y)
{
    if (double_shown) {
        u8 b[80];
        dhgr_row(y, b);
        if (mono)
            row_set(b, x, hires_colour != 0);
        else
            row_paint(b, x, hires_colour);
        dhgr_put_row(y, b);
    } else {
        hires[hires_page - 1][y][x] = (u8)(hires_colour & 7);
        if (hires_page == 1)
            stale |= 1 << 4;
    }
}

static int hplot_width(void) { return double_shown ? (mono ? 4 * DHIRES_W : DHIRES_W) : HIRES_W; }
static int hplot_aim(void) { return double_shown ? (mono ? 5 : 4) : hires_page; }
static int hplot_colour(void) { return double_shown ? (mono ? hires_colour != 0 : hires_colour) : hires_colour & 7; }

static void hplot(int x, int y)
{
    hires_dot(x, y);
    aim(hplot_aim());
    picture_code("plot;%d;%d;%d", x, y, hplot_colour(), 0, 0);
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
        hires_dot(x, y);
        if (x == x1 && y == y1)
            break;
        int e2 = 2 * err;
        if (e2 > -dy) err -= dy, x += sx;
        if (e2 < dx) err += dx, y += sy;
    }
    aim(hplot_aim());
    picture_code("line;%d;%d;%d;%d;%d", hires_x, hires_y, x1, y1, hplot_colour());
    hires_x = x1;
    hires_y = y1;
}

static void shplot(int x, int y)
{
    shr_dot(x, y);
    aim(shr640 ? 7 : 6);
    picture_code("plot;%d;%d;%d", x, y, shr_colour, 0, 0);
    shr_x = x;
    shr_y = y;
}

static void shplot_to(int x1, int y1)         /* as hplot_to */
{
    int x = shr_x, y = shr_y;
    int dx = x1 > x ? x1 - x : x - x1, sx = x < x1 ? 1 : -1;
    int dy = y1 > y ? y1 - y : y - y1, sy = y < y1 ? 1 : -1;
    int err = dx - dy;
    for (;;) {
        shr_dot(x, y);
        if (x == x1 && y == y1)
            break;
        int e2 = 2 * err;
        if (e2 > -dy) err -= dy, x += sx;
        if (e2 < dx) err += dx, y += sy;
    }
    aim(shr640 ? 7 : 6);
    picture_code("line;%d;%d;%d;%d;%d", shr_x, shr_y, x1, y1, shr_colour);
    shr_x = x1;
    shr_y = y1;
}


/* PLOT, HLIN and VLIN: one Lo-Res or Double Lo-Res dot, no code sent. */
static void lores_dot(int x, int y)
{
    if (!double_shown) {
        lores[y][x] = (u8)lores_colour;
        stale |= 1 << 3;
    } else if (x & 1) {
        lores[y][x / 2] = (u8)lores_colour;
        stale |= 1 << 0;
    } else {
        aux_lores[y][x / 2] = (u8)lores_colour;
    }
}

/* ---- Picture memory, laid out as on an Apple II ----
 * Lo-Res is at $400 to $7FF (two dots a byte; the text shares it on an
 * Apple II, but we don't keep text there), and the Hi-Res pages are at
 * $2000 and $4000 (7 dots a byte, and the top bit picks the colours).
 * PEEK, POKE, BSAVE and BLOAD use it, so real Apple II pictures load.
 *
 * We keep a colour for every dot, as jsbasic does, so bytes are worked
 * out from the dots and back. A Hi-Res dot shows only where an Apple II
 * would light it: green and orange on odd columns, violet and blue on
 * even ones. Going back, two lit dots side by side are white, a lone dot
 * takes the colour of its column, and a dark dot between two dots of
 * the same colour takes that colour too, so a colour fill stays solid.
 * Bytes always come back as they went in.
 *
 * The double modes, as on an Apple IIe, use aux memory as well: $400 to
 * $7FF and $2000 to $3FFF in aux, reached when 80STORE is on (49153;
 * DGR and DHGR turn it on) and page 2 picked (-16299). Aux Lo-Res keeps
 * each colour turned one bit right, as a IIe shows it. */

/* Main memory that isn't a picture, kept as plain bytes, so a program
 * can POKE, PEEK, BLOAD and BSAVE anything there (a shape table, say).
 * Nothing else reads it, except the shape table's address and settings
 * (see "Shape tables"). SCALE= starts at 1. */
static u8 ram[0x10000] = { [0xE7] = 1 };

static int ror4(int c) { return (c >> 1 | c << 3) & 15; }
static int rol4(int c) { return (c << 1 | c >> 3) & 15; }

static bool lores_spot(int off, int *row, int *col_)   /* off from $400; false for a gap */
{
    int t = off % 0x80;
    if (t >= 0x78)
        return false;                         /* the 8 unused bytes in each 128 */
    *row = t / 0x28 * 8 + off / 0x80;
    *col_ = t % 0x28;
    return true;
}

static bool hires_spot(int off, int *y, int *bx)        /* off from the page's start */
{
    int r = off % 0x400, t = r % 0x80;
    if (t >= 0x78)
        return false;
    *y = t / 0x28 * 64 + r / 0x80 * 8 + off / 0x400;
    *bx = t % 0x28;
    return true;
}

static bool hires_lit(int c, int x)
{
    return c == 3 || c == 7 || ((c == 1 || c == 5) && (x & 1)) || ((c == 2 || c == 6) && !(x & 1));
}

static int hires_byte(int page, int y, int bx)          /* page 0 or 1 */
{
    int v = 0, high = 0;
    for (int i = 0; i < 7; i++) {
        int x = bx * 7 + i, c = hires[page][y][x];
        if (hires_lit(c, x))
            v |= 1 << i;
        if (c >= 4)
            high++;
        else if (c)
            high--;
    }
    return high > 0 ? v | 0x80 : v;
}

static void hires_decode_row(const u8 *bytes, u8 *out)  /* 40 bytes into 280 dots */
{
    bool lit[HIRES_W + 2];                    /* lit[x + 1]: dot x is on */
    lit[0] = lit[HIRES_W + 1] = false;
    for (int x = 0; x < HIRES_W; x++)
        lit[x + 1] = bytes[x / 7] >> (x % 7) & 1;
    for (int x = 0; x < HIRES_W; x++) {
        bool high = bytes[x / 7] & 0x80;
        if (!lit[x + 1])
            out[x] = high ? 4 : 0;
        else if (lit[x] || lit[x + 2])
            out[x] = high ? 7 : 3;
        else
            out[x] = (x & 1) ? (high ? 5 : 1) : (high ? 6 : 2);
    }
    for (int x = 1; x < HIRES_W - 1; x++)     /* a fill keeps its byte's top bit */
        if (!lit[x + 1] && lit[x] && lit[x + 2] && out[x - 1] == out[x + 1] &&
            out[x - 1] != 3 && out[x - 1] != 7 && (out[x - 1] >= 4) == (out[x] >= 4))
            out[x] = out[x - 1];
}

/* The byte at addr, or -1 if it isn't picture memory. aux: aux memory. */
static int memory_peek(int addr, bool aux)
{
    int r, c;
    if (addr >= 0x400 && addr < 0x800) {
        if (!lores_spot(addr - 0x400, &r, &c))
            return 0;
        if (aux)
            return ror4(aux_lores[2 * r][c]) | ror4(aux_lores[2 * r + 1][c]) << 4;
        return lores[2 * r][c] | lores[2 * r + 1][c] << 4;
    }
    if (aux && addr >= 0x2000 && addr < 0x4000)
        return aux_hires[addr - 0x2000];
    if (addr >= 0x2000 && addr < 0x6000)
        return hires_spot((addr - 0x2000) & 0x1fff, &r, &c) ? hires_byte(addr >= 0x4000, r, c) : 0;
    return -1;
}

static int picture_dot(int page, int x, int y)
{
    switch (page) {
    case 0: return lores[y][x];
    case 1: case 2: return hires[page - 1][y][x];
    case 3: return dgr_dot(x, y);
    default: return dhgr_colour(x, y);
    }
}

/* Sends a whole picture again (a page, as for aim). One code per run of
 * dots of one colour. */
static void send_picture(int page)
{
    static const int width[] = { LORES_W, HIRES_W, HIRES_W, 2 * LORES_W, DHIRES_W };
    aim(page);
    picture_code("clear;0", 0, 0, 0, 0, 0);
    if (page == 6) {                          /* the lines with dots, then the colours */
        for (int y = 0; y < 200; y++)
            for (int i = 0; i < 160; i++)
                if (shr[y * 160 + i]) {
                    shr_send(y * 160, 160);
                    break;
                }
        shr_send(SHR_SCB, (int)sizeof(shr) - SHR_SCB);
        stale &= (u8)~(1 << 6);
        return;
    }
    int w = width[page], h = page == 0 || page == 3 ? LORES_H : HIRES_H;
    int dots[HIRES_W];
    for (int y = 0; y < h; y++) {
        if (page == 4) {
            u8 b[80];
            dhgr_row(y, b);
            for (int x = 0; x < w; x++)
                dots[x] = row_colour(b, x);
        } else {
            for (int x = 0; x < w; x++)
                dots[x] = picture_dot(page, x, y);
        }
        for (int x = 0; x < w; x++) {
            int c = dots[x], end = x;
            if (c == 0 || ((page == 1 || page == 2) && c == 4))
                continue;                     /* black */
            while (end + 1 < w && dots[end + 1] == c)
                end++;
            if (end == x)
                picture_code("plot;%d;%d;%d", x, y, c, 0, 0);
            else
                picture_code("line;%d;%d;%d;%d;%d", x, y, end, y, c);
            x = end;
        }
    }
    stale &= (u8)~(1 << page);
}

static void show_stale(void)                  /* the picture showing, if it's out of date */
{
    int p = shown_page();
    if (p >= 0 && stale >> p & 1)
        send_picture(p);
}

/* Double Hi-Res colours x0 to x1 of row y, to GS/Term, if it shows. */
static void send_dhgr_span(int y, int d0, int d1)        /* dots of 560 */
{
    if (shown_page() != 4) {
        stale |= 1 << 4;
        return;
    }
    u8 b[80];
    dhgr_row(y, b);
    aim(4);
    for (int x = d0 / 4; x <= d1 / 4; x++)
        picture_code("plot;%d;%d;%d", x, y, row_colour(b, x), 0, 0);
}

/* POKE into picture memory: false if addr isn't picture memory. */
static bool memory_poke(int addr, int v, bool aux)
{
    int r, c;
    if (addr >= 0x400 && addr < 0x800) {
        if (!lores_spot(addr - 0x400, &r, &c))
            return true;
        if (aux) {
            aux_lores[2 * r][c] = (u8)rol4(v & 15);
            aux_lores[2 * r + 1][c] = (u8)rol4(v >> 4);
        } else {
            lores[2 * r][c] = (u8)(v & 15);
            lores[2 * r + 1][c] = (u8)(v >> 4);
        }
        int x = aux ? 2 * c : 2 * c + 1;      /* in Double Lo-Res */
        if (shown_page() == 3) {
            aim(3);
            picture_code("plot;%d;%d;%d", x, 2 * r, dgr_dot(x, 2 * r), 0, 0);
            picture_code("plot;%d;%d;%d", x, 2 * r + 1, dgr_dot(x, 2 * r + 1), 0, 0);
            if (!aux)
                stale |= 1 << 0;
        } else if (!aux) {
            aim(0);
            picture_code("plot;%d;%d;%d", c, 2 * r, v & 15, 0, 0);
            picture_code("plot;%d;%d;%d", c, 2 * r + 1, v >> 4, 0, 0);
            stale |= 1 << 3;
        } else {
            stale |= 1 << 3;
        }
        return true;
    }
    if (aux && addr >= 0x2000 && addr < 0x4000) {
        aux_hires[addr - 0x2000] = (u8)(v & 0x7f);
        if (hires_spot(addr - 0x2000, &r, &c))
            send_dhgr_span(r, c * 14, c * 14 + 6);
        return true;
    }
    if (addr >= 0x2000 && addr < 0x6000) {
        int page = addr >= 0x4000;
        if (hires_spot((addr - 0x2000) & 0x1fff, &r, &c)) {
            u8 bytes[40], dots[HIRES_W];
            for (int i = 0; i < 40; i++)
                bytes[i] = (u8)hires_byte(page, r, i);
            bytes[c] = (u8)v;
            hires_decode_row(bytes, dots);
            bool dhgr = page == 0 && shown_page() == 4;
            for (int x = 0; x < HIRES_W; x++) {
                if (dots[x] != hires[page][r][x]) {
                    hires[page][r][x] = dots[x];
                    if (dhgr)
                        continue;
                    aim(page + 1);
                    picture_code("plot;%d;%d;%d", x, r, dots[x], 0, 0);
                }
            }
            if (dhgr) {
                send_dhgr_span(r, c * 14 + 7, c * 14 + 13);
                stale |= 1 << 1;
            } else if (page == 0) {
                stale |= 1 << 4;
            }
        }
        return true;
    }
    return false;
}

/* BLOAD: bytes into memory (aux: aux memory). Only picture memory keeps
 * them. */
static void memory_load(int addr, const u8 *data, usize n, bool aux)
{
    static u8 image[2][0x2000];               /* the Hi-Res pages as bytes */
    bool lo = false, hi[2] = { false, false };
    for (usize i = 0; i < n && addr + (long)i < 0x10000; i++) {
        int a = addr + (int)i, r, c;
        if (a >= 0x400 && a < 0x800) {
            if (lores_spot(a - 0x400, &r, &c)) {
                u8 (*pic)[LORES_W] = aux ? aux_lores : lores;
                pic[2 * r][c] = (u8)(aux ? rol4(data[i] & 15) : data[i] & 15);
                pic[2 * r + 1][c] = (u8)(aux ? rol4(data[i] >> 4) : data[i] >> 4);
                lo = true;
            }
        } else if (aux && a >= 0x2000 && a < 0x4000) {
            aux_hires[a - 0x2000] = data[i] & 0x7f;
            stale |= 1 << 4;
        } else if (a >= 0x2000 && a < 0x6000) {
            int page = a >= 0x4000;
            if (!hi[page]) {                  /* first, the page as it is now */
                memset(image[page], 0, sizeof(image[page]));
                for (int off = 0; off < 0x2000; off++)
                    if (hires_spot(off, &r, &c))
                        image[page][off] = (u8)hires_byte(page, r, c);
                hi[page] = true;
            }
            image[page][(a - 0x2000) & 0x1fff] = data[i];
        } else if (!aux) {
            ram[a] = data[i];
        }
    }
    for (int page = 0; page < 2; page++) {
        if (!hi[page])
            continue;
        for (int y = 0; y < HIRES_H; y++)
            hires_decode_row(image[page] + hires_row_start(y), hires[page][y]);
        if (page == 0)
            stale |= 1 << 4;
        if (!aux)
            send_picture(page + 1);
    }
    if (lo) {
        stale |= 1 << 3;
        if (!aux)
            send_picture(0);
    }
    show_stale();
}

/* ---- Shape tables ----
 * As in Applesoft: the table's address is at $E8 and $E9, SCALE= at
 * $E7, ROT= at $F9, and $EA counts the dots DRAW or XDRAW found lit.
 * The table is a count, a spare byte, then 2 bytes per shape: where it
 * starts, from the table's start. Each shape byte holds up to 3 moves
 * (bits 0-2, 3-5, 6-7): bits 0-1 the way (up, right, down, left), bit 2
 * plot first. A 0 byte ends the shape; moves left over that are all 0
 * are skipped. Each move is made SCALE times (0 is 256).
 *
 * ROT= turns the shape in 64ths of a circle. Quarter turns (0, 16, 32,
 * 48) are exact. In between, each step goes along and sometimes to the
 * side, by the angle's cosine and sine; at small scales they look like
 * the nearest quarter turn, as on an Apple II, but the dots may not
 * match a real one exactly.
 *
 * Dots go on the Hi-Res page HPLOT draws on, by changing its bytes as
 * Applesoft does: DRAW sets the dot's bit and the byte's top bit to the
 * HCOLOR; XDRAW flips them, so a second XDRAW takes the shape away.
 * Moves past the edge wrap to the other side. */

static int memory_read(int a)                 /* main memory, any kind */
{
    a &= 0xffff;
    int m = memory_peek(a, false);
    return m < 0 ? ram[a] : m;
}

static bool shape_dot(int x, int y, bool flip) /* true if it was lit */
{
    int addr = 0x2000 * hires_page + hires_row_start(y) + x / 7;
    int old = memory_peek(addr, false), bit = 1 << x % 7, c = hires_colour & 7;
    int v = (hires_lit(c, x) ? bit : 0) | (c >= 4 ? 0x80 : 0);
    int now = flip ? old ^ v : (old & ~(bit | 0x80)) | v;
    if (now != old)
        memory_poke(addr, now, false);
    return old & bit;
}

static void draw_shape(int n, bool flip)
{
    static const int dx[] = { 0, 1, 0, -1 }, dy[] = { -1, 0, 1, 0 };
    int table = ram[0xE8] | ram[0xE9] << 8;
    if (n < 1 || n > memory_read(table)) {
        fail(E_ILLEGAL_QUANTITY);
        return;
    }
    int at = table + (memory_read(table + 2 * n) | memory_read(table + 2 * n + 1) << 8);
    int rot = ram[0xF9] & 63, turn = rot >> 4, scale = ram[0xE7] ? ram[0xE7] : 256;
    double angle = (rot & 15) * 3.14159265358979 / 32;
    int along = (int)(256 * cos(angle) + 0.5), side = (int)(256 * sin(angle) + 0.5);
    int x = hires_x, y = hires_y, acc1 = 128, acc2 = 128, hits = 0;
    for (int left = 0x10000; left > 0; left--, at++) {   /* a shape with no end stops */
        int b = memory_read(at);
        if (!b)
            break;
        int moves = b >> 6 ? 3 : b >> 3 ? 2 : 1;
        for (int i = 0; i < moves; i++) {
            int m = b >> 3 * i & 7, d = (m + turn) & 3, s = (d + 1) & 3;
            for (int k = 0; k < scale; k++) {
                if (m & 4)
                    hits += shape_dot(x, y, flip);
                if ((acc1 += along) >= 256)
                    acc1 -= 256, x += dx[d], y += dy[d];
                if ((acc2 += side) >= 256)
                    acc2 -= 256, x += dx[s], y += dy[s];
                x = (x + HIRES_W) % HIRES_W;
                y = (y + HIRES_H) % HIRES_H;
            }
        }
    }
    hires_x = x;
    hires_y = y;
    ram[0xEA] = (u8)hits;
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
    if (mode == 40)
        mousetext = false;                    /* 40 columns has no 80-column codes */
    if (mode)
        snprintf(b, sizeof(b), "\x1b]6464;text;%d;24\x1b\\", mode);
    else
        snprintf(b, sizeof(b), "\x1b]6464;text;0;0\x1b\\");
    emits(b);
    /* 40 and 80 columns are always 24 rows: GS/Term draws them in its
     * own box, whatever size Full is (22 rows at 2560 x 1440). */
    scr_cols = mode ? mode : term_cols;
    scr_rows = mode ? 24 : term_rows;
    text_window();
    home();
}

static void put_char(int c)
{
    c &= 0x7f;                                /* an Apple II has 7-bit letters */
    if (dos_on) {
        dos_char(c);
        return;
    }
    if (c == 4) {                             /* Ctrl-D: a ProDOS command follows */
        dos_on = true;
        dos_len = 0;
        return;
    }
    if (io_mode == 'w') {
        file_put(c == 13 ? '\n' : c);
        if (!(monico & MON_O))
            return;
    } else if (out_slot == 4) {
        clock_char(c);
        return;
    }
    if (c >= 32 && c != 127) {
        char ch = (char)c;
        emit(&ch, 1);
        sh_put(row, col, c);
        if (++col >= win_left + win_width)
            screen_new_line();
        if (speed < 255) {
            flush();
            gs_sleep((u64)((256 - speed) * (256 - speed) / 600));
        }
        return;
    }
    switch (c) {
    case 13: screen_new_line(); break;
    case 10: line_feed(); break;
    case 7: bell(); break;
    case 8:
        if (col > win_left) {
            col--;
            goto_cursor();
        }
        break;
    case 17:                               /* Ctrl-Q: leave 80 columns, as on the Apple IIe */
        if (text_mode == 80)
            set_text_mode(40);
        break;
    /* The Apple IIe's 80-column codes, as jsbasic: on in 80 columns and Full. */
    case 14: if (text_mode != 40) set_style(255); break;     /* Ctrl-N: normal */
    case 15: if (text_mode != 40) set_style(63); break;      /* Ctrl-O: inverse */
    case 24: if (text_mode != 40) mousetext = false; break;  /* Ctrl-X */
    case 27: if (text_mode != 40) mousetext = true; break;   /* Esc: MouseText (we draw letters) */
    case 25:                               /* Ctrl-Y: cursor to the window's top left */
        if (text_mode != 40) {
            row = win_top;
            col = win_left;
            goto_cursor();
        }
        break;
    case 26:                               /* Ctrl-Z: clear the cursor's line */
        if (text_mode != 40) {
            int c0 = col;
            col = win_left;
            goto_cursor();
            clear_eol();
            col = c0;
            goto_cursor();
        }
        break;
    }
}

static void put_str(const char *s, int n)
{
    for (int i = 0; i < n; i++)
        put_char((u8)s[i]);
}

static void put_text(const char *s) { put_str(s, (int)strlen(s)); }

static int out_col(void) { return io_mode == 'w' ? fcol : col - win_left; }

static void start_line(void)                 /* a new line, unless we're at the start of one */
{
    if (out_slot == 4 && io_mode != 'w')
        return;
    if (out_col() != 0)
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
    sh_put(row, col, ' ');
    goto_cursor();
}

/* Leaving: the whole screen scrolls again, GS/Term goes back to its own
 * size, and the shell carries on below what we printed. */
static void leave(void)
{
    emits("\x1b[0m");
    if (graphics || shr_on) {
        graphics = shr_on = false;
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

static void flush_all(void);

__attribute__((noreturn)) static void quit_now(int code)
{
    io_mode = out_slot = 0;
    flush_all();                              /* files a program left open */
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
    if (doc)
        check_front();                        /* the sound chip may need sending again */
    notes_due();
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
        notes_due();
        sound_end();
        doc_flush();
        show_cursor(true);                    /* before flush, so it is sent now */
        flush();
        u64 t = GS_FOREVER, now = notes_next ? gs_uptime() : 0;
        if (notes_next)
            t = notes_next > now ? notes_next - now : 1;
        int k = gs_get_key(t);
        if (k)                                /* 0: a note is due */
            take_key(k);
        if (doc)
            check_front();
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
    /* ours: the double modes and Super Hi-Res (docs/basic-spec.md), and ProDOS's BYE and CATALOG */ \
    X(DGR, "DGR") X(DHGR, "DHGR") X(DHGRBW, "DHGRBW") X(SHGR, "SHGR") X(SHCOLOR, "SHCOLOR=") \
    X(SHPLOT, "SHPLOT") X(PALETTE, "PALETTE") X(BYE, "BYE") X(CATALOG, "CATALOG") \
    /* ours: sound (Stage 7, part 4) */ \
    X(WAVE, "WAVE") X(NOTE, "NOTE") X(VOLUME, "VOLUME") X(PAUSE, "PAUSE") X(PLAY, "PLAY")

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
        int addr = to_int(x, -65535, 0xffffff);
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
    case K_SCRN: {                            /* a Lo-Res (or Double Lo-Res) dot's colour */
        int sx = to_int(x, 0, (double_shown ? 2 * LORES_W : LORES_W) - 1);
        if (failed || !expect(','))
            break;
        int sy = int_expr(0, LORES_H - 1);
        if (!failed)
            r.n = double_shown ? dgr_dot(sx, sy) : lores[sy][sx];
        break;
    }
    case K_HSCRN: {                           /* a Hi-Res dot's colour, on the page HPLOT draws on */
        int sx = to_int(x, 0, hplot_width() - 1);
        if (failed || !expect(','))
            break;
        int sy = int_expr(0, HIRES_H - 1);
        if (failed)
            break;
        if (!double_shown) {
            r.n = hires[hires_page - 1][sy][sx];
        } else {
            u8 b[80];
            dhgr_row(sy, b);
            r.n = mono ? (row_lit(b, sx) ? 15 : 0) : row_colour(b, sx);
        }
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
 * -16300 page 1, -16299 page 2, -16298 Lo-Res, -16297 Hi-Res, and the
 * Apple IIe's -16290 double on, -16289 double off. With 80STORE on,
 * page 1 and 2 pick main or aux memory, not the page shown. */
static bool soft_switch(int addr)
{
    switch (addr) {
    case 0xC030: speaker_click(); return true;   /* the speaker: no picture change */
    case 0xC050: graphics = true; break;
    case 0xC051: graphics = false; break;
    case 0xC052: mixed = false; break;
    case 0xC053: mixed = true; break;
    case 0xC054: page2_shown = false; break;
    case 0xC055: page2_shown = true; break;
    case 0xC056: lores_shown = true; break;
    case 0xC057: lores_shown = false; break;
    case 0xC05E: double_shown = true; break;
    case 0xC05F: double_shown = false; break;
    default: return false;
    }
    send_mode();
    return true;
}

/* Addresses past 64 KB, as a IIgs counts them: bank * 65536 + address.
 * Bank $E1's $2000 to $9FFF is Super Hi-Res. Banks $00 and $E0 are main
 * memory, and $01 and $E1 aux; we keep only their pictures. */
static int big_peek(long addr)
{
    int bank = (int)(addr >> 16), off = (int)(addr & 0xffff);
    if (bank == 0xe1 && off >= 0x2000 && off < 0xa000)
        return shr[off - 0x2000];
    if (bank == 0 || bank == 0xe0 || bank == 1 || bank == 0xe1) {
        int m = memory_peek(off, bank & 1);
        return m >= 0 ? m : bank & 1 ? 0 : ram[off];
    }
    return 0;
}

static void big_poke(long addr, int v)
{
    int bank = (int)(addr >> 16), off = (int)(addr & 0xffff);
    if (bank == 0xe1 && off >= 0x2000 && off < 0xa000) {
        u8 b = (u8)v;
        shr_load(off - 0x2000, &b, 1);
    } else if (bank == 0 || bank == 0xe0 || bank == 1 || bank == 0xe1) {
        if (!memory_poke(off, v, bank & 1) && !(bank & 1))
            ram[off] = (u8)v;
    }
}

static int peek(int addr)
{
    if (addr > 0xffff)
        return big_peek(addr);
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
    case 0xC01E: return mousetext ? 128 : 0;  /* MouseText asked for */
    case 0xC01F: return text_mode != 40 ? 128 : 0;   /* 80 columns (or Full) */
    case 0xC018: return store80 ? 128 : 0;
    case 0xC021: return mono ? 128 : 0;       /* the IIgs's colour or black and white */
    case 0xC029: return shr_on ? 0xc1 : 0x01; /* the IIgs's NEWVIDEO: bit 7 Super Hi-Res */
    case 0xC03C: case 0xC03D: case 0xC03E: case 0xC03F: return glu_peek(addr);   /* sound */
    case 0xC000:                              /* the keyboard: bit 7 set if a key waits */
        poll_keys();
        return keys_waiting() ? keyq[kq_head] | 0x80 : last_key;
    case 0xC010:                              /* clear the keyboard strobe */
        poll_keys();
        if (keys_waiting())
            pop_key();
        return last_key;
    default: {
        int m = memory_peek(addr, aux_bank());
        return m < 0 ? ram[addr] : m;
    }
    }
}

static void poke(int addr, int v)
{
    if (addr > 0xffff) {
        big_poke(addr, v);
        return;
    }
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
    case 0xC000: store80 = false; send_mode(); break;   /* 80STORE off (49152) */
    case 0xC001: store80 = true; send_mode(); break;    /* on (49153) */
    case 0xC021: mono = v & 0x80; send_mode(); break;   /* 49185: the IIgs's black and white */
    case 0xC03C: case 0xC03D: case 0xC03E: case 0xC03F: glu_poke(addr, v); break;   /* sound */
    case 0xC029:                              /* 49193: bit 7 shows Super Hi-Res */
        shr_on = v & 0x80;
        if (shr_on)
            graphics = true;
        send_mode();
        text_window();
        break;
    default:                                  /* pictures, or plain memory */
        if (!memory_poke(addr, v, aux_bank()))
            ram[addr] = (u8)v;
        break;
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
        sh_scroll(win_top, win_bottom);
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
        mixed = lores_shown = page2_shown = double_shown = shr_on = false;
        send_mode();
        break;
    case 0xF3F2: hires_clear(0); break;       /* CALL -3086: clear Hi-Res to black */
    case 0xF3F6: hires_clear(hires_colour); break;   /* CALL -3082: to the HCOLOR */
    case 0xFF3A: case 0xFBE4: bell(); break;   /* the bell */
    default: fail(E_NOT_SUPPORTED); break;
    }
}

static int address_expr(void)                 /* up to $FFFFFF, as a IIgs counts */
{
    int a = int_expr(-65535, 0xffffff);
    return a < 0 ? a + 65536 : a;
}

/* SHGR or SHGR 640: Super Hi-Res, cleared, with 4 text lines. Every
 * line uses palette 0, set to the IIgs's usual colours for the mode. */
static int dos_error(int err);
static int read_whole(const char *path, char **out, usize *out_len);

/* SHLOAD name: ours reads a file, where Applesoft read a tape. The
 * table goes just under HIMEM ($9600, as in ProDOS BASIC), and $E8 and
 * $E9 point at it. */
static void do_shload(void)
{
    val v = expr();
    if (failed)
        return;
    if (!v.is_str) {
        fail(E_TYPE_MISMATCH);
        return;
    }
    char name[256];
    memcpy(name, v.s, (usize)v.len);
    name[v.len] = 0;
    char *data;
    usize n;
    int err = read_whole(name, &data, &n);
    if (err < 0) {
        fail(dos_error(err));
        return;
    }
    if (n > 0x9600 - 0x6000) {               /* above Hi-Res page 2 */
        free(data);
        fail(E_OUT_OF_MEMORY);
        return;
    }
    int at = 0x9600 - (int)n;
    memcpy(ram + at, data, n);
    free(data);
    ram[0xE8] = (u8)at;
    ram[0xE9] = (u8)(at >> 8);
}

static void do_shgr(void)
{
    static const u16 colours[2][16] = {
        { 0x000, 0x777, 0x841, 0x72c, 0x00f, 0x080, 0xf70, 0xd00,
          0xfa9, 0xff0, 0x0e0, 0x4df, 0xdaf, 0x78f, 0xccc, 0xfff },
        { 0x000, 0x00f, 0xff0, 0xfff, 0x000, 0xd00, 0x0e0, 0xfff,
          0x000, 0x00f, 0xff0, 0xfff, 0x000, 0xd00, 0x0e0, 0xfff },
    };
    int w = 320;
    if (!at_end()) {
        w = int_expr(0, 640);
        if (failed)
            return;
        if (w != 320 && w != 640) {
            fail(E_ILLEGAL_QUANTITY);
            return;
        }
    }
    shr640 = w == 640;
    if (shr640)
        shr_colour &= 3;
    memset(shr, 0, SHR_DOTS);
    memset(shr + SHR_SCB, shr640 ? 0x80 : 0, 200);
    for (int i = 0; i < 16; i++) {
        shr[SHR_PALETTES + 2 * i] = (u8)(colours[shr640][i] & 0xff);
        shr[SHR_PALETTES + 2 * i + 1] = (u8)(colours[shr640][i] >> 8);
    }
    aim(6);
    picture_code("clear;0", 0, 0, 0, 0, 0);
    shr_send(SHR_SCB, (int)sizeof(shr) - SHR_SCB);
    stale &= (u8)~(1 << 6);
    graphics = shr_on = mixed = true;
    send_mode();
    text_window();
    row = scr_rows - 1;
    col = 0;
    goto_cursor();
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
            int at = out_col(), next = at + 16 - at % 16;
            if (next >= win_width && io_mode != 'w')
                new_line();
            else
                for (int i = at; i < next; i++)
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
                for (int i = out_col() + 1; i < n; i++)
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

/* Where INPUT and GET read from: the keyboard, a file after READ, or
 * the clock after IN#4. */
enum { FROM_KEYS, FROM_FILE, FROM_CLOCK };
static int file_line(char *buf, int max);
static int file_get(void);
static char clock_buf[48];

static int input_from(void) { return io_mode == 'r' ? FROM_FILE : in_slot == 4 ? FROM_CLOCK : FROM_KEYS; }

/* A line for INPUT, after its prompt: -1 for Ctrl-C, -2 at a file's end.
 * A file's lines aren't shown, and there's no prompt (MON I shows both). */
static int get_line(char *buf, int max, const char *prompt, int plen)
{
    int from = input_from();
    if (from == FROM_FILE) {
        int n = file_line(buf, max);
        if (n >= 0 && (monico & MON_I)) {
            put_str(prompt, plen);
            put_str(buf, n);
            new_line();
        }
        return n;
    }
    put_str(prompt, plen);
    if (from == FROM_CLOCK) {
        strlcpy(buf, clock_buf, (usize)max);
        clock_buf[0] = '\0';
        return (int)strlen(buf);
    }
    return read_line(buf, max);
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
    bool typed = input_from() == FROM_KEYS;   /* a typed colon ends an item; a file's doesn't */
again:
    ip = first_var;
    char buf[256];
    int n = get_line(buf, 240, prompt, plen);
    if (n < 0) {
        ip = stmt_start;
        fail(n == -2 ? E_END_OF_DATA : E_BREAK);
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
            if ((n = get_line(buf, 240, "??", 2)) < 0) {
                ip = stmt_start;
                fail(n == -2 ? E_END_OF_DATA : E_BREAK);
                return;
            }
            p = buf;
            left = n;
        }
        char item[256];
        int len = take_item(&p, &left, item, &more, typed);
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
    int k, from = input_from();
    if (from == FROM_FILE) {
        if ((k = file_get()) < 0) {
            fail(E_END_OF_DATA);
            return;
        }
    } else if (from == FROM_CLOCK) {
        k = clock_buf[0] ? clock_buf[0] : 13;
        if (k != 13)
            memmove(clock_buf, clock_buf + 1, strlen(clock_buf));
    } else {
        k = wait_key();
        show_cursor(false);
        if (k < 0) {
            ip = stmt_start;
            fail(E_BREAK);
            return;
        }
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
                fail(E_TYPE_MISMATCH);        /* as jsbasic; a real Apple II says SYNTAX */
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
    double x = num_expr().n;
    if (failed)
        return;
    if (x < 0 || x >= 256) {                  /* as jsbasic: -0.1 is too small, not 0 */
        fail(E_ILLEGAL_QUANTITY);
        return;
    }
    int n = (int)x;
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

static void close_all(void);

static void run_from_start(void)
{
    close_all();                              /* as ProDOS's RUN */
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

/* PR#: 0 40 columns, 3 80 columns, 100 Full (ours), 4 the clock, as
 * jsbasic's ThunderClock. PR#0 after the clock just stops it. */
static void pr_slot(int slot)
{
    if (slot == 4) {
        out_slot = 4;
        return;
    }
    if (slot == 0 && out_slot == 4) {
        out_slot = 0;
        return;
    }
    if (slot == 0 || slot == 3 || slot == 100)
        out_slot = 0;
    if (slot == 0 && text_mode != 40)
        set_text_mode(40);
    else if (slot == 3)
        set_text_mode(80);
    else if (slot == 100)
        set_text_mode(0);
}

static void do_pr(void)
{
    int slot = int_expr(0, 255);
    if (!failed)
        pr_slot(slot);
}

static void do_pause(void)
{
    int n = int_expr(0, 360000);
    if (failed)
        return;
    sound_end();
    doc_flush();
    vclock += (u64)n * 10000;
    u64 end = gs_uptime() + (u64)n * 10;
    for (;;) {
        poll_keys();                          /* sends what's waiting, and stops notes due */
        if (break_pending) {
            break_pending = false;
            sound_quiet();
            ip = stmt_start;
            fail(E_BREAK);
            return;
        }
        u64 now = gs_uptime();
        if (now >= end)
            return;
        u64 t = end - now;
        if (notes_next && notes_next > now && notes_next - now < t)
            t = notes_next - now;
        int k = gs_get_key(t);                /* a key ends the wait early, to be seen */
        if (k)
            take_key(k);
    }
}

/* WAVE, VOLUME, NOTE and PAUSE: see "Sound: our own commands". */
static int voice_expr(void)                   /* 1 to 32, as the chip's 0 to 31 */
{
    int v = int_expr(1, 32);
    return failed || !doc_make() ? -1 : v - 1;
}

static void do_wave(void)
{
    int o = voice_expr();
    if (o < 0 || !expect(','))
        return;
    val w = expr();
    if (failed)
        return;
    if (w.is_str) {
        for (int i = 0; i < 5; i++)
            if (w.len == (int)strlen(wave_names[i]) && !memcmp(w.s, wave_names[i], (usize)w.len)) {
                set_wave(o, i);
                return;
            }
        fail(E_ILLEGAL_QUANTITY);
        return;
    }
    int addr = to_int(w.n, 0, 65535), size = 256;
    if (!failed && *ip == ',') {
        ip++;
        size = int_expr(256, 32768);
    }
    int n = 0;
    while (256 << n < size)
        n++;
    if (failed || 256 << n != size || addr % size) {
        fail(E_ILLEGAL_QUANTITY);
        return;
    }
    voice[o].noise = false;
    voice[o].page = (u8)(addr >> 8);
    voice[o].size = (u8)n;
    voice[o].set = true;
}

static void do_volume(void)
{
    int o = voice_expr();
    if (o < 0 || !expect(','))
        return;
    int n = int_expr(0, 15);
    if (failed)
        return;
    voice[o].volume = (u8)(n + 1);            /* 0 means never set */
    doc_reg_write(0x40 + o, (u8)(n * 17));
}

/* A note name as Hz: a letter, then # or + (sharp) or B, b or - (flat),
 * then the octave (4 if left out: "A" is 440 Hz). 0 if it isn't one. */
static double note_hz(const char *s, int len)
{
    static const int semis[7] = { 9, 11, 0, 2, 4, 5, 7 };   /* A to G, from C */
    int i = 0;
    if (len < 1)
        return 0;
    int c = upper((u8)s[i++]);
    if (c < 'A' || c > 'G')
        return 0;
    int semi = semis[c - 'A'];
    for (; i < len && (s[i] == '#' || s[i] == '+' || s[i] == 'B' || s[i] == 'b' || s[i] == '-'); i++)
        semi += s[i] == '#' || s[i] == '+' ? 1 : -1;
    int octave = 4;
    if (i < len && is_digit(s[i]))
        octave = s[i++] - '0';
    if (i != len)
        return 0;
    return 440 * pow(2, (12 * (octave + 1) + semi - 69) / 12.0);
}

static void do_note(void)
{
    int o = voice_expr();
    if (o < 0 || !expect(','))
        return;
    val p = expr();
    if (failed)
        return;
    double hz = p.is_str ? note_hz(p.s, p.len) : p.n;
    if (p.is_str && hz == 0)
        fail(E_ILLEGAL_QUANTITY);
    if (!p.is_str && (hz != hz || hz < 0 || hz > 100000))
        fail(E_ILLEGAL_QUANTITY);
    int len = 0;
    if (!failed && *ip == ',') {
        ip++;
        len = int_expr(0, 360000);
    }
    if (failed)
        return;
    if (hz == 0) {
        tune_drop(o);
        voice_stop(o);
        return;
    }
    voice_play(o, hz);
    if (len)
        note_end(o, gs_uptime() + (u64)len * 10);
}

static void do_play(void)
{
    int o = voice_expr();
    if (o < 0 || !expect(','))
        return;
    val p = expr();
    if (failed)
        return;
    if (!p.is_str) {
        fail(E_TYPE_MISMATCH);
        return;
    }
    struct tune *t = &tunes[o];
    tune_reset(t);
    struct tune check = *t;                   /* tried first, so a mistake is found here */
    check.s = (char *)p.s;
    check.len = p.len;
    check.pos = 0;
    int midi, r;
    double ms;
    while ((r = tune_step(&check, &midi, &ms)) > 0)
        ;
    if (r < 0) {
        fail(E_ILLEGAL_QUANTITY);
        return;
    }
    if (t->len + p.len + 1 > t->size) {       /* joined to what's waiting */
        if (t->pos > 0) {
            memmove(t->s, t->s + t->pos, (usize)(t->len - t->pos));
            t->len -= t->pos;
            t->pos = 0;
        }
        if (t->len + p.len + 1 > 65536) {
            fail(E_OUT_OF_MEMORY);
            return;
        }
        int size = t->len + p.len + 256;
        char *s = realloc(t->s, (usize)size);
        if (!s) {
            fail(E_OUT_OF_MEMORY);
            return;
        }
        t->s = s;
        t->size = size;
    }
    bool idle = !t->next;
    memcpy(t->s + t->len, p.s, (usize)p.len);
    t->len += p.len;
    t->s[t->len++] = ' ';                     /* so "C" "4" don't join into C4 */
    if (idle) {
        t->next = gs_uptime();
        tunes_due(t->next);                   /* its first note now */
    }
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
        sound_end();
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
        if (graphics || shr_on) {
            graphics = shr_on = false;
            send_mode();
        }
        row = scr_rows - 1;
        col = 0;
        text_window();
        break;
    case K_GR:                                /* Lo-Res, cleared, with 4 text lines */
    case K_DGR:                               /* Double Lo-Res, the same */
        graphics = true;
        mixed = true;
        lores_shown = true;
        shr_on = false;
        double_shown = store80 = t == K_DGR;
        page2_shown = false;
        memset(lores, 0, sizeof(lores));
        if (double_shown)
            memset(aux_lores, 0, sizeof(aux_lores));
        stale = (u8)((stale | (double_shown ? 1 : 8)) & ~(double_shown ? 8 : 1));
        send_mode();
        aim(double_shown ? 3 : 0);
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
        int x = int_expr(0, (double_shown ? 2 * LORES_W : LORES_W) - 1);
        if (failed || !expect(','))
            return;
        int y = int_expr(0, LORES_H - 1);
        if (failed)
            return;
        lores_dot(x, y);
        aim(double_shown ? 3 : 0);
        picture_code("plot;%d;%d;%d", x, y, lores_colour, 0, 0);
        break;
    }
    case K_HLIN:                              /* HLIN x1, x2 AT y */
    case K_VLIN: {                            /* VLIN y1, y2 AT x */
        bool h = t == K_HLIN;
        int w = double_shown ? 2 * LORES_W : LORES_W;
        int a = int_expr(0, (h ? w : LORES_H) - 1);
        if (failed || !expect(','))
            return;
        int b = int_expr(0, (h ? w : LORES_H) - 1);
        if (failed || !expect(K_AT))
            return;
        int at = int_expr(0, (h ? LORES_H : w) - 1);
        if (failed)
            return;
        for (int i = a < b ? a : b; i <= (a < b ? b : a); i++) {
            if (h)
                lores_dot(i, at);
            else
                lores_dot(at, i);
        }
        aim(double_shown ? 3 : 0);
        if (h)
            picture_code("line;%d;%d;%d;%d;%d", a, at, b, at, lores_colour);
        else
            picture_code("line;%d;%d;%d;%d;%d", at, a, at, b, lores_colour);
        break;
    }
    case K_HGR:                               /* Hi-Res page 1, cleared, with 4 text lines */
    case K_HGR2:                              /* page 2, cleared, full */
        graphics = true;
        lores_shown = shr_on = false;
        double_shown = store80 = false;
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
    case K_DHGR:                              /* Double Hi-Res, cleared, with 4 text lines: colour */
    case K_DHGRBW:                            /* black and white (POKE 49185,128) */
        graphics = true;
        lores_shown = page2_shown = shr_on = false;
        double_shown = store80 = mixed = true;
        mono = t == K_DHGRBW;
        hires_page = 1;
        dhgr_clear(0);
        send_mode();
        text_window();
        row = scr_rows - 1;
        col = 0;
        goto_cursor();
        break;
    case K_HCOLOR: {
        int n = int_expr(0, double_shown ? 15 : 7);
        if (!failed)
            hires_colour = n;
        break;
    }
    case K_HPLOT: {                           /* HPLOT x,y [TO x,y ...] or HPLOT TO x,y ... */
        bool to = *ip == K_TO;
        if (to)
            ip++;
        for (;;) {
            int x = int_expr(0, hplot_width() - 1);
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
    case K_DRAW:                              /* DRAW n [AT x,y], XDRAW n [AT x,y] */
    case K_XDRAW: {
        int n = int_expr(0, 255);
        if (failed)
            return;
        if (*ip == K_AT) {
            ip++;
            int x = int_expr(0, HIRES_W - 1);
            if (failed || !expect(','))
                return;
            int y = int_expr(0, HIRES_H - 1);
            if (failed)
                return;
            hires_x = x;
            hires_y = y;
        }
        draw_shape(n, t == K_XDRAW);
        break;
    }
    case K_ROT:
    case K_SCALE: {
        int n = int_expr(0, 255);
        if (!failed)
            ram[t == K_ROT ? 0xF9 : 0xE7] = (u8)n;
        break;
    }
    case K_SHLOAD: do_shload(); break;
    case K_SHGR: do_shgr(); break;
    case K_SHCOLOR: {
        int n = int_expr(0, shr640 ? 3 : 15);
        if (!failed)
            shr_colour = n;
        break;
    }
    case K_SHPLOT: {                          /* SHPLOT x,y [TO x,y ...] or SHPLOT TO x,y ... */
        bool to = *ip == K_TO;
        if (to)
            ip++;
        for (;;) {
            int x = int_expr(0, (shr640 ? 640 : 320) - 1);
            if (failed || !expect(','))
                return;
            int y = int_expr(0, 199);
            if (failed)
                return;
            if (to)
                shplot_to(x, y);
            else
                shplot(x, y);
            if (*ip != K_TO)
                break;
            ip++;
            to = true;
        }
        break;
    }
    case K_PALETTE: {                         /* PALETTE n, red, green, blue: palette 0's colour n */
        int v[4];
        for (int i = 0; i < 4; i++) {
            if (i && !expect(','))
                return;
            v[i] = int_expr(0, 15);
            if (failed)
                return;
        }
        u8 c[2] = { (u8)(v[2] << 4 | v[3]), (u8)v[1] };
        shr_load(SHR_PALETTES + 2 * v[0], c, 2);
        break;
    }
    case K_TRACE: trace = true; break;
    case K_NOTRACE: trace = false; break;
    case K_PR: do_pr(); break;
    case K_IN: {                              /* IN#4: the clock; anything else, the keyboard */
        int slot = int_expr(0, 255);
        if (!failed)
            in_slot = slot == 4 ? 4 : 0;
        break;
    }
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
    case K_WAVE: do_wave(); break;
    case K_NOTE: do_note(); break;
    case K_VOLUME: do_volume(); break;
    case K_PAUSE: do_pause(); break;
    case K_PLAY: do_play(); break;
    case K_BYE: quit_now(0); break;
    case K_CATALOG: do_catalog(NULL); break;
    default:
        /* Tape and machine code. */
        if (t == K_STORE || t == K_RECALL || t == K_AMP || t == K_LOAD || t == K_SAVE)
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
    io_mode = out_slot = in_slot = 0;         /* errors go to the screen, as with ProDOS */
    dos_on = false;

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
        bell();
        const char *q = file_error(code) ? "" : "?";
        const char *e = file_error(code) ? "" : " ERROR";
        if (in_program) {
            can_cont = false;
            error_stopped = true;
            snprintf(b, sizeof(b), "%s%s%s IN %d", q, error_text(code), e, stmt_num);
        } else {
            snprintf(b, sizeof(b), "%s%s%s", q, error_text(code), e);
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
            sound_quiet();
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
        statement_time();
        if (!failed && running && !jumped && !at_end())
            fail(E_SYNTAX);
        if (failed)
            handle_error();
    }
    running = false;
    sound_end();
    doc_flush();
    io_mode = out_slot = in_slot = 0;         /* back at the ] prompt: the screen and keyboard */
    flush_all();                              /* files the program wrote, even if not closed */
    if (failed)
        handle_error();
    flush();
}

/* ---- Files, as in ProDOS BASIC ----
 * Typed at the ] prompt, or printed after Ctrl-D (PRINT CHR$(4);"OPEN F").
 *   Programs are text files (.bas, type TXT): LOAD, SAVE, RUN name,
 *   CHAIN name (keeps the variables) and -name.
 *   Data files are text too: OPEN name[,Ln], APPEND, READ name[,Rn][,Bn],
 *   WRITE name[,Rn][,Bn], POSITION name,Rn, FLUSH and CLOSE. As in
 *   jsbasic, an open file is kept whole in memory; it's written back by
 *   CLOSE, FLUSH, RUN, BYE, or when the program ends.
 *   Pictures: BSAVE name,Aaddr,Llength and BLOAD name[,Aaddr], as Apple
 *   II memory (see "Picture memory").
 *   And CATALOG, PREFIX, CREATE, DELETE, RENAME, LOCK, UNLOCK, MON,
 *   NOMON, PR# and IN#.
 * Errors are ProDOS's (PATH NOT FOUND and so on), and ONERR catches them. */

enum { P_NONE, P_LOAD, P_RUN, P_CHAIN };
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

static bool same_name(const char *a, const char *b)   /* ignoring case */
{
    while (*a && upper((u8)*a) == upper((u8)*b))
        a++, b++;
    return upper((u8)*a) == upper((u8)*b);
}

/* A GS/OS error as the ProDOS one. */
static int dos_error(int err)
{
    switch (err) {
    case GS_ERR_NOT_FOUND: case GS_ERR_NOT_FOLDER: case GS_ERR_BAD_VOLUME: return E_PATH_NOT_FOUND;
    case GS_ERR_EXISTS: return E_DUPLICATE;
    case GS_ERR_NO_SPACE: case GS_ERR_TOO_BIG: return E_DISK_FULL;
    case GS_ERR_FOLDER_FULL: return E_DIR_FULL;
    case GS_ERR_LOCKED: case GS_ERR_DENIED: case GS_ERR_NOT_EMPTY: return E_FILE_LOCKED;
    case GS_ERR_BUSY: return E_FILE_BUSY;
    case GS_ERR_BAD_NAME: return E_SYNTAX;
    case GS_ERR_IS_FOLDER: return E_FILE_TYPE;
    case GS_ERR_NO_MEMORY: return E_NO_BUFFERS;
    default: return E_IO;
    }
}

/* A whole file into memory, with a 0 after it. */
static int read_whole(const char *path, char **out, usize *out_len)
{
    struct gs_file_info info;
    int err = gs_info(path, &info);
    if (err < 0)
        return err;
    if (info.flags & GS_FLAG_FOLDER)
        return GS_ERR_IS_FOLDER;
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return fd;
    usize size = 0, room = 16384;
    char *text = malloc(room);
    for (;;) {
        if (!text) {
            gs_close(fd);
            return GS_ERR_NO_MEMORY;
        }
        i64 got = gs_read(fd, text + size, room - size - 1);
        if (got < 0) {
            free(text);
            gs_close(fd);
            return (int)got;
        }
        if (got == 0)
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
    *out = text;
    *out_len = size;
    return GS_OK;
}

/* A whole file from memory. A new file gets the type given. */
static int write_whole(const char *path, const void *data, usize len, const char *type)
{
    struct gs_file_info info;
    bool is_new = gs_info(path, &info) == GS_ERR_NOT_FOUND;
    int fd = gs_open(path, GS_OPEN_WRITE, is_new ? type : NULL);
    if (fd < 0)
        return fd;
    int err = GS_OK;
    usize done = 0;
    while (done < len) {
        i64 put = gs_write(fd, (const char *)data + done, len - done);
        if (put <= 0) {
            err = put < 0 ? (int)put : GS_ERR_IO;
            break;
        }
        done += (usize)put;
    }
    int closed = gs_close(fd);
    return err == GS_OK && closed < 0 ? closed : err;
}

/* The file a program name means: as given, or with .bas added. */
static void program_file(const char *name, char *path, usize size)
{
    struct gs_file_info info;
    strlcpy(path, name, size);
    if (!has_dot(name) && gs_info(path, &info) == GS_ERR_NOT_FOUND) {
        strlcat(path, ".bas", size);
        if (gs_info(path, &info) != GS_OK)
            strlcpy(path, name, size);
    }
}

/* LOAD, RUN and CHAIN: CHAIN keeps the variables. */
static bool load_file(const char *name, bool chain)
{
    char path[256];
    program_file(name, path, sizeof(path));
    char *text;
    usize size;
    int err = read_whole(path, &text, &size);
    if (err < 0) {
        say("CAN'T LOAD", name, err);
        return false;
    }

    if (chain) {
        for (int i = 0; i < nlines; i++)
            free_line(&lines[i]);
        nlines = 0;
        for (int i = 0; i < NSLOTS; i++)
            fns[i].body = NULL;               /* they pointed into the old program */
        sp = 0;
        onerr_line = -1;
        can_resume = can_cont = false;
    } else {
        clear_program();
    }
    int file_line_num = 0, last_num = -1;
    bool ok = true;
    for (char *p = text; *p && ok;) {
        char *end = p;
        while (*end && *end != '\n')
            end++;
        char *next = *end ? end + 1 : end;
        *end = '\0';
        if (end > p && end[-1] == '\r')
            end[-1] = '\0';
        file_line_num++;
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
        snprintf(b, sizeof(b), "CAN'T LOAD %s: LINE %d OF THE FILE ISN'T A BASIC LINE", name, file_line_num);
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
    strlcpy(path, name, sizeof(path));
    if (!has_dot(path))
        strlcat(path, ".bas", sizeof(path));
    usize size = 1;
    for (int i = 0; i < nlines; i++)
        size += strlen(lines[i].text) + 8;
    char *text = malloc(size), *o = text;
    if (!text) {
        fail(E_NO_BUFFERS);
        return;
    }
    for (int i = 0; i < nlines; i++)
        o += snprintf(o, size - (usize)(o - text), "%d %s\n", lines[i].num, lines[i].text);
    int err = write_whole(path, text, (usize)(o - text), "TXT");
    free(text);
    if (err < 0)
        fail(dos_error(err));
    else
        strlcpy(program_path, path, sizeof(program_path));
}

/* ---- Data files ---- */

#define MAX_FILES 8                           /* as ProDOS */

struct dfile {
    bool open, dirty, locked;
    char name[256];                           /* as the program gave it */
    char *data;
    usize len, room, pos;
    int reclen;                               /* 1, or the record length from OPEN name,Ln */
};

static struct dfile dfiles[MAX_FILES];
static struct dfile *io_file;                 /* the one READ or WRITE picked */

static struct dfile *find_file(const char *name)
{
    for (int i = 0; i < MAX_FILES; i++)
        if (dfiles[i].open && same_name(dfiles[i].name, name))
            return &dfiles[i];
    return NULL;
}

static bool flush_file(struct dfile *f)
{
    if (!f->dirty)
        return true;
    int err = write_whole(f->name, f->data ? f->data : "", f->len, "TXT");
    if (err < 0) {
        fail(dos_error(err));
        return false;
    }
    f->dirty = false;
    return true;
}

static void forget_file(struct dfile *f)
{
    if (io_file == f) {
        io_file = NULL;
        io_mode = 0;
    }
    free(f->data);
    memset(f, 0, sizeof(*f));
}

static void close_file(struct dfile *f)
{
    flush_file(f);
    forget_file(f);                           /* even if it couldn't be written */
}

static void flush_all(void)
{
    for (int i = 0; i < MAX_FILES; i++)
        if (dfiles[i].open)
            flush_file(&dfiles[i]);
}

static void close_all(void)
{
    for (int i = 0; i < MAX_FILES; i++)
        if (dfiles[i].open)
            close_file(&dfiles[i]);
}

/* OPEN: a new file is made at once, empty, as ProDOS does. Opening one
 * that's open already starts it again. */
static struct dfile *open_file(const char *name, int reclen)
{
    struct dfile *f = find_file(name);
    if (f)
        close_file(f);
    if (failed)
        return NULL;
    for (f = dfiles; f < dfiles + MAX_FILES && f->open; f++)
        ;
    if (f == dfiles + MAX_FILES) {
        fail(E_NO_BUFFERS);
        return NULL;
    }
    struct gs_file_info info;
    int err = gs_info(name, &info);
    char *data = NULL;
    usize len = 0;
    if (err == GS_ERR_NOT_FOUND)
        err = write_whole(name, "", 0, "TXT");
    else if (err == GS_OK)
        err = read_whole(name, &data, &len);
    if (err < 0) {
        fail(dos_error(err));
        return NULL;
    }
    f->open = true;
    f->locked = gs_info(name, &info) == GS_OK && (info.flags & GS_FLAG_LOCKED);
    strlcpy(f->name, name, sizeof(f->name));
    f->data = data;
    f->len = len;
    f->room = data ? len + 1 : 0;
    f->reclen = reclen > 0 ? reclen : 1;
    return f;
}

static void file_put(int c)
{
    struct dfile *f = io_file;
    if (f->pos + 1 >= f->room) {
        usize room = f->room ? f->room : 4096;
        while (room <= f->pos + 1)
            room *= 2;
        char *more = f->data ? realloc(f->data, room) : malloc(room);
        if (!more) {
            io_mode = 0;
            fail(E_NO_BUFFERS);
            return;
        }
        f->data = more;
        f->room = room;
    }
    while (f->len < f->pos)
        f->data[f->len++] = 0;                /* a record past the end: fill the gap */
    f->data[f->pos++] = (char)c;
    if (f->pos > f->len)
        f->len = f->pos;
    f->dirty = true;
    fcol = c == '\n' ? 0 : fcol + 1;
}

/* One line of the file: -2 at its end. A line ends with Return, a new
 * line, both, or a 0 (the gap after a record). */
static int file_line(char *buf, int max)
{
    struct dfile *f = io_file;
    if (f->pos >= f->len)
        return -2;
    int n = 0;
    while (f->pos < f->len) {
        char c = f->data[f->pos++];
        if (c == '\r') {
            if (f->pos < f->len && f->data[f->pos] == '\n')
                f->pos++;
            break;
        }
        if (c == '\n' || c == 0)
            break;
        if (n < max - 1)
            buf[n++] = c;
    }
    buf[n] = '\0';
    return n;
}

static int file_get(void)                     /* for GET: -1 at the end */
{
    struct dfile *f = io_file;
    if (f->pos >= f->len)
        return -1;
    int c = (u8)f->data[f->pos++];
    if (c == '\r' && f->pos < f->len && f->data[f->pos] == '\n')
        f->pos++;
    return c == '\n' ? 13 : c;
}

/* ---- The clock (PR#4 and IN#4), as jsbasic's ThunderClock ----
 * A letter printed to it picks the form; INPUT then reads the time. */

static void clock_char(int c)
{
    static const char *const days[] = { "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" };
    static const char *const months[] = { "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                          "JUL", "AUG", "SEP", "OCT", "NOV", "DEC" };
    u64 now = gs_time();
    struct date_time d;
    date_from_seconds(now, &d);
    int day = (int)((now / 86400 + 4) % 7);   /* 1 Jan 1970 was a Thursday */
    int h12 = d.hour % 12 ? d.hour % 12 : 12;
    switch (c) {
    case ' ':                                 /* 12/06 16;32;55.000 */
        snprintf(clock_buf, sizeof(clock_buf), "%02d/%02d %02d;%02d;%02d.000",
                 d.month, d.day, d.hour, d.minute, d.second);
        break;
    case '#':                                 /* month, weekday, date, hour, minute, second */
        snprintf(clock_buf, sizeof(clock_buf), "%d,%d,%d,%d,%d,%d",
                 d.month, day, d.day, d.hour, d.minute, d.second);
        break;
    case '&': case '<':                       /* SUN DEC  6 16:32:55 */
        snprintf(clock_buf, sizeof(clock_buf), "%s %s %2d %2d:%02d:%02d",
                 days[day], months[d.month - 1], d.day, d.hour, d.minute, d.second);
        break;
    default:                                  /* SUN DEC  6  4:32:55 PM */
        snprintf(clock_buf, sizeof(clock_buf), "%s %s %2d %2d:%02d:%02d %s",
                 days[day], months[d.month - 1], d.day, h12, d.minute, d.second,
                 d.hour < 12 ? "AM" : "PM");
        break;
    }
}

/* ---- CATALOG ---- */

static void do_catalog(const char *folder)
{
    static const char *const months[] = { "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                          "JUL", "AUG", "SEP", "OCT", "NOV", "DEC" };
    char path[256];
    if (folder && *folder)
        strlcpy(path, folder, sizeof(path));
    else if (gs_get_prefix(path, sizeof(path)) < 0)
        strlcpy(path, "/", sizeof(path));
    struct gs_file_info info;
    int err = gs_info(path, &info);
    if (err == GS_OK && !(info.flags & GS_FLAG_FOLDER))
        err = GS_ERR_NOT_FOLDER;
    int fd = err < 0 ? err : gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0) {
        fail(dos_error(fd));
        return;
    }
    bool wide = win_width >= 60;              /* 80 columns: wider names, and the time */
    int name_w = wide ? 30 : 15;
    start_line();
    put_text(path);
    new_line();
    new_line();
    int count = 0;
    while (gs_read_folder(fd, &info) == 1) {
        if (info.flags & GS_FLAG_INVISIBLE)
            continue;
        poll_keys();
        if (break_pending) {
            break_pending = false;
            break;
        }
        char b[400], size[16], date[24];
        bool is_folder = info.flags & GS_FLAG_FOLDER;
        if (is_folder)
            size[0] = '\0';
        else
            snprintf(size, sizeof(size), "%u", (unsigned)info.size);
        if (!info.modified) {
            strlcpy(date, "<NO DATE>", sizeof(date));
        } else {
            struct date_time d;
            date_from_seconds(info.modified, &d);
            if (wide)
                snprintf(date, sizeof(date), "%2d-%s-%02d %2d:%02d", d.day, months[d.month - 1],
                         d.year % 100, d.hour, d.minute);
            else
                snprintf(date, sizeof(date), "%2d-%s-%02d", d.day, months[d.month - 1], d.year % 100);
        }
        snprintf(b, sizeof(b), "%c%s%s", info.flags & GS_FLAG_LOCKED ? '*' : ' ', info.name,
                 is_folder ? "/" : "");
        put_text(b);
        for (int w = (int)strlen(b); w < name_w + 1; w++)
            put_char(' ');
        snprintf(b, sizeof(b), " %-4s%7s %s", is_folder ? "DIR" : info.type, size, date);
        put_text(b);
        new_line();
        count++;
    }
    gs_close(fd);
    char b[32];
    snprintf(b, sizeof(b), "%d %s", count, count == 1 ? "FILE" : "FILES");
    new_line();
    put_text(b);
    new_line();
}

/* ---- The commands ---- */

/* Options after the name: ,L16 ,R3 ,B0 ,A$2000 ,TBIN. Slot, drive and
 * volume (S, D, V) are allowed and skipped. False (and a failure) for
 * one that isn't allowed. */
struct dos_opts {
    long v[26];
    bool has[26];
    char type[8];
};

static bool parse_opts(const char *s, const char *allowed, struct dos_opts *o)
{
    memset(o, 0, sizeof(*o));
    for (;;) {
        while (*s == ' ')
            s++;
        if (!*s)
            return true;
        if (*s++ != ',')
            break;
        while (*s == ' ')
            s++;
        int letter = upper((u8)*s);
        if (!is_alpha(letter) || (!strchr(allowed, letter) && !strchr("SDV", letter)))
            break;
        s++;
        while (*s == ' ')
            s++;
        if (letter == 'T') {                  /* a file type, as TXT or BIN */
            int n = 0;
            while (is_alnum((u8)*s) && n < 7)
                o->type[n++] = (char)upper((u8)*s++);
            o->type[n] = '\0';
            if (!n)
                break;
        } else {
            long v = 0;
            bool any = false;
            if (*s == '$') {
                s++;
                for (;; s++) {
                    int c = upper((u8)*s), d = is_digit(c) ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
                    if (d < 0 || v > 0xffffff)
                        break;
                    v = v * 16 + d;
                    any = true;
                }
            } else {
                while (is_digit((u8)*s) && v <= 0xffffff) {
                    v = v * 10 + (*s++ - '0');
                    any = true;
                }
            }
            if (!any)
                break;
            o->v[letter - 'A'] = v;
        }
        o->has[letter - 'A'] = true;
    }
    fail(E_INVALID_PARAM);
    return false;
}

/* The name after a command: up to a comma, without quotes or spaces at
 * either end. *rest is what follows. */
static void take_name(const char *s, char *name, usize size, const char **rest)
{
    while (*s == ' ')
        s++;
    if (*s == '"')
        s++;
    usize n = 0;
    while (*s && *s != ',') {
        if (n + 1 < size)
            name[n++] = *s;
        s++;
    }
    while (n > 0 && (name[n - 1] == ' ' || name[n - 1] == '"'))
        n--;
    name[n] = '\0';
    *rest = s;
}

static bool need_name(const char *name)
{
    if (!*name)
        fail(E_SYNTAX);
    return *name != '\0';
}

/* READ and WRITE: which file, and where. A file opened with ,Ln has
 * records: ,Rn picks one (from 0) and ,Bn a byte in it. A text file
 * goes on from where it was, ,Bn bytes on. */
static void pick_file(const char *name, const char *rest, int mode)
{
    struct dos_opts o;
    if (!need_name(name) || !parse_opts(rest, "RB", &o))
        return;
    struct dfile *f = find_file(name);
    if (!f) {
        fail(E_FILE_NOT_OPEN);
        return;
    }
    if (mode == 'w' && f->locked) {
        fail(E_FILE_LOCKED);
        return;
    }
    if (f->reclen > 1)
        f->pos = (usize)f->reclen * (usize)o.v['R' - 'A'] + (usize)o.v['B' - 'A'];
    else
        f->pos += (usize)o.v['B' - 'A'];
    io_file = f;
    io_mode = mode;
    fcol = 0;
}

/* BSAVE with no A and L: the picture showing, as the Apple II files
 * for it. Double ones are aux memory, then main: 2 KB for Double
 * Lo-Res and 16 KB for Double Hi-Res. */
static void save_picture(const char *name, int page)
{
    static const int start[] = { 0x400, 0x2000, 0x4000, 0x400, 0x2000 };
    int len = page == 0 || page == 3 ? 0x400 : 0x2000, two = page >= 3;
    u8 *bytes = malloc((usize)len * 2);
    if (!bytes) {
        fail(E_NO_BUFFERS);
        return;
    }
    for (int half = 0; half <= two; half++)
        for (int i = 0; i < len; i++)
            bytes[half * len + i] = (u8)memory_peek(start[page] + i, two && half == 0);
    int err = write_whole(name, bytes, (usize)len << two, "BIN");
    free(bytes);
    if (err < 0)
        fail(dos_error(err));
}

static void do_bsave(const char *name, const char *rest)
{
    struct dos_opts o;
    if (!need_name(name) || !parse_opts(rest, "AL", &o))
        return;
    long a = o.v['A' - 'A'], l = o.v['L' - 'A'];
    int p = shown_page();
    if (!o.has['A' - 'A'] && !o.has['L' - 'A'] && p == 6) {
        int err = write_whole(name, shr, sizeof(shr), "PIC");   /* the IIgs's picture file */
        if (err < 0)
            fail(dos_error(err));
        return;
    }
    if (!o.has['A' - 'A'] && !o.has['L' - 'A'] && p >= 0) {
        save_picture(name, p);                /* ours: the picture showing */
        return;
    }
    if (!o.has['A' - 'A'] || !o.has['L' - 'A']) {
        fail(E_INVALID_PARAM);                /* ProDOS asks for both for a new file; we always do */
        return;
    }
    if (a > 0xffffff || (a & 0xffff) + l > 0x10000) {   /* within one bank */
        fail(E_RANGE);
        return;
    }
    u8 *bytes = malloc((usize)l + 1);
    if (!bytes) {
        fail(E_NO_BUFFERS);
        return;
    }
    for (long i = 0; i < l; i++) {
        int m = a > 0xffff ? big_peek(a + i) : memory_peek((int)(a + i), aux_bank());
        bytes[i] = (u8)(m < 0 ? ram[a + i] : m);
    }
    int err = write_whole(name, bytes, (usize)l, "BIN");
    free(bytes);
    if (err < 0)
        fail(dos_error(err));
}

/* BLOAD past 64 KB: bank $E1's Super Hi-Res, or main or aux memory. */
static void big_load(long a, const u8 *bytes, usize n)
{
    int bank = (int)(a >> 16), off = (int)(a & 0xffff);
    if (bank == 0xe1 && off < 0x2000 && off + (long)n > 0x2000) {
        usize k = (usize)(0x2000 - off);      /* aux Lo-Res, then Super Hi-Res */
        memory_load(off, bytes, k, true);
        big_load(a + (long)k, bytes + k, n - k);
    } else if (bank == 0xe1 && off >= 0x2000) {
        shr_load(off - 0x2000, bytes, n < 0xa000 - (usize)off ? n : 0xa000 - (usize)off);
    } else if (bank == 0 || bank == 0xe0 || bank == 1 || bank == 0xe1) {
        memory_load(off, bytes, n, bank & 1);
    }
}

/* BLOAD name[,Aaddr][,Llength][,Boffset]. With no A: Lo-Res ($400) if the
 * file is 1 KB or less, Double Lo-Res if it's 2 KB, Double Hi-Res if
 * it's 16 KB (aux, then main, as BSAVE makes them), Super Hi-Res if it's
 * 32 KB (the IIgs's picture file, at $E1/2000), else Hi-Res page 1
 * ($2000). An address past 64 KB is a IIgs one, as $E12000. (ProDOS keeps the address with the file; GS/OS doesn't.) */
static void do_bload(const char *name, const char *rest)
{
    struct dos_opts o;
    if (!need_name(name) || !parse_opts(rest, "ALB", &o))
        return;
    char *data;
    usize size;
    int err = read_whole(name, &data, &size);
    if (err < 0) {
        fail(dos_error(err));
        return;
    }
    usize from = (usize)o.v['B' - 'A'];
    usize n = from < size ? size - from : 0;
    if (o.has['L' - 'A'] && (usize)o.v['L' - 'A'] < n)
        n = (usize)o.v['L' - 'A'];
    long a = o.has['A' - 'A'] ? o.v['A' - 'A'] : size <= 0x400 || size == 0x800 ? 0x400 :
             size == 0x8000 ? 0xe12000 : 0x2000;
    const u8 *bytes = (const u8 *)data + from;
    usize half = a == 0x400 ? 0x400 : 0x2000;
    if (a > 0xffffff || (a > 0xffff && (a & 0xffff) + (long)n > 0x10000)) {
        fail(E_RANGE);
    } else if (a > 0xffff) {
        big_load(a, bytes, n);
    } else if (!o.has['A' - 'A'] && (size == 0x800 || size == 0x4000) && n == size) {
        memory_load((int)a, bytes, half, true);           /* a double picture */
        memory_load((int)a, bytes + half, half, false);
    } else {
        memory_load((int)a, bytes, n, aux_bank());
    }
    free(data);
}

/* A ProDOS command. typed: at the ] prompt, where READ is BASIC's and a
 * word that isn't a command is a BASIC line (false). After Ctrl-D, a
 * word that isn't a command is a SYNTAX ERROR. True if it was one. */
static bool dos_command(const char *s, bool typed)
{
    while (*s == ' ')
        s++;
    if (!typed) {
        io_mode = 0;                          /* any command ends READ and WRITE */
        if (monico & MON_C) {
            put_text(s);
            new_line();
        }
        if (!*s)
            return true;                      /* Ctrl-D alone just ends them */
    }
    if (*s == '-') {                          /* -name: run it */
        char name[256];
        const char *rest;
        take_name(s + 1, name, sizeof(name), &rest);
        if (need_name(name)) {
            pending = P_RUN;
            strlcpy(pending_path, name, sizeof(pending_path));
            if (running)
                stop_here();
        }
        return true;
    }
    char word[16];
    int n = 0;
    while (is_alpha((u8)*s) && n < 15)
        word[n++] = (char)upper((u8)*s++);
    word[n] = '\0';
    if (is_alpha((u8)*s)) {
        if (!typed)
            fail(E_SYNTAX);
        return !typed;
    }
    if (strcmp(word, "PR") == 0 || strcmp(word, "IN") == 0) {
        while (*s == ' ')
            s++;
        if (*s != '#') {
            if (!typed)
                fail(E_SYNTAX);
            return !typed;
        }
        s++;
        int slot = 0;
        while (*s == ' ')
            s++;
        while (is_digit((u8)*s) && slot < 1000)
            slot = slot * 10 + (*s++ - '0');
        if (word[0] == 'P')
            pr_slot(slot);
        else
            in_slot = slot == 4 ? 4 : 0;
        return true;
    }
    if (strcmp(word, "MON") == 0 || strcmp(word, "NOMON") == 0) {
        int bits = 0;
        for (; *s; s++) {
            int c = upper((u8)*s);
            bits |= c == 'C' ? MON_C : c == 'I' ? MON_I : c == 'O' ? MON_O : 0;
        }
        if (word[0] == 'M')
            monico |= bits;
        else
            monico &= ~bits;
        return true;
    }

    while (*s == ' ')
        s++;
    if (typed && *s == '=')
        return false;                         /* CAT = 5 is a variable */
    char name[256], name2[256];
    const char *rest;
    take_name(s, name, sizeof(name), &rest);

    if (strcmp(word, "BYE") == 0 && !*name)
        quit_now(0);
    if (strcmp(word, "CATALOG") == 0 || strcmp(word, "CAT") == 0) {
        do_catalog(name);
        return true;
    }
    if (strcmp(word, "PREFIX") == 0) {
        if (*name) {
            int err = gs_set_prefix(name);
            if (err < 0)
                fail(dos_error(err));
        } else {
            char path[256];
            if (gs_get_prefix(path, sizeof(path)) < 0)
                strlcpy(path, "/", sizeof(path));
            start_line();
            put_text(path);
            new_line();
        }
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
    if ((strcmp(word, "LOAD") == 0 || strcmp(word, "RUN") == 0 || strcmp(word, "CHAIN") == 0) &&
        *name && !is_digit((u8)*name)) {
        pending = word[0] == 'L' ? P_LOAD : word[0] == 'R' ? P_RUN : P_CHAIN;
        strlcpy(pending_path, name, sizeof(pending_path));
        if (running)
            stop_here();                      /* LOAD, RUN and CHAIN end the program */
        return true;
    }
    if (strcmp(word, "BSAVE") == 0) {
        do_bsave(name, rest);
        return true;
    }
    if (strcmp(word, "BLOAD") == 0) {
        do_bload(name, rest);
        return true;
    }
    if (strcmp(word, "CREATE") == 0) {        /* a folder, or with ,T a file of that type */
        struct dos_opts o;
        if (need_name(name) && parse_opts(rest, "T", &o)) {
            int err = o.has['T' - 'A'] ? gs_create(name, o.type) : gs_create_folder(name);
            if (err < 0)
                fail(dos_error(err));
        }
        return true;
    }
    if (strcmp(word, "DELETE") == 0 || strcmp(word, "LOCK") == 0 || strcmp(word, "UNLOCK") == 0) {
        struct dos_opts o;
        if (need_name(name) && parse_opts(rest, "", &o)) {
            struct dfile *f = find_file(name);
            int err;
            if (word[0] == 'D') {
                if (f)
                    forget_file(f);           /* deleted: nothing to write back */
                err = gs_delete(name);
            } else {
                err = gs_lock(name, word[0] == 'L');
                if (f && err == GS_OK)
                    f->locked = word[0] == 'L';
            }
            if (err < 0)
                fail(dos_error(err));
        }
        return true;
    }
    if (strcmp(word, "RENAME") == 0) {
        struct dos_opts o;
        if (*rest == ',')
            take_name(rest + 1, name2, sizeof(name2), &rest);
        else
            name2[0] = '\0';
        if (need_name(name) && need_name(name2) && parse_opts(rest, "", &o)) {
            struct dfile *f = find_file(name);
            if (f)
                close_file(f);
            int err = failed ? GS_OK : gs_rename(name, name2);
            if (err < 0)
                fail(dos_error(err));
        }
        return true;
    }
    if (strcmp(word, "CLOSE") == 0 || strcmp(word, "FLUSH") == 0) {
        bool closing = word[0] == 'C';
        if (!*name) {
            if (closing)
                close_all();
            else
                flush_all();
        } else {
            struct dfile *f = find_file(name);
            if (f && closing)
                close_file(f);
            else if (f)
                flush_file(f);
        }
        return true;
    }
    if (strcmp(word, "OPEN") == 0 || strcmp(word, "APPEND") == 0 || strcmp(word, "POSITION") == 0 ||
        strcmp(word, "WRITE") == 0 || (strcmp(word, "READ") == 0 && !typed)) {
        if (typed) {
            fail(E_NOT_DIRECT);               /* as ProDOS: these are for programs */
            return true;
        }
        if (word[0] == 'R' || word[0] == 'W') {
            pick_file(name, rest, word[0] == 'R' ? 'r' : 'w');
            return true;
        }
        struct dos_opts o;
        if (!need_name(name) || !parse_opts(rest, word[0] == 'P' ? "R" : "L", &o))
            return true;
        if (word[0] == 'P') {                 /* POSITION name,Rn: n lines on */
            struct dfile *f = find_file(name);
            if (!f) {
                fail(E_FILE_NOT_OPEN);
                return true;
            }
            for (long i = 0; i < o.v['R' - 'A']; i++) {
                while (f->pos < f->len && f->data[f->pos] != '\n' && f->data[f->pos] != '\r' &&
                       f->data[f->pos] != 0)
                    f->pos++;
                if (f->pos >= f->len) {
                    fail(E_END_OF_DATA);
                    return true;
                }
                if (f->data[f->pos++] == '\r' && f->pos < f->len && f->data[f->pos] == '\n')
                    f->pos++;
            }
            return true;
        }
        struct dfile *f = open_file(name, (int)o.v['L' - 'A']);
        if (f && word[0] == 'A')
            f->pos = f->len;                  /* APPEND: carry on at the end */
        return true;
    }
    if (!typed)
        fail(E_SYNTAX);
    return !typed;
}

static void dos_char(int c)
{
    if (c == 13) {
        dos_on = false;
        dos_buf[dos_len] = '\0';
        dos_len = 0;
        dos_command(dos_buf, false);
    } else if (dos_len < (int)sizeof(dos_buf) - 1) {
        dos_buf[dos_len++] = (char)c;
    }
}

/* ---- The ] prompt ---- */

static u8 direct_tok[10 * 256 + 16];

static void start_program(bool keep_vars)
{
    close_all();                              /* as ProDOS's RUN */
    if (failed) {
        stmt_line = -1;
        handle_error();
    }
    if (!keep_vars)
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
        if (load_file(pending_path, what == P_CHAIN) && what != P_LOAD)
            start_program(what == P_CHAIN);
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
            bell();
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
    if (dos_command(s, true)) {
        if (failed) {
            stmt_line = -1;
            handle_error();
        }
        return;
    }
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
    sh_rows = term_rows < 24 ? 24 : term_rows;  /* 40 x 24 may be more than the terminal */
    sh_cols = term_cols < 80 ? 80 : term_cols;
    sh_text = malloc((usize)sh_rows * sh_cols);
    sh_style = malloc((usize)sh_rows * sh_cols);
    if (!sh_text || !sh_style) {
        free(sh_text);
        free(sh_style);
        sh_text = sh_style = NULL;
    }
    sh_clear();
    gs_random(&rng, sizeof(rng));
    if (!rng)
        rng = 1;
    set_text_mode(40);

    if (argc > 1) {                           /* gsbasic hello.bas */
        if (!load_file(argv[1], false))
            quit_now(1);
        start_program(false);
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
