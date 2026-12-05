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
    if (!d)
        return -1;
    tb_show_window(d);
    /* The keys start where they were left, or on the first control
     * that takes them; a text field's text is selected, ready to type over. */
    tb_control *f = tbw_focus(d);
    if (f)
        tb_focus(f);

    int result = -1;
    for (;;) {
        tbx_paint_and_send();
        int key = gs_get_key(TB_FOREVER);
        if (key < 0) {
            tb_quit();               /* the program is being stopped */
            break;
        }
        if (key == 0)
            continue;
        if (key == GS_KEY_REDRAW) {
            tbe_redraw();
            continue;
        }
        if (edit_key(d, key))
            continue;
        tb_event e;
        memset(&e, 0, sizeof(e));
        int used = tbw_key(key, &e);
        if (used == 0) {
            print("\a");             /* a key nothing here uses */
            continue;
        }
        tbx_invalidate();
        if (used == 2 && e.kind == TB_EVENT_CLOSE)
            break;                   /* Esc */
        if (used == 2 && e.kind == TB_EVENT_CONTROL && e.control->kind == TBC_BUTTON) {
            result = tbc_button_number(e.control);
            break;
        }
    }
    tb_close_window(d);
    return result;
}
