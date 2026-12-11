/* Toolbox.tnkl's functions (docs/tinker-spec.md, milestone 2): windows
 * and their controls, wrapping the GS/OS Toolbox (toolbox.h). A Window,
 * Button, Label, Check, Radio, Dropdown, Combo, Field, Search, Tabs, Bar,
 * List, TextArea (the control a text area is) or Menu is the Toolbox's own pointer, which Tinker passes around and never looks inside (a type
 * made in C). A MenuItem is one of ours (`struct item`): the Toolbox
 * knows an item by its menu and number.
 *
 * Windows and controls placed in points (newWindowAt and the other
 * ...At calls) wrap the Toolbox's _at calls: desktop only, so newWindowAt
 * run in text stops the program (Paul's choice A, 9 Dec 2026).
 *
 * The Toolbox starts with the first window. run() waits for events and
 * calls the Tinker function a control or window was given (onClick,
 * onCheck, onChoose, onEdit, onResize), handed the new value (through
 * tk_rt_hand, as filter and map do); an error it gives back is shown in a
 * Stop alert (Paul's choice B). Closing a window hides it and gives up
 * its handlers; it isn't freed, so a control the program still holds
 * never points at freed memory. Closing the last one ends run(), the
 * Toolbox gives the screen back, and the program carries on. */

#include "runtime.h"
#include "toolbox.h"
#include "ink.h"
#include "foundry.h"
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* A handler a control, menu item or window has: the control or item
 * (NULL for a window's, but a painting window's canvas), its window
 * (NULL for a menu item's: menus can be on several), what it answers (a
 * TB_EVENT_, and for the mouse which TB_MOUSE_; or PAINT), what it's
 * handed (`hand`, below), and its own reference to the Tinker function,
 * or NULL. A list has two: a row picked (onChoose) and opened (onClick);
 * so has a combo box: a name picked (onChoose) and its words (onEdit). */
#define PAINT (-1)                  /* no event: the Toolbox calls the painter while it draws */
#define PAINT_GPU (-2)              /* the same, for the GPU's painter */
#define PAINT_BEHIND (-3)           /* the same, under the controls (onPaintBehind) */
#define SEARCHED (-3)               /* no event: a list's mark that it has a search box */
struct handler;
typedef void hand_fn(struct handler *h, const tb_event *e);
struct handler {
    void *of;
    tb_window *window;
    int event, how;
    hand_fn *hand;
    struct tk_function *f;
};

/* A menu item: its menu and the number the Toolbox gave it. */
struct item {
    tb_menu *menu;
    int number;
};

static struct {
    bool started;
    u64 began;                      /* gs_uptime when the Toolbox started: frames' time counts from it */
    i64 windows;                    /* open now */
    struct handler *handlers;
    i64 count, room;
    struct item **items;            /* every menu item made, never freed (as windows aren't) */
    i64 item_count, item_room;
    struct tk_string *error;        /* a handler's, to show once it's back (painting can't show one) */
} tb;

static void start(void)
{
    if (tb.started)
        return;
    if (!tb_start())
        tk_rt_stop_here(TK_STOP_NO_SCREEN);
    tb.started = true;
    tb.began = gs_uptime();
    tk_rt_before_stop = tb_end;         /* a stop gives the screen back first, so it's seen */
}

/* A new window, shown: one placed in cells, or in points (desktop only). */
static tb_window *shown(tb_window *w)
{
    if (!w)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    tb_show_window(w);
    tb.windows++;
    return w;
}

struct tk_handle *tinker_newWindow(struct tk_string *title, i64 rows, i64 columns)
{
    start();
    return tk_rt_handle(shown(tb_new_window(title->bytes, (int)rows, (int)columns, TB_WINDOW_CLOSE)), NULL);
}

struct tk_handle *tinker_newWindowAt(struct tk_string *title, i64 width, i64 height)
{
    start();
    if (!tb_has(TB_FEATURE_PICTURES))
        tk_rt_stop_here(TK_STOP_NEEDS_DESKTOP);
    return tk_rt_handle(shown(tb_new_window_at(title->bytes, (int)width, (int)height, TB_WINDOW_CLOSE)), NULL);
}

/* A control just made: there, or out of memory. */
static tb_control *made(tb_control *c)
{
    if (!c)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    return c;
}

/* Room for a control's, menu item's or window's handler, with none yet. */
static void add_handler(void *of, tb_window *w, int event, int how, hand_fn *hand)
{
    if (tb.count == tb.room) {
        i64 room = tb.room ? tb.room * 2 : 16;
        struct handler *more = realloc(tb.handlers, (usize)room * sizeof(*more));
        if (!more)
            tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
        tb.handlers = more;
        tb.room = room;
    }
    tb.handlers[tb.count++] = (struct handler){ of, w, event, how, hand, NULL };
}

static struct handler *handler_of(const void *of, const tb_window *w, int event, int how);

/* ---- What each handler is handed ---- */

static void call(struct handler *h, const i64 *values, const struct tk_shape *const *shapes, i64 count);

static void hand_nothing(struct handler *h, const tb_event *e)
{
    (void)e;
    call(h, NULL, NULL, 0);
}

/* A value with no shape: a check box's tick, a choice. */
static void hand_value(struct handler *h, const tb_event *e)
{
    (void)e;
    const i64 values[1] = { tb_get_value(h->of) };
    const struct tk_shape *const shapes[1] = { NULL };
    call(h, values, shapes, 1);
}

/* A combo box's name picked: its place in the names, as the event gives
 * it (the Toolbox keeps no choice for one). */
static void hand_item(struct handler *h, const tb_event *e)
{
    const i64 values[1] = { e ? e->item : 0 };
    const struct tk_shape *const shapes[1] = { NULL };
    call(h, values, shapes, 1);
}

/* A field's text, as a new string. */
static struct tk_string *text_of(tb_control *field)
{
    usize len = tb_get_text(field, NULL, 0);
    char *bytes = malloc(len + 1);
    if (!bytes)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    tb_get_text(field, bytes, len + 1);
    struct tk_string *s = tk_rt_text(bytes, (i64)len);
    free(bytes);
    return s;
}

/* A field's text, which the handler takes over. */
static void hand_text(struct handler *h, const tb_event *e)
{
    (void)e;
    const i64 values[1] = { (i64)text_of(h->of) };
    const struct tk_shape *const shapes[1] = { &tk_rt_shape_string };
    call(h, values, shapes, 1);
}

/* A points window's new inside. */
static void hand_size(struct handler *h, const tb_event *e)
{
    (void)e;
    int width, height;
    tb_content_size_at(h->window, &width, &height);
    const i64 values[2] = { width, height };
    const struct tk_shape *const shapes[2] = { NULL, NULL };
    call(h, values, shapes, 2);
}

/* Where the pointer is, in points from the window's top left. */
static void hand_point(struct handler *h, const tb_event *e)
{
    const i64 values[2] = { e->x, e->y };
    const struct tk_shape *const shapes[2] = { NULL, NULL };
    call(h, values, shapes, 2);
}

static void hand_wheel(struct handler *h, const tb_event *e)
{
    const i64 values[4] = { e->x, e->y, e->wheel_x, e->wheel_y };
    const struct tk_shape *const shapes[4] = { NULL, NULL, NULL, NULL };
    call(h, values, shapes, 4);
}

/* A key, as JavaScript's KeyboardEvent.key names it: the character
 * typed, or the key's name. Characters past ASCII come a byte at a time
 * (UTF-8), so they're gathered here and handed over whole. */
static struct { char bytes[4]; int have, want; } typing;

