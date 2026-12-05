/* The Toolbox's Control Manager, text version: labels, tabs, lists and
 * bars so far (text areas are TextEdit's, in textedit.c). Buttons, check boxes, radio buttons and text fields come
 * with step 4.
 *
 *   Tabs   Tasks  Shells  Activity    the current one white and underlined
 *   List   rows with a blue highlight bar, columns, a grey heading row
 *   Bar    ██████░░░░  60%
 *   Label  text */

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
    if (c->text && strcmp(c->text, text) == 0)
        return;
    char *s = tbx_strdup(text);
    if (s) {
        free(c->text);
        c->text = s;
        tbx_invalidate();
    }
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

bool tbc_takes_keys(tb_control *c)
{
    return c->kind == TBC_LIST || c->kind == TBC_TEXT;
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
    /* Scroll so the highlight shows. */
    if (l->value < l->top)
        l->top = l->value;
    if (l->value >= l->top + rows)
        l->top = l->value - rows + 1;
    if (l->top > l->count - rows)
        l->top = l->count - rows > 0 ? l->count - rows : 0;
    for (int i = 0; i < rows; i++) {
        int n = l->top + i;
        if (n >= l->count)
            break;
        bool chosen = n == l->value;
        paint_row(l, first + i, col, cols, l->items[n].text, l->items[n].colour,
                  chosen ? TB_BLUE : TB_DEFAULT, chosen ? TB_BLACK : TB_DEFAULT);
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
        x += tbx_text(row, x, col + cols - x, name, current ? TB_WHITE : TB_GREY, TB_DEFAULT,
                      current ? TB_UNDERLINE | TB_BOLD : 0);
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

void tbc_paint(tb_control *c, int row, int col, int rows, int cols)
{
    switch (c->kind) {
    case TBC_LABEL:
        tbx_text(row, col, cols, c->text, c->colour, TB_DEFAULT, 0);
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
        tbt_paint(c->te, row, col, rows, cols);
        break;
    }
}
