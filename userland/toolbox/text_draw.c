/* The text back end's drawing calls: each thing the managers ask for
 * (tb_private.h, "Drawing calls"), as characters and blocks of colour in
 * the screen grid (text_screen.c). The look is Paul's (5 Dec 2026):
 * square blocks of colour, no brackets; check boxes and radio buttons as
 * symbols; the rainbow strip along the top. */

#include "tb_private.h"

static const int rainbow[6] = { TB_GREEN, TB_YELLOW, TB_ORANGE, TB_RED, TB_PURPLE, TB_BLUE };

static int width_of(const char *s)
{
    int w = 0;
    while (*s)
        w += tbx_char_width(tbx_utf8_next(&s));
    return w;
}

static void encode(u32 c, char *s)
{
    if (c < 0x80) {
        *s++ = (char)c;
    } else if (c < 0x800) {
        *s++ = (char)(0xc0 | (c >> 6));
        *s++ = (char)(0x80 | (c & 0x3f));
    } else if (c < 0x10000) {
        *s++ = (char)(0xe0 | (c >> 12));
        *s++ = (char)(0x80 | ((c >> 6) & 0x3f));
        *s++ = (char)(0x80 | (c & 0x3f));
    } else {
        *s++ = (char)(0xf0 | (c >> 18));
        *s++ = (char)(0x80 | ((c >> 12) & 0x3f));
        *s++ = (char)(0x80 | ((c >> 6) & 0x3f));
        *s++ = (char)(0x80 | (c & 0x3f));
    }
    *s = '\0';
}

static void clear(void)
{
    tbx_clear(TB_DEFAULT);
    tbx_cursor(-1, 0);
}

/* ---- Window frames ---- */

static void full_frame(int rows, int cols, int t, const char *title, const char *info,
                       int keys_row, const char *keys)
{
    tbx_fill(0, 0, rows, cols, ' ', TB_DEFAULT, TB_DEFAULT, 0);
    for (int i = 0; i < 6; i++) {
        int from = cols * i / 6, to = cols * (i + 1) / 6;
        tbx_fill(0, from, 1, to - from, 0x2584, rainbow[i], TB_DEFAULT, 0);   /* ▄ */
    }
    tbx_fill(t, 0, 1, cols, 0x2500, TB_GREY, TB_DEFAULT, 0);
    int used = tbx_text(t, 4, cols - 8, " ", TB_DEFAULT, TB_DEFAULT, 0);
    used += tbx_text(t, 4 + used, cols - 8 - used, title, TB_WHITE, TB_DEFAULT, TB_BOLD);
    tbx_text(t, 4 + used, 1, " ", TB_DEFAULT, TB_DEFAULT, 0);
    if (info[0])
        tbx_text(t + 1, 1, cols - 2, info, TB_GREY, TB_DEFAULT, 0);
    if (keys_row >= 0) {
        tbx_fill(keys_row - 1, 0, 1, cols, 0x2500, TB_GREY, TB_DEFAULT, 0);
        tbx_text(keys_row, 1, cols - 2, keys, TB_YELLOW, TB_DEFAULT, 0);
    }
}

static void floating_frame(int top, int left, int height, int width, int title_row,
                           const char *title, const char *info, int keys_row, const char *keys)
{
    tbx_fill(top, left, height, width, ' ', TB_DEFAULT, TB_DEFAULT, 0);
    tbx_box(top, left, height, width, TB_WHITE);
    int inner = width - 2;
    for (int i = 0; i < 6; i++) {
        int from = inner * i / 6, to = inner * (i + 1) / 6;
        tbx_fill(top + 1, left + 1 + from, 1, to - from, ' ', TB_DEFAULT, rainbow[i], 0);
    }
    tbx_text(title_row, left + 3, width - 6, title, TB_WHITE, TB_DEFAULT, TB_BOLD);
    if (info[0])
        tbx_text(title_row + 1, left + 3, width - 6, info, TB_GREY, TB_DEFAULT, 0);
    if (keys_row >= 0)
        tbx_text(keys_row, left + 3, width - 6, keys, TB_YELLOW, TB_DEFAULT, 0);
}

