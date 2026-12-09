/* Toolbox.tnkl's functions (docs/tinker-spec.md, milestone 2): windows
 * and their controls, wrapping the GS/OS Toolbox (toolbox.h). A Window,
 * Button, Label, Check, Radio, Popup, Field or Menu is the Toolbox's own
 * pointer, which Tinker passes around and never looks inside (a type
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
#include <stdlib.h>

/* A handler a control, menu item or window has: the control or item
 * (NULL for a window's), its window (NULL for a menu item's: menus can
 * be on several), what it's handed (`hand`, below), and its own
 * reference to the Tinker function, or NULL. */
struct handler;
typedef void hand_fn(struct handler *h);
struct handler {
    void *of;
    tb_window *window;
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
    i64 windows;                    /* open now */
    struct handler *handlers;
    i64 count, room;
    struct item **items;            /* every menu item made, never freed (as windows aren't) */
    i64 item_count, item_room;
} tb;

static void start(void)
{
    if (tb.started)
        return;
    if (!tb_start())
        tk_rt_stop_here(TK_STOP_NO_SCREEN);
    tb.started = true;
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

tb_window *tinker_newWindow(struct tk_string *title, i64 rows, i64 columns)
{
    start();
    return shown(tb_new_window(title->bytes, (int)rows, (int)columns, TB_WINDOW_CLOSE));
}

tb_window *tinker_newWindowAt(struct tk_string *title, i64 width, i64 height)
{
    start();
    if (!tb_has(TB_FEATURE_PICTURES))
        tk_rt_stop_here(TK_STOP_NEEDS_DESKTOP);
    return shown(tb_new_window_at(title->bytes, (int)width, (int)height, TB_WINDOW_CLOSE));
}

/* A control just made: there, or out of memory. */
static tb_control *made(tb_control *c)
{
    if (!c)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    return c;
}

/* Room for a control's, menu item's or window's handler, with none yet. */
static void add_handler(void *of, tb_window *w, hand_fn *hand)
{
    if (tb.count == tb.room) {
        i64 room = tb.room ? tb.room * 2 : 16;
        struct handler *more = realloc(tb.handlers, (usize)room * sizeof(*more));
        if (!more)
            tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
        tb.handlers = more;
        tb.room = room;
    }
    tb.handlers[tb.count++] = (struct handler){ of, w, hand, NULL };
}

/* ---- What each handler is handed ---- */

static void call(struct handler *h, const i64 *values, const struct tk_shape *const *shapes, i64 count);

static void hand_nothing(struct handler *h)
{
    call(h, NULL, NULL, 0);
}

/* A value with no shape: a check box's tick, a choice. */
static void hand_value(struct handler *h)
{
    const i64 values[1] = { tb_get_value(h->of) };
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
static void hand_text(struct handler *h)
{
    const i64 values[1] = { (i64)text_of(h->of) };
    const struct tk_shape *const shapes[1] = { &tk_rt_shape_string };
    call(h, values, shapes, 1);
}

/* A points window's new inside. */
static void hand_size(struct handler *h)
{
    int width, height;
    tb_content_size_at(h->window, &width, &height);
    const i64 values[2] = { width, height };
    const struct tk_shape *const shapes[2] = { NULL, NULL };
    call(h, values, shapes, 2);
}

/* A control that can have a handler, there with room for one. */
static tb_control *handled(tb_control *c, tb_window *w, hand_fn *hand)
{
    add_handler(made(c), w, hand);
    return c;
}

/* Names as the Toolbox keeps them, "a|b": a | in a name shows as ¦, as
 * Standard File shows one. */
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
    return handled(c, p->w, hand_value);
}

static tb_control *radio(const char *names, const struct place *p)
{
    return tb_new_radio(p->w, (int)p->a, (int)p->b, names, p->flags);
}

static tb_control *radio_at(const char *names, const struct place *p)
{
    return tb_new_radio_at(p->w, (int)p->a, (int)p->b, (int)p->c, (int)p->d, names, p->flags);
}

static tb_control *popup(const char *names, const struct place *p)
{
    return tb_new_popup(p->w, (int)p->a, (int)p->b, (int)p->c, names);
}

static tb_control *popup_at(const char *names, const struct place *p)
{
    return tb_new_popup_at(p->w, (int)p->a, (int)p->b, (int)p->c, (int)p->d, names);
}

/* ---- Controls ---- */

tb_control *tinker_newButton(tb_window *w, i64 row, i64 column, struct tk_string *name)
{
    return handled(tb_new_button(w, (int)row, (int)column, name->bytes, 0), w, hand_nothing);
}

tb_control *tinker_newButtonAt(tb_window *w, i64 x, i64 y, i64 width, i64 height, struct tk_string *name)
{
    return handled(tb_new_button_at(w, (int)x, (int)y, (int)width, (int)height, name->bytes, 0), w, hand_nothing);
}

tb_control *tinker_newCheck(tb_window *w, i64 row, i64 column, struct tk_string *name)
{
    return handled(tb_new_check(w, (int)row, (int)column, name->bytes), w, hand_value);
}

tb_control *tinker_newCheckAt(tb_window *w, i64 x, i64 y, i64 width, i64 height, struct tk_string *name)
{
    return handled(tb_new_check_at(w, (int)x, (int)y, (int)width, (int)height, name->bytes), w, hand_value);
}

tb_control *tinker_newRadio(tb_window *w, i64 row, i64 column, struct tk_list *names, i64 down)
{
    const struct place p = { w, row, column, 0, 0, down ? TB_RADIO_DOWN : 0 };
    return with_names(names, radio, &p);
}

tb_control *tinker_newRadioAt(tb_window *w, i64 x, i64 y, i64 width, i64 height, struct tk_list *names, i64 down)
{
    const struct place p = { w, x, y, width, height, down ? TB_RADIO_DOWN : 0 };
    return with_names(names, radio_at, &p);
}

tb_control *tinker_newPopup(tb_window *w, i64 row, i64 column, i64 columns, struct tk_list *names)
{
    const struct place p = { w, row, column, columns, 0, 0 };
    return with_names(names, popup, &p);
}

tb_control *tinker_newPopupAt(tb_window *w, i64 x, i64 y, i64 width, i64 height, struct tk_list *names)
{
    const struct place p = { w, x, y, width, height, 0 };
    return with_names(names, popup_at, &p);
}

tb_control *tinker_newField(tb_window *w, i64 row, i64 column, i64 columns, struct tk_string *text)
{
    return handled(tb_new_field(w, (int)row, (int)column, (int)columns, text->bytes), w, hand_text);
}

tb_control *tinker_newFieldAt(tb_window *w, i64 x, i64 y, i64 width, i64 height, struct tk_string *text)
{
    return handled(tb_new_field_at(w, (int)x, (int)y, (int)width, (int)height, text->bytes), w, hand_text);
}

tb_control *tinker_newPasswordField(tb_window *w, i64 row, i64 column, i64 columns)
{
    return handled(tb_new_password_field(w, (int)row, (int)column, (int)columns), w, hand_text);
}

tb_control *tinker_newPasswordFieldAt(tb_window *w, i64 x, i64 y, i64 width, i64 height)
{
    return handled(tb_new_password_field_at(w, (int)x, (int)y, (int)width, (int)height), w, hand_text);
}

tb_control *tinker_newLabel(tb_window *w, i64 row, i64 column, i64 columns, struct tk_string *text)
{
    return made(tb_new_label(w, (int)row, (int)column, (int)columns, text->bytes));
}

tb_control *tinker_newLabelAt(tb_window *w, i64 x, i64 y, i64 width, i64 height, struct tk_string *text)
{
    return made(tb_new_label_at(w, (int)x, (int)y, (int)width, (int)height, text->bytes));
}

void tinker_moveAt(tb_control *c, i64 x, i64 y, i64 width, i64 height)
{
    tb_move_at(c, (int)x, (int)y, (int)width, (int)height);
}

void tinker_setSizeLimitsAt(tb_window *w, i64 min_width, i64 min_height, i64 max_width, i64 max_height)
{
    tb_set_size_limits_at(w, (int)min_width, (int)min_height, (int)max_width, (int)max_height);
}

/* ---- Menus ---- */

tb_menu *tinker_newMenu(struct tk_string *title)
{
    start();
    tb_menu *m = tb_new_menu(title->bytes);
    if (!m)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    return m;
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

struct item *tinker_addItem(tb_menu *m, struct tk_string *name, struct tk_string *shortcut)
{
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
    add_handler(it, NULL, hand_nothing);
    return it;
}

void tinker_addSeparator(tb_menu *m)
{
    tb_add_separator(m);
}

void tinker_setMenuBar(tb_window *w, struct tk_list *menus)
{
    tb_menu **bar = malloc((usize)(menus->len ? menus->len : 1) * sizeof(*bar));
    if (!bar)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    for (i64 i = 0; i < menus->len; i++)
        bar[i] = (tb_menu *)menus->items[i];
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

i64 tinker_isTicked(struct item *it)
{
    return (tb_get_item(it->menu, it->number) & TB_ITEM_TICKED) != 0;
}

void tinker_setTicked(struct item *it, i64 on)
{
    set_flag(it, TB_ITEM_TICKED, on);
}

i64 tinker_isEnabled(void *thing)
{
    const struct item *it = item_of(thing);
    return it ? !(tb_get_item(it->menu, it->number) & TB_ITEM_DISABLED) : tb_is_enabled(thing);
}

void tinker_setEnabled(void *thing, i64 on)
{
    const struct item *it = item_of(thing);
    if (it)
        set_flag(it, TB_ITEM_DISABLED, !on);
    else
        tb_enable(thing, on != 0);
}

/* ---- Values ---- */

void tinker_setText(tb_control *c, struct tk_string *text)
{
    tb_set_text(c, text->bytes);
}

struct tk_string *tinker_getText(tb_control *field)
{
    return text_of(field);
}

i64 tinker_isChecked(tb_control *check)
{
    return tb_get_value(check) != 0;
}

void tinker_setChecked(tb_control *check, i64 on)
{
    tb_set_value(check, on ? 1 : 0);
}

i64 tinker_getChoice(tb_control *c)
{
    return tb_get_value(c);
}

void tinker_setChoice(tb_control *c, i64 choice)
{
    tb_set_value(c, (int)choice);
}

/* ---- Handlers ---- */

/* The handler kept for a control or menu item, or for a window (of
 * NULL). */
static struct handler *handler_of(const void *of, const tb_window *w)
{
    for (i64 i = 0; i < tb.count; i++)
        if (tb.handlers[i].of == of && (of || tb.handlers[i].window == w))
            return &tb.handlers[i];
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

/* A control whose window has been closed is gone: nothing to keep. */
static void on(void *of, struct tk_function *f)
{
    struct handler *h = handler_of(of, NULL);
    if (h)
        keep(h, f);
}

void tinker_onClick(void *control, struct tk_function *f)
{
    on(control, f);
}

void tinker_onCheck(tb_control *check, struct tk_function *f)
{
    on(check, f);
}

void tinker_onChoose(tb_control *c, struct tk_function *f)
{
    on(c, f);
}

void tinker_onEdit(tb_control *field, struct tk_function *f)
{
    on(field, f);
}

/* A window's resize handler, handed its new width and height. Only a
 * window placed in points has one: a window in cells (and any window in
 * text) is never resized by the program. */
void tinker_onResize(tb_window *w, struct tk_function *f)
{
    struct handler *h = handler_of(NULL, w);
    if (!h) {
        int width, height;
        tb_content_size_at(w, &width, &height);
        if (!width)
            return;
        add_handler(NULL, w, hand_size);
        h = &tb.handlers[tb.count - 1];
    }
    keep(h, f);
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
        } else {
            tb.handlers[kept++] = tb.handlers[i];
        }
    }
    tb.count = kept;
}

/* A handler called with its values, and any error it gives back shown in
 * a Stop alert. */
static void call(struct handler *h, const i64 *values, const struct tk_shape *const *shapes, i64 count)
{
    struct tk_function *f = h->f;
    tk_rt_retain_as((i64)f, &tk_rt_shape_function);    /* kept through the call */
    struct tk_string *err = (struct tk_string *)tk_rt_hand(f, values, shapes, count);
    tk_rt_release(f);
    if (err) {
        tb_alert(TB_STOP, err->bytes, "OK");
        tk_rt_release(err);
    }
}

/* What happened to a control, menu item or window: its handler, if it
 * has one, handed what it takes. */
static void happened(const void *of, const tb_window *w)
{
    struct handler *h = handler_of(of, w);
    if (h && h->f)
        h->hand(h);
}

void tinker_run(void)
{
    if (!tb.started)
        return;                     /* no window was ever opened: nothing to wait for */
    tb_event e;
    while (tb.windows > 0 && tb_next_event(&e, TB_FOREVER)) {
        if ((e.kind == TB_EVENT_CONTROL || e.kind == TB_EVENT_TEXT) && e.control) {
            happened(e.control, NULL);
        } else if (e.kind == TB_EVENT_MENU) {
            const struct item *it = chosen(e.menu, e.item);
            if (it)
                happened(it, NULL);
        } else if (e.kind == TB_EVENT_RESIZE && e.window) {
            happened(NULL, e.window);
        } else if (e.kind == TB_EVENT_CLOSE && e.window) {
            forget_handlers(e.window);
            tb_close_window(e.window);      /* hidden, not freed: the program may still hold its parts */
            tb.windows--;
        } else if (e.kind == TB_EVENT_QUIT) {
            tb_quit();
        }
    }
    forget_handlers(NULL);
    tb_end();
    tk_rt_before_stop = NULL;
    tb.started = false;
    tb.windows = 0;
}
