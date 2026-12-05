/* The Toolbox's Control Manager, text version (text areas are
 * TextEdit's, in textedit.c; keys are handled in window.c).
 *
 *   Tabs       Tasks  Shells  Activity    the current one white and underlined
 *   List       rows with a blue highlight bar, columns, a grey heading row
 *   Bar        ██████░░░░  60%
 *   Label      text
 *   Button     [ Cancel ]  [< Find >]     the default has < >
 *   Check box  [x] Match case
 *   Radio set  (•) Down  ( ) Up
 *   Text field [notes.txt____]            a one-line TextEdit area
 *   Pop-up      sam ▾                     opens a small menu of choices
 *
 * The control with the keys shows black on blue (a text field shows its
 * cursor and white brackets instead). */

#include "tb_private.h"

tb_control *tbc_new(tb_window *w, int kind, int row, int col, int rows, int cols)
{
    tb_control *c = calloc(1, sizeof(*c));
    if (!c)
        return NULL;
    c->kind = kind;
    c->window = w;
    c->row = row;
    c->column = col;
    c->rows = rows;
    c->columns = cols;
    c->colour = TB_DEFAULT;
    tb_control **p = &w->controls;
    while (*p)
        p = &(*p)->next;
    *p = c;
    tbx_invalidate();
    return c;
}

/* The width of some UTF-8 text in columns. */
static int text_width(const char *s, const char *end)
{
    int w = 0;
    while (*s && (!end || s < end))
        w += tbx_char_width(tbx_utf8_next(&s));
    return w;
}

/* Frees a control and everything it owns. It must already be off its
 * window's list (window.c does that). */
static tb_control *pop;              /* the pop-up whose menu is open */
static int pop_pick, pop_top;

void tbc_free(tb_control *c)
{
    if (pop == c)
        pop = NULL;
    free(c->text);
    free(c->headings);
    for (int i = 0; i < c->count; i++)
        free(c->items[i].text);
    free(c->items);
    if (c->te)
        tbt_free(c->te);
    free(c);
}

tb_control *tb_new_label(tb_window *w, int row, int col, int cols, const char *text)
{
    tb_control *c = tbc_new(w, TBC_LABEL, row, col, 1, cols);
    if (c)
        c->text = tbx_strdup(text);
    return c;
}

tb_control *tb_new_tabs(tb_window *w, int row, int col, const char *names)
{
    /* Its width: the names, two spaces apart. */
    int width = text_width(names, NULL);
    for (const char *s = names; *s; s++)
        if (*s == '|')
            width += 1;              /* "|" counts 1 already: two spaces */
    tb_control *c = tbc_new(w, TBC_TABS, row, col, 1, width);
    if (c)
        c->text = tbx_strdup(names);
    return c;
}

tb_control *tb_new_bar(tb_window *w, int row, int col, int cols)
{
    return tbc_new(w, TBC_BAR, row, col, 1, cols);
}

/* Counts the |-separated names in `names`. */
static int count_names(const char *names)
{
    int n = 1;
    for (const char *s = names; *s; s++)
        n += *s == '|';
    return n;
}

/* Copies the n-th |-separated name into out. */
static void nth_name(const char *names, int n, char *out, usize max)
{
    const char *s = names;
    for (int i = 0; i < n && s; i++) {
        s = strchr(s, '|');
        if (s)
            s++;
    }
    usize len = 0;
    if (s)
        while (s[len] && s[len] != '|')
            len++;
    if (len >= max)
        len = max - 1;
    if (s)
        memcpy(out, s, len);
    out[len] = '\0';
}

tb_control *tb_new_button(tb_window *w, int row, int col, const char *name, int flags)
{
    tb_control *c = tbc_new(w, TBC_BUTTON, row, col, 1, 0);
    if (c) {
        c->text = tbx_strdup(name);
        c->flags = flags;
        c->columns = tbc_button_width(c);
    }
    return c;
}

tb_control *tb_new_check(tb_window *w, int row, int col, const char *name)
{
    tb_control *c = tbc_new(w, TBC_CHECK, row, col, 1, 4 + text_width(name, NULL));
    if (c)
        c->text = tbx_strdup(name);
    return c;
}