static void hand_key(struct handler *h, const tb_event *e)
{
    static const struct { int key; const char *name; } named[] = {
        { GS_KEY_RETURN, "Enter" }, { GS_KEY_ESCAPE, "Escape" }, { GS_KEY_BACKSPACE, "Backspace" },
        { GS_KEY_TAB, "Tab" }, { GS_KEY_UP, "ArrowUp" }, { GS_KEY_DOWN, "ArrowDown" },
        { GS_KEY_LEFT, "ArrowLeft" }, { GS_KEY_RIGHT, "ArrowRight" }, { GS_KEY_HOME, "Home" },
        { GS_KEY_END, "End" }, { GS_KEY_PAGE_UP, "PageUp" }, { GS_KEY_PAGE_DOWN, "PageDown" },
        { GS_KEY_INSERT, "Insert" }, { GS_KEY_DELETE, "Delete" }, { 127, "Delete" },
    };
    int k = GS_KEY_BASE(e->key);
    bool shift = e->key & GS_KEY_SHIFT, ctrl = e->key & GS_KEY_CTRL, alt = e->key & GS_KEY_ALT;
    const char *name = NULL;
    char one[2] = { 0, 0 };
    for (usize i = 0; i < sizeof(named) / sizeof(named[0]) && !name; i++)
        if (named[i].key == k)
            name = named[i].name;
    struct tk_string *key;
    if (name) {
        typing.have = 0;
        key = tk_rt_text(name, (i64)strlen(name));
    } else if (k >= 1 && k <= 26) {         /* Ctrl alone and a letter: its control code */
        typing.have = 0;
        one[0] = (char)('a' + k - 1);
        ctrl = true;
        key = tk_rt_text(one, 1);
    } else if (k >= 0x20 && k < 0x7f) {
        typing.have = 0;
        one[0] = (char)k;
        key = tk_rt_text(one, 1);
    } else if (k >= 0xc2 && k <= 0xf4) {    /* the first byte of a longer character */
        typing.bytes[0] = (char)k;
        typing.have = 1;
        typing.want = k >= 0xf0 ? 4 : k >= 0xe0 ? 3 : 2;
        return;
    } else if (k >= 0x80 && k <= 0xbf && typing.have > 0) {
        typing.bytes[typing.have++] = (char)k;
        if (typing.have < typing.want)
            return;
        typing.have = 0;
        key = tk_rt_text(typing.bytes, typing.want);
    } else {
        typing.have = 0;                    /* nothing JavaScript names */
        return;
    }
    const i64 values[4] = { (i64)key, shift, ctrl, alt };
    const struct tk_shape *const shapes[4] = { &tk_rt_shape_string, NULL, NULL, NULL };
    call(h, values, shapes, 4);
}

/* A decimal as it travels, its 64 bits. */
static i64 bits_of(double d)
{
    i64 v;
    memcpy(&v, &d, sizeof(v));
    return v;
}

/* The time now, in milliseconds since the program's windows started, as
 * JavaScript's requestAnimationFrame hands its time. */
static void hand_time(struct handler *h, const tb_event *e)
{
    (void)e;
    const i64 values[1] = { bits_of((double)(gs_uptime() - tb.began)) };
    const struct tk_shape *const shapes[1] = { NULL };
    call(h, values, shapes, 1);
}

/* The window's canvas (the handler's `of`, held by it), live only while
 * this lasts, and its size in points. */
static void hand_paint(struct handler *h, const tb_event *e)
{
    (void)e;
    struct tk_handle *canvas = h->of;
    const struct tk_canvas *c = canvas->c;
    tk_rt_retain_as((i64)canvas, &tk_rt_shape_handle);     /* the handler takes this one over */
    const i64 values[3] = { (i64)canvas, bits_of(ink_width(c->ink)), bits_of(ink_height(c->ink)) };
    const struct tk_shape *const shapes[3] = { &tk_rt_shape_handle, NULL, NULL };
    call(h, values, shapes, 3);
}

/* A control that can have a handler, there with room for one: for the
 * event it answers, and what it's handed. */
static tb_control *handled(tb_control *c, tb_window *w, int event, hand_fn *hand)
{
    add_handler(made(c), w, event, 0, hand);
    return c;
}

/* Names (or a list row's cells) as the Toolbox keeps them, "a|b": a | in
 * a name shows as ¦, as Standard File shows one. */
static char *joined(struct tk_list *names)
{
    i64 room = 1;
    for (i64 i = 0; i < names->len; i++) {
        const struct tk_string *n = (const struct tk_string *)names->items[i];
        room += n->len + 1;
        for (i64 k = 0; k < n->len; k++)
            room += n->bytes[k] == '|';      /* ¦ takes two bytes */
    }
    char *out = malloc((usize)room);
    if (!out)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    char *p = out;
    for (i64 i = 0; i < names->len; i++) {
        const struct tk_string *n = (const struct tk_string *)names->items[i];
        if (i)
            *p++ = '|';
        for (i64 k = 0; k < n->len; k++) {
            if (n->bytes[k] == '|') {
                *p++ = (char)0xc2;
                *p++ = (char)0xa6;
            } else {
                *p++ = n->bytes[k];
            }
        }
    }
    *p = '\0';
    return out;
}

/* Where a control made from names goes, in cells or points, and how. */
struct place {
    tb_window *w;
    i64 a, b, c, d;             /* row, column, columns; or x, y, width, height */
    int flags;
};

/* A control made from names, the joined names given up after. */
static tb_control *with_names(struct tk_list *names, tb_control *(*make)(const char *, const struct place *),
                              const struct place *p)
{
    char *j = joined(names);
    tb_control *c = make(j, p);
    free(j);
    return handled(c, p->w, TB_EVENT_CONTROL, hand_value);
}

static tb_control *radio(const char *names, const struct place *p)
{
    return tb_new_radio(p->w, (int)p->a, (int)p->b, names, p->flags);
}

static tb_control *radio_at(const char *names, const struct place *p)
{
    return tb_new_radio_at(p->w, (int)p->a, (int)p->b, (int)p->c, (int)p->d, names, p->flags);
}

static tb_control *dropdown(const char *names, const struct place *p)
{
    return tb_new_dropdown(p->w, (int)p->a, (int)p->b, (int)p->c, names);
}

static tb_control *dropdown_at(const char *names, const struct place *p)
{
    return tb_new_dropdown_at(p->w, (int)p->a, (int)p->b, (int)p->c, (int)p->d, names);
}

static tb_control *tabs(const char *names, const struct place *p)
{
    return tb_new_tabs(p->w, (int)p->a, (int)p->b, names);
}

static tb_control *tabs_at(const char *names, const struct place *p)
{
    return tb_new_tabs_at(p->w, (int)p->a, (int)p->b, (int)p->c, (int)p->d, names);
}

/* ---- Controls ---- */

struct tk_handle *tinker_newButton(struct tk_handle *w_h, i64 row, i64 column, struct tk_string *name)
{
    tb_window *w = w_h->c;
    return tk_rt_handle(handled(tb_new_button(w, (int)row, (int)column, name->bytes, 0), w, TB_EVENT_CONTROL, hand_nothing), NULL);
}

struct tk_handle *tinker_newButtonAt(struct tk_handle *w_h, i64 x, i64 y, i64 width, i64 height, struct tk_string *name)
{
    tb_window *w = w_h->c;
    return tk_rt_handle(handled(tb_new_button_at(w, (int)x, (int)y, (int)width, (int)height, name->bytes, 0), w, TB_EVENT_CONTROL, hand_nothing), NULL);
}

struct tk_handle *tinker_newCheck(struct tk_handle *w_h, i64 row, i64 column, struct tk_string *name)
{
    tb_window *w = w_h->c;
    return tk_rt_handle(handled(tb_new_check(w, (int)row, (int)column, name->bytes), w, TB_EVENT_CONTROL, hand_value), NULL);
}

struct tk_handle *tinker_newCheckAt(struct tk_handle *w_h, i64 x, i64 y, i64 width, i64 height, struct tk_string *name)
{
    tb_window *w = w_h->c;
    return tk_rt_handle(handled(tb_new_check_at(w, (int)x, (int)y, (int)width, (int)height, name->bytes), w, TB_EVENT_CONTROL, hand_value), NULL);
}

struct tk_handle *tinker_newRadio(struct tk_handle *w_h, i64 row, i64 column, struct tk_list *names, i64 down)
{
    tb_window *w = w_h->c;
    const struct place p = { w, row, column, 0, 0, down ? TB_RADIO_DOWN : 0 };
    return tk_rt_handle(with_names(names, radio, &p), NULL);
}