/* ---- Menus ---- */

static void menu_bar(int row, int cols)
{
    tbx_fill(row, 0, 1, cols, ' ', TB_DEFAULT, TB_DEFAULT, 0);
}

/* An open menu's title is a blue block, a space wider on each side. */
static int menu_title(int row, int col, int max, const char *title, bool open)
{
    if (open)
        tbx_fill(row, col - 1, 1, width_of(title) + 2, ' ', TB_DEFAULT, TB_BLUE, 0);
    return tbx_text(row, col, max, title, open ? TB_BLACK : TB_WHITE,
                    open ? TB_BLUE : TB_DEFAULT, 0);
}

static void menu_box(int top, int left, int rows, int width)
{
    tbx_fill(top, left, rows + 2, width, ' ', TB_DEFAULT, TB_DEFAULT, 0);
    tbx_box(top, left, rows + 2, width, TB_WHITE);
}

static void menu_separator(int row, int left, int width)
{
    tbx_fill(row, left, 1, 1, 0x251c, TB_WHITE, TB_DEFAULT, 0);              /* ├ */
    tbx_fill(row, left + 1, 1, width - 2, 0x2500, TB_GREY, TB_DEFAULT, 0);   /* ─ */
    tbx_fill(row, left + width - 1, 1, 1, 0x2524, TB_WHITE, TB_DEFAULT, 0);  /* ┤ */
}

/* │ ✓ text…   ^S │ */
static void menu_item(int row, int left, int width, const char *text, bool ticked,
                      int shortcut, bool lit, bool disabled)
{
    int bg = lit ? TB_BLUE : TB_DEFAULT;
    int fg = lit ? TB_BLACK : disabled ? TB_DARK_GREY : TB_DEFAULT;
    tbx_fill(row, left + 1, 1, width - 2, ' ', TB_DEFAULT, bg, 0);
    if (ticked)
        tbx_text(row, left + 2, 1, "\xe2\x9c\x93", lit ? TB_BLACK : TB_GREEN, bg, 0);   /* ✓ */
    tbx_text(row, left + 4, width - 6, text, fg, bg, 0);
    if (shortcut) {
        char k[3] = { '^', (char)shortcut, '\0' };
        tbx_text(row, left + width - 4, 2, k, lit ? TB_BLACK : TB_GREY, bg, 0);
    }
}

static void more(int row, int col, bool down, bool on_dropdown)
{
    tbx_text(row, col, 1, down ? "\xe2\x96\xbe" : "\xe2\x96\xb4",        /* ▾ ▴ */
             TB_GREY, on_dropdown ? TB_DARK_GREY : TB_DEFAULT, 0);
}

/* ---- Alerts ---- */

static void alert_box(int top, int left, int height, int width, int kind)
{
    static const int kind_colour[3] = { TB_BLUE, TB_YELLOW, TB_RED };
    static const char *const kind_sign[3] = { "i", "!", "x" };
    int colour = kind_colour[kind];
    tbx_fill(top, left, height, width, ' ', TB_DEFAULT, TB_DEFAULT, 0);
    tbx_box(top, left, height, width, TB_WHITE);
    tbx_fill(top + 1, left + 1, 1, width - 2, ' ', TB_DEFAULT, colour, 0);
    tbx_text(top + 3, left + 3, 1, kind_sign[kind], colour, TB_DEFAULT, TB_BOLD);
}

static int message(int row, int col, int max, const char *text)
{
    return tbx_text(row, col, max, text, TB_DEFAULT, TB_DEFAULT, 0);
}

/* ---- Controls ---- */

static int label(int row, int col, int max, const char *text, int colour, bool greyed)
{
    return tbx_text(row, col, max, text, greyed ? TB_DIM_GREY : colour, TB_DEFAULT, 0);
}

static int tab(int row, int col, int max, const char *name, bool current, bool greyed)
{
    int colour = greyed ? TB_DIM_GREY : current ? TB_WHITE : TB_GREY;
    return tbx_text(row, col, max, name, colour, TB_DEFAULT,
                    current && !greyed ? TB_UNDERLINE | TB_BOLD : 0);
}