/* Across: "(•) Spaces  ( ) Tabs". Down: one to a row. */
static void radio_size(tb_control *c)
{
    int n = count_names(c->text), widest = 0, across = 0;
    for (int i = 0; i < n; i++) {
        char name[64];
        nth_name(c->text, i, name, sizeof(name));
        int w = 4 + text_width(name, NULL);
        widest = w > widest ? w : widest;
        across += w + (i ? 2 : 0);
    }
    bool down = c->flags & TB_RADIO_DOWN;
    c->rows = down ? n : 1;
    c->columns = down ? widest : across;
}

tb_control *tb_new_radio(tb_window *w, int row, int col, const char *names, int flags)
{
    tb_control *c = tbc_new(w, TBC_RADIO, row, col, 1, 1);
    if (c) {
        c->text = tbx_strdup(names);
        c->flags = flags;
        if (c->text)
            radio_size(c);
    }
    return c;
}

/* The text area sits inside the brackets, so it's 2 narrower. */
tb_control *tb_new_field(tb_window *w, int row, int col, int cols, const char *text)
{
    if (cols < 3)
        cols = 3;
    tb_text *t = tb_new_text(w, row, col + 1, 1, cols - 2, TB_TEXT_SINGLE_LINE);
    if (!t)
        return NULL;
    if (text)
        tb_text_set(t, text, strlen(text));
    return tbt_control(t);
}

/* ---- Pop-ups ---- */

static int popup_count(tb_control *c)
{
    return c->text && c->text[0] ? count_names(c->text) : 0;
}

/* " name ▾ ": the widest name, a space either side, and the arrow. */
static void popup_size(tb_control *c)
{
    if (!c->fit)
        return;
    int widest = 4;                      /* "none" */
    for (int i = 0; i < popup_count(c); i++) {
        char name[64];
        nth_name(c->text, i, name, sizeof(name));
        int w = text_width(name, NULL);
        widest = w > widest ? w : widest;
    }
    c->columns = widest + 4;
}

tb_control *tb_new_popup(tb_window *w, int row, int col, int cols, const char *names)
{
    tb_control *c = tbc_new(w, TBC_POPUP, row, col, 1, cols);
    if (c) {
        c->text = tbx_strdup(names ? names : "");
        c->fit = cols <= 0;
        popup_size(c);
    }
    return c;
}

void tb_popup_name(tb_control *c, char *out, usize max)
{
    if (!max)
        return;
    out[0] = '\0';
    if (c && c->kind == TBC_POPUP && c->value < popup_count(c))
        nth_name(c->text, c->value, out, max);
}

int tbc_popup_open(tb_control *c, tb_event *e)
{
    (void)e;
    if (popup_count(c) == 0) {
        print("\a");
        return 1;
    }
    pop = c;
    pop_pick = c->value;
    pop_top = 0;
    tbx_invalidate();
    return 1;
}

#define POPUP_ROWS 8

int tbc_popup_key(int key, tb_event *e)
{
    if (!pop)
        return 0;
    tb_control *c = pop;
    if (c->hidden || c->disabled || tb_front_window() != c->window || popup_count(c) == 0) {
        pop = NULL;
        tbx_invalidate();
        return 0;
    }
    int n = popup_count(c), base = GS_KEY_BASE(key);
    tbx_invalidate();
    switch (base) {
    case GS_KEY_UP:        if (pop_pick > 0) pop_pick--; return 1;
    case GS_KEY_DOWN:      if (pop_pick < n - 1) pop_pick++; return 1;
    case GS_KEY_HOME:
    case GS_KEY_PAGE_UP:   pop_pick = 0; return 1;
    case GS_KEY_END:
    case GS_KEY_PAGE_DOWN: pop_pick = n - 1; return 1;
    case GS_KEY_TAB:
        pop = NULL;
        return 0;                        /* closed: Tab moves on as usual */
    }
    if (key == GS_KEY_ESCAPE) {
        pop = NULL;
        return 1;
    }
    if (key == GS_KEY_RETURN || key == ' ') {
        pop = NULL;
        if (pop_pick == c->value)
            return 1;
        c->value = pop_pick;
        e->kind = TB_EVENT_CONTROL;
        e->control = c;
        e->window = c->window;
        e->item = c->value;
        return 2;
    }
    if (key > ' ' && key < 127) {        /* the next name starting with it */
        for (int k = 1; k <= n; k++) {
            int i = (pop_pick + k) % n;
            char name[64];
            nth_name(c->text, i, name, sizeof(name));
            if ((name[0] | 0x20) == (key | 0x20)) {
                pop_pick = i;
                break;
            }
        }
        return 1;
    }
    return 1;                            /* anything else: ignored while open */
}

