/* The Toolbox's TextEdit, text version: an editing area in a window.
 *
 * It does most of an editor's work, so any program gets proper editing
 * for free: typing, moving, selecting with Shift, undo and redo grouped
 * by word, find and replace, cut, copy and paste through the Scrap, word
 * wrap and line numbers.
 *
 *     3  - milk and some bread█
 *     4  - apples (the green
 *        ones)                      a wrapped line: its number shows once
 *
 * How it's kept: a gap buffer. The text sits in one block of memory with
 * a gap at the cursor; typing fills the gap, so it's quick anywhere in a
 * big file. Moving the cursor far moves the gap with it, once.
 *
 *     [Shopping\n- bre|.........gap.........|ad\n- milk]
 *                     gap                gap_end
 *
 * Positions are byte offsets into the text (without the gap). Text is
 * UTF-8: the cursor always moves a whole character at a time, and wide
 * characters (emoji, Chinese) take two cells on screen.
 *
 * Rows and lines: a line ends with a newline. With word wrap on, a long
 * line is shown on several rows, broken after a space where it can be.
 * The screen starts at `top`, which is always the start of a row. */

#include "tb_private.h"

/* ---- What one area keeps ---- */

enum { OP_INSERT, OP_DELETE };
enum { MERGE_NONE, MERGE_TYPE, MERGE_BACK, MERGE_FORWARD };

struct op {                     /* one change, kept for undo */
    u8 kind;
    u32 step;                   /* changes made by one action share a step */
    usize pos, len;
    char *text;
};

struct tb_text {
    tb_control *control;
    char *buf;
    usize cap, gap, gap_end;    /* the text is buf[0, gap) then buf[gap_end, cap) */
    usize cursor, anchor;       /* the selection runs between them */
    usize cursor_line;          /* counted from 0 */
    usize top, top_line;        /* the first row shown, and its line */
    usize lines;                /* newlines + 1 */
    int left;                   /* columns scrolled off the left (no wrap) */
    int view_rows, view_width;  /* as last painted (0 before) */
    /* Scrolled by hand (the wheel): the view stays put, not following the
     * cursor, until the cursor or the selection moves. */
    bool by_hand;
    usize hand_cursor, hand_anchor;
    /* The scroll pill: rows in all and above the top, counted only while
     * it shows, and kept until the text, the width or the top changes. */
    bool rows_ok;
    int rows_width;
    usize rows_top, rows_all, rows_above;
    usize widest;               /* with wrap off: the longest line, in cells (counted with the rows) */
    int goal_x;                 /* the column Up and Down aim for, or -1 */
    int flags, tab_width;
    /* undo */
    struct op *ops;
    usize nops, room, done;     /* ops[0, done) are in the text; the rest can be redone */
    u32 next_step, step, base_state, saved;
    int merge;                  /* MERGE_: can this key join the last step? */
    /* the mouse: the last click, how many in a row (1 to 3), and the
     * word or line a double or triple click picked, which a drag keeps */
    u64 click_time;
    int click_row, click_col, clicks;
    usize unit_from, unit_to;
    /* marks by the line numbers (tb_text_set_marks): lines from 1 */
    usize marks[256];
    int mark_count;
    usize lit_line;
    /* a note after one line's end (tb_text_set_note), 0 for none */
    usize note_line;
    char note[160];
};

#ifndef MAX_OPS
#define MAX_OPS 20000           /* past this the oldest steps are forgotten */
#endif

/* The Scrap is the person's, kept by System/Scrap (libgs gs_scrap_...,
 * desktop-spec step 6). If it can't be reached, the program keeps its
 * own here, as before. */
static char *scrap;
static usize scrap_len;

/* ---- The gap buffer ---- */

static usize length(tb_text *t)
{
    return t->cap - (t->gap_end - t->gap);
}

static u8 at(tb_text *t, usize i)
{
    return (u8)t->buf[i < t->gap ? i : i + (t->gap_end - t->gap)];
}

static void move_gap(tb_text *t, usize pos)
{
    if (pos < t->gap) {
        usize n = t->gap - pos;
        memmove(t->buf + t->gap_end - n, t->buf + pos, n);
        t->gap = pos;
        t->gap_end -= n;
    } else if (pos > t->gap) {
        usize n = pos - t->gap;
        memmove(t->buf + t->gap, t->buf + t->gap_end, n);
        t->gap += n;
        t->gap_end += n;
    }
}

static bool make_room(tb_text *t, usize n)
{
    if (t->gap_end - t->gap >= n)
        return true;
    usize cap = t->cap * 2 + n + 1024;
    char *b = malloc(cap);
    if (!b)
        return false;
    usize back = t->cap - t->gap_end;
    memcpy(b, t->buf, t->gap);
    memcpy(b + cap - back, t->buf + t->gap_end, back);
    free(t->buf);
    t->buf = b;
    t->gap_end = cap - back;
    t->cap = cap;
    return true;
}

/* The text as one piece (moves the gap to the end). */
static const char *flat(tb_text *t)
{
    move_gap(t, length(t));
    return t->buf;
}

static usize count_newlines(tb_text *t, usize from, usize to)
{
    usize n = 0;
    for (usize i = from; i < to; i++)
        n += at(t, i) == '\n';
    return n;
}

static usize count_in(const char *s, usize n)
{
    usize k = 0;
    for (usize i = 0; i < n; i++)
        k += s[i] == '\n';
    return k;
}

/* ---- Characters ---- */

/* The character at `p`: its code point, and its length in bytes. Bytes
 * that aren't proper UTF-8 count as one character each. */