struct tk_handle *tinker_newRadioAt(struct tk_handle *w_h, i64 x, i64 y, i64 width, i64 height, struct tk_list *names, i64 down)
{
    tb_window *w = w_h->c;
    const struct place p = { w, x, y, width, height, down ? TB_RADIO_DOWN : 0 };
    return tk_rt_handle(with_names(names, radio_at, &p), NULL);
}

struct tk_handle *tinker_newDropdown(struct tk_handle *w_h, i64 row, i64 column, i64 columns, struct tk_list *names)
{
    tb_window *w = w_h->c;
    const struct place p = { w, row, column, columns, 0, 0 };
    return tk_rt_handle(with_names(names, dropdown, &p), NULL);
}

struct tk_handle *tinker_newDropdownAt(struct tk_handle *w_h, i64 x, i64 y, i64 width, i64 height, struct tk_list *names)
{
    tb_window *w = w_h->c;
    const struct place p = { w, x, y, width, height, 0 };
    return tk_rt_handle(with_names(names, dropdown_at, &p), NULL);
}

struct tk_handle *tinker_newTabs(struct tk_handle *w_h, i64 row, i64 column, struct tk_list *names)
{
    tb_window *w = w_h->c;
    const struct place p = { w, row, column, 0, 0, 0 };
    return tk_rt_handle(with_names(names, tabs, &p), NULL);
}

struct tk_handle *tinker_newTabsAt(struct tk_handle *w_h, i64 x, i64 y, i64 width, i64 height, struct tk_list *names)
{
    tb_window *w = w_h->c;
    const struct place p = { w, x, y, width, height, 0 };
    return tk_rt_handle(with_names(names, tabs_at, &p), NULL);
}

struct tk_handle *tinker_newBar(struct tk_handle *w_h, i64 row, i64 column, i64 columns)
{
    tb_window *w = w_h->c;
    return tk_rt_handle(made(tb_new_bar(w, (int)row, (int)column, (int)columns)), NULL);
}

struct tk_handle *tinker_newBarAt(struct tk_handle *w_h, i64 x, i64 y, i64 width, i64 height)
{
    tb_window *w = w_h->c;
    return tk_rt_handle(made(tb_new_bar_at(w, (int)x, (int)y, (int)width, (int)height)), NULL);
}

/* A list's two handlers: a row picked, handed the row, and a row opened
 * (Return, or a click on the row already picked). */
static tb_control *list_handled(tb_control *c, tb_window *w)
{
    add_handler(made(c), w, TB_EVENT_SELECT, 0, hand_value);
    add_handler(c, w, TB_EVENT_CONTROL, 0, hand_nothing);
    return c;
}

/* A list's headings ("a|b", or NULL for none) and its columns' widths,
 * ending with 0 as the Toolbox takes them (the last column takes what's
 * left, and it shows 8 at most). */
#define MOST_COLUMNS 8
struct columns {
    char *headings;
    int widths[MOST_COLUMNS];
};

static void columns_of(struct tk_list *headings, struct tk_list *widths, struct columns *out)
{
    out->headings = headings->len ? joined(headings) : NULL;
    i64 n = widths->len < MOST_COLUMNS - 1 ? widths->len : MOST_COLUMNS - 1;
    for (i64 i = 0; i < n; i++)
        out->widths[i] = (int)widths->items[i];
    out->widths[n] = 0;
}

struct tk_handle *tinker_newList(struct tk_handle *w_h, i64 row, i64 column, i64 rows, i64 columns,
                           struct tk_list *headings, struct tk_list *widths)
{
    tb_window *w = w_h->c;
    struct columns c;
    columns_of(headings, widths, &c);
    tb_control *l = tb_new_list(w, (int)row, (int)column, (int)rows, (int)columns, c.headings, c.widths);
    free(c.headings);
    return tk_rt_handle(list_handled(l, w), NULL);
}

struct tk_handle *tinker_newListAt(struct tk_handle *w_h, i64 x, i64 y, i64 width, i64 height,
                             struct tk_list *headings, struct tk_list *widths)
{
    tb_window *w = w_h->c;
    struct columns c;
    columns_of(headings, widths, &c);
    tb_control *l = tb_new_list_at(w, (int)x, (int)y, (int)width, (int)height, c.headings, c.widths);
    free(c.headings);
    return tk_rt_handle(list_handled(l, w), NULL);
}

/* A combo box: a field with a list of names. Its two handlers: a name
 * picked (onChoose), handed its place in the names, and its words
 * changed (onEdit), as a field's. */
static tb_control *combo_handled(tb_control *c, tb_window *w)
{
    add_handler(made(c), w, TB_EVENT_CONTROL, 0, hand_item);
    add_handler(c, w, TB_EVENT_TEXT, 0, hand_text);
    return c;
}

struct tk_handle *tinker_newCombo(struct tk_handle *w_h, i64 row, i64 column, i64 columns, struct tk_list *names)
{
    tb_window *w = w_h->c;
    char *j = joined(names);
    tb_control *c = tb_new_combo(w, (int)row, (int)column, (int)columns, j);
    free(j);
    return tk_rt_handle(combo_handled(c, w), NULL);
}

struct tk_handle *tinker_newComboAt(struct tk_handle *w_h, i64 x, i64 y, i64 width, i64 height, struct tk_list *names)
{
    tb_window *w = w_h->c;
    char *j = joined(names);
    tb_control *c = tb_new_combo_at(w, (int)x, (int)y, (int)width, (int)height, j);
    free(j);
    return tk_rt_handle(combo_handled(c, w), NULL);
}

/* A combo box's names, in place of the ones it had; its words stay. */
void tinker_setNames(struct tk_handle *combo_h, struct tk_list *names)
{
    char *j = joined(names);
    tb_combo_names(combo_h->c, j);
    free(j);
}

/* A search box over a list, as a field: onEdit is handed its words. The
 * list keeps its own handlers, and its rows are counted as ever, shown
 * or not. A list takes one search box: one with a box has a SEARCHED
 * mark among the handlers (never called), so a second stops plainly
 * rather than as out of memory. */
static void one_search(tb_control *list)
{
    if (handler_of(list, NULL, SEARCHED, 0))
        tk_rt_stop_here(TK_STOP_TWO_SEARCHES);
}

static tb_control *search_handled(tb_control *s, tb_control *list, tb_window *w)
{
    handled(s, w, TB_EVENT_TEXT, hand_text);
    add_handler(list, w, SEARCHED, 0, NULL);
    return s;
}

struct tk_handle *tinker_newSearch(struct tk_handle *w_h, i64 row, i64 column, i64 columns, struct tk_handle *list_h)
{
    tb_window *w = w_h->c;
    tb_control *list = list_h->c;
    one_search(list);
    return tk_rt_handle(search_handled(tb_new_search(w, (int)row, (int)column, (int)columns, list), list, w), NULL);
}

struct tk_handle *tinker_newSearchAt(struct tk_handle *w_h, i64 x, i64 y, i64 width, i64 height, struct tk_handle *list_h)
{
    tb_window *w = w_h->c;
    tb_control *list = list_h->c;
    one_search(list);
    return tk_rt_handle(search_handled(tb_new_search_at(w, (int)x, (int)y, (int)width, (int)height, list), list, w),
                        NULL);
}

/* A list's rows, each a list of its cells, in place of the ones it had. */
void tinker_setRows(struct tk_handle *list_h, struct tk_list *rows)
{
    tb_control *list = list_h->c;
    tb_list_set_count(list, (int)rows->len);
    for (i64 i = 0; i < rows->len; i++) {
        char *cells = joined((struct tk_list *)rows->items[i]);
        tb_list_set_row(list, (int)i, cells);
        free(cells);
    }
}

/* A text area, as the control it is, so the calls every control takes
 * work on it. */
static tb_control *area(tb_text *t, tb_window *w)
{
    tb_control *c = handled(t ? tb_text_control(t) : NULL, w, TB_EVENT_TEXT, hand_text);
    add_handler(c, w, TB_EVENT_MARGIN, 0, hand_item);   /* onLineNumberClick */
    return c;
}