/* The open menu: under the pop-up (or above it, if there's no room),
 * a tick by the current choice, the highlight blue. */
void tbc_paint_popup_menu(void)
{
    if (!pop || pop->hidden || tb_front_window() != pop->window)
        return;
    tb_control *c = pop;
    int n = popup_count(c);
    if (!n)
        return;
    int screen_rows, screen_cols;
    tbx_size(&screen_rows, &screen_cols);
    int widest = 0;
    for (int i = 0; i < n; i++) {
        char name[64];
        nth_name(c->text, i, name, sizeof(name));
        int w = text_width(name, NULL);
        widest = w > widest ? w : widest;
    }
    int width = widest + 5;              /* "✓ name  " */
    if (width < c->columns)
        width = c->columns;
    int rows = n < POPUP_ROWS ? n : POPUP_ROWS;
    int top = c->at_row + 1;
    if (top + rows > screen_rows)
        top = c->at_row - rows;
    if (top < 0)
        top = 0;
    int left = c->at_column;
    if (left + width > screen_cols)
        left = screen_cols - width;
    if (left < 0)
        left = 0;
    if (pop_pick < pop_top)
        pop_top = pop_pick;
    if (pop_pick >= pop_top + rows)
        pop_top = pop_pick - rows + 1;

    tbx_cursor(-1, 0);
    for (int r = 0; r < rows; r++) {
        int i = pop_top + r;
        char name[64], line[80];
        nth_name(c->text, i, name, sizeof(name));
        bool lit = i == pop_pick;
        int bg = lit ? TB_BLUE : TB_DARK_GREY, fg = lit ? TB_BLACK : TB_WHITE;
        tbx_fill(top + r, left, 1, width, ' ', fg, bg, 0);
        snprintf(line, sizeof(line), "%s %s", i == c->value ? "\xe2\x9c\x93" : " ", name);  /* ✓ */
        tbx_text(top + r, left + 1, width - 2, line, fg, bg, 0);
    }
    if (pop_top > 0)
        tbx_text(top, left + width - 1, 1, "\xe2\x96\xb4", TB_GREY, TB_DARK_GREY, 0);
    if (pop_top + rows < n)
        tbx_text(top + rows - 1, left + width - 1, 1, "\xe2\x96\xbe", TB_GREY, TB_DARK_GREY, 0);
}

bool tbc_field(tb_control *c)
{
    return c && c->kind == TBC_TEXT && (tb_text_get_flags(c->te) & TB_TEXT_SINGLE_LINE);
}

int tbc_button_width(tb_control *c)
{
    bool deflt = tbw_default_button(c->window) == c || (c->flags & TB_BUTTON_DEFAULT);
    (void)deflt;                     /* every button is " name ", default or not */
    return text_width(c->text ? c->text : "", NULL) + 2;
}

int tbc_button_number(tb_control *c)
{
    int n = 0;
    for (tb_control *k = c->window->controls; k && k != c; k = k->next)
        n += k->kind == TBC_BUTTON;
    return n;
}

void tb_focus(tb_control *c)
{
    if (!c || c->hidden || !tbc_takes_keys(c))
        return;
    c->window->focus = c;
    if (tbc_field(c))
        tb_text_select_all(c->te);
    tbx_invalidate();
}

tb_control *tb_get_focus(tb_window *w)
{
    return w ? tbw_focus(w) : NULL;
}