static u32 char_at(tb_text *t, usize p, usize *len)
{
    usize end = length(t);
    u32 c = at(t, p);
    int more = c < 0x80 ? 0 : (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2
             : (c & 0xf8) == 0xf0 ? 3 : -1;
    *len = 1;
    if (more < 0)
        return 0xfffd;
    if (more == 0)
        return c;
    c &= more == 1 ? 0x1f : more == 2 ? 0x0f : 0x07;
    for (int i = 1; i <= more; i++) {
        if (p + (usize)i >= end || (at(t, p + (usize)i) & 0xc0) != 0x80)
            return 0xfffd;
        c = (c << 6) | (at(t, p + (usize)i) & 0x3f);
    }
    *len = 1 + (usize)more;
    return c;
}

static usize next_char(tb_text *t, usize p)
{
    if (p >= length(t))
        return p;
    usize n;
    char_at(t, p, &n);
    return p + n;
}

static usize prev_char(tb_text *t, usize p)
{
    if (p == 0)
        return 0;
    usize q = p - 1;
    while (q > 0 && p - q < 4 && (at(t, q) & 0xc0) == 0x80)
        q--;
    usize n;
    char_at(t, q, &n);
    return q + n == p ? q : p - 1;
}

/* What a character looks like on screen, and how many cells it takes at
 * column x. Tabs reach the next tab stop; control characters show as
 * their Unicode picture (␍ for a carriage return). */
static u32 shown_as(tb_text *t, u32 c, int x, int *width)
{
    if (t->flags & TB_TEXT_HIDDEN) {       /* a password: every letter a dot */
        *width = 1;
        return 0x2022;
    }
    if (c == '\t') {
        *width = t->tab_width - x % t->tab_width;
        return ' ';
    }
    if (c < 32 || c == 127) {
        *width = 1;
        return c == 127 ? 0x2421 : 0x2400 + c;
    }
    *width = tbx_char_width(c);
    return c;
}

static bool is_space(u32 c)
{
    return c == ' ' || c == '\t' || c == '\n';
}

static bool is_word(u32 c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
        || c == '_' || c >= 0x80;
}

/* ---- Code colouring (TB_TEXT_CODE) ----
 * Tinker's words, as tinker/lex.c knows them. A scanner walks the text
 * from the start, a byte at a time and only forwards, saying how each
 * byte looks: painting walks it to the top row, then along the rows. */
static const char *const code_words[] = {
    "let", "const", "function", "return", "if", "else", "for", "while", "break",
    "continue", "switch", "case", "default", "type", "import", "export", "try",
    "true", "false", "none", "from", "of",
};
enum { CODE_NORMAL, CODE_LINE_COMMENT, CODE_BLOCK_COMMENT, CODE_STRING };
struct code {
    usize pos, until;          /* bytes before `until` look as `kind` */
    int kind, mode, look;
    u8 quote;
};

static bool word_start(u8 c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static int code_classify(tb_text *t, struct code *s, usize p, usize len)
{
    u8 c = at(t, p), next = p + 1 < len ? at(t, p + 1) : 0;
    if (p < s->until)
        return s->kind;
    switch (s->mode) {
    case CODE_LINE_COMMENT:
        if (c == '\n') {
            s->mode = CODE_NORMAL;
            return TBP_CHAR_PLAIN;
        }
        return TBP_CHAR_COMMENT;
    case CODE_BLOCK_COMMENT:
        if (c == '*' && next == '/') {
            s->until = p + 2;
            s->kind = TBP_CHAR_COMMENT;
            s->mode = CODE_NORMAL;
        }
        return TBP_CHAR_COMMENT;
    case CODE_STRING:
        if (c == '\\') {
            s->until = p + 2;
            s->kind = TBP_CHAR_STRING;
        } else if (c == s->quote || (c == '\n' && s->quote != '`')) {
            s->mode = CODE_NORMAL;
        }
        return TBP_CHAR_STRING;
    }
    if (c == '/' && next == '/') {
        s->mode = CODE_LINE_COMMENT;
        return TBP_CHAR_COMMENT;
    }
    if (c == '/' && next == '*') {
        s->mode = CODE_BLOCK_COMMENT;
        s->until = p + 2;
        s->kind = TBP_CHAR_COMMENT;
        return TBP_CHAR_COMMENT;
    }
    if (c == '"' || c == '\'' || c == '`') {
        s->mode = CODE_STRING;
        s->quote = c;
        return TBP_CHAR_STRING;
    }
    if ((c >= '0' && c <= '9') || word_start(c)) {
        usize e = p;
        while (e < len && (is_word(at(t, e)) || (c <= '9' && at(t, e) == '.')))
            e++;
        int kind = TBP_CHAR_NUMBER;
        if (c > '9') {
            kind = TBP_CHAR_PLAIN;
            for (usize i = 0; i < sizeof(code_words) / sizeof(code_words[0]); i++)
                if (strlen(code_words[i]) == e - p) {
                    usize k = 0;
                    while (k < e - p && at(t, p + k) == (u8)code_words[i][k])
                        k++;
                    if (k == e - p)
                        kind = TBP_CHAR_KEYWORD;
                }
            if (kind == TBP_CHAR_PLAIN) {
                usize a = e;
                while (a < len && (at(t, a) == ' ' || at(t, a) == '\t'))
                    a++;
                if (a < len && at(t, a) == '(')
                    kind = TBP_CHAR_CALL;
            }
        }
        s->until = e;
        s->kind = kind;
        return kind;
    }
    return TBP_CHAR_PLAIN;
}

/* How the byte at q looks: q never goes backwards. */
static int code_look(tb_text *t, struct code *s, usize q)
{
    usize len = length(t);
    while (s->pos <= q && s->pos < len)
        s->look = code_classify(t, s, s->pos++, len);
    return s->look;
}

/* ---- Rows ---- */

/* The size of the text, inside the window (0 rows or columns made it
 * take the rest of the window). */
static void area(tb_text *t, int *rows, int *cols)
{
    tb_control *c = t->control;
    int r, col, nr, nc;
    tbw_content_origin(c->window, &r, &col, &nr, &nc);
    *rows = c->rows > 0 && c->rows < nr - c->row ? c->rows : nr - c->row;
    *cols = c->columns > 0 && c->columns < nc - c->column ? c->columns : nc - c->column;
    if (*rows < 1) *rows = 1;
    if (*cols < 1) *cols = 1;
}

static int digits(usize n)
{
    int d = 1;
    while (n >= 10) {
        n /= 10;
        d++;
    }
    return d;
}

/* Columns used by the line numbers (or the margin) on the left, in an
 * area `cols` wide. At least one column is always left for the text. */
static int gutter(tb_text *t, int cols)
{
    if (t->flags & TB_TEXT_SINGLE_LINE)
        return 0;                       /* a text field: its brackets are the margin */
    int g = (t->flags & TB_TEXT_LINE_NUMBERS) ? digits(t->lines) + 3 : 1;
    return g < cols ? g : cols - 1;
}

static int text_width(tb_text *t)
{
    int rows, cols;
    area(t, &rows, &cols);
    return cols - gutter(t, cols);
}

struct row {
    usize end;          /* where its shown characters end */
    usize next;         /* where the next row starts */
    bool ends_line;     /* the row ends at a newline or the end of the text */
};

/* Lays out the row starting at `p`. With wrap on, it breaks after the
 * last space that fits, or mid-word if a word is wider than the row. A
 * space that falls just past the edge stays on this row, unshown. */
static struct row layout(tb_text *t, usize p, int width)
{
    struct row r;
    usize len = length(t), start = p, brk = 0;
    bool wrap = (t->flags & TB_TEXT_WRAP) && !(t->flags & TB_TEXT_SINGLE_LINE);
    int x = 0;
    for (;;) {
        if (p >= len) {
            r.end = r.next = len;
            r.ends_line = true;
            return r;
        }
        usize n;
        u32 c = char_at(t, p, &n);
        if (c == '\n') {
            r.end = p;
            r.next = p + 1;
            r.ends_line = true;
            return r;
        }
        if (wrap) {
            int w;
            shown_as(t, c, x, &w);
            if (x + w > width && p > start) {
                if (c == ' ') {
                    r.end = p;
                    r.next = p + 1;
                } else {
                    r.end = r.next = brk ? brk : p;
                }
                r.ends_line = false;
                return r;
            }
            x += w;
        }
        p += n;
        if (c == ' ' || c == '\t')
            brk = p;
    }
}

static usize line_start(tb_text *t, usize p)
{
    while (p > 0 && at(t, p - 1) != '\n')
        p--;
    return p;
}

/* The start of the row that `p` is shown on. */
static usize row_start(tb_text *t, usize p, int width)
{
    usize r = line_start(t, p);
    for (;;) {
        struct row ri = layout(t, r, width);
        if (ri.ends_line || p < ri.next)
            return r;
        r = ri.next;
    }
}

static usize prev_row(tb_text *t, usize r, int width)
{
    if (r == 0)
        return 0;
    usize p = at(t, r - 1) == '\n' ? line_start(t, r - 1) : line_start(t, r);
    for (;;) {
        struct row ri = layout(t, p, width);
        if (ri.next >= r || ri.ends_line)
            return p;
        p = ri.next;
    }
}

/* The column `pos` is shown at, in the row starting at `r`. */
static int x_of(tb_text *t, usize r, usize pos)
{
    int x = 0;
    while (r < pos) {
        usize n;
        int w;
        u32 c = char_at(t, r, &n);
        if (c == '\n')
            break;
        shown_as(t, c, x, &w);
        x += w;
        r += n;
    }
    return x;
}

/* The position in the row starting at `r` nearest column `goal`. */
static usize pos_at_x(tb_text *t, usize r, int goal, int width)
{
    struct row ri = layout(t, r, width);
    usize p = r;
    int x = 0;
    while (p < ri.end) {
        usize n;
        int w;
        u32 c = char_at(t, p, &n);
        shown_as(t, c, x, &w);
        if (goal < x + w)
            return p;
        x += w;
        p += n;
    }
    /* Past the end: on a wrapped row, stop before the break, so the
     * cursor doesn't jump to the next row. */
    if (!ri.ends_line && ri.end == ri.next && p > r)
        return prev_char(t, p);
    return p;
}

/* ---- The cursor and the view ---- */

static void set_cursor(tb_text *t, usize p, bool extend)
{
    usize len = length(t);
    if (p > len)
        p = len;
    if (p > t->cursor)
        t->cursor_line += count_newlines(t, t->cursor, p);
    else
        t->cursor_line -= count_newlines(t, p, t->cursor);
    t->cursor = p;
    if (!extend)
        t->anchor = p;
}

static void set_top(tb_text *t, usize p)
{
    if (p > t->top)
        t->top_line += count_newlines(t, t->top, p);
    else
        t->top_line -= count_newlines(t, p, t->top);
    t->top = p;
}

static usize sel_from(tb_text *t) { return t->cursor < t->anchor ? t->cursor : t->anchor; }
static usize sel_to(tb_text *t)   { return t->cursor < t->anchor ? t->anchor : t->cursor; }

/* Scrolls so the cursor shows. */
static void show_cursor(tb_text *t, int rows, int width)
{
    t->top = row_start(t, t->top, width);       /* wrapping may have moved */
    usize cr = row_start(t, t->cursor, width);
    if (cr < t->top) {
        set_top(t, cr);
    } else {
        usize p = t->top;
        int i = 0;
        while (p != cr && i < rows) {
            struct row ri = layout(t, p, width);
            if (ri.next == p)
                break;
            p = ri.next;
            i++;
        }
        if (i >= rows) {                         /* below: put it on the last row */
            set_top(t, cr);
            for (int k = 1; k < rows && t->top > 0; k++)
                set_top(t, prev_row(t, t->top, width));
        }
    }
    if (!(t->flags & TB_TEXT_WRAP) || (t->flags & TB_TEXT_SINGLE_LINE)) {
        int x = x_of(t, cr, t->cursor);
        if (x < t->left)
            t->left = x;
        if (x >= t->left + width)
            t->left = x - width + 1;
    } else {
        t->left = 0;
    }
}

/* Keeps the window's info bar up to date, if asked to. */
static void update_info(tb_text *t)
{
    if (!(t->flags & TB_TEXT_INFO_BAR))
        return;
    char b[96];
    usize from = sel_from(t), to = sel_to(t);
    if (from != to) {
        usize chars = 0;
        for (usize p = from; p < to; p = next_char(t, p))
            chars++;
        usize lines = count_newlines(t, from, to) + 1;
        if (lines > 1)
            snprintf(b, sizeof(b), "%lu character%s selected, on %lu lines",
                     chars, chars == 1 ? "" : "s", lines);
        else
            snprintf(b, sizeof(b), "%lu character%s selected", chars, chars == 1 ? "" : "s");
    } else {
        usize line, col;
        tb_text_cursor(t, &line, &col);
        snprintf(b, sizeof(b), "Line %lu of %lu \xc2\xb7 Column %lu", line, t->lines, col);
    }
    if (strcmp(b, t->control->window->info) != 0)
        tb_set_info(t->control->window, b);
}

static void changed_view(tb_text *t)
{
    update_info(t);
    tbx_invalidate();
}

/* ---- Changing the text (without undo) ----
 * These keep the cursor, the selection and the top of the view in the
 * right place. */

/* Marks and the lit line follow their lines: k lines added (k > 0) or
 * taken away (k < 0) just after line `line`. A mark on a line taken away
 * goes to `line`; two on one line become one. */
static void marks_follow(tb_text *t, usize line, long k)
{
    if (k == 0 || (t->mark_count == 0 && t->lit_line == 0 && t->note_line == 0))
        return;
    int kept = 0;
    for (int i = 0; i < t->mark_count; i++) {
        usize m = t->marks[i];
        if (m > line)
            m = k > 0 ? m + (usize)k : m > line + (usize)-k ? m - (usize)-k : line;
        bool twice = false;
        for (int j = 0; j < kept; j++)
            twice |= t->marks[j] == m;
        if (!twice)
            t->marks[kept++] = m;
    }
    t->mark_count = kept;
    if (t->note_line > line)
        t->note_line = k > 0 ? t->note_line + (usize)k : t->note_line > line + (usize)-k ? t->note_line - (usize)-k : line;
    if (t->lit_line > line)
        t->lit_line = k > 0 ? t->lit_line + (usize)k : t->lit_line > line + (usize)-k ? t->lit_line - (usize)-k : line;
}

/* The line (from 1) of position pos; a mark on it moves when lines go in
 * at its very start, so `line` is the one before. */
static usize line_before(tb_text *t, usize pos, bool at_start_moves)
{
    usize line = count_newlines(t, 0, pos) + 1;
    if (at_start_moves && (pos == 0 || at(t, pos - 1) == '\n'))
        line--;
    return line;
}

static bool raw_insert(tb_text *t, usize pos, const char *s, usize n)
{
    if (t->mark_count || t->lit_line || t->note_line) {
        usize k = 0;
        for (usize i = 0; i < n; i++)
            k += s[i] == '\n';
        if (k)
            marks_follow(t, line_before(t, pos, true), (long)k);
    }
    if (!make_room(t, n))
        return false;
    t->by_hand = false;                  /* an edit: show it */
    t->rows_ok = false;
    move_gap(t, pos);
    memcpy(t->buf + t->gap, s, n);
    if (t->flags & TB_TEXT_SINGLE_LINE)  /* a text field keeps to one line */
        for (usize i = 0; i < n; i++)
            if (t->buf[t->gap + i] == '\n' || t->buf[t->gap + i] == '\r')
                t->buf[t->gap + i] = ' ';
    usize k = count_in(t->buf + t->gap, n);
    t->gap += n;
    t->lines += k;
    if (t->cursor >= pos) {
        t->cursor += n;
        t->cursor_line += k;
    }
    if (t->anchor >= pos)
        t->anchor += n;
    if (t->top > pos) {
        t->top += n;
        t->top_line += k;
    }
    return true;
}

static void raw_delete(tb_text *t, usize pos, usize n)
{
    usize end = pos + n;
    usize k = count_newlines(t, pos, end);
    if (k && (t->mark_count || t->lit_line || t->note_line))
        marks_follow(t, line_before(t, pos, false), -(long)k);
    t->by_hand = false;                  /* an edit: show it */
    t->rows_ok = false;
    if (t->cursor >= end) {
        t->cursor -= n;
        t->cursor_line -= k;
    } else if (t->cursor > pos) {
        t->cursor_line -= count_newlines(t, pos, t->cursor);
        t->cursor = pos;
    }
    if (t->anchor >= end)
        t->anchor -= n;
    else if (t->anchor > pos)
        t->anchor = pos;
    if (t->top >= end) {
        t->top -= n;
        t->top_line -= k;
    } else if (t->top > pos) {
        t->top_line -= count_newlines(t, pos, t->top);
        t->top = pos;
    }
    move_gap(t, pos);
    t->gap_end += n;
    t->lines -= k;
}

static char *copy_out(tb_text *t, usize from, usize to)
{
    char *s = malloc(to - from + 1);
    if (!s)
        return NULL;
    for (usize i = from; i < to; i++)
        s[i - from] = (char)at(t, i);
    s[to - from] = '\0';
    return s;
}

/* ---- Undo ---- */

static u32 state(tb_text *t)
{
    return t->done ? t->ops[t->done - 1].step : t->base_state;
}

static void forget_redo(tb_text *t)
{
    for (usize i = t->done; i < t->nops; i++)
        free(t->ops[i].text);
    t->nops = t->done;
}

static void forget_all(tb_text *t)
{
    for (usize i = 0; i < t->nops; i++)
        free(t->ops[i].text);
    t->nops = t->done = 0;
    t->base_state = state(t);
}

/* Forgets the oldest step, when there are too many to keep. */
static void forget_oldest(tb_text *t)
{
    u32 s = t->ops[0].step;
    usize n = 0;
    while (n < t->done && t->ops[n].step == s)
        free(t->ops[n++].text);
    if (n == 0)
        return;
    memmove(t->ops, t->ops + n, (t->nops - n) * sizeof(struct op));
    t->nops -= n;
    t->done -= n;
    t->base_state = s;
}

/* A new action: its changes undo together. */
static void new_step(tb_text *t)
{
    t->step = ++t->next_step;
    t->merge = MERGE_NONE;
}

static void record(tb_text *t, int kind, usize pos, char *text, usize len)
{
    forget_redo(t);
    if (t->nops >= MAX_OPS)
        forget_oldest(t);
    if (t->nops == t->room) {
        usize room = t->room ? t->room * 2 : 64;
        struct op *ops = realloc(t->ops, room * sizeof(struct op));
        if (!ops) {
            free(text);
            forget_all(t);               /* can't keep it: undo can't go back past here */
            return;
        }
        t->ops = ops;
        t->room = room;
    }
    t->ops[t->nops++] = (struct op){ (u8)kind, t->step, pos, len, text };
    t->done = t->nops;
}

static bool edit_insert(tb_text *t, usize pos, const char *s, usize n)
{
    if (n == 0)
        return true;
    char *copy = malloc(n);
    if (!copy)
        return false;
    memcpy(copy, s, n);
    if (!raw_insert(t, pos, s, n)) {
        free(copy);
        return false;
    }
    record(t, OP_INSERT, pos, copy, n);
    return true;
}

static void edit_delete(tb_text *t, usize from, usize to)
{
    if (from >= to)
        return;
    char *copy = copy_out(t, from, to);
    raw_delete(t, from, to - from);
    if (copy)
        record(t, OP_DELETE, from, copy, to - from);
    else
        forget_all(t);
}

/* Can this key's change join the last step? Typing joins until a new
 * word starts (a letter after a space), and so does Backspace or Delete,
 * the other way round. Never across a save, so "edited" stays right. */
static struct op *joinable(tb_text *t, int kind)
{
    if (t->merge != kind || t->done == 0 || t->done != t->nops || state(t) == t->saved)
        return NULL;
    struct op *o = &t->ops[t->done - 1];
    return o->step == t->step ? o : NULL;
}

static bool grow_op(struct op *o, const char *s, usize n, bool at_start)
{
    char *text = realloc(o->text, o->len + n);
    if (!text)
        return false;
    if (at_start)
        memmove(text + n, text, o->len);
    memcpy(at_start ? text : text + o->len, s, n);
    o->text = text;
    o->len += n;
    return true;
}

/* Typing: replaces any selection. */
static void type(tb_text *t, const char *s, usize n)
{
    usize from = sel_from(t), to = sel_to(t);
    if (from != to) {
        new_step(t);
        edit_delete(t, from, to);
        edit_insert(t, t->cursor, s, n);
        t->merge = MERGE_TYPE;
        return;
    }
    struct op *o = joinable(t, MERGE_TYPE);
    if (o && o->kind == OP_INSERT && o->pos + o->len == t->cursor
        && !(o->len && is_space((u8)o->text[o->len - 1]) && !is_space((u8)s[0]))) {
        if (raw_insert(t, t->cursor, s, n) && !grow_op(o, s, n, false))
            forget_all(t);
        return;
    }
    new_step(t);
    edit_insert(t, t->cursor, s, n);
    t->merge = MERGE_TYPE;
}

static void delete_back_or_forward(tb_text *t, bool back)
{
    usize from = sel_from(t), to = sel_to(t);
    if (from != to) {
        new_step(t);
        edit_delete(t, from, to);
        return;
    }
    from = back ? prev_char(t, t->cursor) : t->cursor;
    to = back ? t->cursor : next_char(t, t->cursor);
    if (from == to)
        return;
    int kind = back ? MERGE_BACK : MERGE_FORWARD;
    struct op *o = joinable(t, kind);
    u8 c = at(t, from);
    if (o && o->kind == OP_DELETE && (back ? o->pos == to : o->pos == from)) {
        u8 edge = (u8)(back ? o->text[0] : o->text[o->len - 1]);
        if (!(is_space(c) && !is_space(edge))) {
            char bytes[4];
            for (usize i = from; i < to; i++)
                bytes[i - from] = (char)at(t, i);
            raw_delete(t, from, to - from);
            if (!grow_op(o, bytes, to - from, back))
                forget_all(t);
            else if (back)
                o->pos = from;
            return;
        }
    }
    new_step(t);
    edit_delete(t, from, to);
    t->merge = kind;
}

/* Return: a new line, with the same indent as this one if asked. */
static void new_line(tb_text *t)
{
    char b[128];
    usize n = 0;
    b[n++] = '\n';
    if (t->flags & TB_TEXT_AUTO_INDENT) {
        usize p = line_start(t, sel_from(t));
        while (n < sizeof(b) && p < sel_from(t) && (at(t, p) == ' ' || at(t, p) == '\t'))
            b[n++] = (char)at(t, p++);
    }
    type(t, b, n);
}

static void tab(tb_text *t)
{
    if (!(t->flags & TB_TEXT_TAB_SPACES)) {
        type(t, "\t", 1);
        return;
    }
    /* Spaces to the next tab stop, counted from the start of the line. */
    usize p = line_start(t, sel_from(t));
    int x = 0;
    while (p < sel_from(t)) {
        usize n;
        int w;
        shown_as(t, char_at(t, p, &n), x, &w);
        x += w;
        p += n;
    }
    char b[16];
    int n = t->tab_width - x % t->tab_width;
    if (n > (int)sizeof(b))
        n = sizeof(b);
    memset(b, ' ', (usize)n);
    type(t, b, (usize)n);
}

/* ---- Moving ---- */

static usize word_left(tb_text *t, usize p)
{
    usize n;
    while (p > 0 && !is_word(char_at(t, prev_char(t, p), &n)))
        p = prev_char(t, p);
    while (p > 0 && is_word(char_at(t, prev_char(t, p), &n)))
        p = prev_char(t, p);
    return p;
}

static usize word_right(tb_text *t, usize p)
{
    usize len = length(t), n;
    while (p < len && is_word(char_at(t, p, &n)))
        p += n;
    while (p < len && !is_word(char_at(t, p, &n)))
        p += n;
    return p;
}

static usize row_down(tb_text *t, usize p, int goal, int width)
{
    usize r = row_start(t, p, width);
    struct row ri = layout(t, r, width);
    if (ri.end == length(t) && ri.ends_line)
        return length(t);                   /* the last row: go to the end */
    return pos_at_x(t, ri.next, goal, width);
}

static usize row_up(tb_text *t, usize p, int goal, int width)
{
    usize r = row_start(t, p, width);
    if (r == 0)
        return 0;
    return pos_at_x(t, prev_row(t, r, width), goal, width);
}

/* ---- The mouse (graphics) ----
 * A click puts the cursor at the nearer edge of the character clicked;
 * Shift-click stretches the selection to there. Two clicks pick a word,
 * three a whole line. Dragging stretches the selection (by words or
 * lines after two or three clicks); past the top or bottom it scrolls. */

/* The position nearest half-cell `half` (two per column) in the row
 * starting at `r`: before a character if the click is on its left half. */
static usize pos_at_half(tb_text *t, usize r, int half, int width)
{
    struct row ri = layout(t, r, width);
    usize p = r;
    int x = 0;
    while (p < ri.end) {
        usize n;
        int w;
        u32 c = char_at(t, p, &n);
        shown_as(t, c, x, &w);
        if (half < 2 * x + w)
            return p;
        x += w;
        p += n;
    }
    if (!ri.ends_line && ri.end == ri.next && p > r)
        return prev_char(t, p);
    return p;
}

/* The position at a cell of the area (row and column from its top left,
 * either may be outside it), `right` if on the cell's right half. */
static usize pos_at_cell(tb_text *t, int dr, int dc, bool right)
{
    tb_control *c = t->control;
    int cols = c->at_columns;
    if (cols < 1)
        return t->cursor;
    int width = cols - gutter(t, cols);
    usize len = length(t);
    usize p = row_start(t, t->top, width);
    if (t->flags & TB_TEXT_SINGLE_LINE)
        dr = 0;
    for (; dr < 0 && p > 0; dr++)
        p = prev_row(t, p, width);
    if (dr < 0)
        return 0;                       /* above the first row */
    for (; dr > 0; dr--) {
        struct row ri = layout(t, p, width);
        if (ri.ends_line && ri.end == len)
            return len;                 /* below the last row */
        p = ri.next;
    }
    int half = 2 * (dc - gutter(t, cols) + t->left) + (right ? 1 : 0);
    return pos_at_half(t, p, half < 0 ? 0 : half, width);
}

static bool same_kind(u32 a, u32 b)
{
    if (is_word(a) || is_word(b))
        return is_word(a) && is_word(b);
    return (a == ' ' || a == '\t') && (b == ' ' || b == '\t');
}

/* The word (or run of spaces, or one other character) at `p`. */
static void word_at(tb_text *t, usize p, usize *from, usize *to)
{
    usize len = length(t), n;
    if (p >= len || at(t, p) == '\n') {
        if (p == 0 || at(t, p - 1) == '\n') {
            *from = *to = p;            /* an empty line */
            return;
        }
        p = prev_char(t, p);            /* past the end of a line: the word before */
    }
    u32 c = char_at(t, p, &n);
    usize a = p, b = p + n;
    if (is_word(c) || c == ' ' || c == '\t') {
        while (a > 0 && same_kind(char_at(t, prev_char(t, a), &n), c))
            a = prev_char(t, a);
        while (b < len && same_kind(char_at(t, b, &n), c))
            b += n;
    }
    *from = a;
    *to = b;
}

/* The whole line at `p`, its newline included. */
static void line_at(tb_text *t, usize p, usize *from, usize *to)
{
    usize len = length(t), b = p;
    while (b < len && at(t, b) != '\n')
        b++;
    *from = line_start(t, p);
    *to = b < len ? b + 1 : b;
}

/* Stretches the selection from the word or line first picked to the
 * one at `p`, so the first stays picked whichever way it goes. */
static void select_units(tb_text *t, usize p)
{
    usize a, b;
    if (t->clicks >= 3)
        line_at(t, p, &a, &b);
    else
        word_at(t, p, &a, &b);
    if (a < t->unit_from) {
        set_cursor(t, t->unit_to, false);
        set_cursor(t, a, true);
    } else {
        set_cursor(t, t->unit_from, false);
        set_cursor(t, b > t->unit_to ? b : t->unit_to, true);
    }
}

/* The line (from 1) whose number is at a cell of the area, or 0 if the
 * cell isn't on the line numbers (TB_EVENT_MARGIN). */
usize tbt_margin_line(tb_text *t, int dr, int dc)
{
    tb_control *c = t->control;
    int cols = c->at_columns;
    if (cols < 1 || !(t->flags & TB_TEXT_LINE_NUMBERS) || (t->flags & TB_TEXT_SINGLE_LINE) ||
        dc < 0 || dc >= gutter(t, cols) || dr < 0)
        return 0;
    usize p = pos_at_cell(t, dr, gutter(t, cols), false);
    usize top = row_start(t, t->top, cols - gutter(t, cols));
    if (p < top)
        return 0;
    usize line = t->top_line;
    for (usize i = top; i < p; i++)
        if (at(t, i) == '\n')
            line++;
    return line + 1;
}

void tb_text_set_marks(tb_text *t, const usize *lines, int count)
{
    if (!t)
        return;
    if (count < 0)
        count = 0;
    if (count > 256)
        count = 256;
    for (int i = 0; i < count; i++)
        t->marks[i] = lines[i];
    t->mark_count = count;
    tbx_invalidate();
}

void tb_text_set_note(tb_text *t, usize line, const char *note)
{
    if (!t)
        return;
    t->note_line = note && note[0] ? line : 0;
    snprintf(t->note, sizeof(t->note), "%s", note ? note : "");
    tbx_invalidate();
}

int tb_text_get_marks(tb_text *t, usize *lines, int room)
{
    int n = 0;
    for (int i = 0; t && i < t->mark_count && n < room; i++)
        lines[n++] = t->marks[i];
    return n;
}

void tb_text_set_lit_line(tb_text *t, usize line)
{
    if (!t)
        return;
    t->lit_line = line;
    tbx_invalidate();
}

static int mark_of(tb_text *t, usize line)
{
    int mark = line == t->lit_line ? TBP_MARK_LIT : 0;
    for (int i = 0; i < t->mark_count; i++)
        if (t->marks[i] == line)
            return mark | TBP_MARK_STOP;
    return mark;
}

/* A click at a cell of the area; `mods` the GS_MOD_ keys held, `right`
 * if on the right half of the cell. */
void tbt_click(tb_text *t, int dr, int dc, int mods, bool right)
{
    u64 now = gs_uptime();
    bool again = t->clicks > 0 && now - t->click_time <= 500
              && dr == t->click_row && (dc - t->click_col <= 1 && t->click_col - dc <= 1);
    t->clicks = again && t->clicks < 3 ? t->clicks + 1 : 1;
    t->click_time = now;
    t->click_row = dr;
    t->click_col = dc;
    usize p = pos_at_cell(t, dr, dc, right);
    if (t->clicks == 1) {
        set_cursor(t, p, (mods & 1) != 0);   /* Shift */
    } else {
        if (t->clicks >= 3)
            line_at(t, p, &t->unit_from, &t->unit_to);
        else
            word_at(t, p, &t->unit_from, &t->unit_to);
        set_cursor(t, t->unit_from, false);
        set_cursor(t, t->unit_to, true);
    }
    t->goal_x = -1;
    t->merge = MERGE_NONE;
    changed_view(t);
}

/* The pointer moved to a cell while the press is held. */
void tbt_drag(tb_text *t, int dr, int dc, bool right)
{
    usize p = pos_at_cell(t, dr, dc, right);
    if (t->clicks >= 2)
        select_units(t, p);
    else
        set_cursor(t, p, true);
    t->goal_x = -1;
    t->merge = MERGE_NONE;
    changed_view(t);
}

/* Is there a row after the one starting at `p`? (A last line with no
 * newline has no empty row after it; one with a newline has.) */
static bool row_after(tb_text *t, usize p, int width, usize *next)
{
    struct row ri = layout(t, p, width);
    usize len = length(t);
    *next = ri.next;
    if (ri.next == p)
        return false;
    return ri.next < len || (len > 0 && at(t, len - 1) == '\n');
}

/* For the scroll pill: rows in all, and above the top, at this width. */
static void count_rows(tb_text *t, int width)
{
    if (t->rows_ok && t->rows_width == width && t->rows_top == t->top)
        return;
    usize p = 0, n = 0, above = 0, next, widest = 0;
    bool across = !(t->flags & TB_TEXT_WRAP);   /* each row is a line: how wide? */
    usize len = length(t);
    for (;;) {
        if (p == t->top)
            above = n;
        n++;
        if (across) {
            usize w = (usize)x_of(t, p, len);
            if (w > widest)
                widest = w;
        }
        if (!row_after(t, p, width, &next))
            break;
        p = next;
    }
    t->widest = widest;
    t->rows_all = n;
    t->rows_above = above;
    t->rows_width = width;
    t->rows_top = t->top;
    t->rows_ok = true;
}

/* Wrap off: cells across, the longest line and room for the cursor after
 * it (or as far as the view has slid, if further). */
static u64 text_full_width(tb_text *t)
{
    u64 full = (u64)t->widest + 1;
    if (t->left > 0 && full < (u64)t->left + (u64)t->view_width)
        full = (u64)t->left + (u64)t->view_width;
    return full;
}

/* For the pill's mouse: rows counted at the width last painted. */
void tbt_pill_count(tb_text *t)
{
    tb_control *c = t->control;
    if (t->view_width < 1 || t->view_rows < 1)
        return;
    t->top = row_start(t, t->top, t->view_width);
    count_rows(t, t->view_width);
    c->pill_total = t->rows_all;
    c->pill_first = t->rows_above;
    c->pill_shown = (u64)t->view_rows;
    if (!(t->flags & TB_TEXT_WRAP)) {       /* and the pill along the bottom */
        c->xpill_total = text_full_width(t);
        c->xpill_first = (u64)t->left;
        c->xpill_shown = (u64)t->view_width;
    }
}

bool tbt_left_to(tb_text *t, u64 n)
{
    if (t->view_width < 1 || (t->flags & (TB_TEXT_WRAP | TB_TEXT_SINGLE_LINE)))
        return false;
    tbt_pill_count(t);
    u64 full = (u64)t->widest + 1, most = full > (u64)t->view_width ? full - (u64)t->view_width : 0;
    if (n > most)
        n = most;
    t->by_hand = true;
    t->hand_cursor = t->cursor;
    t->hand_anchor = t->anchor;
    if ((int)n == t->left)
        return false;
    t->left = (int)n;
    tbx_invalidate();
    return true;
}

bool tbt_wheel_across(tb_text *t, int cells)
{
    i64 n = (i64)t->left + cells;
    return tbt_left_to(t, n < 0 ? 0 : (u64)n);
}

/* Row `n` (counted from 0, wrapped rows) at the top, as far as the last
 * row at the bottom; the view then stays put, as with the wheel. */
void tbt_top_row(tb_text *t, u64 n)
{
    tbt_pill_count(t);
    u64 last = t->rows_all > (usize)t->view_rows ? t->rows_all - (usize)t->view_rows : 0;
    if (n > last)
        n = last;
    if (n != t->rows_above) {
        /* From wherever is nearer: the top now, or the start. */
        usize p, next;
        u64 at;
        if (n >= t->rows_above) {
            p = t->top;
            at = t->rows_above;
        } else {
            p = 0;
            at = 0;
        }
        while (at < n && row_after(t, p, t->view_width, &next)) {
            p = next;
            at++;
        }
        set_top(t, p);
        tbx_invalidate();
    }
    t->by_hand = true;
    t->hand_cursor = t->cursor;
    t->hand_anchor = t->anchor;
}

/* The wheel: `rows` down (up if less than 0), as far as the last row at
 * the bottom. The view then stays put until the cursor moves or the
 * text changes. Returns true if it moved. */
bool tbt_wheel(tb_text *t, int rows)
{
    int shown = t->view_rows, width = t->view_width;
    if (shown < 1 || width < 1 || (t->flags & TB_TEXT_SINGLE_LINE))
        return false;
    usize was = t->top;
    t->top = row_start(t, t->top, width);
    for (; rows < 0 && t->top > 0; rows++)
        set_top(t, prev_row(t, t->top, width));
    for (; rows > 0; rows--) {
        /* Only if a row is hidden below the bottom one. */
        usize p = t->top, next = p;
        int i = 0;
        while (i < shown && row_after(t, p, width, &next)) {
            p = next;
            i++;
        }
        if (i < shown)
            break;
        row_after(t, t->top, width, &next);
        set_top(t, next);
    }
    t->by_hand = true;
    t->hand_cursor = t->cursor;
    t->hand_anchor = t->anchor;
    if (t->top == was)
        return false;
    tbx_invalidate();
    return true;
}

/* ---- Keys ---- */

static int keys(tb_text *t, int key, tb_event *e)
{
    int base = GS_KEY_BASE(key);
    bool shift = key & GS_KEY_SHIFT, ctrl = key & GS_KEY_CTRL;
    int rows, cols;
    area(t, &rows, &cols);
    int width = text_width(t);
    usize p = t->cursor, from = sel_from(t), to = sel_to(t);
    bool vertical = false;

    /* A text field leaves Return, Tab, Up and Down to the dialog. */
    if ((t->flags & TB_TEXT_SINGLE_LINE)
        && (base == GS_KEY_RETURN || base == GS_KEY_TAB
            || (base >= GS_KEY_UP && base <= GS_KEY_DOWN)
            || base == GS_KEY_PAGE_UP || base == GS_KEY_PAGE_DOWN))
        return 0;

    switch (base) {
    case GS_KEY_LEFT:
        p = ctrl ? word_left(t, p) : (!shift && from != to) ? from : prev_char(t, p);
        break;
    case GS_KEY_RIGHT:
        p = ctrl ? word_right(t, p) : (!shift && from != to) ? to : next_char(t, p);
        break;
    case GS_KEY_HOME:
        p = ctrl ? 0 : row_start(t, p, width);
        break;
    case GS_KEY_END:
        p = ctrl ? length(t) : pos_at_x(t, row_start(t, p, width), 1 << 30, width);
        break;
    case GS_KEY_UP:
    case GS_KEY_DOWN:
    case GS_KEY_PAGE_UP:
    case GS_KEY_PAGE_DOWN: {
        vertical = true;
        if (t->goal_x < 0)
            t->goal_x = x_of(t, row_start(t, p, width), p);
        int times = base == GS_KEY_UP || base == GS_KEY_DOWN ? 1 : (rows > 1 ? rows - 1 : 1);
        bool down = base == GS_KEY_DOWN || base == GS_KEY_PAGE_DOWN;
        for (int i = 0; i < times; i++) {
            p = down ? row_down(t, p, t->goal_x, width) : row_up(t, p, t->goal_x, width);
            if (times > 1) {                 /* a page: the view moves too */
                usize top = row_start(t, t->top, width);
                if (down) {
                    struct row ri = layout(t, top, width);
                    if (!(ri.ends_line && ri.end == length(t)))
                        set_top(t, ri.next);
                } else if (top > 0) {
                    set_top(t, prev_row(t, top, width));
                }
            }
        }
        break;
    }
    default:
        goto editing;
    }
    if (!vertical)
        t->goal_x = -1;
    set_cursor(t, p, shift);
    t->merge = MERGE_NONE;
    changed_view(t);
    return 1;

editing:
    if (ctrl || (key & GS_KEY_ALT))
        return 0;
    bool edit = true;
    if (base == GS_KEY_RETURN && !shift)
        new_line(t);
    else if (base == GS_KEY_TAB && !shift)
        tab(t);
    else if (base == GS_KEY_BACKSPACE)
        delete_back_or_forward(t, true);
    else if (base == GS_KEY_DELETE)
        delete_back_or_forward(t, false);
    else if ((key >= 32 && key < 127) || (key >= 0x80 && key <= 0xff)) {
        char c = (char)key;
        type(t, &c, 1);
    } else
        edit = false;
    if (!edit)
        return 0;
    t->goal_x = -1;
    changed_view(t);
    e->kind = TB_EVENT_TEXT;
    e->window = t->control->window;
    e->control = t->control;
    e->text = t;
    return 2;
}

/* 0 not used, 1 used, 2 used and *e filled (TB_EVENT_TEXT). A
 * read-only area moves and selects, and swallows typing. */
int tbt_key(tb_text *t, int key, tb_event *e)
{
    if (t->flags & TB_TEXT_READ_ONLY) {
        int base = GS_KEY_BASE(key);
        bool moving = base >= GS_KEY_UP && base <= GS_KEY_PAGE_DOWN;
        if (!moving) {
            bool typing = base == GS_KEY_RETURN || base == GS_KEY_BACKSPACE
                       || base == GS_KEY_DELETE || (key >= 32 && key < 127)
                       || (key >= 0x80 && key <= 0xff);
            return typing ? 1 : 0;           /* swallowed, so it doesn't leak out as a key */
        }
    }
    return keys(t, key, e);
}

/* ---- Painting ---- */

void tbt_paint(tb_text *t, int row, int col, int rows, int cols)
{
    if (rows < 1 || cols < 1)
        return;
    int g = gutter(t, cols);
    int width = cols - g;
    if (t->by_hand && t->cursor == t->hand_cursor && t->anchor == t->hand_anchor) {
        t->top = row_start(t, t->top, width);   /* wrapping may have moved */
    } else {
        t->by_hand = false;
        show_cursor(t, rows, width);
    }
    t->view_rows = rows;
    t->view_width = width;
    tb_window *w = t->control->window;
    bool focused = tbw_focus(w) == t->control && tb_front_window() == w;
    bool greyed = t->control->disabled;
    tbp->text_area(row, col, rows, cols, ((t->flags & TB_TEXT_SINGLE_LINE) ? TBP_FIELD : 0)
                   | (focused ? TBP_KEYS : 0) | (greyed ? TBP_AREA_GREYED : 0));
    /* The selection isn't shown at all when greyed out. */
    usize len = length(t), from = sel_from(t), to = greyed ? sel_from(t) : sel_to(t);
    usize p = t->top, line = t->top_line;
    int nd = digits(t->lines);
    bool code = (t->flags & TB_TEXT_CODE) && !(t->flags & TB_TEXT_HIDDEN);
    struct code scan = { 0, 0, TBP_CHAR_PLAIN, CODE_NORMAL, TBP_CHAR_PLAIN, 0 };

    for (int i = 0; i < rows; i++) {
        struct row ri = layout(t, p, width);
        if ((t->flags & TB_TEXT_LINE_NUMBERS) && (p == 0 || at(t, p - 1) == '\n')) {
            char num[24];
            snprintf(num, sizeof(num), "%*lu", nd + 1, line + 1);
            tbp->line_number(row + i, col, g, num, mark_of(t, line + 1), width);
        }
        /* The characters. */
        int x = 0;
        usize q = p;
        while (q < ri.end) {
            usize n;
            int cw;
            u32 c = shown_as(t, char_at(t, q, &n), x, &cw);
            bool sel = q >= from && q < to;
            int sx = x - t->left;
            if (sx >= 0 && sx < width) {
                u32 raw = at(t, q);
                int look = sel ? TBP_CHAR_SELECTED
                         : (raw < 32 && raw != '\t') || raw == 127 ? TBP_CHAR_CONTROL
                         : code ? code_look(t, &scan, q) : TBP_CHAR_PLAIN;
                int span = cw <= width - sx ? cw : width - sx;
                /* A tab, or a wide one cut off at the edge, is blank. */
                tbp->character(row + i, col + g + sx, span, c == ' ' || cw > span ? 0 : c, look);
            }
            x += cw;
            q += n;
        }
        /* The line's note, two cells after its end. */
        if (ri.ends_line && t->note_line == line + 1 && t->note[0]) {
            int nx = x + 2 - t->left;
            for (const u8 *s = (const u8 *)t->note; *s && nx < width;) {
                u32 c = *s++;
                if (c >= 0xc0) {                 /* UTF-8: two to four bytes */
                    int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1;
                    c &= 0x3f >> more;
                    while (more-- && (*s & 0xc0) == 0x80)
                        c = c << 6 | (*s++ & 0x3f);
                }
                if (nx >= 0)
                    tbp->character(row + i, col + g + nx, 1, c == ' ' ? 0 : c, TBP_CHAR_NOTE);
                nx++;
            }
        }
        /* A selected newline shows as one selected cell. */
        if (ri.ends_line && ri.end < len && ri.end >= from && ri.end < to) {
            int sx = x - t->left;
            if (sx >= 0 && sx < width)
                tbp->character(row + i, col + g + sx, 1, 0, TBP_CHAR_SELECTED);
        }
        /* The cursor. */
        if (focused && t->cursor >= p && (t->cursor < ri.next || (ri.next == len && t->cursor == len && ri.ends_line && ri.end == len))) {
            int cx = x_of(t, p, t->cursor) - t->left;
            bool away = t->by_hand && (cx < 0 || cx > width - 1);   /* slid out of sight by hand */
            if (cx > width - 1)
                cx = width - 1;
            if (cx < 0)
                cx = 0;
            if (!away)
                tbp->cursor(row + i, col + g + cx);
        }
        if (ri.ends_line)
            line++;
        if (ri.next == p || (ri.end == len && ri.ends_line))
            break;
        p = ri.next;
    }
    if (!(t->flags & TB_TEXT_SINGLE_LINE)) {
        /* Rows are counted only while the pill shows (or the mouse needs
         * them: tbt_pill_count); otherwise "unknown". */
        int alpha = tbc_pill_alpha(t->control, (u64)t->top, (u64)rows << 32 | (u64)width);
        if (alpha > 0)
            count_rows(t, width);
        bool known = alpha > 0;
        tbc_pill_draw(t->control, row, col, rows, cols, known ? (u64)t->rows_all : 0,
                      known ? (u64)t->rows_above : 0, (u64)rows, alpha);
        /* Wrap off: the pill along the bottom, over the text (not the line
         * numbers), when a line is wider than shows. */
        if (!(t->flags & TB_TEXT_WRAP)) {
            int xalpha = tbc_xpill_alpha(t->control, (u64)t->left, (u64)width);
            if (xalpha > 0)
                count_rows(t, width);
            u64 full = text_full_width(t);
            tbc_xpill_draw(t->control, row, col + g, rows, width, xalpha > 0 ? full : 0,
                           (u64)t->left, (u64)width, xalpha);
        }
    }
}

/* ---- Making one, and the calls programs use ---- */

/* A new text area on a control just made (NULL: none), or NULL with the
 * control taken away if there's no memory. */
static tb_text *text_on(tb_control *c, int flags)
{
    if (!c)
        return NULL;
    tb_text *t = calloc(1, sizeof(*t));
    char *buf = t ? malloc(4096) : NULL;
    if (!buf) {
        free(t);
        tb_dispose_control(c);
        return NULL;
    }
    t->cap = 4096;
    t->buf = buf;
    c->te = t;
    t->control = c;
    t->gap_end = t->cap;
    t->lines = 1;
    t->goal_x = -1;
    t->flags = flags;
    t->tab_width = 4;
    update_info(t);
    return t;
}

tb_text *tb_new_text(tb_window *w, int row, int column, int rows, int columns, int flags)
{
    return text_on(tbc_new(w, TBC_TEXT, row, column, rows, columns), flags);
}

tb_text *tb_new_text_at(tb_window *w, int x, int y, int width, int height, int flags)
{
    tb_text *t = text_on(tbc_new_at(w, TBC_TEXT), flags);
    if (t)
        tb_move_at(t->control, x, y, width, height);
    return t;
}

void tbt_free(tb_text *t)
{
    for (usize i = 0; i < t->nops; i++)
        free(t->ops[i].text);
    free(t->ops);
    free(t->buf);
    free(t);
}

void tb_dispose_text(tb_text *t)
{
    if (t)
        tb_dispose_control(t->control);
}

tb_control *tb_text_control(tb_text *t)
{
    return t->control;
}

tb_text *tb_control_text(tb_control *c)
{
    return c ? c->te : NULL;
}

bool tb_text_set(tb_text *t, const char *text, usize len)
{
    usize cap = len + 4096;
    char *b = malloc(cap);
    if (!b)
        return false;
    memcpy(b, text, len);
    if (t->flags & TB_TEXT_SINGLE_LINE)
        for (usize i = 0; i < len; i++)
            if (b[i] == '\n' || b[i] == '\r')
                b[i] = ' ';
    free(t->buf);
    t->buf = b;
    t->cap = cap;
    t->gap = len;
    t->gap_end = cap;
    t->cursor = t->anchor = t->top = 0;
    t->cursor_line = t->top_line = 0;
    t->lines = count_in(b, len) + 1;
    t->left = 0;
    t->goal_x = -1;
    t->by_hand = t->rows_ok = false;
    t->control->pill_seen = false;      /* new text: the pill shows there's more */
    forget_all(t);
    t->saved = state(t);
    t->merge = MERGE_NONE;
    changed_view(t);
    return true;
}

usize tb_text_length(tb_text *t)
{
    return length(t);
}

usize tb_text_get(tb_text *t, char *out, usize max)
{
    usize len = length(t);
    usize n = len < max ? len : max;
    memcpy(out, flat(t), n);
    if (n < max)
        out[n] = '\0';
    return len;
}

void tb_text_cursor(tb_text *t, usize *line, usize *column)
{
    usize col = 1;
    for (usize p = line_start(t, t->cursor); p < t->cursor; p = next_char(t, p))
        col++;
    if (line)
        *line = t->cursor_line + 1;
    if (column)
        *column = col;
}

usize tb_text_lines(tb_text *t)
{
    return t->lines;
}

usize tb_text_selected(tb_text *t)
{
    usize n = 0;
    for (usize p = sel_from(t); p < sel_to(t); p = next_char(t, p))
        n++;
    return n;
}

usize tb_text_get_selected(tb_text *t, char *out, usize max)
{
    usize from = sel_from(t), to = sel_to(t);
    usize n = to - from < max ? to - from : max;
    for (usize i = 0; i < n; i++)
        out[i] = (char)at(t, from + i);
    if (n < max)
        out[n] = '\0';
    return to - from;
}

void tb_text_select(tb_text *t, usize from, usize to)
{
    usize len = length(t);
    if (from > len) from = len;
    if (to > len) to = len;
    set_cursor(t, from, false);
    set_cursor(t, to, true);
    t->merge = MERGE_NONE;
    t->goal_x = -1;
    changed_view(t);
}

void tb_text_select_all(tb_text *t)
{
    tb_text_select(t, 0, length(t));
}

void tb_text_go_to_line(tb_text *t, usize line)
{
    if (line < 1)
        line = 1;
    usize p = 0, len = length(t);
    for (usize n = 1; n < line && p < len; p++)
        if (at(t, p) == '\n')
            n++;
    tb_text_select(t, p, p);
}

bool tb_text_insert(tb_text *t, const char *s, usize len)
{
    if (t->flags & TB_TEXT_READ_ONLY)
        return false;
    new_step(t);
    edit_delete(t, sel_from(t), sel_to(t));
    bool ok = edit_insert(t, t->cursor, s, len);
    t->goal_x = -1;
    changed_view(t);
    return ok;
}

int tb_text_get_flags(tb_text *t)
{
    return t->flags;
}

void tb_text_set_flags(tb_text *t, int flags)
{
    if (t->flags != flags) {
        t->flags = flags;
        t->left = 0;
        t->goal_x = -1;
        changed_view(t);
    }
}

void tb_text_set_tab_width(tb_text *t, int width)
{
    if (width < 1) width = 1;
    if (width > 16) width = 16;
    t->tab_width = width;
    tbx_invalidate();
}

/* ---- Cut, copy and paste ---- */

void tb_text_copy(tb_text *t)
{
    usize from = sel_from(t), to = sel_to(t);
    if (from == to || (t->flags & TB_TEXT_HIDDEN))
        return;
    char *s = copy_out(t, from, to);
    if (!s)
        return;
    struct gs_scrap_kind k = { "TXT", s, to - from };
    int err = gs_scrap_put(&k, 1);
    if (err == GS_OK || err == GS_ERR_TOO_BIG) {
        free(s);
        free(scrap);                         /* the Scrap has it now */
        scrap = NULL;
        scrap_len = 0;
        if (err == GS_ERR_TOO_BIG)           /* and keeps what it had (question 82) */
            tb_alert(TB_NOTE, "Too big to copy.", "OK");
        return;
    }
    free(scrap);
    scrap = s;
    scrap_len = to - from;
}

/* Can't reach the Scrap: not running, or no answer. */
static bool scrap_away(int err)
{
    return err != GS_OK && err != GS_ERR_NOT_FOUND;
}

bool tbt_scrap_has_text(void)
{
    struct gs_scrap_kind kinds[GS_SCRAP_KINDS];
    int n = gs_scrap_list(kinds, GS_SCRAP_KINDS);
    if (n < 0)
        return scrap_away(n) && scrap != NULL;
    for (int i = 0; i < n; i++)
        if (strcmp(kinds[i].type, "TXT") == 0)
            return true;
    return false;
}

/* A right click: the cursor goes there, unless it's on the selection. */
void tbt_right_click(tb_text *t, int dr, int dc, bool right)
{
    usize p = pos_at_cell(t, dr, dc, right);
    if (sel_from(t) != sel_to(t) && p >= sel_from(t) && p <= sel_to(t))
        return;
    set_cursor(t, p, false);
    t->goal_x = -1;
    t->merge = MERGE_NONE;
    changed_view(t);
}

void tb_text_cut(tb_text *t)
{
    if (sel_from(t) == sel_to(t) || (t->flags & (TB_TEXT_READ_ONLY | TB_TEXT_HIDDEN)))
        return;
    tb_text_copy(t);
    new_step(t);
    edit_delete(t, sel_from(t), sel_to(t));
    changed_view(t);
}

void tb_text_paste(tb_text *t)
{
    struct gs_scrap s;
    int err = gs_scrap_get("TXT", &s);
    if (err == GS_OK) {
        tb_text_insert(t, (const char *)s.data, s.length);
        gs_scrap_done(&s);
    } else if (scrap_away(err) && scrap) {
        tb_text_insert(t, scrap, scrap_len);
    }
}

/* ---- Undo and redo ---- */

bool tb_text_can_undo(tb_text *t) { return t->done > 0; }
bool tb_text_can_redo(tb_text *t) { return t->done < t->nops; }

void tb_text_undo(tb_text *t)
{
    if (!t->done)
        return;
    u32 s = t->ops[t->done - 1].step;
    while (t->done && t->ops[t->done - 1].step == s) {
        struct op *o = &t->ops[--t->done];
        if (o->kind == OP_INSERT) {
            raw_delete(t, o->pos, o->len);
            set_cursor(t, o->pos, false);
        } else {
            raw_insert(t, o->pos, o->text, o->len);
            set_cursor(t, o->pos + o->len, false);
        }
    }
    t->merge = MERGE_NONE;
    t->goal_x = -1;
    changed_view(t);
}

void tb_text_redo(tb_text *t)
{
    if (t->done == t->nops)
        return;
    u32 s = t->ops[t->done].step;
    while (t->done < t->nops && t->ops[t->done].step == s) {
        struct op *o = &t->ops[t->done++];
        if (o->kind == OP_INSERT) {
            raw_insert(t, o->pos, o->text, o->len);
            set_cursor(t, o->pos + o->len, false);
        } else {
            raw_delete(t, o->pos, o->len);
            set_cursor(t, o->pos, false);
        }
    }
    t->merge = MERGE_NONE;
    t->goal_x = -1;
    changed_view(t);
}

bool tb_text_changed(tb_text *t)
{
    return state(t) != t->saved;
}

void tb_text_saved(tb_text *t)
{
    t->saved = state(t);
    t->merge = MERGE_NONE;
}

/* ---- Find and replace ---- */

static u8 fold(u8 c)
{
    return c >= 'A' && c <= 'Z' ? (u8)(c + 32) : c;
}

static bool match(const char *s, const char *what, usize n, bool exact)
{
    if (exact)
        return memcmp(s, what, n) == 0;
    for (usize i = 0; i < n; i++)
        if (fold((u8)s[i]) != fold((u8)what[i]))
            return false;
    return true;
}

/* Where `what` next appears from `start` (going round to the beginning),
 * or -1. Going backwards, the last one before `start`. */
static i64 search(tb_text *t, const char *what, usize start, int flags)
{
    usize n = strlen(what), len = length(t);
    if (n == 0 || n > len)
        return -1;
    const char *s = flat(t);
    bool exact = flags & TB_FIND_MATCH_CASE;
    usize last = len - n;
    if (flags & TB_FIND_BACKWARDS) {
        for (usize i = 0; i <= last; i++) {          /* i steps back from start-1, round */
            usize p = (start + len * 2 - 1 - i) % (len + 1);
            if (p <= last && match(s + p, what, n, exact))
                return (i64)p;
        }
        return -1;
    }
    for (usize i = 0; i <= len; i++) {
        usize p = (start + i) % (len + 1);
        if (p <= last && match(s + p, what, n, exact))
            return (i64)p;
    }
    return -1;
}

bool tb_text_find(tb_text *t, const char *what, int flags)
{
    usize start = (flags & TB_FIND_BACKWARDS) ? sel_from(t) : sel_to(t);
    if (!(flags & TB_FIND_BACKWARDS) && sel_from(t) == sel_to(t))
        start = t->cursor;
    i64 at_pos = search(t, what, start, flags);
    if (at_pos < 0)
        return false;
    tb_text_select(t, (usize)at_pos, (usize)at_pos + strlen(what));
    return true;
}

usize tb_text_replace_all(tb_text *t, const char *what, const char *with, int flags)
{
    usize n = strlen(what), m = strlen(with), len = length(t);
    if (n == 0 || n > len || (t->flags & TB_TEXT_READ_ONLY))
        return 0;
    /* Find them all first, then change from the end backwards, so the
     * places found don't move. It undoes as one step. */
    usize *found = NULL, count = 0, room = 0;
    const char *s = flat(t);
    bool exact = flags & TB_FIND_MATCH_CASE;
    for (usize p = 0; p + n <= len; ) {
        if (match(s + p, what, n, exact)) {
            if (count == room) {
                room = room ? room * 2 : 64;
                usize *f = realloc(found, room * sizeof(usize));
                if (!f) {
                    free(found);
                    return 0;
                }
                found = f;
            }
            found[count++] = p;
            p += n;
        } else {
            p++;
        }
    }
    if (count) {
        new_step(t);
        for (usize i = count; i-- > 0; ) {
            edit_delete(t, found[i], found[i] + n);
            edit_insert(t, found[i], with, m);
        }
        set_cursor(t, t->cursor, false);
        t->goal_x = -1;
        changed_view(t);
    }
    free(found);
    return count;
}
