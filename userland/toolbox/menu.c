/* The Toolbox's Menu Manager, text version.
 *
 * A full-screen window's menu bar sits under the rainbow strip. Ctrl-Space
 * opens it, with the first menu dropped down:
 *
 *   ▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
 *  [File] Edit  Search  Window             the open menu's title in blue
 *  ┌──────────────────┐
 *  │   New        ^N  │   (a reserved key: no ^N shown)
 *  │   Save       ^S  │   the highlight bar, in blue
 *  ├──────────────────┤
 *  │ ✓ Word wrap      │   ticked
 *  │   Print          │   disabled, in grey
 *  └──────────────────┘
 *
 * While a menu is open it takes every key, but timers still go off, so
 * a clock keeps ticking behind it. The Window menu (text only) is made
 * here on the fly from the program's full-screen windows. */

#include "tb_private.h"

/* ---- Making menus ---- */

/* Letters a terminal can't send as Ctrl and the letter, or that the
 * system takes first. See toolbox.h. */
static const char reserved[] = "TNELHIJM";

#define WARNINGS 512
static char warnings[WARNINGS];

static void warn(const char *menu, const char *item, int letter)
{
    char line[160];
    snprintf(line, sizeof(line),
             "Toolbox: \"%s\" in the %s menu can't use Ctrl-%c in text (it's reserved),\n"
             "         so it has no shortcut here. It will on the desktop.\n",
             item, menu, letter);
    strlcat(warnings, line, sizeof(warnings));
}

tb_menu *tb_new_menu(const char *title)
{
    tb_menu *m = calloc(1, sizeof(*m));
    if (!m)
        return NULL;
    m->title = tbx_strdup(title);
    if (!m->title) {
        free(m);
        return NULL;
    }
    return m;
}

/* Room for one more item; returns its number, or -1. */
static int new_item(tb_menu *m)
{
    if (m->count == m->room) {
        int room = m->room ? m->room * 2 : 8;
        struct tbm_item *items = realloc(m->items, (usize)room * sizeof(*items));
        if (!items)
            return -1;
        m->items = items;
        m->room = room;
    }
    memset(&m->items[m->count], 0, sizeof(m->items[0]));
    return m->count++;
}

int tb_add_item(tb_menu *m, const char *text, int shortcut, int flags)
{
    if (!m)
        return -1;
    char *s = tbx_strdup(text);
    if (!s)
        return -1;
    int n = new_item(m);
    if (n < 0) {
        free(s);
        return -1;
    }
    struct tbm_item *it = &m->items[n];
    it->text = s;
    it->flags = flags;
    if (shortcut >= 'a' && shortcut <= 'z')
        shortcut -= 'a' - 'A';
    if (shortcut >= 'A' && shortcut <= 'Z') {
        it->shortcut = shortcut;
        it->text_shortcut = !strchr(reserved, shortcut);
        if (!it->text_shortcut)
            warn(m->title, text, shortcut);
    }
    tbx_invalidate();
    return n;
}

void tb_add_separator(tb_menu *m)
{
    if (m && new_item(m) >= 0)
        m->items[m->count - 1].separator = true;
}

void tb_set_item(tb_menu *m, int item, int flags)
{
    if (m && item >= 0 && item < m->count && m->items[item].flags != flags) {
        m->items[item].flags = flags;
        tbx_invalidate();
    }
}

int tb_get_item(tb_menu *m, int item)
{
    return m && item >= 0 && item < m->count ? m->items[item].flags : 0;
}

void tb_set_menu_bar(tb_window *w, tb_menu **menus, int count)
{
    tb_menu **copy = NULL;
    if (count > 0) {
        copy = malloc((usize)count * sizeof(*copy));
        if (!copy)
            return;
        memcpy(copy, menus, (usize)count * sizeof(*copy));
    }
    free(w->menus);
    w->menus = copy;
    w->nmenus = count;
    tbx_invalidate();
}

/* ---- The bar's menus, with the Window menu ---- */

#define MAX_MENUS 16
#define MAX_LISTED 16