tb_control *tb_new_list(tb_window *w, int row, int col, int rows, int cols,
                        const char *headings, const int *widths)
{
    tb_control *c = tbc_new(w, TBC_LIST, row, col, rows, cols);
    if (!c)
        return NULL;
    if (headings)
        c->headings = tbx_strdup(headings);
    /* As many columns as there are widths, up to the last (0 or not). */
    c->ncolumns = 1;
    if (widths) {
        int n = 0;
        while (n < 7 && widths[n] > 0)
            n++;
        for (int i = 0; i < n; i++)
            c->widths[i] = widths[i];
        c->ncolumns = n + 1;
    }
    return c;
}

/* ---- Values ---- */

int tb_get_value(tb_control *c)
{
    return c ? c->value : 0;
}

void tb_set_value(tb_control *c, int value)
{
    if (!c)
        return;
    if (c->kind == TBC_LIST) {
        if (value >= c->count) value = c->count - 1;
        if (value < 0) value = 0;
    } else if (c->kind == TBC_BAR) {
        if (value > 100) value = 100;
        if (value < 0) value = 0;
    } else if (c->kind == TBC_CHECK) {
        value = value != 0;
    } else if (c->kind == TBC_POPUP) {
        int n = popup_count(c);
        if (value >= n) value = n - 1;
        if (value < 0) value = 0;
    } else if (c->kind == TBC_RADIO || c->kind == TBC_TABS) {
        int n = c->text ? count_names(c->text) : 1;
        if (value >= n) value = n - 1;
        if (value < 0) value = 0;
    }
    if (c->value != value) {
        c->value = value;
        tbx_invalidate();
    }
}

void tb_set_text(tb_control *c, const char *text)
{
    if (!c)
        return;
    if (c->kind == TBC_TEXT) {              /* a text field, or any text area */
        tb_text_set(c->te, text, strlen(text));
        return;
    }
    if (c->text && strcmp(c->text, text) == 0)
        return;
    char *s = tbx_strdup(text);
    if (s) {
        free(c->text);
        c->text = s;
        if (c->kind == TBC_BUTTON)
            c->columns = tbc_button_width(c);
        else if (c->kind == TBC_CHECK)
            c->columns = 4 + text_width(s, NULL);
        else if (c->kind == TBC_RADIO)
            radio_size(c);
        else if (c->kind == TBC_POPUP) {
            popup_size(c);
            if (pop == c)
                pop = NULL;
            int n = popup_count(c);
            if (c->value >= n)
                c->value = n ? n - 1 : 0;
        }
        tbx_invalidate();
    }
}

usize tb_get_text(tb_control *c, char *out, usize max)
{
    if (!c)
        return 0;
    if (c->kind == TBC_TEXT)
        return tb_text_get(c->te, out, max);
    const char *s = c->text ? c->text : "";
    usize len = strlen(s);
    if (max) {
        usize n = len < max ? len : max;
        memcpy(out, s, n);
        if (n < max)
            out[n] = '\0';
    }
    return len;
}

void tb_set_colour(tb_control *c, int colour)
{
    if (c && c->colour != colour) {
        c->colour = colour;
        tbx_invalidate();
    }
}

void tb_show_control(tb_control *c, bool show)
{
    if (c && c->hidden == show) {
        c->hidden = !show;
        tbx_invalidate();
    }
}

void tb_enable(tb_control *c, bool enabled)
{
    if (!c || c->disabled == !enabled)
        return;
    c->disabled = !enabled;
    tbx_invalidate();                /* tbw_focus moves the keys on if need be */
}

bool tb_is_enabled(tb_control *c)
{
    return c && !c->disabled;
}

bool tbc_takes_keys(tb_control *c)
{
    if (c->disabled)
        return false;
    return c->kind == TBC_LIST || c->kind == TBC_TEXT || c->kind == TBC_BUTTON
        || c->kind == TBC_CHECK || c->kind == TBC_RADIO || c->kind == TBC_POPUP;
}

/* ---- Lists ---- */

