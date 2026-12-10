/* Controls Lab (Apps/Controls Lab): every Toolbox control in one window,
 * in each of its states, for seeing a controls theme in real life and
 * trying it by hand (docs/theme-format-spec.md, "The Toolbox draws
 * controls from a theme: the plan"; Paul, 10 Dec 2026).
 *
 * Buttons (plain, default, greyed), tick boxes (on, off, greyed), radio
 * sets across and down, pop-ups, fields (and a greyed one), tabs, a list
 * and a progress bar. The buttons move the bar, so the fill can be
 * watched growing; Grey Out greys or brings back the controls marked
 * as greyable. Whatever was last used shows at the bottom. */

#include "gs.h"
#include "toolbox.h"

static tb_window *win;
static tb_control *bar, *status, *grey_check, *less, *more, *greyable[4];
static int amount = 40;

static void say(const char *what)
{
    tb_set_text(status, what);
}

int main(void)
{
    if (!tb_start())
        return 1;
    win = tb_new_window("Controls Lab", 22, 60, 0);
    if (!win)
        return 1;

    tb_new_label(win, 0, 0, 20, "Buttons");
    less = tb_new_button(win, 1, 0, "Less", 0);
    more = tb_new_button(win, 1, 9, "More", 0);
    greyable[0] = tb_new_button(win, 1, 18, "Greyed", 0);
    tb_new_label(win, 3, 0, 20, "Tick boxes");
    tb_set_value(tb_new_check(win, 4, 0, "Play startup chime"), 1);
    tb_new_check(win, 5, 0, "Play alert sounds");
    greyable[1] = tb_new_check(win, 6, 0, "Greyed tick box");
    grey_check = tb_new_check(win, 7, 0, "Grey out");
    tb_set_value(grey_check, 1);

    tb_new_label(win, 9, 0, 20, "Radios across");
    tb_set_value(tb_new_radio(win, 10, 0, "Low|Medium|High", 0), 1);
    tb_new_label(win, 12, 0, 20, "Radios down");
    tb_new_radio(win, 13, 0, "Green|Yellow|Blue", TB_RADIO_DOWN);

    tb_new_label(win, 0, 32, 20, "Pop-ups");
    tb_new_popup(win, 1, 32, 16, "Glass|Sosumi|Wild Eep|Chime");
    greyable[2] = tb_new_popup(win, 3, 32, 16, "Greyed");
    tb_new_label(win, 5, 32, 20, "Fields");
    tb_new_field(win, 6, 33, 20, "Studio speakers");
    greyable[3] = tb_new_field(win, 8, 33, 20, "Greyed field");

    tb_new_tabs(win, 10, 32, "General|Sound|Display");
    tb_control *list = tb_new_list(win, 12, 32, 4, 24, NULL, NULL);
    static const char *const rows[] = { "Chimes", "Glass", "Sosumi", "Wild Eep", "Boing", "Droplet" };
    tb_list_set_count(list, 6);
    for (int i = 0; i < 6; i++)
        tb_list_set_row(list, i, rows[i]);

    tb_new_label(win, 17, 0, 20, "Progress");
    bar = tb_new_bar(win, 18, 0, 56);
    tb_set_value(bar, amount);
    status = tb_new_label(win, 20, 0, 40, "Use anything: it shows here.");
    tb_new_button(win, TB_BUTTON_ROW, 0, "Cancel", 0);
    tb_new_button(win, TB_BUTTON_ROW, 0, "OK", TB_BUTTON_DEFAULT);
    for (int i = 0; i < 4; i++)
        tb_enable(greyable[i], false);
    tb_show_window(win);

    for (;;) {
        tb_event e;
        if (!tb_next_event(&e, TB_FOREVER) || e.kind == TB_EVENT_QUIT || e.kind == TB_EVENT_CLOSE)
            break;
        if (e.kind != TB_EVENT_CONTROL && e.kind != TB_EVENT_SELECT)
            continue;
        tb_control *c = e.control;
        char what[80];
        if (c == grey_check) {
            for (int i = 0; i < 4; i++)
                tb_enable(greyable[i], !tb_get_value(c));
            snprintf(what, sizeof(what), "Grey out: %s", tb_get_value(c) ? "on" : "off");
        } else if (c == less) {
            amount = amount >= 10 ? amount - 10 : 0;
            tb_set_value(bar, amount);
            snprintf(what, sizeof(what), "Progress: %d%%", amount);
        } else if (c == more) {
            amount = amount <= 90 ? amount + 10 : 100;
            tb_set_value(bar, amount);
            snprintf(what, sizeof(what), "Progress: %d%%", amount);
        } else {
            snprintf(what, sizeof(what), "Used: its value is now %d", e.item);
        }
        say(what);
    }
    return 0;
}