static void bar(int row, int col, int cols, int value, int colour)
{
    char percent[8];
    snprintf(percent, sizeof(percent), " %3d%%", value);
    int width = cols - 5;
    if (width < 1)
        width = 1;
    int fill = value * width / 100;
    tbx_fill(row, col, 1, fill, 0x2588, colour, TB_DEFAULT, 0);                 /* █ */
    tbx_fill(row, col + fill, 1, width - fill, 0x2591, TB_GREY, TB_DEFAULT, 0); /* ░ */
    tbx_text(row, col + width, cols - width, percent, TB_DEFAULT, TB_DEFAULT, 0);
}

/* Buttons and drop-downs are blocks of colour: grey, the default blue, the
 * one with the keys white, and greyed-out ones dark with dim words. */
static void block_colours(int state, int *fg, int *bg)
{
    if (state & TBP_GREYED)       { *fg = TB_DIM_GREY; *bg = TB_DARKER_GREY; }
    else if (state & TBP_LIT)     { *fg = TB_BLACK;    *bg = TB_WHITE; }
    else if (state & TBP_DEFAULT) { *fg = TB_BLACK;    *bg = TB_BLUE; }
    else                          { *fg = TB_WHITE;    *bg = TB_DARK_GREY; }
}

static int button(int row, int col, int cols, const char *name, int state)
{
    char b[80];
    snprintf(b, sizeof(b), " %s ", name ? name : "");
    int fg, bg;
    block_colours(state, &fg, &bg);
    return tbx_text(row, col, cols, b, fg, bg, 0);
}

static void edge_tab(int row, int col, int rows, bool open)
{
    for (int r = 0; r < (rows > 0 ? rows : 1); r++)
        tbx_text(row + r, col, 1, r == rows / 2 ? (open ? "<" : ">") : " ", TB_BLACK, TB_LIGHT_GREY, 0);
}

/* Check boxes and radio buttons are symbols, not blocks, so ones stacked
 * under each other never join into a bar: the symbol, a space, then the
 * name, which turns into a white block while it has the keys. */
static int choice(int row, int col, int cols, bool radio, bool on, const char *name, int state)
{
    if (cols <= 0)
        return 0;
    bool lit = state & TBP_LIT, greyed = state & TBP_GREYED;
    const char *symbol = radio ? (on ? "\xe2\x97\x89" : "\xe2\x97\x8b")   /* ◉ ○ */
                               : (on ? "\xe2\x98\x91" : "\xe2\x98\x90");  /* ☑ ☐ */
    int sym = greyed ? TB_DIM_GREY : lit ? TB_WHITE : TB_LIGHT_GREY;
    int x = tbx_text(row, col, cols, symbol, sym, TB_DEFAULT, 0);
    char b[72];
    snprintf(b, sizeof(b), "  %s ", name);         /* the space, then " name " */
    if (lit) {
        x += tbx_text(row, col + x, cols - x, " ", TB_DEFAULT, TB_DEFAULT, 0);
        x += tbx_text(row, col + x, cols - x, b + 1, TB_BLACK, TB_WHITE, 0);
    } else {
        x += tbx_text(row, col + x, cols - x, b, greyed ? TB_DIM_GREY : TB_DEFAULT,
                      TB_DEFAULT, 0);
    }
    return x;
}

/* A closed drop-down: a block like a button, the choice and an arrow. */
static void dropdown(int row, int col, int cols, const char *name, int state)
{
    char b[80];
    int fg, bg;
    block_colours(state & ~TBP_DEFAULT, &fg, &bg);
    if ((state & TBP_NONE) && !(state & TBP_GREYED))
        fg = TB_GREY;
    tbx_fill(row, col, 1, cols, ' ', fg, bg, 0);
    snprintf(b, sizeof(b), " %s", name);
    tbx_text(row, col, cols - 2, b, fg, bg, 0);
    tbx_text(row, col + cols - 2, 1, "\xe2\x96\xbe", fg, bg, 0);            /* ▾ */
}