void tb_list_set_count(tb_control *l, int n)
{
    if (!l || l->kind != TBC_LIST || n < 0)
        return;
    if (n > l->room) {
        int room = l->room ? l->room : 16;
        while (room < n)
            room *= 2;
        struct list_row *items = realloc(l->items, (usize)room * sizeof(*items));
        if (!items)
            return;
        memset(items + l->room, 0, (usize)(room - l->room) * sizeof(*items));
        l->items = items;
        l->room = room;
    }
    for (int i = n; i < l->count; i++) {    /* rows no longer used */
        free(l->items[i].text);
        memset(&l->items[i], 0, sizeof(l->items[i]));
    }
    l->count = n;
    if (l->value >= n)
        l->value = n ? n - 1 : 0;
    tbx_invalidate();
}

void tb_list_set_row(tb_control *l, int row, const char *cells)
{
    if (!l || l->kind != TBC_LIST || row < 0)
        return;
    if (row >= l->count)
        tb_list_set_count(l, row + 1);
    if (row >= l->count)
        return;
    struct list_row *r = &l->items[row];
    if (r->text && strcmp(r->text, cells) == 0)
        return;
    char *s = tbx_strdup(cells);
    if (s) {
        free(r->text);
        r->text = s;
        tbx_invalidate();
    }
}

void tb_list_set_colour(tb_control *l, int row, int column, int colour)
{
    if (!l || l->kind != TBC_LIST || row < 0 || row >= l->count || column < 0 || column >= 8)
        return;
    if (l->items[row].colour[column] != colour) {
        l->items[row].colour[column] = (u8)colour;
        tbx_invalidate();
    }
}

/* ---- Painting ---- */

/* Copies the n-th |-separated part of `cells` into out. */
static void cell_text(const char *cells, int n, char *out, usize max)
{
    const char *s = cells ? cells : "";
    for (int i = 0; i < n && s; i++) {
        s = strchr(s, '|');
        if (s)
            s++;
    }
    usize len = 0;
    if (s)
        while (s[len] && s[len] != '|')
            len++;
    if (len >= max)
        len = max - 1;
    if (s)
        memcpy(out, s, len);
    out[len] = '\0';
}

static void paint_row(tb_control *l, int row, int col, int cols, const char *cells,
                      const u8 *colours, int background, int fallback)
{
    tbx_fill(row, col, 1, cols, ' ', TB_DEFAULT, background, 0);
    int x = col + 1;
    int end = col + cols;
    for (int i = 0; i < l->ncolumns && x < end; i++) {
        char text[128];
        cell_text(cells, i, text, sizeof(text));
        int width = i < l->ncolumns - 1 ? l->widths[i] : end - x;
        if (x + width > end)
            width = end - x;
        int colour = colours && colours[i] && background == TB_DEFAULT ? colours[i] : fallback;
        tbx_text(row, x, width - 1, text, colour, background, 0);
        x += width;
    }
}

static bool has_keys(tb_control *c);

static void paint_list(tb_control *l, int row, int col, int rows, int cols)
{
    int first = row;
    if (l->headings) {
        paint_row(l, row, col, cols, l->headings, NULL, TB_DEFAULT, TB_GREY);
        first++;
        rows--;
    }
    if (rows <= 0)
        return;
    /* Scroll so the highlight shows. (Inside the Toolbox a list's
     * value can be -1: nothing chosen, as in Standard File's sidebar.) */
    if (l->value >= 0 && l->value < l->top)
        l->top = l->value;
    if (l->value >= l->top + rows)
        l->top = l->value - rows + 1;
    if (l->top > l->count - rows)
        l->top = l->count - rows > 0 ? l->count - rows : 0;
    if (l->top < 0)
        l->top = 0;
    /* The highlight is blue on the list with the keys, grey on another. */
    bool keys = has_keys(l);
    for (int i = 0; i < rows; i++) {
        int n = l->top + i;
        if (n >= l->count)
            break;
        bool chosen = n == l->value;
        if (l->disabled)
            paint_row(l, first + i, col, cols, l->items[n].text, NULL,
                      chosen ? TB_DARKER_GREY : TB_DEFAULT, TB_DIM_GREY);
        else
            paint_row(l, first + i, col, cols, l->items[n].text, l->items[n].colour,
                      chosen ? (keys ? TB_BLUE : TB_DARK_GREY) : TB_DEFAULT,
                      chosen ? (keys ? TB_BLACK : TB_WHITE) : TB_DEFAULT);
    }
    /* More above or below: small arrows on the right. */
    if (l->top > 0)
        tbx_text(first, col + cols - 1, 1, "\xe2\x96\xb4", TB_GREY, TB_DEFAULT, 0);
    if (l->top + rows < l->count)
        tbx_text(first + rows - 1, col + cols - 1, 1, "\xe2\x96\xbe", TB_GREY, TB_DEFAULT, 0);
}

