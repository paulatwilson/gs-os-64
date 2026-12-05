/* System Settings (Apps/System Settings): your own settings, like macOS's
 * System Settings. Panels down the left, the chosen panel on the right.
 *
 *   Appearance   CLI Colour: your prompt and welcome
 *   Startup      Start Mode: CLI or GUI (the desktop)
 *   File Colours the colour each file type shows in, in cat
 *
 * Everything here is yours alone: it's kept in Home/Settings/System
 * Settings.ini (settings.h), which only you can read. A change is saved
 * as soon as it's made, as on a Mac; the shell picks up the colour at
 * its next prompt, and the start mode counts from your next login.
 *
 * Keys: Up and Down choose a panel; Return, Right or Tab go into it;
 * Shift-Tab comes back out. ^Q quits. */

#include "toolbox.h"
#include "settings.h"

#define SIDEBAR_COLS 18
#define PANEL_COL    (SIDEBAR_COLS + 4)
#define PANEL_COLS   46

enum { PANEL_APPEARANCE, PANEL_STARTUP, PANEL_FILES, PANELS };
static const char *const panel_names[PANELS] = { "Appearance", "Startup", "File Colours" };
#define WINDOW_ROWS 17

static gs_settings *cfg;
static tb_window *win;
static tb_menu *file_menu;
static int close_item, quit_item;
static tb_control *sidebar;

/* Each panel's controls, so the panel can be shown or hidden. */
#define MAX_PANEL_CONTROLS 8
static tb_control *panel_controls[PANELS][MAX_PANEL_CONTROLS];
static int panel_count[PANELS];
static tb_control *panel_first[PANELS];     /* where Tab or Return lands */
static int shown = -1;

static tb_control *colour_radio, *preview;
static tb_control *mode_radio, *mode_note;
static tb_control *types_list, *type_colour_radio, *defaults_button;

/* ---- Building the panels ---- */

static tb_control *add(int panel, tb_control *c)
{
    if (c && panel_count[panel] < MAX_PANEL_CONTROLS)
        panel_controls[panel][panel_count[panel]++] = c;
    return c;
}

static tb_control *label(int panel, int row, const char *text, int colour)
{
    tb_control *c = add(panel, tb_new_label(win, row, PANEL_COL, PANEL_COLS, text));
    if (colour)
        tb_set_colour(c, colour);
    return c;
}

static void build_appearance(int colour)
{
    int p = PANEL_APPEARANCE;
    label(p, 1, "Appearance", TB_WHITE);
    label(p, 3, "CLI Colour", 0);
    label(p, 4, "Used for your prompt and your welcome.", TB_GREY);
    colour_radio = add(p, tb_new_radio(win, 6, PANEL_COL,
                                       "Green|Yellow|Orange|Red|Purple|Blue", TB_RADIO_DOWN));
    tb_set_value(colour_radio, colour);
    label(p, 13, "Preview:", TB_GREY);
    preview = add(p, tb_new_label(win, 13, PANEL_COL + 9, 12, "Home ]"));
    panel_first[p] = colour_radio;
}

static void build_startup(bool desktop)
{
    int p = PANEL_STARTUP;
    label(p, 1, "Startup", TB_WHITE);
    label(p, 3, "Start Mode", 0);
    label(p, 4, "How GS/OS 64 starts when you log in.", TB_GREY);
    mode_radio = add(p, tb_new_radio(win, 6, PANEL_COL,
                                     "CLI: the command line|GUI: the desktop", TB_RADIO_DOWN));
    tb_set_value(mode_radio, desktop ? 1 : 0);
    mode_note = label(p, 9, "The desktop isn't built yet, so you'll", TB_YELLOW);
    add(p, tb_new_label(win, 10, PANEL_COL, PANEL_COLS, "start in the CLI for now."));
    tb_set_colour(panel_controls[p][panel_count[p] - 1], TB_YELLOW);
    panel_first[p] = mode_radio;
}

/* A file colour (settings.h) as a toolbox colour. */
static int tb_file_colour(int colour)
{
    if (colour >= 0 && colour < 6)
        return TB_GREEN + colour;
    if (colour == GS_FILE_WHITE)
        return TB_WHITE;
    if (colour == GS_FILE_GREY)
        return TB_GREY;
    return TB_DEFAULT;
}

/* Each type's name in its colour; the radio set shows the chosen type's. */
static void show_file_colours(void)
{
    for (int i = 0; i < GS_FILE_TYPES; i++)
        tb_list_set_colour(types_list, i, 0, tb_file_colour(gs_file_colour(cfg, gs_file_types[i])));
    tb_set_value(type_colour_radio, gs_file_colour(cfg, gs_file_types[tb_get_value(types_list)]));
}

static void build_file_colours(void)
{
    int p = PANEL_FILES;
    label(p, 1, "File Colours", TB_WHITE);
    label(p, 3, "The colour each type shows in, in cat.", TB_GREY);
    static const int widths[] = { 12 };
    types_list = add(p, tb_new_list(win, 5, PANEL_COL, GS_FILE_TYPES, 12, NULL, widths));
    tb_list_set_count(types_list, GS_FILE_TYPES);
    tb_list_set_row(types_list, 0, "Folders");
    for (int i = 1; i < GS_FILE_TYPES; i++)
        tb_list_set_row(types_list, i, gs_file_types[i]);
    type_colour_radio = add(p, tb_new_radio(win, 5, PANEL_COL + 16,
                            "Green|Yellow|Orange|Red|Purple|Blue|White|Grey|Plain", TB_RADIO_DOWN));
    defaults_button = add(p, tb_new_button(win, 15, PANEL_COL, "Use Defaults", 0));
    show_file_colours();
    panel_first[p] = types_list;
}