struct tk_handle *tinker_newTextArea(struct tk_handle *w_h, i64 row, i64 column, i64 rows, i64 columns)
{
    tb_window *w = w_h->c;
    return tk_rt_handle(area(tb_new_text(w, (int)row, (int)column, (int)rows, (int)columns, 0), w), NULL);
}

struct tk_handle *tinker_newTextAreaAt(struct tk_handle *w_h, i64 x, i64 y, i64 width, i64 height)
{
    tb_window *w = w_h->c;
    return tk_rt_handle(area(tb_new_text_at(w, (int)x, (int)y, (int)width, (int)height, 0), w), NULL);
}

struct tk_handle *tinker_newField(struct tk_handle *w_h, i64 row, i64 column, i64 columns, struct tk_string *text)
{
    tb_window *w = w_h->c;
    return tk_rt_handle(handled(tb_new_field(w, (int)row, (int)column, (int)columns, text->bytes), w, TB_EVENT_TEXT, hand_text), NULL);
}

struct tk_handle *tinker_newFieldAt(struct tk_handle *w_h, i64 x, i64 y, i64 width, i64 height, struct tk_string *text)
{
    tb_window *w = w_h->c;
    return tk_rt_handle(handled(tb_new_field_at(w, (int)x, (int)y, (int)width, (int)height, text->bytes), w, TB_EVENT_TEXT, hand_text), NULL);
}

struct tk_handle *tinker_newPasswordField(struct tk_handle *w_h, i64 row, i64 column, i64 columns)
{
    tb_window *w = w_h->c;
    return tk_rt_handle(handled(tb_new_password_field(w, (int)row, (int)column, (int)columns), w, TB_EVENT_TEXT, hand_text), NULL);
}

struct tk_handle *tinker_newPasswordFieldAt(struct tk_handle *w_h, i64 x, i64 y, i64 width, i64 height)
{
    tb_window *w = w_h->c;
    return tk_rt_handle(handled(tb_new_password_field_at(w, (int)x, (int)y, (int)width, (int)height), w, TB_EVENT_TEXT, hand_text), NULL);
}

struct tk_handle *tinker_newLabel(struct tk_handle *w_h, i64 row, i64 column, i64 columns, struct tk_string *text)
{
    tb_window *w = w_h->c;
    return tk_rt_handle(made(tb_new_label(w, (int)row, (int)column, (int)columns, text->bytes)), NULL);
}

struct tk_handle *tinker_newLabelAt(struct tk_handle *w_h, i64 x, i64 y, i64 width, i64 height, struct tk_string *text)
{
    tb_window *w = w_h->c;
    return tk_rt_handle(made(tb_new_label_at(w, (int)x, (int)y, (int)width, (int)height, text->bytes)), NULL);
}

void tinker_moveAt(struct tk_handle *c_h, i64 x, i64 y, i64 width, i64 height)
{
    tb_control *c = c_h->c;
    tb_move_at(c, (int)x, (int)y, (int)width, (int)height);
}

void tinker_setSizeLimitsAt(struct tk_handle *w_h, i64 min_width, i64 min_height, i64 max_width, i64 max_height)
{
    tb_window *w = w_h->c;
    tb_set_size_limits_at(w, (int)min_width, (int)min_height, (int)max_width, (int)max_height);
}

void tinker_setTitle(struct tk_handle *w_h, struct tk_string *title)
{
    tb_set_title(w_h->c, title->bytes);
}

i64 tinker_showProgramIn(struct tk_handle *w_h, i64 program, i64 x, i64 y, i64 width, i64 height, i64 design)
{
    return tb_show_program_in(w_h->c, (int)program, (int)x, (int)y, (int)width, (int)height, design != 0);
}

i64 tinker_hideProgramIn(struct tk_handle *w_h, i64 program)
{
    return tb_hide_program_in(w_h->c, (int)program);
}

/* ---- Menus ---- */

struct tk_handle *tinker_newMenu(struct tk_string *title)
{
    start();
    tb_menu *m = tb_new_menu(title->bytes);
    if (!m)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    return tk_rt_handle(m, NULL);
}

