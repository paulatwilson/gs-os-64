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
/* Letters the Toolbox's own items use in every program: Quit. */
static const char toolbox_keys[] = "Q";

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
    if (shortcut && strchr(toolbox_keys, shortcut)) {
        char line[160];
        snprintf(line, sizeof(line), "Toolbox: \"%s\" in the %s menu can't use %c: it's the Toolbox's\n"
                 "         own (Quit, in every program), so it has no shortcut.\n", text, m->title, shortcut);
        strlcat(warnings, line, sizeof(warnings));
        shortcut = 0;
    }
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

static struct tbm_item window_items[MAX_LISTED + 2];
static tb_window *window_list[MAX_LISTED];
static int listed_from;             /* window_items' first window: after Tuck Away and a line */
static tb_menu window_menu = { "Window", window_items, 0, MAX_LISTED + 2 };

/* Quit, the Toolbox's own in every program (toolbox.h): after a line at
 * the bottom of the first menu, which bar_menus shows as `first_menu`, a
 * copy of the program's with these two added; or, for a window with no
 * menus, alone in a File menu. The program's menu itself is never
 * changed, so its item numbers stay its own. */
static struct tbm_item quit_items[2] = {
    { .text = "", .separator = true },
    { .text = "Quit", .shortcut = 'Q', .text_shortcut = true },
};
static tb_menu file_menu = { "File", &quit_items[1], 1, 1 };
static tb_menu first_menu;
static tb_menu *first_of;           /* the program's menu first_menu copies */

/* first_menu, as `m` with Quit after it. False if there's no memory. */
static bool with_quit(tb_menu *m)
{
    int count = m->count + 2;
    if (first_menu.room < count) {
        struct tbm_item *items = realloc(first_menu.items, (usize)count * sizeof(*items));
        if (!items)
            return false;
        first_menu.items = items;
        first_menu.room = count;
    }
    memcpy(first_menu.items, m->items, (usize)m->count * sizeof(*m->items));
    memcpy(first_menu.items + m->count, quit_items, sizeof(quit_items));
    first_menu.title = m->title;
    first_menu.count = count;
    first_of = m;
    return true;
}

/* The menus on `w`'s bar: the first with Quit, and the Window menu last
 * if it's needed. */
static int bar_menus(tb_window *w, tb_menu **out)
{
    int n = 0;
    for (int i = 0; i < w->nmenus && n < MAX_MENUS - 1; i++)
        out[n++] = w->menus[i];
    if (tbe_quit_allowed() && n == 0)
        out[n++] = &file_menu;
    else if (tbe_quit_allowed() && with_quit(out[0]))
        out[0] = &first_menu;
    tb_window *front = tbw_base_window();
    int k = 0;
    for (tb_window *x = tbw_first_made(); x && k < MAX_LISTED; x = x->made_next)
        if (x->shown && !(x->flags & (TB_WINDOW_FLOATING | TBW_DESKTOP_LAYER)))
            window_list[k++] = x;
    /* On the desktop, a window that resizes has Tuck Away first, the
     * system key and M (questions 44 to 46; tuck replaced zoom, 10 Dec
     * 2026); the list of windows follows a line, if there's more than one.
     * In text there's no Tuck Away, and the menu shows only with more than
     * one window (question 33), as before. */
    bool tuck = tbx_graphics && tbw_resizable(w);
    int i = 0;
    if (tuck) {
        window_items[i++] = (struct tbm_item){ .text = "Tuck Away", .shortcut = 'M',
                                               .flags = w->full_screen ? TB_ITEM_DISABLED : 0 };
        /* Full Screen (question 111): ticked while it is; the system key
         * and Return, which the window server does itself. */
        window_items[i++] = (struct tbm_item){ .text = "Full Screen",
                                               .flags = w->full_screen ? TB_ITEM_TICKED : 0 };
        if (k >= 2)
            window_items[i++] = (struct tbm_item){ .text = "", .separator = true };
    }
    listed_from = i;
    for (int j = 0; j < k && k >= 2; j++)
        window_items[i++] = (struct tbm_item){
            .text = window_list[j]->title,
            .flags = window_list[j] == front ? TB_ITEM_TICKED : 0,
        };
    if (i > 0) {
        window_menu.count = i;
        out[n++] = &window_menu;
    }
    return n;
}

/* The window whose bar `w` shows: a floating window shows the bar of the
 * full-size window behind it (as in text); a dialog has none. */
static tb_window *bar_owner(tb_window *w)
{
    if (!w || w->dialog)
        return NULL;
    return w->flags & TB_WINDOW_FLOATING ? tbw_base_window() : w;
}