/* The preview in the chosen colour; the desktop note only for GUI. */
static void update(void)
{
    tb_set_colour(preview, TB_GREEN + tb_get_value(colour_radio));
    bool note = shown == PANEL_STARTUP && tb_get_value(mode_radio) == 1;
    tb_show_control(mode_note, note);
    tb_show_control(panel_controls[PANEL_STARTUP][panel_count[PANEL_STARTUP] - 1], note);
}

static void show_panel(int panel)
{
    if (panel == shown)
        return;
    shown = panel;
    for (int p = 0; p < PANELS; p++)
        for (int i = 0; i < panel_count[p]; i++)
            tb_show_control(panel_controls[p][i], p == panel);
    update();
}

/* ---- Saving ---- */

static void save(void)
{
    int err = gs_settings_save(cfg);
    if (err == GS_ERR_BAD_FILE)
        tb_alert(TB_STOP, "Your settings file couldn't be read, so it wasn't changed.", "OK");
    else if (err != GS_OK) {
        char m[200];
        snprintf(m, sizeof(m), "Your settings couldn't be saved: %s.", gs_error_text(err));
        tb_alert(TB_STOP, m, "OK");
    }
}

static void changed(tb_control *c)
{
    if (c == colour_radio)
        gs_settings_set_colour(cfg, GS_SET_COLOUR, tb_get_value(c));
    else if (c == mode_radio)
        gs_settings_set_text(cfg, GS_SET_START_IN, tb_get_value(c) == 1 ? "desktop" : "cli");
    else if (c == type_colour_radio)
        gs_settings_set_file_colour(cfg, gs_file_types[tb_get_value(types_list)], tb_get_value(c));
    else if (c == defaults_button) {
        if (tb_alert(TB_CAUTION, "Set every file colour back to its default?",
                     "Use Defaults|Cancel") != 0)
            return;
        for (int i = 0; i < GS_FILE_TYPES; i++)
            gs_settings_set_file_colour(cfg, gs_file_types[i], gs_file_colour_default(gs_file_types[i]));
    } else
        return;
    save();
    if (c == type_colour_radio || c == defaults_button)
        show_file_colours();
    update();
}

/* ---- The window ---- */

static void make_window(void)
{
    win = tb_new_window("System Settings", 0, 0, TB_WINDOW_CLOSE);
    tb_set_info(win, "Your own settings: other people have theirs.");
    tb_set_key_bar(win, "Up Down  Panels   Tab  Into a panel   ^Q Quit");

    file_menu = tb_new_menu("File");
    close_item = tb_add_item(file_menu, "Close", 'W', 0);
    tb_add_separator(file_menu);
    quit_item = tb_add_item(file_menu, "Quit", 'Q', 0);
    tb_set_menu_bar(win, &file_menu, 1);

    static const int widths[] = { SIDEBAR_COLS };
    sidebar = tb_new_list(win, 1, 1, PANELS, SIDEBAR_COLS, NULL, widths);
    tb_list_set_count(sidebar, PANELS);
    for (int i = 0; i < PANELS; i++)
        tb_list_set_row(sidebar, i, panel_names[i]);

    /* A line between the sidebar and the panel. */
    for (int r = 0; r < WINDOW_ROWS; r++)
        tb_set_colour(tb_new_label(win, r, SIDEBAR_COLS + 2, 1, "\xe2\x94\x82"), TB_DARK_GREY);  /* │ */
}

int main(void)
{
    if (!tb_start())
        return 1;

    cfg = gs_settings_open(GS_SYSTEM_SETTINGS);
    if (!cfg) {
        tb_alert(TB_STOP, "System Settings couldn't find your home folder.", "OK");
        tb_end();
        return 1;
    }
    /* Login has already put your settings in the file; these are only
     * for a file that's gone missing since. */
    struct gs_user_info me;
    int colour = 5;
    if (gs_get_user(&me) == GS_OK && me.colour < 6)
        colour = (int)me.colour;
    colour = gs_settings_colour(cfg, GS_SET_COLOUR, colour);
    char mode[16];
    gs_settings_text(cfg, GS_SET_START_IN, mode, sizeof(mode), "cli");

    make_window();
    build_appearance(colour);
    build_startup(strcmp(mode, "desktop") == 0);
    build_file_colours();
    show_panel(PANEL_APPEARANCE);
    tb_show_window(win);
    tb_focus(sidebar);

    tb_event e;
    while (tb_next_event(&e, TB_FOREVER)) {
        switch (e.kind) {
        case TB_EVENT_SELECT:
            if (e.control == sidebar)
                show_panel(e.item);
            else if (e.control == types_list)
                show_file_colours();
            break;
        case TB_EVENT_CONTROL:
            if (e.control == sidebar)
                tb_focus(panel_first[shown]);       /* Return: into the panel */
            else if (e.control == types_list)
                tb_focus(type_colour_radio);        /* Return: on to its colour */
            else
                changed(e.control);
            break;
        case TB_EVENT_KEY:
            if (GS_KEY_BASE(e.key) == GS_KEY_RIGHT && tb_get_focus(win) == sidebar)
                tb_focus(panel_first[shown]);
            break;
        case TB_EVENT_MENU:
            if (e.item == close_item || e.item == quit_item)
                tb_quit();
            break;
        case TB_EVENT_CLOSE:
        case TB_EVENT_QUIT:
            tb_quit();          /* nothing to ask: every change is saved already */
            break;
        }
    }
    tb_end();
    gs_settings_close(cfg);
    return 0;
}