static struct tbm_item window_items[MAX_LISTED];
static tb_window *window_list[MAX_LISTED];
static tb_menu window_menu = { "Window", window_items, 0, MAX_LISTED };

/* The menus on `w`'s bar, the Window menu last if it's needed. */
static int bar_menus(tb_window *w, tb_menu **out)
{
    int n = 0;
    for (int i = 0; i < w->nmenus && n < MAX_MENUS - 1; i++)
        out[n++] = w->menus[i];
    tb_window *front = tbw_base_window();
    int k = 0;
    for (tb_window *x = tbw_first_made(); x && k < MAX_LISTED; x = x->made_next) {
        if (x->shown && !(x->flags & TB_WINDOW_FLOATING)) {
            window_list[k] = x;
            window_items[k] = (struct tbm_item){
                .text = x->title,
                .flags = x == front ? TB_ITEM_TICKED : 0,
            };
            k++;
        }
    }
    if (k >= 2) {
        window_menu.count = k;
        out[n++] = &window_menu;
    }
    return n;
}

bool tbm_has_bar(tb_window *w)
{
    tb_menu *menus[MAX_MENUS];
    return !(w->flags & TB_WINDOW_FLOATING) && bar_menus(w, menus) > 0;
}

/* ---- What's open ---- */

static struct {
    bool open;
    tb_window *window;      /* whose bar */
    int menu;               /* which menu on it */
    int item;               /* the highlighted item, or -1 */
    int top;                /* the first item shown, if it scrolls */
} now;

static bool selectable(tb_menu *m, int i)
{
    return i >= 0 && i < m->count && !m->items[i].separator
        && !(m->items[i].flags & TB_ITEM_DISABLED);
}

/* The next selectable item from `from`, going `by` (1 or -1), wrapping;
 * -1 if there are none. */
static int step_item(tb_menu *m, int from, int by)
{
    for (int k = 1; k <= m->count; k++) {
        int i = ((from + by * k) % m->count + m->count) % m->count;
        if (selectable(m, i))
            return i;
    }
    return -1;
}

static void open_menu(tb_window *w, int menu, tb_menu **menus)
{
    now.open = true;
    now.window = w;
    now.menu = menu;
    now.top = 0;
    now.item = step_item(menus[menu], -1, 1);
    tbx_invalidate();
}

static void close_menu(void)
{
    if (now.open) {
        now.open = false;
        tbx_invalidate();
    }
}

/* A window is being disposed: a menu open on its bar closes. */
void tbm_forget_window(tb_window *w)
{
    if (now.window == w) {
        now.open = false;
        now.window = NULL;
    }
}

void tb_dispose_menu(tb_menu *m)
{
    if (!m)
        return;
    /* Off every window's bar first, so none is left pointing at it. */
    for (tb_window *w = tbw_first_made(); w; w = w->made_next) {
        int k = 0;
        for (int i = 0; i < w->nmenus; i++)
            if (w->menus[i] != m)
                w->menus[k++] = w->menus[i];
        w->nmenus = k;
    }
    close_menu();                    /* the open one may have been it */
    tbe_forget(NULL, NULL, NULL, m);
    for (int i = 0; i < m->count; i++)
        free(m->items[i].text);
    free(m->items);
    free(m->title);
    free(m);
}

void tbm_end(void)
{
    now.open = false;
    if (warnings[0]) {
        print(warnings);
        warnings[0] = '\0';
    }
}

/* ---- Painting ---- */

static int width_of(const char *s)
{
    int w = 0;
    while (*s)
        w += tbx_char_width(tbx_utf8_next(&s));
    return w;
}

/* Where each title starts on the bar. */
static void title_columns(tb_menu **menus, int n, int *at)
{
    int x = 2;
    for (int i = 0; i < n; i++) {
        at[i] = x;
        x += width_of(menus[i]->title) + 2;
    }
}