int tbm_bar_menus(tb_window *w, tb_menu **out, int max)
{
    tb_window *owner = bar_owner(w);
    tb_menu *menus[MAX_MENUS];
    int n = owner ? bar_menus(owner, menus) : 0;
    if (n > max)
        n = max;
    memcpy(out, menus, (usize)n * sizeof(*out));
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
    free(first_menu.items);
    first_menu = (tb_menu){ 0 };
    first_of = NULL;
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
    tbp->menu_bar(row, columns);
    for (int i = 0; i < n; i++) {
        bool open = now.open && now.window == w && now.menu == i;
        tbp->menu_title(row, at[i], columns - at[i], menus[i]->title, open);
    }
}

void tbm_paint_open(void)
{
    if (!now.open)
        return;
    tbp->cursor(-1, 0);                 /* no text cursor while a menu is open */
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

    tbp->menu_box(top, left, shown, width);
    for (int r = 0; r < shown; r++) {
        int i = now.top + r;
        int row = top + 1 + r;
        struct tbm_item *it = &m->items[i];
        if (it->separator)
            tbp->menu_separator(row, left, width);
        else
            tbp->menu_item(row, left, width, it->text, it->flags & TB_ITEM_TICKED,
                           it->text_shortcut ? it->shortcut : 0, i == now.item,
                           it->flags & TB_ITEM_DISABLED);
    }
    /* More above or below: small arrows on the frame. */
    if (now.top > 0)
        tbp->more(top, left + width - 3, false, false);
    if (now.top + shown < m->count)
        tbp->more(top + shown + 1, left + width - 3, true, false);
}

/* ---- Keys ---- */

/* Chooses item `i` of menu `menu`: an event for the program, or, for the
 * Window menu, bringing that window forward (TB_EVENT_FRONT, if it
 * wasn't already in front). */
static int choose(tb_menu **menus, int menu, int i, tb_event *e)
{
    tb_window *w = now.window;
    close_menu();
    bool first = menus[menu] == &first_menu;
    if (menus[menu] == &file_menu || (first && i >= first_of->count))
        return tbe_person_quit(e);
    if (menus[menu] == &window_menu) {
        if (i < listed_from) {           /* Tuck Away and Full Screen: the window server does them */
            if (i == 0)
                tbg_tuck(w);
            else if (w)
                tbg_full_screen(w, !w->full_screen);
            return 1;
        }
        tb_window *x = window_list[i - listed_from];
        tb_window *was = tb_front_window();
        tb_show_window(x);
        if (x == was)
            return 1;
        e->kind = TB_EVENT_FRONT;
        e->window = x;
        return 2;
    }
    e->kind = TB_EVENT_MENU;
    e->menu = first ? first_of : menus[menu];      /* the program's own menu */
    e->item = i;
    e->window = w;
    return 2;
}

/* A Ctrl-letter shortcut on `w`'s menus; on the desktop, the system key
 * and a letter (TBX_COMMAND), which works for reserved letters too. */
static int shortcut(tb_window *w, int key, tb_event *e)
{
    bool command = key & TBX_COMMAND;
    int letter = command ? key & 0xff : 'A' + key - 1;
    if (command ? letter < 'A' || letter > 'Z' : key < 1 || key > 26)
        return 0;
    /* Every menu on the bar, the Toolbox's items too (Quit, and the
     * Window menu's Tuck Away: the system key and M). */
    tb_menu *menus[MAX_MENUS];
    int n = bar_menus(w, menus);
    for (int m = 0; m < n; m++) {
        tb_menu *menu = menus[m];
        for (int i = 0; i < menu->count; i++) {
            struct tbm_item *it = &menu->items[i];
            if (it->shortcut == letter && (it->text_shortcut || command) && selectable(menu, i)) {
                now.window = w;
                return choose(menus, m, i, e);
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
        /* On the desktop the window server opens its bar (question 19). */
        if (key == GS_KEY_CTRL_SPACE && tbx_graphics) {
            tbg_open_menus();
            return 1;
        }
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

/* ---- The desktop's bar ---- */

/* An item chosen from the desktop's bar, in window `w`'s menus. */
int tbm_desktop_choice(tb_window *w, int menu, int item, tb_event *e)
{
    tb_window *owner = bar_owner(w);
    if (!owner)
        return 0;
    tb_menu *menus[MAX_MENUS];
    int n = bar_menus(owner, menus);
    if (menu < 0 || menu >= n || !selectable(menus[menu], item))
        return 0;                    /* changed since it was chosen */
    now.window = owner;
    return choose(menus, menu, item, e);
}
