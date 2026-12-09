/* Toolbox.tnkl's functions (docs/tinker-spec.md, milestone 2): windows,
 * buttons and labels, wrapping the GS/OS Toolbox (toolbox.h). A Window,
 * Button or Label is the Toolbox's own pointer, which Tinker passes
 * around and never looks inside (a type made in C).
 *
 * Windows, buttons and labels placed in points (newWindowAt and the other
 * ...At calls) wrap the Toolbox's _at calls: desktop only, so newWindowAt
 * run in text stops the program (Paul's choice A, 9 Dec 2026).
 *
 * The Toolbox starts with the first window. run() waits for events and
 * calls the Tinker function onClick gave a button, or onResize a points
 * window (through tk_rt_hand, as filter and map do); an error it gives
 * back is shown in a Stop alert (Paul's choice B). Closing a window hides
 * it and gives up its handlers; it isn't freed, so a Button or Label the program still holds
 * never points at freed memory. Closing the last one ends run(), the
 * Toolbox gives the screen back, and the program carries on. */

#include "runtime.h"
#include "toolbox.h"
#include <stdlib.h>

/* A handler a button or a window has (onClick, onResize): the button
 * (NULL for a window's), its window, and its own reference to it, or
 * NULL. */
struct handler {
    tb_control *button;
    tb_window *window;
    struct tk_function *f;
};

static struct {
    bool started;
    i64 windows;                    /* open now */
    struct handler *handlers;
    i64 count, room;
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

/* Room for a button's or window's handler, with none yet. */
static void add_handler(tb_control *button, tb_window *w)
{
    if (tb.count == tb.room) {
        i64 room = tb.room ? tb.room * 2 : 16;
        struct handler *more = realloc(tb.handlers, (usize)room * sizeof(*more));
        if (!more)
            tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
        tb.handlers = more;
        tb.room = room;
    }
    tb.handlers[tb.count++] = (struct handler){ button, w, NULL };
}

static tb_control *new_button(tb_control *c, tb_window *w)
{
    add_handler(made(c), w);
    return c;
}

tb_control *tinker_newButton(tb_window *w, i64 row, i64 column, struct tk_string *name)
{
    return new_button(tb_new_button(w, (int)row, (int)column, name->bytes, 0), w);
}

tb_control *tinker_newButtonAt(tb_window *w, i64 x, i64 y, i64 width, i64 height, struct tk_string *name)
{
    return new_button(tb_new_button_at(w, (int)x, (int)y, (int)width, (int)height, name->bytes, 0), w);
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

void tinker_setText(tb_control *label, struct tk_string *text)
{
    tb_set_text(label, text->bytes);
}

/* The handler kept for a button, or for a window (button NULL). */
static struct handler *handler_of(const tb_control *button, const tb_window *w)
{
    for (i64 i = 0; i < tb.count; i++)
        if (tb.handlers[i].button == button && (button || tb.handlers[i].window == w))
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

/* A button whose window has been closed is gone: nothing to keep. */
void tinker_onClick(tb_control *button, struct tk_function *f)
{
    struct handler *h = handler_of(button, NULL);
    if (h)
        keep(h, f);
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
        add_handler(NULL, w);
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
    if (!h || !h->f)
        return;
    struct tk_function *f = h->f;
    tk_rt_retain_as((i64)f, &tk_rt_shape_function);    /* kept through the call */
    struct tk_string *err = (struct tk_string *)tk_rt_hand(f, values, shapes, count);
    tk_rt_release(f);
    if (err) {
        tb_alert(TB_STOP, err->bytes, "OK");
        tk_rt_release(err);
    }
}

/* A points window was resized: its handler, handed the new size. */
static void resized(tb_window *w)
{
    int width, height;
    tb_content_size_at(w, &width, &height);
    const i64 values[2] = { width, height };
    const struct tk_shape *const shapes[2] = { NULL, NULL };
    call(handler_of(NULL, w), values, shapes, 2);
}

void tinker_run(void)
{
    if (!tb.started)
        return;                     /* no window was ever opened: nothing to wait for */
    tb_event e;
    while (tb.windows > 0 && tb_next_event(&e, TB_FOREVER)) {
        if (e.kind == TB_EVENT_CONTROL && e.control) {
            call(handler_of(e.control, NULL), NULL, NULL, 0);
        } else if (e.kind == TB_EVENT_RESIZE && e.window) {
            resized(e.window);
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