void tbm_paint_bar(tb_window *w, int row, int columns)
{
    tb_menu *menus[MAX_MENUS];
    int at[MAX_MENUS];
    int n = bar_menus(w, menus);
    title_columns(menus, n, at);
    tbx_fill(row, 0, 1, columns, ' ', TB_DEFAULT, TB_DEFAULT, 0);
    for (int i = 0; i < n; i++) {
        bool open = now.open && now.window == w && now.menu == i;
        int len = width_of(menus[i]->title);
        if (open)
            tbx_fill(row, at[i] - 1, 1, len + 2, ' ', TB_DEFAULT, TB_BLUE, 0);
        tbx_text(row, at[i], columns - at[i], menus[i]->title,
                 open ? TB_BLACK : TB_WHITE, open ? TB_BLUE : TB_DEFAULT, 0);
    }
}

void tbm_paint_open(void)
{
    if (!now.open)
        return;
    tbx_cursor(-1, 0);                  /* no text cursor while a menu is open */
    tb_window *w = now.window;
    tb_menu *menus[MAX_MENUS];
    int at[MAX_MENUS];
    int n = bar_menus(w, menus);
    if (now.menu >= n) {             /* the Window menu went away */
        now.open = false;
        return;
    }
    title_columns(menus, n, at);
    tb_menu *m = menus[now.menu];

    int rows, cols;
    tbx_size(&rows, &cols);
    int text = 0;
    bool shortcuts = false;
    for (int i = 0; i < m->count; i++) {
        if (m->items[i].separator)
            continue;
        int t = width_of(m->items[i].text);
        if (t > text)
            text = t;
        shortcuts |= m->items[i].text_shortcut;
    }
    /* │ ✓ text…   ^S │ */
    int width = text + 6 + (shortcuts ? 5 : 0);
    if (width < 12)
        width = 12;
    if (width > cols)
        width = cols;
    int left = at[now.menu] - 1;
    if (left + width > cols)
        left = cols - width;
    if (left < 0)
        left = 0;
    int top = 2;                     /* under the bar on row 1 */
    int shown = m->count;
    if (shown > rows - top - 2)
        shown = rows - top - 2;
    if (shown < 1)
        return;
    if (now.item >= 0 && now.item < now.top)
        now.top = now.item;
    if (now.item >= now.top + shown)
        now.top = now.item - shown + 1;

    tbx_fill(top, left, shown + 2, width, ' ', TB_DEFAULT, TB_DEFAULT, 0);
    tbx_box(top, left, shown + 2, width, TB_WHITE);
    for (int r = 0; r < shown; r++) {
        int i = now.top + r;
        int row = top + 1 + r;
        struct tbm_item *it = &m->items[i];
        if (it->separator) {
            tbx_fill(row, left, 1, 1, 0x251c, TB_WHITE, TB_DEFAULT, 0);              /* ├ */
            tbx_fill(row, left + 1, 1, width - 2, 0x2500, TB_GREY, TB_DEFAULT, 0);   /* ─ */
            tbx_fill(row, left + width - 1, 1, 1, 0x2524, TB_WHITE, TB_DEFAULT, 0);  /* ┤ */
            continue;
        }
        bool lit = i == now.item;
        bool off = it->flags & TB_ITEM_DISABLED;
        int bg = lit ? TB_BLUE : TB_DEFAULT;
        int fg = lit ? TB_BLACK : off ? TB_DARK_GREY : TB_DEFAULT;
        tbx_fill(row, left + 1, 1, width - 2, ' ', TB_DEFAULT, bg, 0);
        if (it->flags & TB_ITEM_TICKED)
            tbx_text(row, left + 2, 1, "\xe2\x9c\x93", lit ? TB_BLACK : TB_GREEN, bg, 0);   /* ✓ */
        tbx_text(row, left + 4, width - 6, it->text, fg, bg, 0);
        if (it->text_shortcut) {
            char k[3] = { '^', (char)it->shortcut, '\0' };
            tbx_text(row, left + width - 4, 2, k, lit ? TB_BLACK : TB_GREY, bg, 0);
        }
    }
    /* More above or below: small arrows on the frame. */
    if (now.top > 0)
        tbx_text(top, left + width - 3, 1, "\xe2\x96\xb4", TB_GREY, TB_DEFAULT, 0);
    if (now.top + shown < m->count)
        tbx_text(top + shown + 1, left + width - 3, 1, "\xe2\x96\xbe", TB_GREY, TB_DEFAULT, 0);
}

