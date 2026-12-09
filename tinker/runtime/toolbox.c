/* Toolbox.tnkl's functions (docs/tinker-spec.md, milestone 2): windows,
 * buttons and labels, wrapping the GS/OS Toolbox (toolbox.h). A Window,
 * Button or Label is the Toolbox's own pointer, which Tinker passes
 * around and never looks inside (a type made in C).
 *
 * The Toolbox starts with the first window. run() waits for events and
 * calls the Tinker function onClick gave a button (through tk_rt_hand, as
 * filter and map do); an error it gives back is shown in a Stop alert
 * (Paul's choice B). Closing a window hides it and gives up its buttons'
 * handlers; it isn't freed, so a Button or Label the program still holds
 * never points at freed memory. Closing the last one ends run(), the
 * Toolbox gives the screen back, and the program carries on. */

#include "runtime.h"
#include "toolbox.h"
#include <stdlib.h>

/* Each button newButton made, its window, and its handler, if any. */
struct button {
    tb_control *button;
    tb_window *window;
    struct tk_function *f;          /* its own reference, or NULL */
};

static struct {
    bool started;
    i64 windows;                    /* open now */
    struct button *buttons;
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

tb_window *tinker_newWindow(struct tk_string *title, i64 rows, i64 columns)
{
    start();
    tb_window *w = tb_new_window(title->bytes, (int)rows, (int)columns, TB_WINDOW_CLOSE);
    if (!w)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    tb_show_window(w);
    tb.windows++;
    return w;
}

tb_control *tinker_newButton(tb_window *w, i64 row, i64 column, struct tk_string *name)
{
    if (tb.count == tb.room) {
        i64 room = tb.room ? tb.room * 2 : 16;
        struct button *more = realloc(tb.buttons, (usize)room * sizeof(*more));
        if (!more)
            tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
        tb.buttons = more;
        tb.room = room;
    }
    tb_control *c = tb_new_button(w, (int)row, (int)column, name->bytes, 0);
    if (!c)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    tb.buttons[tb.count++] = (struct button){ c, w, NULL };
    return c;
}

tb_control *tinker_newLabel(tb_window *w, i64 row, i64 column, i64 columns, struct tk_string *text)
{
    tb_control *c = tb_new_label(w, (int)row, (int)column, (int)columns, text->bytes);
    if (!c)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    return c;
}

void tinker_setText(tb_control *label, struct tk_string *text)
{
    tb_set_text(label, text->bytes);
}

static struct button *button_of(const tb_control *button)
{
    for (i64 i = 0; i < tb.count; i++)
        if (tb.buttons[i].button == button)
            return &tb.buttons[i];
    return NULL;
}

/* The handler is borrowed (C borrows what it's handed), so the button
 * keeps a reference of its own; a second onClick replaces the first. A
 * button whose window has been closed is gone: nothing to keep. */
void tinker_onClick(tb_control *button, struct tk_function *f)
{
    struct button *b = button_of(button);
    if (!b)
        return;
    tk_rt_retain_as((i64)f, &tk_rt_shape_function);
    if (b->f)
        tk_rt_release(b->f);
    b->f = f;
}

/* Forgets a window's buttons, or every one (window NULL), giving up their
 * handlers. */
static void forget_buttons(const tb_window *window)
{
    i64 kept = 0;
    for (i64 i = 0; i < tb.count; i++) {
        if (!window || tb.buttons[i].window == window) {
            if (tb.buttons[i].f)
                tk_rt_release(tb.buttons[i].f);
        } else {
            tb.buttons[kept++] = tb.buttons[i];
        }
    }
    tb.count = kept;
}

/* A button was pressed: its handler, and any error it gives back shown in
 * a Stop alert. */
static void clicked(const tb_control *button)
{
    struct button *b = button_of(button);
    if (!b || !b->f)
        return;
    struct tk_function *f = b->f;
    tk_rt_retain_as((i64)f, &tk_rt_shape_function);    /* kept through the call */
    struct tk_string *err = (struct tk_string *)tk_rt_hand(f, NULL, NULL, 0);
    tk_rt_release(f);
    if (err) {
        tb_alert(TB_STOP, err->bytes, "OK");
        tk_rt_release(err);
    }
}

void tinker_run(void)
{
    if (!tb.started)
        return;                     /* no window was ever opened: nothing to wait for */
    tb_event e;
    while (tb.windows > 0 && tb_next_event(&e, TB_FOREVER)) {
        if (e.kind == TB_EVENT_CONTROL && e.control) {
            clicked(e.control);
        } else if (e.kind == TB_EVENT_CLOSE && e.window) {
            forget_buttons(e.window);
            tb_close_window(e.window);      /* hidden, not freed: the program may still hold its parts */
            tb.windows--;
        } else if (e.kind == TB_EVENT_QUIT) {
            tb_quit();
        }
    }
    forget_buttons(NULL);
    tb_end();
    tk_rt_before_stop = NULL;
    tb.started = false;
    tb.windows = 0;
}
