/* Controls Lab (Apps/Controls Lab): every Toolbox control in one window,
 * in each of its states, for seeing a controls theme in real life and
 * trying it by hand (docs/theme-format-spec.md, "The Toolbox draws
 * controls from a theme: the plan"; Paul, 10 Dec 2026).
 *
 * Laid out as a form: each control's name on its left, a clear row
 * between controls. Less and More move the bar, so the fill can be
 * watched growing; Grey out greys or brings back the greyed controls.
 * The list lets several rows be picked. Whatever was last used shows
 * at the bottom. On the right, a combo box and a search box over a list
 * (Paul, 10 Dec 2026). */

#include "gs.h"
#include "toolbox.h"

#define COL 12                           /* where the controls start */
#define RIGHT 54                         /* the right-hand column's controls */

static tb_window *win;
static tb_control *bar, *status, *grey_check, *less, *more, *busy, *greyable[4];
static tb_control *combo, *found;
static const char *const themes[] = { "Keycap", "Keys", "Phosphor", "Pinstripe", "Needle",
                                      "Console", "Instrument", "Soft", "Retro", "Bare",
                                      "Hockey Sticks", "Keyboard", "Monkey", "Turnkey" };
#define THEMES ((int)(sizeof(themes) / sizeof(themes[0])))
static int amount = 40;

/* TEMP: close-lock-up tracing */
static void ct(const char *fmt, ...)
{
    char line[160];
    va_list a;
    va_start(a, fmt);
    int n = vsnprintf(line, sizeof(line), fmt, a);
    va_end(a);
    if (n > 0)
        gs_log_line(GS_LOG_INFO, line, (usize)(n < (int)sizeof(line) ? n : (int)sizeof(line) - 1));
}

int main(void)
{
    if (!tb_start())
        return 1;
    win = tb_new_window("Controls Lab", 34, 80, 0);
    if (!win)
        return 1;

    tb_set_value(tb_new_check(win, 0, COL, "Play startup chime"), 1);
    tb_new_check(win, 1, COL, "Play alert sounds");
    greyable[0] = tb_new_check(win, 2, COL, "Greyed tick box");
    grey_check = tb_new_check(win, 3, COL, "Grey out");
    tb_set_value(grey_check, 1);

    tb_new_label(win, 5, 0, COL, "Alert:");
    tb_new_dropdown(win, 5, COL, 16, "Glass|Sosumi|Wild Eep|Chime");
    greyable[1] = tb_new_dropdown(win, 5, COL + 18, 12, "Greyed");

    tb_new_label(win, 7, 0, COL, "Name:");
    tb_new_field(win, 7, COL + 1, 20, "Studio speakers");
    tb_new_label(win, 9, 0, COL, "Greyed:");
    greyable[2] = tb_new_field(win, 9, COL + 1, 20, "Greyed field");

    tb_new_label(win, 11, 0, COL, "Volume:");
    tb_set_value(tb_new_radio(win, 11, COL, "Low|Medium|High", 0), 1);

    tb_new_label(win, 13, 0, COL, "Colour:");
    tb_set_value(tb_new_radio(win, 13, COL, "Green|Yellow|Blue", TB_RADIO_DOWN), 2);

    tb_new_label(win, 17, 0, COL, "Tabs:");
    tb_new_tabs(win, 17, COL + 1, "General|Sound|Display");

    tb_new_label(win, 20, 0, COL, "Sounds:");
    tb_control *list = tb_new_list(win, 20, COL + 1, 5, 24, NULL, NULL);
    static const char *const rows[] = { "Chimes", "Glass", "Sosumi", "Wild Eep", "Boing", "Droplet", "Quack" };
    tb_list_set_count(list, 7);
    for (int i = 0; i < 7; i++)
        tb_list_set_row(list, i, rows[i]);
    tb_list_pick_several(list, true);

    tb_new_label(win, 27, 0, COL, "Copying:");
    bar = tb_new_bar(win, 27, COL, 30);
    tb_set_value(bar, amount);
    less = tb_new_button(win, 29, COL, "Less", 0);
    more = tb_new_button(win, 29, COL + 8, "More", 0);
    greyable[3] = tb_new_button(win, 29, COL + 16, "Greyed", 0);
    busy = tb_new_button(win, 29, COL + 26, "Busy 5 s", 0);   /* the wait watch: no answer for 5 seconds */

    tb_new_label(win, 5, RIGHT - 8, 8, "Theme:");
    combo = tb_new_combo(win, 5, RIGHT, 22, "Keycap|Keys|Phosphor|Pinstripe|Needle|Console|Instrument");
    tb_new_label(win, 9, RIGHT - 8, 8, "Find:");
    found = tb_new_list(win, 11, RIGHT + 1, 8, 20, NULL, NULL);
    tb_list_set_count(found, THEMES);
    for (int i = 0; i < THEMES; i++)
        tb_list_set_row(found, i, themes[i]);
    tb_list_pick_several(found, true);
    tb_new_search(win, 9, RIGHT, 22, found);

    status = tb_new_label(win, 32, 0, 78, "Use anything: it shows here.");
    tb_new_button(win, TB_BUTTON_ROW, 0, "Cancel", 0);
    tb_new_button(win, TB_BUTTON_ROW, 0, "OK", TB_BUTTON_DEFAULT);
    for (int i = 0; i < 4; i++)
        tb_enable(greyable[i], false);
    tb_show_window(win);

    for (;;) {
        tb_event e;
        bool got = tb_next_event(&e, TB_FOREVER);
        ct("[closetrace] app: event got=%d kind=%d", (int)got, got ? (int)e.kind : -1);
        if (!got || e.kind == TB_EVENT_QUIT || e.kind == TB_EVENT_CLOSE)
            break;
        if (e.kind != TB_EVENT_CONTROL && e.kind != TB_EVENT_SELECT)
            continue;
        tb_control *c = e.control;
        char what[80];
        if (c == grey_check) {
            for (int i = 0; i < 4; i++)
                tb_enable(greyable[i], !tb_get_value(c));
            snprintf(what, sizeof(what), "Grey out: %s", tb_get_value(c) ? "on" : "off");
        } else if (c == busy) {
            ct("[closetrace] app: busy start");
            gs_sleep(5000);              /* not reading letters: the pointer over it is the watch */
            ct("[closetrace] app: busy end");
            snprintf(what, sizeof(what), "Busy for 5 seconds");
        } else if (c == less || c == more) {
            amount += c == less ? -10 : 10;
            amount = amount < 0 ? 0 : amount > 100 ? 100 : amount;
            tb_set_value(bar, amount);
            snprintf(what, sizeof(what), "Progress: %d%%", amount);
        } else if (c == combo) {
            char typed[64];
            tb_get_text(combo, typed, sizeof(typed));
            snprintf(what, sizeof(what), "Combo box: picked %s (name %d)", typed, e.item);
        } else if (c == found) {
            /* Rows count every row, even while narrowed. */
            int n = tb_list_picked_count(found), first = -1;
            for (int i = 0; i < THEMES && first < 0; i++)
                if (tb_list_picked(found, i))
                    first = i;
            if (n == 0)
                snprintf(what, sizeof(what), "Search list: none picked");
            else if (n == 1)
                snprintf(what, sizeof(what), "Search list: row %d, %s", first, themes[first]);
            else
                snprintf(what, sizeof(what), "Search list: %d picked, first row %d, %s", n, first, themes[first]);
        } else {
            snprintf(what, sizeof(what), "Used: its value is now %d", e.item);
        }
        tb_set_text(status, what);
    }
    ct("[closetrace] app: leaving main");
    return 0;
}