static void paint_tabs(tb_control *c, int row, int col, int cols)
{
    const char *s = c->text;
    int x = col, n = 0;
    while (*s && x < col + cols) {
        const char *bar = strchr(s, '|');
        usize len = bar ? (usize)(bar - s) : strlen(s);
        char name[64];
        if (len >= sizeof(name))
            len = sizeof(name) - 1;
        memcpy(name, s, len);
        name[len] = '\0';
        bool current = n == c->value;
        int colour = c->disabled ? TB_DIM_GREY : current ? TB_WHITE : TB_GREY;
        x += tbx_text(row, x, col + cols - x, name, colour, TB_DEFAULT,
                      current && !c->disabled ? TB_UNDERLINE | TB_BOLD : 0);
        x += 2;
        n++;
        s = bar ? bar + 1 : s + len;
    }
}

static void paint_bar(tb_control *c, int row, int col, int cols)
{
    char percent[8];
    snprintf(percent, sizeof(percent), " %3d%%", c->value);
    int width = cols - 5;
    if (width < 1)
        width = 1;
    int fill = c->value * width / 100;
    tbx_fill(row, col, 1, fill, 0x2588, c->colour, TB_DEFAULT, 0);             /* █ */
    tbx_fill(row, col + fill, 1, width - fill, 0x2591, TB_GREY, TB_DEFAULT, 0); /* ░ */
    tbx_text(row, col + width, cols - width, percent, TB_DEFAULT, TB_DEFAULT, 0);
}

static bool has_keys(tb_control *c)
{
    return tb_front_window() == c->window && tbw_focus(c->window) == c;
}

/* Buttons, check boxes and radio buttons are blocks of colour (Paul's
 * choice, 5 Dec 2026): grey, the default blue, the one with the keys
 * white, and greyed-out ones dark with dim words. */
static void block_colours(tb_control *c, bool lit, bool blue, int *fg, int *bg)
{
    if (c->disabled)  { *fg = TB_DIM_GREY; *bg = TB_DARKER_GREY; }
    else if (lit)     { *fg = TB_BLACK;    *bg = TB_WHITE; }
    else if (blue)    { *fg = TB_BLACK;    *bg = TB_BLUE; }
    else              { *fg = TB_WHITE;    *bg = TB_DARK_GREY; }
}

static void paint_button(tb_control *c, int row, int col, int cols)
{
    char b[80];
    snprintf(b, sizeof(b), " %s ", c->text ? c->text : "");
    int fg, bg;
    block_colours(c, has_keys(c), tbw_default_button(c->window) == c, &fg, &bg);
    tbx_text(row, col, cols, b, fg, bg, 0);
}

/* Check boxes and radio buttons are symbols, not blocks, so ones stacked
 * under each other never join into a bar (Paul's choice, 5 Dec 2026):
 * the symbol, a space, then the name, which turns into a white block
 * while it has the keys. */