/* A row of an open drop-down's menu: a tick by the current choice. */
/* Text with the letters matching tbx_match in blue (on a plain
 * background only: on the blue highlight they'd vanish). */
static int lit_text(int row, int col, int max, const char *text, int fg, int bg)
{
    const char *m = bg != TB_BLUE && text ? tbx_find_match(text, tbx_match) : NULL;
    if (!m)
        return tbx_text(row, col, max, text, fg, bg, 0);
    char part[256];
    usize a = (usize)(m - text), b = a + strlen(tbx_match);
    int used = 0;
    for (int i = 0; i < 3 && used < max; i++) {
        usize from = i == 0 ? 0 : i == 1 ? a : b, to = i == 0 ? a : i == 1 ? b : strlen(text);
        usize n = to - from < sizeof(part) - 1 ? to - from : sizeof(part) - 1;
        memcpy(part, text + from, n);
        part[n] = '\0';
        if (n)
            used += tbx_text(row, col + used, max - used, part, i == 1 ? TB_BLUE : fg, bg, 0);
    }
    return used;
}

static void dropdown_item(int row, int left, int width, const char *name, bool ticked, bool lit)
{
    int bg = lit ? TB_BLUE : TB_DARK_GREY, fg = lit ? TB_BLACK : TB_WHITE;
    tbx_fill(row, left, 1, width, ' ', fg, bg, 0);
    tbx_text(row, left + 1, 1, ticked ? "\xe2\x9c\x93" : " ", fg, bg, 0);   /* ✓ */
    lit_text(row, left + 3, width - 4, name, fg, bg);
}

/* Lists: the highlight is blue on the list with the keys, grey on one
 * without; greyed-out lists are dim. A cell's own colour shows only on
 * a row that isn't highlighted. */
static int row_background(int look)
{
    switch (look) {
    case TBP_ROW_CHOSEN:      return TB_BLUE;
    case TBP_ROW_CHOSEN_AWAY: return TB_DARK_GREY;
    case TBP_ROW_GREY_CHOSEN: return TB_DARKER_GREY;
    default:                  return TB_DEFAULT;
    }
}

static int row_colour(int look)
{
    switch (look) {
    case TBP_ROW_HEADING:     return TB_GREY;
    case TBP_ROW_CHOSEN:      return TB_BLACK;
    case TBP_ROW_CHOSEN_AWAY: return TB_WHITE;
    case TBP_ROW_GREY:
    case TBP_ROW_GREY_CHOSEN: return TB_DIM_GREY;
    default:                  return TB_DEFAULT;
    }
}

static void list_row(int row, int col, int cols, int look)
{
    tbx_fill(row, col, 1, cols, ' ', TB_DEFAULT, row_background(look), 0);
}

/* Text has no room for icons: they take no columns. */
static int list_icon(int row, int col, const struct ink_picture *icon, int look)
{
    (void)row; (void)col; (void)icon; (void)look;
    return 0;
}

static int list_cell(int row, int col, int max, const char *text, int colour, int look)
{
    int bg = row_background(look);
    int fg = colour && bg == TB_DEFAULT ? colour : row_colour(look);
    if (look == TBP_ROW_HEADING)
        return tbx_text(row, col, max, text, fg, bg, 0);
    return lit_text(row, col, max, text, fg, bg);
}

/* ---- Text areas ----
 * A text field is a dark block, a shade lighter with the keys. The
 * selection is blue with the keys, grey without (as in lists). The area's
 * colours hold for the characters drawn after it. */
static int base_fg, base_bg, sel_fg, sel_bg;

static void text_area(int row, int col, int rows, int cols, int look)
{
    bool field = look & TBP_FIELD, keys = look & TBP_KEYS;
    base_bg = !field ? TB_DEFAULT : keys ? TB_DARK_GREY : TB_DARKER_GREY;
    base_fg = (look & TBP_AREA_GREYED) ? TB_DIM_GREY : field ? TB_WHITE : TB_DEFAULT;
    sel_fg = keys ? TB_BLACK : TB_WHITE;
    sel_bg = keys ? TB_BLUE : TB_DARK_GREY;
    tbx_fill(row, col, rows, cols, ' ', base_fg, base_bg, 0);
}