/* A shortcut: one letter, or "" for none. */
static int shortcut_of(const struct tk_string *s)
{
    if (s->len == 0)
        return 0;
    char c = s->bytes[0];
    if (s->len != 1 || !((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')))
        tk_rt_stop_here(TK_STOP_NOT_A_SHORTCUT);
    return c;
}

struct tk_handle *tinker_addItem(struct tk_handle *m_h, struct tk_string *name, struct tk_string *shortcut)
{
    tb_menu *m = m_h->c;
    int number = tb_add_item(m, name->bytes, shortcut_of(shortcut), 0);
    struct item *it = number >= 0 ? malloc(sizeof(*it)) : NULL;
    if (tb.item_count == tb.item_room && it) {
        i64 room = tb.item_room ? tb.item_room * 2 : 16;
        struct item **more = realloc(tb.items, (usize)room * sizeof(*more));
        if (!more) {
            free(it);
            it = NULL;
        } else {
            tb.items = more;
            tb.item_room = room;
        }
    }
    if (!it)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    *it = (struct item){ m, number };
    tb.items[tb.item_count++] = it;
    add_handler(it, NULL, TB_EVENT_MENU, 0, hand_nothing);
    return tk_rt_handle(it, NULL);
}

void tinker_addSeparator(struct tk_handle *m_h)
{
    tb_menu *m = m_h->c;
    tb_add_separator(m);
}

void tinker_setMenuBar(struct tk_handle *w_h, struct tk_list *menus)
{
    tb_window *w = w_h->c;
    tb_menu **bar = malloc((usize)(menus->len ? menus->len : 1) * sizeof(*bar));
    if (!bar)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    for (i64 i = 0; i < menus->len; i++)
        bar[i] = ((const struct tk_handle *)menus->items[i])->c;
    tb_set_menu_bar(w, bar, (int)menus->len);
    free(bar);
}

/* The menu item a thing is, or NULL: a control. */
static struct item *item_of(const void *thing)
{
    for (i64 i = 0; i < tb.item_count; i++)
        if (tb.items[i] == thing)
            return tb.items[i];
    return NULL;
}

/* The item the Toolbox chose, by its menu and number. */
static struct item *chosen(const tb_menu *m, int number)
{
    for (i64 i = 0; i < tb.item_count; i++)
        if (tb.items[i]->menu == m && tb.items[i]->number == number)
            return tb.items[i];
    return NULL;
}

/* An item's flags with one turned on or off. */
static void set_flag(const struct item *it, int flag, bool on)
{
    int flags = tb_get_item(it->menu, it->number);
    tb_set_item(it->menu, it->number, on ? flags | flag : flags & ~flag);
}

i64 tinker_isTicked(struct tk_handle *it_h)
{
    struct item *it = it_h->c;
    return (tb_get_item(it->menu, it->number) & TB_ITEM_TICKED) != 0;
}

void tinker_setTicked(struct tk_handle *it_h, i64 on)
{
    struct item *it = it_h->c;
    set_flag(it, TB_ITEM_TICKED, on);
}

i64 tinker_isEnabled(struct tk_handle *thing_h)
{
    void *thing = thing_h->c;
    const struct item *it = item_of(thing);
    return it ? !(tb_get_item(it->menu, it->number) & TB_ITEM_DISABLED) : tb_is_enabled(thing);
}

void tinker_setEnabled(struct tk_handle *thing_h, i64 on)
{
    void *thing = thing_h->c;
    const struct item *it = item_of(thing);
    if (it)
        set_flag(it, TB_ITEM_DISABLED, !on);
    else
        tb_enable(thing, on != 0);
}

/* Shown or hidden: a panel's controls that come and go. */
void tinker_setShown(struct tk_handle *control_h, i64 on)
{
    tb_show_control(control_h->c, on != 0);
}

/* ---- Values ---- */

/* A value for the Toolbox, which keeps it in range (a bar 0 to 100, a
 * choice one of its names): one past an int's range is its nearest end,
 * not a wrapped number. */
static int small(i64 v)
{
    return v < INT_MIN ? INT_MIN : v > INT_MAX ? INT_MAX : (int)v;
}

/* A text area's options: one TB_TEXT_ flag each, on or off. */
static void text_option(struct tk_handle *area_h, int flag, i64 on)
{
    tb_text *t = tb_control_text(area_h->c);
    int flags = tb_text_get_flags(t);
    tb_text_set_flags(t, on ? flags | flag : flags & ~flag);
}

void tinker_setWordWrap(struct tk_handle *area_h, i64 on)    { text_option(area_h, TB_TEXT_WRAP, on); }
void tinker_setLineNumbers(struct tk_handle *area_h, i64 on) { text_option(area_h, TB_TEXT_LINE_NUMBERS, on); }
void tinker_setReadOnly(struct tk_handle *area_h, i64 on)    { text_option(area_h, TB_TEXT_READ_ONLY, on); }
void tinker_setTabSpaces(struct tk_handle *area_h, i64 on)   { text_option(area_h, TB_TEXT_TAB_SPACES, on); }
void tinker_setAutoIndent(struct tk_handle *area_h, i64 on)  { text_option(area_h, TB_TEXT_AUTO_INDENT, on); }
void tinker_setInfoBar(struct tk_handle *area_h, i64 on)     { text_option(area_h, TB_TEXT_INFO_BAR, on); }

void tinker_setTabWidth(struct tk_handle *area_h, i64 columns)
{
    tb_text_set_tab_width(tb_control_text(area_h->c), small(columns));
}

void tinker_setCodeColours(struct tk_handle *area_h, i64 on) { text_option(area_h, TB_TEXT_CODE, on); }

i64 tinker_getLine(struct tk_handle *area_h)
{
    usize line, column;
    tb_text_cursor(tb_control_text(area_h->c), &line, &column);
    return (i64)line;
}

void tinker_goToLine(struct tk_handle *area_h, i64 line)
{
    tb_text_go_to_line(tb_control_text(area_h->c), line < 1 ? 1 : (usize)line);
}

static void on(void *of, hand_fn *hand, struct tk_function *f);

void tinker_setLineMarks(struct tk_handle *area_h, struct tk_list *lines)
{
    usize got[256];
    int n = 0;
    for (i64 i = 0; i < lines->len && n < 256; i++)
        if (lines->items[i] > 0)
            got[n++] = (usize)lines->items[i];
    tb_text_set_marks(tb_control_text(area_h->c), got, n);
}

static const struct tk_shape ints = { TK_SHAPE_LIST, 1, { NULL } };   /* ints have no shape */

struct tk_list *tinker_lineMarks(struct tk_handle *area_h)
{
    usize got[256];
    int n = tb_text_get_marks(tb_control_text(area_h->c), got, 256);
    struct tk_list *l = tk_rt_list_new(&ints, n);
    for (int i = 0; i < n; i++)
        l->items[i] = (i64)got[i];
    return l;
}

void tinker_setLineNote(struct tk_handle *area_h, i64 line, struct tk_string *note)
{
    tb_text_set_note(tb_control_text(area_h->c), line < 0 ? 0 : (usize)line, note->bytes);
}

void tinker_setLitLine(struct tk_handle *area_h, i64 line)
{
    tb_text_set_lit_line(tb_control_text(area_h->c), line < 0 ? 0 : (usize)line);
}

void tinker_onLineNumberClick(struct tk_handle *area_h, struct tk_function *f)
{
    on(area_h->c, hand_item, f);
}

void tinker_setText(struct tk_handle *c_h, struct tk_string *text)
{
    tb_control *c = c_h->c;
    tb_set_text(c, text->bytes);
}

struct tk_string *tinker_getText(struct tk_handle *field_h)
{
    tb_control *field = field_h->c;
    return text_of(field);
}

/* The person's look (tb_theme_name, tb_look_light). */
static struct tk_string *theme_name(int kind)
{
    char name[64];
    tb_theme_name(kind, name, sizeof(name));
    return tk_rt_text(name, (i64)strlen(name));
}

struct tk_string *tinker_getControlsTheme(void) { return theme_name(TB_THEME_CONTROLS); }
struct tk_string *tinker_getTitleBarTheme(void) { return theme_name(TB_THEME_TITLE_BAR); }
struct tk_string *tinker_getPointerTheme(void)  { return theme_name(TB_THEME_POINTERS); }
i64 tinker_isLight(void) { return tb_look_light(); }

/* The text cursor (toolbox-spec, "The text cursor"). */
double tinker_drawCursor(struct tk_handle *canvas, double x, double y, struct tk_string *font, double size,
                         i64 colour)
{
    const struct tk_canvas *c = canvas->c;
    if (!c->ink)
        tk_rt_stop_here(TK_STOP_NOT_PAINTING);
    double width = tb_draw_cursor(c->ink, (float)x, (float)y, tk_font_named(font), (float)size, tk_colour(colour));
    if (c->ink->out_of_memory)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    return width;
}

double tinker_cursorWidth(struct tk_string *font, double size)
{
    return tb_cursor_width(tk_font_named(font), (float)size);
}

void tinker_cursorTyped(void) { tb_cursor_typed(); }
i64  tinker_isCursorLit(void) { return tb_cursor_lit(); }

i64 tinker_cursorWait(void)
{
    u64 ms = tb_cursor_wait();
    return ms == TB_FOREVER ? -1 : (i64)ms;
}

i64 tinker_isChecked(struct tk_handle *check_h)
{
    tb_control *check = check_h->c;
    return tb_get_value(check) != 0;
}

void tinker_setChecked(struct tk_handle *check_h, i64 on)
{
    tb_control *check = check_h->c;
    tb_set_value(check, on ? 1 : 0);
}

i64 tinker_getPercent(struct tk_handle *bar_h)
{
    tb_control *bar = bar_h->c;
    return tb_get_value(bar);
}

void tinker_setPercent(struct tk_handle *bar_h, i64 percent)
{
    tb_control *bar = bar_h->c;
    tb_set_value(bar, small(percent));
}

i64 tinker_getChoice(struct tk_handle *c_h)
{
    tb_control *c = c_h->c;
    return tb_get_value(c);
}

void tinker_setChoice(struct tk_handle *c_h, i64 choice)
{
    tb_control *c = c_h->c;
    tb_set_value(c, small(choice));
}

/* ---- Handlers ---- */

/* The handler kept for a control or menu item, or else for a window
 * (of NULL), that answers this event. */
static struct handler *handler_of(const void *of, const tb_window *w, int event, int how)
{
    for (i64 i = 0; i < tb.count; i++) {
        const struct handler *h = &tb.handlers[i];
        if ((of ? h->of == of : h->window == w) && h->event == event && h->how == how)
            return &tb.handlers[i];
    }
    return NULL;
}

/* Handlers are borrowed (C borrows what it's handed), so each keeps a
 * reference of its own; a second one replaces the first. */
static void keep(struct handler *h, struct tk_function *f)
{
    tk_rt_retain_as((i64)f, &tk_rt_shape_function);
    if (h->f)
        tk_rt_release(h->f);
    h->f = f;
}

/* The handler handed this (`hand`): a control whose window has been
 * closed has none, so there's nothing to keep. */
static void on(void *of, hand_fn *hand, struct tk_function *f)
{
    for (i64 i = 0; i < tb.count; i++)
        if (tb.handlers[i].of == of && tb.handlers[i].hand == hand) {
            keep(&tb.handlers[i], f);
            return;
        }
}

void tinker_onClick(struct tk_handle *control_h, struct tk_function *f)
{
    void *control = control_h->c;
    on(control, hand_nothing, f);
}

void tinker_onCheck(struct tk_handle *check_h, struct tk_function *f)
{
    tb_control *check = check_h->c;
    on(check, hand_value, f);
}

void tinker_onChoose(struct tk_handle *c_h, struct tk_function *f)
{
    tb_control *c = c_h->c;
    on(c, hand_value, f);
    on(c, hand_item, f);            /* a combo box's (it has only one of the two) */
}

void tinker_onEdit(struct tk_handle *field_h, struct tk_function *f)
{
    tb_control *field = field_h->c;
    on(field, hand_text, f);
}

/* A window's resize handler, handed its new width and height. Only a
 * window placed in points has one: a window in cells (and any window in
 * text) is never resized by the program. */
/* A window's handler for this, made the first time it's asked for. */
static struct handler *window_handler(tb_window *w, int event, int how, hand_fn *hand)
{
    struct handler *h = handler_of(NULL, w, event, how);
    if (!h) {
        add_handler(NULL, w, event, how, hand);
        h = &tb.handlers[tb.count - 1];
    }
    return h;
}

/* A painting handler (PAINT or PAINT_GPU) lends its window's canvas to
 * the Tinker function, for the call only. */
static void paint_with(struct handler *h, struct ink_canvas *ink)
{
    if (!h || !h->f)
        return;
    struct tk_handle *canvas = h->of;
    struct tk_canvas *c = canvas->c;
    tk_rt_retain_as((i64)canvas, &tk_rt_shape_handle);     /* kept through the call */
    c->ink = ink;
    h->hand(h, NULL);
    c->ink = NULL;
    tk_rt_release(canvas);
}

/* The painter for every window with an onPaint handler. */
static void painted(struct ink_canvas *ink)
{
    int x, y, width, height;
    tb_window *w = tb_painting_part(&x, &y, &width, &height);
    paint_with(handler_of(NULL, w, PAINT, 0), ink);
}

/* The GPU's painter for every window with an onGpuPaint handler: the
 * frame says which window, and its canvas is Ink drawn by the GPU. */
static void gpu_painted(const struct tb_gpu_frame *f)
{
    paint_with(handler_of(NULL, f->window, PAINT_GPU, 0), f->ink);
}

/* A window's painting handler of this kind, made the first time, with a
 * canvas of its own (freed once nothing holds it). */
static struct handler *painter(tb_window *w, int kind)
{
    struct handler *h = handler_of(NULL, w, kind, 0);
    if (!h) {
        struct tk_canvas *c = malloc(sizeof(*c));
        if (!c)
            tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
        *c = (struct tk_canvas){ w, NULL };
        struct tk_handle *canvas = tk_rt_handle(c, free);
        h = window_handler(w, kind, 0, hand_paint);
        h->of = canvas;             /* the handler's reference */
    }
    return h;
}

/* A window's painter: on the desktop, its handler draws the window,
 * whenever the Toolbox paints it (after the controls, so over them). In
 * text there's nothing to draw on, so it's never called. */
void tinker_onPaint(struct tk_handle *w_h, struct tk_function *f)
{
    tb_window *w = w_h->c;
    keep(painter(w, PAINT), f);
    tb_set_painter(w, painted);
    tb_redraw_window(w);
}

/* The painter under the controls, for every window with an
 * onPaintBehind handler. */
static void painted_behind(tb_window *w, struct ink_canvas *ink)
{
    paint_with(handler_of(NULL, w, PAINT_BEHIND, 0), ink);
}

/* A window's drawing under its controls: panels, headings, tiles. */
void tinker_onPaintBehind(struct tk_handle *w_h, struct tk_function *f)
{
    tb_window *w = w_h->c;
    keep(painter(w, PAINT_BEHIND), f);
    tb_set_back_painter(w, painted_behind);
}

void tinker_drawTitleBar(struct tk_handle *canvas, double x, double y, double width, struct tk_string *title,
                         i64 resizable)
{
    const struct tk_canvas *c = canvas->c;
    if (!c->ink)
        tk_rt_stop_here(TK_STOP_NOT_PAINTING);
    tb_draw_title_bar(c->ink, (float)x, (float)y, (float)width, title->bytes, resizable != 0);
}

void tinker_setButtonStyle(struct tk_handle *b_h, i64 style)
{
    tb_set_button_style(b_h->c, (int)style);
}

/* A game's painter on the GPU: as onPaint, drawn by the GPU, while the
 * onPaint handler draws whenever the GPU can't. False, and nothing kept,
 * with no GPU (and always in text). */
i64 tinker_onGpuPaint(struct tk_handle *w_h, struct tk_function *f)
{
    tb_window *w = w_h->c;
    if (!tb_set_gpu_painter(w, gpu_painted))
        return 0;
    keep(painter(w, PAINT_GPU), f);
    tb_redraw_window(w);
    return 1;
}

/* ---- Layers (milestone 3, Foundry step 3) ----
 *
 * A layer is a view's worth of dots, drawn with Ink and stacked by the
 * GPU (toolbox.h, "Games: drawing with the GPU"). Tinker's two kinds are
 * the Toolbox's: a redrawn layer is the Toolbox's own (window-sized,
 * cleared where it was drawn the frame before), and a kept layer is the
 * Toolbox's scrolling layer, so any kept layer can scroll, and only the
 * parts not yet drawn (new in view, or asked for by redrawLayer) are
 * handed to `draw`. On a canvas the GPU doesn't draw (onPaint, blurred,
 * a sprite's), the canvas lends `draw` a clear block the view's size,
 * laid on the canvas after, so both painters draw the same picture. A
 * layer the GPU can't have dots for (no memory, or no room for another
 * GPU picture) stops, as running out of memory does everywhere. */
struct layer {
    tb_layer *l;
    tb_window *window;
    bool kept, solid;
    bool shown;                     /* drawn on the GPU: view, sx, sy and per are its last */
    struct gs_rect view;            /* on the window, in dots */
    i32 sx, sy;                     /* the layer's dot at the view's top left */
    float per;                      /* dots per point */
};

static void give_up_layer(void *c)
{
    struct layer *y = c;
    tb_dispose_layer(y->l);
    free(y);
}

/* A layer of the window's: layerRedrawn or layerKept (C's numbers);
 * solid: no see-through dots (where nothing's drawn is black). */
struct tk_handle *tinker_newLayer(struct tk_handle *w_h, i64 kind, i64 solid)
{
    if (kind != 0 && kind != TB_LAYER_KEPT)
        tk_rt_stop_here(TK_STOP_NOT_A_LAYER_KIND);
    struct layer *y = calloc(1, sizeof(*y));
    if (!y)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    y->window = w_h->c;
    y->kept = kind == TB_LAYER_KEPT;
    y->solid = solid != 0;
    y->l = tb_new_layer(y->window, (y->kept ? TB_LAYER_SCROLL : 0) | (y->solid ? TB_LAYER_SOLID : 0));
    if (!y->l) {
        free(y);
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    }
    return tk_rt_handle(y, give_up_layer);
}

/* draw handed a part to draw: the Tinker canvas lent `part` for the
 * call, and where the part is on the layer, in points. Gives back
 * draw's error; out of memory stops. */
static i64 draw_part(struct tk_handle *canvas, ink_canvas *part, struct tk_function *draw, float per, i64 x, i64 y,
                     i64 width, i64 height)
{
    struct tk_canvas *c = canvas->c;
    ink_canvas *under = c->ink;
    c->ink = part;
    tk_rt_retain_as((i64)canvas, &tk_rt_shape_handle);     /* draw takes this one over */
    const i64 values[5] = { (i64)canvas, bits_of((double)x / per), bits_of((double)y / per),
                            bits_of((double)width / per), bits_of((double)height / per) };
    const struct tk_shape *const shapes[5] = { &tk_rt_shape_handle, NULL, NULL, NULL, NULL };
    i64 err = tk_rt_hand(draw, values, shapes, 5);
    c->ink = under;
    if (part->out_of_memory)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    return err;
}

/* By the GPU, into the Toolbox's layer. The view is on the window's
 * frame, which is the size of a redrawn layer's dots. */
static i64 layer_by_gpu(struct tk_handle *canvas, struct layer *y, const struct gs_rect *view, i32 sx, i32 sy,
                        float per, float opacity, struct tk_function *draw)
{
    ink_canvas *on = ((struct tk_canvas *)canvas->c)->ink;
    i64 err = 0;
    if (y->kept) {
        if (!tb_scroll_layer(y->l, view, sx, sy))
            tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
        y->shown = true;
        y->view = *view;
        y->sx = sx;
        y->sy = sy;
        y->per = per;
        struct tb_layer_part p;
        while (!err && tb_layer_part(y->l, &p)) {
            p.canvas->zoom = on->zoom;
            err = draw_part(canvas, p.canvas, draw, per, p.x, p.y, p.width, p.height);
        }
        tb_draw_layer(y->l, opacity);
        return err;
    }
    ink_canvas *all = tb_layer_canvas(y->l);
    if (!all)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    ink_canvas part;
    ink_canvas_init(&part, all->pixels + (usize)view->y * (usize)all->stride + view->x, (int)view->width,
                    (int)view->height, all->stride, all->scale);
    part.zoom = on->zoom;
    err = draw_part(canvas, &part, draw, per, sx, sy, view->width, view->height);
    int x, y0, w, h;
    if (ink_take_changed(&part, &x, &y0, &w, &h))
        tb_layer_changed(y->l, (i32)view->x + x, (i32)view->y + y0, w, h);
    foundry_clip(view);                 /* a solid layer is black past what was drawn */
    tb_draw_layer(y->l, opacity);
    foundry_clip(NULL);                 /* as each frame starts: Tinker clips nothing else */
    return err;
}

/* By Ink, on any canvas: draw handed all of the view at once, on a block
 * of its own (black for a solid layer, as the GPU shows it), laid on
 * the canvas after. */
static i64 layer_by_ink(struct tk_handle *canvas, struct layer *y, const struct gs_rect *view, i32 sx, i32 sy,
                        float per, float opacity, struct tk_function *draw)
{
    ink_canvas *on = ((struct tk_canvas *)canvas->c)->ink;
    usize n = (usize)view->width * view->height;
    u32 *block = y->solid ? malloc(n * sizeof(u32)) : calloc(n, sizeof(u32));
    if (!block)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    if (y->solid)
        for (usize i = 0; i < n; i++)
            block[i] = 0xff000000u;
    ink_canvas own;
    ink_canvas_init(&own, block, (int)view->width, (int)view->height, (int)view->width, on->scale);
    own.zoom = on->zoom;
    i64 err = draw_part(canvas, &own, draw, per, sx, sy, view->width, view->height);
    ink_draw_dots_turned(on, block, (int)view->width, (int)view->height, (int)view->width, (float)view->x / per,
                         (float)view->y / per, (float)view->width / per, (float)view->height / per, opacity, 0,
                         false);
    free(block);
    if (on->out_of_memory)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    return err;
}

/* An i32's limits, for a layer's dots. */
#define I32_LOW (-2147483648.0)
#define I32_HIGH 2147483647.0

/* The layer drawn on the canvas over the view x, y, width by height
 * (points on the window), the layer's point (left, top) at its top
 * left, `opacity` 0 to 1. draw is handed each part to draw: a canvas
 * whose 0, 0 is the layer's point (x, y), and the part's size. A
 * redrawn layer: all of the view, each time. A kept layer: what's new
 * in view, and what redrawLayer asked for (all of it the first time
 * and at a new view size). Gives back draw's error. */
i64 tinker_drawLayer(struct tk_handle *canvas, struct tk_handle *layer, double x, double y, double width,
                     double height, double left, double top, double opacity, struct tk_function *draw)
{
    struct tk_canvas *c = canvas->c;
    if (!c->ink)
        tk_rt_stop_here(TK_STOP_NOT_PAINTING);
    struct layer *ly = layer->c;
    if (c->window != ly->window)
        tk_rt_stop_here(TK_STOP_OTHER_WINDOW);
    ink_canvas *on = c->ink;
    float per = ink_dots(on);
    /* The view in dots, to the nearest dot, cut to the canvas (the
     * layer's point at its top left moving with what's cut off). */
    double vx0 = floor(x * per + 0.5), vy0 = floor(y * per + 0.5);
    double vx1 = floor((x + width) * per + 0.5), vy1 = floor((y + height) * per + 0.5);
    double sx = floor(left * per + 0.5), sy = floor(top * per + 0.5);
    if (vx0 < 0) {
        sx -= vx0;
        vx0 = 0;
    }
    if (vy0 < 0) {
        sy -= vy0;
        vy0 = 0;
    }
    vx1 = vx1 < on->width ? vx1 : on->width;
    vy1 = vy1 < on->height ? vy1 : on->height;
    if (!(vx1 > vx0) || !(vy1 > vy0))
        return 0;                       /* nothing in view */
    if (sx < I32_LOW || sy < I32_LOW || sx + (vx1 - vx0) > I32_HIGH || sy + (vy1 - vy0) > I32_HIGH)
        tk_rt_stop_here(TK_STOP_LAYER_TOO_FAR);
    struct gs_rect view = { (u32)vx0, (u32)vy0, (u32)(vx1 - vx0), (u32)(vy1 - vy0) };
    float o = opacity < 0 ? 0 : opacity > 1 ? 1 : (float)opacity;
    if (on->engine)
        return layer_by_gpu(canvas, ly, &view, (i32)sx, (i32)sy, per, o, draw);
    return layer_by_ink(canvas, ly, &view, (i32)sx, (i32)sy, per, o, draw);
}

/* The part of a kept layer x, y, width by height (its own points) is
 * handed to draw again, next time it's drawn by the GPU. A redrawn
 * layer is drawn whole each time, and Ink draws a kept one whole each
 * time, so there's nothing to do for them; nor for a part out of view,
 * which is drawn as it comes into view. */
void tinker_redrawLayer(struct tk_handle *layer, double x, double y, double width, double height)
{
    struct layer *ly = layer->c;
    if (!ly->kept || !ly->shown)
        return;
    /* In the layer's dots, out to whole dots, cut to the view. */
    double x0 = floor(x * ly->per), y0 = floor(y * ly->per);
    double x1 = ceil((x + width) * ly->per), y1 = ceil((y + height) * ly->per);
    double vx1 = (double)ly->sx + ly->view.width, vy1 = (double)ly->sy + ly->view.height;
    x0 = x0 > ly->sx ? x0 : ly->sx;
    y0 = y0 > ly->sy ? y0 : ly->sy;
    x1 = x1 < vx1 ? x1 : vx1;
    y1 = y1 < vy1 ? y1 : vy1;
    if (!(x1 > x0) || !(y1 > y0))
        return;
    /* The Toolbox takes it on the window. */
    tb_layer_changed(ly->l, (i32)(ly->view.x + (x0 - ly->sx)), (i32)(ly->view.y + (y0 - ly->sy)), (i32)(x1 - x0),
                     (i32)(y1 - y0));
}

/* Paints the window again, soon: its onPaint handler is called. */
void tinker_redraw(struct tk_handle *w_h)
{
    tb_window *w = w_h->c;
    tb_redraw_window(w);
}

void tinker_onMouseDown(struct tk_handle *w_h, struct tk_function *f)
{
    tb_window *w = w_h->c;
    keep(window_handler(w, TB_EVENT_MOUSE, TB_MOUSE_DOWN, hand_point), f);
}

void tinker_onMouseMove(struct tk_handle *w_h, struct tk_function *f)
{
    tb_window *w = w_h->c;
    keep(window_handler(w, TB_EVENT_MOUSE, TB_MOUSE_MOVED, hand_point), f);
}

void tinker_onMouseUp(struct tk_handle *w_h, struct tk_function *f)
{
    tb_window *w = w_h->c;
    keep(window_handler(w, TB_EVENT_MOUSE, TB_MOUSE_UP, hand_point), f);
}

/* The wheel turned over the window's own drawing: where, and its clicks
 * across and down. */
void tinker_onMouseWheel(struct tk_handle *w_h, struct tk_function *f)
{
    tb_window *w = w_h->c;
    keep(window_handler(w, TB_EVENT_MOUSE, TB_MOUSE_WHEEL, hand_wheel), f);
}

/* A key pressed while the window is in front (one no control or menu
 * used): handed the key, as JavaScript's KeyboardEvent.key, and whether
 * Shift, Ctrl and Alt were held. */
void tinker_onKeyDown(struct tk_handle *w_h, struct tk_function *f)
{
    tb_window *w = w_h->c;
    keep(window_handler(w, TB_EVENT_KEY, 0, hand_key), f);
}

/* A game's frames, on the desktop: each time the screen can show a new
 * picture of the window, its handler is handed the time; it moves the
 * game on by the time since the last, and calls redraw to show it. In
 * text there are no frames. */
void tinker_onFrame(struct tk_handle *w_h, struct tk_function *f)
{
    tb_window *w = w_h->c;
    keep(window_handler(w, TB_EVENT_FRAME, 0, hand_time), f);
    tb_want_frames(w, true);
}

/* A window's timer: its handler is the window's TB_EVENT_TIMER one, its
 * `how` the Toolbox's timer number. */
void tinker_onTimer(struct tk_handle *w_h, i64 ms, struct tk_function *f)
{
    tb_window *w = w_h->c;
    for (i64 i = 0; i < tb.count; i++) {
        struct handler *h = &tb.handlers[i];
        if (h->window == w && h->event == TB_EVENT_TIMER && h->how) {
            tb_stop_timer(h->how);
            h->how = 0;
            if (h->f)
                tk_rt_release(h->f);
            h->f = NULL;
        }
    }
    if (ms <= 0)
        return;
    int timer = tb_set_timer((u64)(ms < 10 ? 10 : ms), true);
    if (!timer)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    add_handler(NULL, w, TB_EVENT_TIMER, timer, hand_nothing);
    keep(&tb.handlers[tb.count - 1], f);
}

/* JavaScript's key codes (KeyboardEvent.code), each to its USB number
 * (keyboard.h), for the keys the Toolbox follows; the modifier keys
 * (Shift, Ctrl, Alt, the system key) never come as keys, so they're
 * not here. */
static const struct {
    const char *code;
    int usb;
} key_codes[] = {
    { "Enter", 0x28 }, { "Escape", 0x29 }, { "Backspace", 0x2a }, { "Tab", 0x2b }, { "Space", 0x2c },
    { "Minus", 0x2d }, { "Equal", 0x2e }, { "BracketLeft", 0x2f }, { "BracketRight", 0x30 },
    { "Backslash", 0x31 }, { "Semicolon", 0x33 }, { "Quote", 0x34 }, { "Backquote", 0x35 },
    { "Comma", 0x36 }, { "Period", 0x37 }, { "Slash", 0x38 },
    { "ArrowRight", 0x4f }, { "ArrowLeft", 0x50 }, { "ArrowDown", 0x51 }, { "ArrowUp", 0x52 },
};

/* A key code's USB number, or 0 if the Toolbox doesn't follow it:
 * KeyA to KeyZ, Digit0 to Digit9 and F1 to F12 run in order. */
static int usb_of(const char *code)
{
    usize n = strlen(code);
    if (n == 4 && strncmp(code, "Key", 3) == 0 && code[3] >= 'A' && code[3] <= 'Z')
        return 0x04 + (code[3] - 'A');
    if (n == 6 && strncmp(code, "Digit", 5) == 0 && code[5] >= '0' && code[5] <= '9')
        return code[5] == '0' ? 0x27 : 0x1e + (code[5] - '1');
    if ((n == 2 || n == 3) && code[0] == 'F' && code[1] >= '1' && code[1] <= '9') {
        int f = n == 2 ? code[1] - '0' : (code[2] >= '0' && code[2] <= '9' ? (code[1] - '0') * 10 + code[2] - '0' : 0);
        return f >= 1 && f <= 12 ? 0x3a + f - 1 : 0;
    }
    for (usize i = 0; i < sizeof(key_codes) / sizeof(key_codes[0]); i++)
        if (strcmp(code, key_codes[i].code) == 0)
            return key_codes[i].usb;
    return 0;
}

/* Whether a key is held down now, by its JavaScript code ("KeyA",
 * "ArrowLeft", "Space"), the same key whatever the keyboard's letters.
 * The front window's keys only; always false in text. */
i64 tinker_isKeyDown(struct tk_string *code)
{
    int usb = usb_of(code->bytes);
    if (!usb)
        tk_rt_stop_here(TK_STOP_NOT_A_KEY);
    return tb_key_held(usb);
}

void tinker_onResize(struct tk_handle *w_h, struct tk_function *f)
{
    tb_window *w = w_h->c;
    int width, height;
    tb_content_size_at(w, &width, &height);
    if (width)
        keep(window_handler(w, TB_EVENT_RESIZE, 0, hand_size), f);
}

/* Forgets a window's handlers, or every one (window NULL), giving them
 * up. */
static void forget_handlers(const tb_window *window)
{
    i64 kept = 0;
    for (i64 i = 0; i < tb.count; i++) {
        if (!window || tb.handlers[i].window == window) {
            if (tb.handlers[i].f)
                tk_rt_release(tb.handlers[i].f);
            if (tb.handlers[i].event == PAINT)
                tk_rt_release(tb.handlers[i].of);       /* the canvas it held */
        } else {
            tb.handlers[kept++] = tb.handlers[i];
        }
    }
    tb.count = kept;
}

/* A handler called with its values; any error it gives back is shown in
 * a Stop alert once it's back in run() (`show_error`). */
static void call(struct handler *h, const i64 *values, const struct tk_shape *const *shapes, i64 count)
{
    struct tk_function *f = h->f;
    tk_rt_retain_as((i64)f, &tk_rt_shape_function);    /* kept through the call */
    struct tk_string *err = (struct tk_string *)tk_rt_hand(f, values, shapes, count);
    tk_rt_release(f);
    if (err) {
        if (tb.error)
            tk_rt_release(tb.error);    /* two in one go (both paints): the last is shown */
        tb.error = err;
    }
}

static void show_error(void)
{
    if (tb.error) {
        struct tk_string *err = tb.error;
        tb.error = NULL;
        tb_alert(TB_STOP, err->bytes, "OK");
        tk_rt_release(err);
    }
}

/* What happened to a control, menu item or window: its handler for that
 * event, if it has one, handed what it takes. */
static void happened(const void *of, const tb_window *w, const tb_event *e)
{
    struct handler *h = handler_of(of, w, e->kind, e->kind == TB_EVENT_MOUSE ? e->how : 0);
    if (h && h->f)
        h->hand(h, e);
}

void tinker_run(void)
{
    if (!tb.started)
        return;                     /* no window was ever opened: nothing to wait for */
    tb_event e;
    while (tb.windows > 0 && tb_next_event(&e, TB_FOREVER)) {
        if (e.kind == TB_EVENT_MENU) {
            const struct item *it = chosen(e.menu, e.item);
            if (it)
                happened(it, NULL, &e);
        } else if ((e.kind == TB_EVENT_RESIZE || e.kind == TB_EVENT_MOUSE || e.kind == TB_EVENT_FRAME) && e.window) {
            happened(NULL, e.window, &e);
        } else if (e.kind == TB_EVENT_KEY) {
            tb_window *front = tb_front_window();
            if (front)
                happened(NULL, front, &e);
        } else if (e.kind == TB_EVENT_TIMER) {
            for (i64 i = 0; i < tb.count; i++)
                if (tb.handlers[i].event == TB_EVENT_TIMER && tb.handlers[i].how == e.timer) {
                    if (tb.handlers[i].f)
                        tb.handlers[i].hand(&tb.handlers[i], &e);
                    break;
                }
        } else if (e.kind == TB_EVENT_CLOSE && e.window) {
            for (i64 i = 0; i < tb.count; i++)      /* its timers stop with it */
                if (tb.handlers[i].window == e.window && tb.handlers[i].event == TB_EVENT_TIMER && tb.handlers[i].how)
                    tb_stop_timer(tb.handlers[i].how);
            forget_handlers(e.window);
            tb_close_window(e.window);      /* hidden, not freed: the program may still hold its parts */
            tb.windows--;
        } else if (e.kind == TB_EVENT_QUIT) {
            tb_quit();
        } else if (e.control) {             /* pressed, changed, typed in, a row picked */
            happened(e.control, NULL, &e);
        }
        show_error();
    }
    forget_handlers(NULL);
    tb_end();
    tk_rt_before_stop = NULL;
    tb.started = false;
    tb.windows = 0;
}