static int paint_choice(tb_control *c, int row, int col, int cols, const char *symbol,
                        const char *name, bool lit)
{
    if (cols <= 0)
        return 0;
    int sym = c->disabled ? TB_DIM_GREY : lit ? TB_WHITE : TB_LIGHT_GREY;
    int x = tbx_text(row, col, cols, symbol, sym, TB_DEFAULT, 0);
    char b[72];
    snprintf(b, sizeof(b), "  %s ", name);         /* the space, then " name " */
    if (lit) {
        x += tbx_text(row, col + x, cols - x, " ", TB_DEFAULT, TB_DEFAULT, 0);
        x += tbx_text(row, col + x, cols - x, b + 1, TB_BLACK, TB_WHITE, 0);
    } else {
        x += tbx_text(row, col + x, cols - x, b, c->disabled ? TB_DIM_GREY : TB_DEFAULT,
                      TB_DEFAULT, 0);
    }
    return x;
}

static void paint_check(tb_control *c, int row, int col, int cols)
{
    paint_choice(c, row, col, cols, c->value ? "\xe2\x98\x91" : "\xe2\x98\x90",   /* ☑ ☐ */
                 c->text ? c->text : "", has_keys(c));
}

static void paint_radio(tb_control *c, int row, int col, int rows, int cols)
{
    if (!c->text)
        return;
    bool focus = has_keys(c), down = c->flags & TB_RADIO_DOWN;
    int n = count_names(c->text), x = col;
    for (int i = 0; i < n; i++) {
        char name[64];
        nth_name(c->text, i, name, sizeof(name));
        bool on = i == c->value;
        int r = down ? row + i : row, at = down ? col : x;
        if (down && i >= rows)
            break;
        int room = col + cols - at;
        if (room <= 0)
            break;
        x += paint_choice(c, r, at, room, on ? "\xe2\x97\x89" : "\xe2\x97\x8b",   /* ◉ ○ */
                          name, focus && on) + 1;
    }
}

/* A closed pop-up: a block like a button, the choice and an arrow. */
static void paint_popup(tb_control *c, int row, int col, int cols)
{
    c->at_row = row;
    c->at_column = col;
    char name[64], b[80];
    bool none = popup_count(c) == 0;
    if (none)
        strlcpy(name, "none", sizeof(name));
    else
        nth_name(c->text, c->value, name, sizeof(name));
    int fg, bg;
    block_colours(c, has_keys(c) || pop == c, false, &fg, &bg);
    if (none && !c->disabled)
        fg = TB_GREY;
    tbx_fill(row, col, 1, cols, ' ', fg, bg, 0);
    snprintf(b, sizeof(b), " %s", name);
    tbx_text(row, col, cols - 2, b, fg, bg, 0);
    tbx_text(row, col + cols - 2, 1, "\xe2\x96\xbe", fg, bg, 0);            /* ▾ */
}

/* A text field: the TextEdit area, with brackets just outside it. */
/* A text field is a dark block, a shade lighter while it has the keys;
 * the spaces either side are part of it. */
static void paint_field(tb_control *c, int row, int col, int cols)
{
    int bg = !c->disabled && has_keys(c) ? TB_DARK_GREY : TB_DARKER_GREY;
    tbx_fill(row, col - 1, 1, 1, ' ', TB_DEFAULT, bg, 0);
    tbt_paint(c->te, row, col, 1, cols);
    tbx_fill(row, col + cols, 1, 1, ' ', TB_DEFAULT, bg, 0);
}

void tbc_paint(tb_control *c, int row, int col, int rows, int cols)
{
    switch (c->kind) {
    case TBC_LABEL:
        tbx_text(row, col, cols, c->text, c->disabled ? TB_DIM_GREY : c->colour, TB_DEFAULT, 0);
        break;
    case TBC_TABS:
        paint_tabs(c, row, col, cols);
        break;
    case TBC_LIST:
        paint_list(c, row, col, rows, cols);
        break;
    case TBC_BAR:
        paint_bar(c, row, col, cols);
        break;
    case TBC_TEXT:
        if (tbc_field(c))
            paint_field(c, row, col, cols);
        else
            tbt_paint(c->te, row, col, rows, cols);
        break;
    case TBC_BUTTON:
        paint_button(c, row, col, cols);
        break;
    case TBC_CHECK:
        paint_check(c, row, col, cols);
        break;
    case TBC_RADIO:
        paint_radio(c, row, col, rows, cols);
        break;
    case TBC_POPUP:
        paint_popup(c, row, col, cols);
        break;
    }
}