/* The spaces either side of a field are part of its block. */
static void field_ends(int row, int col, int cols, int look)
{
    bool greyed = look & TBP_AREA_GREYED;
    int bg = (look & TBP_KEYS) && !greyed ? TB_DARK_GREY : TB_DARKER_GREY;
    if (look & (TBP_COMBO | TBP_SEARCH))   /* the whole block: the words don't fill it */
        tbx_fill(row, col - 1, 1, cols + 2, ' ', TB_DEFAULT, bg, 0);
    tbx_fill(row, col - 1, 1, 1, ' ', TB_DEFAULT, bg, 0);
    tbx_fill(row, col + cols, 1, 1, ' ', TB_DEFAULT, bg, 0);
    int mark = greyed ? TB_DIM_GREY : TB_BLUE;
    if (look & TBP_COMBO)
        tbx_text(row, col + cols - 1, 1, "\xe2\x96\xbe", mark, bg, 0);            /* ▾ */
    if (look & TBP_SEARCH)
        tbx_text(row, col, 1, "/", TB_GREY, bg, 0);           /* as vi and less search */
    if ((look & TBP_CLEAR) && !greyed)
        tbx_text(row, col + cols - 1, 1, "x", TB_GREY, bg, 0);
}

/* In text: a stop point's number in red, a paused line's in yellow. */
static void line_number(int row, int col, int width, const char *number, int mark, int text_cols)
{
    (void)text_cols;
    int colour = (mark & TBP_MARK_LIT) ? TB_YELLOW : (mark & TBP_MARK_STOP) ? TB_RED : TB_GREY;
    tbx_text(row, col, width, number, colour, TB_DEFAULT, 0);
}

static void character(int row, int col, int span, u32 ch, int look)
{
    int colour = look == TBP_CHAR_SELECTED ? sel_fg
               : look == TBP_CHAR_CONTROL || look == TBP_CHAR_COMMENT ? TB_GREY
               : look == TBP_CHAR_KEYWORD ? TB_PURPLE
               : look == TBP_CHAR_CALL ? TB_BLUE
               : look == TBP_CHAR_STRING ? TB_GREEN
               : look == TBP_CHAR_NUMBER || look == TBP_CHAR_NOTE ? TB_YELLOW : base_fg;
    int bg = look == TBP_CHAR_SELECTED ? sel_bg : base_bg;
    if (!ch) {
        tbx_fill(row, col, 1, span, ' ', colour, bg, 0);
    } else {
        char s[5];
        encode(ch, s);
        tbx_text(row, col, span, s, colour, bg, 0);
    }
}

/* Text has no scroll pill: its lists and text areas show as before. */
/* Cells are the screen's: a text window's controls all count from 0, 0. */
static void no_origin(float x, float y)
{
    (void)x;
    (void)y;
}

static void no_scroll_pill(float x, float y, float w, float h, int alpha, u32 glow)
{
    (void)x; (void)y; (void)w; (void)h; (void)alpha; (void)glow;
}

const struct tbp_drawing tbp_text_drawing = {
    .clear = clear,
    .cursor = tbx_cursor,
    .full_frame = full_frame,
    .floating_frame = floating_frame,
    .menu_bar = menu_bar,
    .menu_title = menu_title,
    .menu_box = menu_box,
    .menu_separator = menu_separator,
    .menu_item = menu_item,
    .more = more,
    .alert_box = alert_box,
    .message = message,
    .label = label,
    .tab = tab,
    .bar = bar,
    .button = button,
    .edge_tab = edge_tab,
    .choice = choice,
    .dropdown = dropdown,
    .dropdown_item = dropdown_item,
    .list_row = list_row,
    .list_cell = list_cell,
    .list_icon = list_icon,
    .text_area = text_area,
    .field_ends = field_ends,
    .line_number = line_number,
    .character = character,
    .scroll_pill = no_scroll_pill,
    .origin = no_origin,
};

const struct tbp_drawing *tbp = &tbp_text_drawing;
