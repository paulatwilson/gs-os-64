/* The Toolbox's Dialog Manager: dialogs the program fills with controls.
 * (Alerts, the ready-made kind, are in alert.c.)
 *
 *   ┌──────────────────────────────────────────┐
 *   │ rainbow strip                            │
 *   │  Find                                    │
 *   │                                          │
 *   │  [milk________________________________]  │
 *   │                                          │
 *   │  [x] Match case    (•) Down  ( ) Up      │
 *   │                                          │
 *   │                    [ Cancel ]  [< Find >]│
 *   └──────────────────────────────────────────┘
 *
 * A dialog is a floating window that only shows while tb_run_dialog is
 * running. tb_run_dialog takes every key (no menus, no shortcuts) until
 * a button is pressed or Esc cancels, then hides it again. The controls
 * keep their values, so it can be run again. This is the IIgs's
 * ModalDialog cut down: only buttons come back to the program.
 *
 * The program's menus are off while a dialog is up, so the dialog
 * gives its text fields the usual Edit keys itself: ^Z Undo, ^Y Redo,
 * ^X Cut, ^C Copy, ^V Paste and ^A Select All. */

#include "tb_private.h"

tb_window *tb_new_dialog(const char *title, int rows, int columns)
{
    tb_window *d = tb_new_window(title, rows, columns, TB_WINDOW_FLOATING | TB_WINDOW_CLOSE);
    if (!d)
        return NULL;
    d->dialog = true;
    tb_close_window(d);              /* it shows when it's run */
    return d;
}

/* The Edit keys, for a text field (or area) with the keys. */
static bool edit_key(tb_window *d, int key)
{
    tb_control *f = tbw_focus(d);
    if (!f || f->kind != TBC_TEXT)
        return false;
    tb_text *t = f->te;
    switch (key) {
    case 'Z' - 64: tb_text_undo(t);       break;
    case 'Y' - 64: tb_text_redo(t);       break;
    case 'X' - 64: tb_text_cut(t);        break;
    case 'C' - 64: tb_text_copy(t);       break;
    case 'V' - 64: tb_text_paste(t);      break;
    case 'A' - 64: tb_text_select_all(t); break;
    default: return false;
    }
    tbx_invalidate();
    return true;
}

int tb_run_dialog(tb_window *d)
{
    return tbd_run(d, NULL);
}

/* The loop behind tb_run_dialog. Standard File passes hooks, so it can
 * react to lists and keys as well as buttons; the public call passes
 * none. Esc always ends it with -1. */
int tbd_run(tb_window *d, const struct tbd_hooks *h)
{
    if (!d)
        return -1;
    tb_show_window(d);
    /* The keys start where they were left, or on the first control
     * that takes them; a text field's text is selected, ready to type over. */
    tb_control *f = tbw_focus(d);
    if (f)
        tb_focus(f);
    if (h && h->started)
        h->started(h->data);

    int result = -1;
    tbe_modal_start();
    for (;;) {
        tbx_paint_and_send();
        struct tbx_input in;
        if (tbw_scroll_tick())               /* a text selection held past the edge */
            continue;
        tbe_modal_wait(tbw_scroll_wait(), &in);
        if (in.kind == TBX_STOPPING) {
            tb_quit();               /* the program is being stopped */
            break;
        }
        if (in.kind == TBX_REDRAW) {
            tbe_redraw();
            continue;
        }
        if (in.kind == TBX_CLOSE && in.window == d)
            break;                   /* its close box: as Esc */
        tb_event e;
        memset(&e, 0, sizeof(e));
        int used;
        if (in.kind == TBX_CONTEXT && in.window == d) {   /* the text menu, on a field or label */
            if (!tbw_label_menu(d, in.row, in.col, in.x, in.y))
                tbw_text_menu(d, in.row, in.col, in.x, in.y);
            continue;
        }
        if ((in.kind == TBX_MOVED || in.kind == TBX_LET_GO) && tbk_held()) {   /* picking a label's text */
            tbk_drag(in.x, in.y);
            if (in.kind == TBX_LET_GO)
                tbk_let_go();
            tbx_invalidate();
            continue;
        }
        /* A press held in a text area or field: dragging picks text, as
         * in a window (Get Info, About boxes). */
        if (in.kind == TBX_MOVED) {
            tbw_moved(in.x, in.y, &e);
            tbx_invalidate();
            continue;
        }
        if (in.kind == TBX_CONTEXT_CHOICE) {
            if (tbc_context_choosable(in.col) && !tbw_label_menu_choice(in.col))
                tbw_text_menu_choice(in.col, &e);
            tbx_invalidate();
            continue;
        }
        if (in.kind == TBX_LET_GO) {
            used = tbw_let_go(&e);           /* a press on one of several picked rows */
            if (used == 0) {
                tbx_invalidate();
                continue;
            }
        } else if (in.kind == TBX_CLICK && in.window == d) {
            tbw_press_at(in.x, in.y, in.mods);   /* where, and Shift: for text clicks */
            if (tbw_label_press(d, in.row, in.x, in.y, in.mods)) {
                tbx_invalidate();
                continue;
            }
            tbk_clear();
            used = tbc_dropdown_click(d, in.row, in.col, in.x, in.y, &e);
            if (used == 0)
                used = tbw_click(d, in.row, in.col, in.x, in.y, false, &e);
            if (used == 0)
                continue;
        } else if (in.kind == TBX_KEY) {
            int key = in.key;
            if (tbk_key(key))
                continue;
            if (h && h->key && h->key(key, h->data)) {
                tbx_invalidate();
                continue;
            }
            if (edit_key(d, key))
                continue;
            used = tbw_key(key, &e);
            if (used == 0) {
                print("\a");         /* a key nothing here uses */
                continue;
            }
        } else {
            continue;
        }
        tbx_invalidate();
        if (used == 2 && e.kind == TB_EVENT_CLOSE)
            break;                   /* Esc */
        if (h && h->after) {
            if (used == 1)
                e.kind = TB_EVENT_NONE;
            int r = h->after(&e, h->data);
            if (r != TBD_GO_ON) {
                result = r;
                break;
            }
            continue;
        }
        if (used == 2 && e.kind == TB_EVENT_CONTROL && e.control->kind == TBC_BUTTON) {
            result = tbc_button_number(e.control);
            break;
        }
    }
    tbe_modal_end();
    tb_close_window(d);
    return result;
}