/* ---- Keys ---- */

/* Chooses item `i` of menu `menu`: an event for the program, or, for the
 * Window menu, bringing that window forward (TB_EVENT_FRONT, if it
 * wasn't already in front). */
static int choose(tb_menu **menus, int menu, int i, tb_event *e)
{
    tb_window *w = now.window;
    close_menu();
    if (menus[menu] == &window_menu) {
        tb_window *was = tb_front_window();
        tb_show_window(window_list[i]);
        if (window_list[i] == was)
            return 1;
        e->kind = TB_EVENT_FRONT;
        e->window = window_list[i];
        return 2;
    }
    e->kind = TB_EVENT_MENU;
    e->menu = menus[menu];
    e->item = i;
    e->window = w;
    return 2;
}

/* A Ctrl-letter shortcut on `w`'s menus. */
static int shortcut(tb_window *w, int key, tb_event *e)
{
    if (key < 1 || key > 26)
        return 0;
    int letter = 'A' + key - 1;
    for (int m = 0; m < w->nmenus; m++) {
        tb_menu *menu = w->menus[m];
        for (int i = 0; i < menu->count; i++) {
            struct tbm_item *it = &menu->items[i];
            if (it->shortcut == letter && it->text_shortcut && selectable(menu, i)) {
                now.window = w;
                return choose(w->menus, m, i, e);
            }
        }
    }
    return 0;
}

int tbm_key(int key, tb_event *e)
{
    tb_window *w = tbw_base_window();
    if (!w)
        return 0;
    tb_menu *menus[MAX_MENUS];
    int n = bar_menus(w, menus);

    if (now.open && (now.window != w || now.menu >= n))
        close_menu();                /* its window went away */

    if (!now.open) {
        if (key == GS_KEY_CTRL_SPACE && n > 0) {
            open_menu(w, 0, menus);
            return 1;
        }
        return shortcut(w, key, e);
    }

    /* A menu is open: it takes every key. */
    tb_menu *m = menus[now.menu];
    int base = GS_KEY_BASE(key);
    tbx_invalidate();
    if (key == GS_KEY_ESCAPE || key == GS_KEY_CTRL_SPACE) {
        close_menu();
        return 1;
    }
    switch (base) {
    case GS_KEY_LEFT:
        open_menu(w, (now.menu + n - 1) % n, menus);
        return 1;
    case GS_KEY_RIGHT:
        open_menu(w, (now.menu + 1) % n, menus);
        return 1;
    case GS_KEY_UP:
        now.item = step_item(m, now.item < 0 ? 0 : now.item, -1);
        return 1;
    case GS_KEY_DOWN:
        now.item = step_item(m, now.item, 1);
        return 1;
    case GS_KEY_HOME:
    case GS_KEY_PAGE_UP:
        now.item = step_item(m, -1, 1);
        return 1;
    case GS_KEY_END:
    case GS_KEY_PAGE_DOWN:
        now.item = step_item(m, 0, -1);
        return 1;
    case GS_KEY_RETURN:
        if (selectable(m, now.item))
            return choose(menus, now.menu, now.item, e);
        return 1;
    }
    /* A menu's first letter jumps to it (the next one, if several share
     * the letter). */
    if (key > ' ' && key < 127) {
        int k = key | 0x20;
        for (int j = 1; j <= n; j++) {
            int i = (now.menu + j) % n;
            if ((menus[i]->title[0] | 0x20) == k) {
                open_menu(w, i, menus);
                break;
            }
        }
        return 1;
    }
    /* A shortcut works with the menu open too. */
    if (key >= 1 && key <= 26) {
        close_menu();
        int used = shortcut(w, key, e);
        return used ? used : 1;
    }
    return 1;
}
