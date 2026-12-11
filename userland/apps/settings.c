/* System Settings (Apps/System Settings): your own settings, like macOS's
 * System Settings. Panels down the left, the chosen panel on the right.
 *
 *   Appearance   Colour: your prompt, welcome and controls; Picture: yours
 *                on the login screen (System/Pictures/People); Controls: the
 *                controls theme (System/Themes/Controls), the title bar
 *                theme (System/Themes/Title Bars) and Light or Dark;
 *                apps redraw once saved (WS_LOOK_CHANGED)
 *   Desktop      the desktop picture (System/Pictures/Desktop), the screen
 *                saver (System/Screen Savers) and how long before it starts;
 *                the window server is told once saved (WINDOWSERVER_SETTINGS)
 *   Display      the computer's screen size: 1080p, 2K or 4K, for everyone,
 *                from the next restart. Saving it runs addo screensize, so
 *                an admin's password is asked for (screensize.c)
 *   Graphics     Draw with the GPU (greyed with no GPU; asks before turning
 *                it off) and Show Frame Times on the menu bar; the window
 *                server is told once saved too
 *   Startup      Start Mode: CLI or GUI (the desktop)
 *   File Colours the colour each file type shows in, in cat
 *   Apps         who may run each app (run lists, runlist.h)
 *
 * Everything but Apps is yours alone: it's kept in Home/Settings/System
 * Settings.ini (settings.h), which only you can read. Apps changes each
 * app's own package.info, so it's for everyone; anyone may look, and
 * only those with U on an app's package.info (its owner and admins, by
 * default) may change it.
 *
 * Your own settings wait for Save (the button, or ^S; Paul, 8 Dec 2026):
 * nothing is written, and the window server isn't told, until then.
 * Closing or quitting with changes not saved asks Save, Don't Save or
 * Cancel, as GS Edit does. Apps changes the shared package.info files
 * at once, as before (its bigger changes ask first). Once saved, the
 * shell picks up the colour at its next prompt, and the start mode
 * counts from your next login.
 *
 * Keys: Up and Down choose a panel; Return, Right or Tab go into it;
 * Shift-Tab comes back out. ^S saves, ^Q quits. */

#include "toolbox.h"
#include "settings.h"
#include "names.h"
#include "runlist.h"
#include "accounts.h"
#include "windowserver.h"
#include <string.h>

#define SIDEBAR_COLS 18
#define PANEL_COL    (SIDEBAR_COLS + 4)
#define PANEL_COLS   46

enum { PANEL_APPEARANCE, PANEL_DESKTOP, PANEL_DISPLAY, PANEL_GRAPHICS, PANEL_STORAGE, PANEL_STARTUP, PANEL_FILES,
       PANEL_APPS, PANELS };
static const char *const panel_names[PANELS] = { "Appearance", "Desktop", "Display", "Graphics",
                                                 "Storage", "Startup", "File Colours", "Apps" };
#define WINDOW_ROWS 17

static gs_settings *cfg;
static tb_window *win;
static tb_menu *file_menu;
static int save_item, close_item;
static tb_control *sidebar;

/* Each panel's controls, so the panel can be shown or hidden. */
#define MAX_PANEL_CONTROLS 20
static tb_control *panel_controls[PANELS][MAX_PANEL_CONTROLS];
static int panel_count[PANELS];
static tb_control *panel_first[PANELS];     /* where Tab or Return lands */
static int shown = -1;

static tb_control *colour_radio, *preview, *picture_dropdown, *theme_dropdown, *light_dropdown, *bar_dropdown, *pointer_dropdown;
static tb_control *blink_dropdown;
static tb_control *mode_radio;
static tb_control *backdrop_dropdown, *saver_dropdown, *after_dropdown, *try_button;
static tb_control *gpu_check, *times_check;
static tb_control *swap_status, *swap_size, *swap_enable;
static tb_control *size_radio, *text_radio, *pointer_radio;
static tb_control *types_list, *type_colour_radio, *defaults_button;
static tb_control *apps_list, *apps_status, *runs_list, *remove_button, *open_button, *owner_button;
static tb_control *people_dropdown, *add_person_button, *groups_dropdown, *add_group_button;
static tb_control *rights_label, *apps_note;
static tb_control *save_button;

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

/* Picture: one of System/Pictures/People, by name. Login gives everyone
 * one, so yours is normally there; a drop-down always shows a choice, so if
 * yours has gone it shows the first until you pick (nothing is saved). */
static char picture_names[GS_PICTURES_MAX][GS_PICTURE_NAME_MAX];
static int picture_count;

static void build_picture(int p)
{
    static char choices[GS_PICTURES_MAX * GS_PICTURE_NAME_MAX];
    choices[0] = '\0';
    picture_count = pictures_list(picture_names, GS_PICTURES_MAX);
    if (picture_count < 0)
        picture_count = 0;
    for (int i = 0; i < picture_count; i++) {
        if (i)
            strlcat(choices, "|", sizeof(choices));
        strlcat(choices, picture_names[i], sizeof(choices));
    }
    label(p, 15, "Picture", 0);
    picture_dropdown = add(p, tb_new_dropdown(win, 15, PANEL_COL + 9, 0, choices));
    label(p, 16, "Yours on the login screen.", TB_GREY);

    char mine[GS_PICTURE_NAME_MAX];
    gs_settings_text(cfg, GS_SET_PICTURE, mine, sizeof(mine), "");
    for (int i = 0; i < picture_count; i++)
        if (strcmp(picture_names[i], mine) == 0)
            tb_set_value(picture_dropdown, i);
    tb_enable(picture_dropdown, picture_count > 0);
}

/* Controls and title bars: a theme from System/Themes/Controls and one
 * from System/Themes/Title Bars (or None, the built-in look), and Light
 * or Dark. */
#define THEMES_MAX 32
static char theme_names[THEMES_MAX][64], bar_names[THEMES_MAX][64], pointer_names[THEMES_MAX][64];
static int theme_count, bar_count, pointer_count;

/* The SVG files in a themes folder, then None, as names and a menu. */
static int read_themes(const char *folder, char names[][64], char *menu, usize menu_size)
{
    int n = 0;
    strlcpy(menu, "", menu_size);
    struct gs_volume_info vol;
    char path[300];
    if (gs_volume(&vol) == GS_OK) {
        snprintf(path, sizeof(path), "/%s/%s", vol.name, folder);
        int fd = gs_open(path, GS_OPEN_READ, NULL);
        struct gs_file_info info;
        while (fd >= 0 && n < THEMES_MAX - 1 && gs_read_folder(fd, &info) == 1)
            if (strcmp(info.type, "SVG") == 0 && strlen(info.name) < 64 && !strchr(info.name, '|')) {
                strlcpy(names[n++], info.name, 64);
                strlcat(menu, info.name, menu_size);
                strlcat(menu, "|", menu_size);
            }
        if (fd >= 0)
            gs_close(fd);
    }
    strlcpy(names[n++], GS_NONE, 64);
    strlcat(menu, "None", menu_size);
    return n;
}

static tb_control *theme_choice(int p, int row, const char *title, const char *menu, char names[][64], int n,
                                const char *key, const char *fallback)
{
    add(p, tb_new_label(win, row, PANEL_COL + 18, 10, title));
    tb_control *d = add(p, tb_new_dropdown(win, row, PANEL_COL + 28, 0, menu));
    char mine[64];
    gs_settings_text(cfg, key, mine, sizeof(mine), fallback);
    for (int i = 0; i < n; i++)
        if (strcmp(names[i], mine) == 0)
            tb_set_value(d, i);
    return d;
}

/* The text cursor's blink (toolbox-spec, "The text cursor"): ms lit,
 * then dark; 0 never blinks. Normal is GS/OS's from the start. A number
 * put in the file by hand shows as the nearest. */
static const int blink_ms[] = { 0, 500, GS_DEFAULT_CURSOR_BLINK, 125 };
#define BLINK_CHOICES 4

static void build_blink(int p)
{
    add(p, tb_new_label(win, 14, PANEL_COL + 18, 10, "Cursor"));
    blink_dropdown = add(p, tb_new_dropdown(win, 14, PANEL_COL + 28, 0, "Steady|Slow|Normal|Fast"));
    i64 mine = gs_settings_number(cfg, GS_SET_CURSOR_BLINK, GS_DEFAULT_CURSOR_BLINK);
    int best = 2;
    for (int i = 0; i < BLINK_CHOICES; i++) {
        i64 d = mine - blink_ms[i], b = mine - blink_ms[best];
        if ((d < 0 ? -d : d) < (b < 0 ? -b : b))
            best = i;
    }
    tb_set_value(blink_dropdown, best);
}

static void build_theme(int p)
{
    static char menu[THEMES_MAX * 64], bar_menu[THEMES_MAX * 64], pointer_menu[THEMES_MAX * 64];
    theme_count = read_themes(CONTROLS_THEMES_FOLDER, theme_names, menu, sizeof(menu));
    bar_count = read_themes(TITLE_BAR_THEMES_FOLDER, bar_names, bar_menu, sizeof(bar_menu));
    theme_dropdown = theme_choice(p, 6, "Controls", menu, theme_names, theme_count, GS_SET_CONTROLS_THEME,
                                  GS_DEFAULT_CONTROLS_THEME);
    bar_dropdown = theme_choice(p, 10, "Title Bars", bar_menu, bar_names, bar_count, GS_SET_TITLE_BAR_THEME,
                                GS_DEFAULT_TITLE_BAR_THEME);
    pointer_count = read_themes(POINTER_THEMES_FOLDER, pointer_names, pointer_menu, sizeof(pointer_menu));
    pointer_dropdown = theme_choice(p, 12, "Pointers", pointer_menu, pointer_names, pointer_count,
                                    GS_SET_POINTER_THEME, GS_DEFAULT_POINTER_THEME);
    char mine[64];
    add(p, tb_new_label(win, 8, PANEL_COL + 18, 10, "Mode"));
    light_dropdown = add(p, tb_new_dropdown(win, 8, PANEL_COL + 28, 0, "Dark|Light"));
    gs_settings_text(cfg, GS_SET_LIGHT_DARK, mine, sizeof(mine), "dark");
    tb_set_value(light_dropdown, strcasecmp(mine, "light") == 0 ? 1 : 0);
    build_blink(p);
}

static void build_appearance(int colour)
{
    int p = PANEL_APPEARANCE;
    label(p, 1, "Appearance", TB_WHITE);
    label(p, 3, "Colour", 0);
    label(p, 4, "Your prompt, your welcome and your controls.", TB_GREY);
    colour_radio = add(p, tb_new_radio(win, 6, PANEL_COL,
                                       "Green|Yellow|Orange|Red|Purple|Blue", TB_RADIO_DOWN));
    tb_set_value(colour_radio, colour);
    label(p, 13, "Preview:", TB_GREY);
    preview = add(p, tb_new_label(win, 13, PANEL_COL + 9, 12, "Home ]"));
    build_picture(p);
    build_theme(p);
    panel_first[p] = colour_radio;
}

/* ---- Desktop: picture and screen saver ---- */

#define CHOICES_MAX 64
#define CHOICE_MAX  64
static char backdrops[CHOICES_MAX][CHOICE_MAX], savers[CHOICES_MAX][CHOICE_MAX];
static int backdrop_count, saver_count;
static const int after_minutes[] = { 1, 2, 5, 10, 15, 30, 0 };
#define AFTER_CHOICES 7

/* "None", then the names in a folder of the system's of one type, for a
 * drop-down. Returns how many, None included. */
static int list_choices(const char *folder, const char *type, char names[][CHOICE_MAX], char *menu, usize size)
{
    strlcpy(names[0], GS_NONE, CHOICE_MAX);
    strlcpy(menu, GS_NONE, size);
    int n = 1;
    struct gs_volume_info vol;
    char path[300];
    if (gs_volume(&vol) != GS_OK)
        return n;
    snprintf(path, sizeof(path), "/%s/%s", vol.name, folder);
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return n;
    struct gs_file_info info;
    while (n < CHOICES_MAX && gs_read_folder(fd, &info) == 1)
        if (strcmp(info.type, type) == 0 && strlen(info.name) < CHOICE_MAX && !strchr(info.name, '|')) {
            strlcpy(names[n++], info.name, CHOICE_MAX);
            strlcat(menu, "|", size);
            strlcat(menu, info.name, size);
        }
    gs_close(fd);
    return n;
}

static void choose(tb_control *dropdown, char names[][CHOICE_MAX], int count, const char *setting,
                   const char *fallback)
{
    char mine[CHOICE_MAX];
    gs_settings_text(cfg, setting, mine, sizeof(mine), fallback);
    for (int i = 0; i < count; i++)
        if (strcmp(names[i], mine) == 0)
            tb_set_value(dropdown, i);
}

static void build_desktop(void)
{
    int p = PANEL_DESKTOP;
    static char menu[CHOICES_MAX * CHOICE_MAX];
    label(p, 1, "Desktop", TB_WHITE);

    label(p, 3, "Picture", 0);
    backdrop_count = list_choices(DESKTOP_PICTURES_FOLDER, "SVG", backdrops, menu, sizeof(menu));
    backdrop_dropdown = add(p, tb_new_dropdown(win, 3, PANEL_COL + 14, 0, menu));
    choose(backdrop_dropdown, backdrops, backdrop_count, GS_SET_DESKTOP_PICTURE, GS_DEFAULT_DESKTOP_PICTURE);
    label(p, 4, "Behind your icons and windows.", TB_GREY);

    label(p, 6, "Screen Saver", 0);
    saver_count = list_choices(SCREEN_SAVERS_FOLDER, "SYS", savers, menu, sizeof(menu));
    saver_dropdown = add(p, tb_new_dropdown(win, 6, PANEL_COL + 14, 0, menu));
    choose(saver_dropdown, savers, saver_count, GS_SET_SCREEN_SAVER, GS_DEFAULT_SCREEN_SAVER);

    label(p, 8, "Start After", 0);
    after_dropdown = add(p, tb_new_dropdown(win, 8, PANEL_COL + 14, 0,
                                      "1 minute|2 minutes|5 minutes|10 minutes|15 minutes|30 minutes|Never"));
    i64 after = gs_settings_number(cfg, GS_SET_SAVER_AFTER, GS_DEFAULT_SAVER_AFTER);
    for (int i = 0; i < AFTER_CHOICES; i++)
        if (after_minutes[i] == after)
            tb_set_value(after_dropdown, i);
    label(p, 9, "With no key, click or move.", TB_GREY);

    try_button = add(p, tb_new_button(win, 11, PANEL_COL, "Try It Now", 0));
    tb_enable(try_button, tb_get_value(saver_dropdown) > 0);
    label(p, 13, "Waking it asks for your password.", TB_GREY);
    panel_first[p] = backdrop_dropdown;
}

/* ---- Graphics: the GPU and Frame Times ---- */

static bool has_gpu(void)
{
    struct gs_gpu_info g;
    return gs_gpu_info(&g) == GS_OK && g.kind == GS_GPU_VIRGL;
}

/* ---- Display: the computer's screen size ---- */

static const char *const screen_sizes[] = { "1080p", "2K", "4K" };
static const u32 screen_widths[] = { 1920, 2560, 3840 };
#define SCREEN_SIZES 3
static int saved_size = -1;              /* the setting's choice, -1 for none */

static void build_display(void)
{
    int p = PANEL_DISPLAY;
    label(p, 1, "Display", TB_WHITE);
    label(p, 3, "Screen Size", 0);
    size_radio = add(p, tb_new_radio(win, 4, PANEL_COL,
                                     "1080p: 1920 by 1080|2K: 2560 by 1440|4K: 3840 by 2160",
                                     TB_RADIO_DOWN));
    label(p, 7, "More room; everything stays as sharp.", TB_GREY);
    label(p, 8, "For everyone, after a restart. Asks an admin.", TB_GREY);

    /* Yours alone: the Toolbox and the window server read them. */
    char words[16];
    label(p, 10, "Text Size", 0);
    text_radio = add(p, tb_new_radio(win, 11, PANEL_COL, "Normal|Large|Larger", 0));
    gs_settings_text(cfg, GS_SET_TEXT_SIZE, words, sizeof(words), "normal");
    tb_set_value(text_radio, strcasecmp(words, "larger") == 0 ? 2 : strcasecmp(words, "large") == 0 ? 1 : 0);
    label(p, 12, "Open apps take it when they next start.", TB_GREY);

    label(p, 14, "Pointer Size", 0);
    pointer_radio = add(p, tb_new_radio(win, 15, PANEL_COL, "Normal|Large", 0));
    gs_settings_text(cfg, GS_SET_POINTER_SIZE, words, sizeof(words), "normal");
    tb_set_value(pointer_radio, strcasecmp(words, "large") == 0 ? 1 : 0);

    /* The setting, or with none the size the screen is now. */
    gs_settings *sys = gs_settings_open_system();
    char now[16] = "";
    if (sys) {
        gs_settings_text(sys, GS_SET_SCREEN_SIZE, now, sizeof(now), "");
        gs_settings_close(sys);
    }
    int shown_size = 1;
    struct gs_screen_info screen;
    for (int i = 0; i < SCREEN_SIZES; i++)
        if (strcasecmp(now, screen_sizes[i]) == 0)
            saved_size = shown_size = i;
    if (saved_size < 0 && gs_display_size(&screen) == GS_OK)
        for (int i = 0; i < SCREEN_SIZES; i++)
            if (screen.width == screen_widths[i])
                saved_size = shown_size = i;
    tb_set_value(size_radio, shown_size);
    if (gs_display_size(&screen) != GS_OK)
        tb_enable(size_radio, false);
    panel_first[p] = size_radio;
}

/* Run addo screensize: the system's password box asks, as admin. True
 * if it was changed. */
static bool save_screen_size(int pick)
{
    struct gs_volume_info vol;
    char path[400];
    if (gs_volume(&vol) != GS_OK)
        return false;
    snprintf(path, sizeof(path), "/%s/System/Commands/addo", vol.name);
    char *args[] = { "addo", "--reason", "System Settings wants to change the screen size.",
                     "screensize", (char *)screen_sizes[pick], NULL };
    int id = gs_spawn(path, 5, args);
    return id >= 0 && gs_wait(id) == 0;
}

static const char *const swap_sizes[] = { "16", "32", "64", "96" };

static void update_swap(void)
{
    i64 configured = gs_swap_area(0);
    struct gs_swap_info active;
    char text[64];
    if (configured < 0 || gs_swap_info(&active) != GS_OK) {
        strlcpy(text, "Swap is unavailable.", sizeof(text));
        configured = -1;
    } else if (active.total_bytes) {
        snprintf(text, sizeof(text), "%lu MiB enabled.", active.total_bytes >> 20);
    } else if (configured) {
        snprintf(text, sizeof(text), "%ld MiB reserved. Restart to enable.", configured);
    } else {
        strlcpy(text, "Swap is disabled.", sizeof(text));
    }
    tb_set_text(swap_status, text);
    tb_enable(swap_size, configured == 0);
    tb_enable(swap_enable, configured == 0);
}

static void build_storage(void)
{
    int p = PANEL_STORAGE;
    label(p, 1, "Swap on the main drive", TB_DEFAULT);
    swap_status = label(p, 3, "", TB_DEFAULT);
    label(p, 5, "Reserved space", TB_DEFAULT);
    swap_size = add(p, tb_new_dropdown(win, 5, PANEL_COL + 17, 0, "16 MiB|32 MiB|64 MiB|96 MiB"));
    tb_set_value(swap_size, 2);
    swap_enable = add(p, tb_new_button(win, 7, PANEL_COL, "Enable Swap", 0));
    label(p, 9, "Requires an administrator and a restart.", TB_GREY);
    panel_first[p] = swap_size;
}

static void enable_swap(void)
{
    int pick = tb_get_value(swap_size);
    if (pick < 0 || (usize)pick >= sizeof(swap_sizes) / sizeof(swap_sizes[0]))
        return;
    struct gs_volume_info vol;
    int err = gs_volume(&vol);
    if (!err) {
        char addo[400], command[400], reason[96];
        snprintf(addo, sizeof(addo), "/%s/System/Commands/addo", vol.name);
        snprintf(command, sizeof(command), "/%s/System/Commands/swaparea", vol.name);
        snprintf(reason, sizeof(reason), "System Settings wants to reserve %s MiB for swap.", swap_sizes[pick]);
        char *args[] = { "addo", "--reason", reason, command, (char *)swap_sizes[pick], NULL };
        err = gs_run(addo, 5, args);
    }
    update_swap();
    if (err == -GS_ERR_NO_SPACE) {
        tb_alert(TB_STOP, "There isn't enough contiguous space for that swap area.", "OK");
    } else if (err && err != -GS_ERR_EXISTS) {
        tb_alert(TB_NOTE, "Swap wasn't enabled.", "OK");
    } else {
        tb_alert(TB_NOTE, "Swap space is reserved. Restart to enable it.", "OK");
    }
}

static void build_graphics(void)
{
    int p = PANEL_GRAPHICS;
    label(p, 1, "Graphics", TB_WHITE);

    gpu_check = add(p, tb_new_check(win, 3, PANEL_COL, "Draw with the GPU"));
    if (has_gpu()) {
        tb_set_value(gpu_check, gs_settings_on(cfg, GS_SET_DRAW_WITH_GPU, true));
        label(p, 4, "Windows move faster and more smoothly.", TB_GREY);
    } else {
        tb_enable(gpu_check, false);
        label(p, 4, "No GPU found, so the CPU draws.", TB_GREY);
    }

    times_check = add(p, tb_new_check(win, 6, PANEL_COL, "Show Frame Times"));
    tb_set_value(times_check, gs_settings_on(cfg, GS_SET_FRAME_TIMES, false));
    label(p, 7, "How fast the screen draws, on the menu bar.", TB_GREY);
    panel_first[p] = tb_is_enabled(gpu_check) ? gpu_check : times_check;
}

/* The window server takes a change at once. */
static void tell_window_server(u32 kind)
{
    gs_box_post(WINDOWSERVER_BOX, &kind, sizeof(kind));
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
    static const int widths[] = { 12, 0 };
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


/* ---- Apps: who may run each one ---- */

#define MAX_APPS 128
struct app {
    char path[GSNAMES_PATH_MAX + 64];
    char name[64];
};
static struct app apps[MAX_APPS];
static int app_count;
static struct gs_run_list run;          /* the chosen app's */
/* What each row of runs_list is: a group, then the people. */
static bool run_row_person[2 * GS_RUN_NAMES_MAX];
static char run_row_name[2 * GS_RUN_NAMES_MAX][GS_RUN_NAME_MAX];

static void read_apps(const char *folder, const char *where)
{
    int fd = gs_open(folder, GS_OPEN_READ, NULL);
    if (fd < 0)
        return;
    struct gs_file_info info;
    while (app_count < MAX_APPS && gs_read_folder(fd, &info) == 1) {
        if (!(info.flags & GS_FLAG_FOLDER) || strcmp(info.type, "APP") != 0)
            continue;
        struct app *a = &apps[app_count];
        path_join(a->path, sizeof(a->path), folder, info.name);
        strlcpy(a->name, info.name, sizeof(a->name));
        char row[128];
        snprintf(row, sizeof(row), "%s|%s", info.name, where);
        tb_list_set_row(apps_list, app_count, row);
        app_count++;
    }
    gs_close(fd);
}

static void list_apps(void)
{
    struct gs_names_where w;
    gs_names_where(&w);
    app_count = 0;
    read_apps(w.utilities, "System");
    read_apps(w.apps, "Apps");
    read_apps(w.home_apps, "Your Apps");
    read_apps(w.commands, "Command");
    tb_list_set_count(apps_list, app_count);
}

struct people_text { char *out; usize size; };

static void add_person_choice(void *ctx, const char *name)
{
    struct people_text *t = ctx;
    for (int i = 0; i < run.people_count; i++)
        if (strcmp(run.people[i], name) == 0)
            return;                          /* on the list already */
    if (t->out[0])
        strlcat(t->out, "|", t->size);
    strlcat(t->out, name, t->size);
}

/* Everything on the Apps panel, from the chosen app's package.info. */
static void show_app(void)
{
    char text[160];
    memset(&run, 0, sizeof(run));
    int at = tb_get_value(apps_list);
    int err = app_count > 0 ? gs_run_list_read(apps[at].path, &run) : GS_ERR_NOT_FOUND;
    bool have = err == GS_OK;
    bool can = have && run.can_change;

    if (err == GS_ERR_BAD_FORMAT)
        tb_set_text(apps_status, "Its run list is damaged, so nobody can run it.");
    else if (!have)
        tb_set_text(apps_status, app_count ? "Its package.info couldn't be read." : "No apps found.");
    else if (!run.restricted)
        tb_set_text(apps_status, "Anyone with X may run it.");
    else {
        char owner[40];
        user_name(&run.owner, owner, sizeof(owner));
        bool names = run.group_count + run.people_count > 0;
        snprintf(text, sizeof(text),
                 names ? "Its owner (%s), its group (%s), and:" : "Only its owner (%s) and group (%s).",
                 owner, group_name(&run.group));
        tb_set_text(apps_status, text);
    }

    int rows = 0;
    for (int i = 0; i < run.group_count; i++) {
        snprintf(text, sizeof(text), "%s|group", run.groups[i]);
        tb_list_set_row(runs_list, rows, text);
        run_row_person[rows] = false;
        strlcpy(run_row_name[rows++], run.groups[i], GS_RUN_NAME_MAX);
    }
    for (int i = 0; i < run.people_count; i++) {
        snprintf(text, sizeof(text), "%s|person", run.people[i]);
        tb_list_set_row(runs_list, rows, text);
        run_row_person[rows] = true;
        strlcpy(run_row_name[rows++], run.people[i], GS_RUN_NAME_MAX);
    }
    tb_list_set_count(runs_list, rows);
    tb_show_control(runs_list, run.restricted);

    /* The drop-downs offer only people and groups not on the list, so
     * nobody can be added twice or by a wrong name. */
    static char people[1024];
    people[0] = '\0';
    struct people_text t = { people, sizeof(people) };
    if (have)
        gs_run_people_each(add_person_choice, &t);
    tb_set_text(people_dropdown, people);
    char groups[64] = "";
    for (int g = 0; g < GS_RUN_GROUP_COUNT && have; g++) {
        bool listed = false;
        for (int i = 0; i < run.group_count; i++)
            if (strcmp(run.groups[i], gs_run_group_names[g]) == 0)
                listed = true;
        if (!listed) {
            if (groups[0])
                strlcat(groups, "|", sizeof(groups));
            strlcat(groups, gs_run_group_names[g], sizeof(groups));
        }
    }
    tb_set_text(groups_dropdown, groups);

    tb_enable(runs_list, rows > 0);
    tb_enable(remove_button, can && rows > 0);
    tb_enable(open_button, can && run.restricted);
    tb_enable(owner_button, can && (!run.restricted || rows > 0));
    tb_enable(people_dropdown, can && people[0]);
    tb_enable(add_person_button, can && people[0]);
    tb_enable(groups_dropdown, can && groups[0]);
    tb_enable(add_group_button, can && groups[0]);

    if (!have || !run.rights[0])
        snprintf(text, sizeof(text), "Rights: none");
    else
        snprintf(text, sizeof(text), "Rights: %s%s", run.rights,
                 run.rights_count ? "" : " (don't count here)");
    tb_set_text(rights_label, text);

    if (have && !can) {
        tb_set_text(apps_note, "Only its owner or an admin can change this.");
        tb_set_colour(apps_note, TB_YELLOW);
    } else {
        tb_set_text(apps_note, "Rights are set when GS/OS is built.");
        tb_set_colour(apps_note, TB_GREY);
    }
}

static void build_apps(void)
{
    int p = PANEL_APPS;
    label(p, 1, "Apps", TB_WHITE);
    label(p, 2, "Who may run each app. This is for everyone.", TB_GREY);
    static const int widths[] = { 26, 0 };
    apps_list = add(p, tb_new_list(win, 3, PANEL_COL, 6, PANEL_COLS, NULL, widths));
    apps_status = label(p, 9, "", 0);
    static const int run_widths[] = { 14, 0 };
    /* Buttons spill 2 points above and below their row (Keycap's 20-point
     * keys), so each has an empty row between it and the next (Paul,
     * 10 Dec 2026). */
    runs_list = add(p, tb_new_list(win, 10, PANEL_COL, 5, 22, NULL, run_widths));
    remove_button = add(p, tb_new_button(win, 10, PANEL_COL + 24, "Remove", 0));
    open_button = add(p, tb_new_button(win, 12, PANEL_COL + 24, "Anyone Can Run It", 0));
    owner_button = add(p, tb_new_button(win, 14, PANEL_COL + 24, "Owner Only", 0));
    label(p, 16, "Person", 0);
    people_dropdown = add(p, tb_new_dropdown(win, 16, PANEL_COL + 8, 14, ""));
    add_person_button = add(p, tb_new_button(win, 16, PANEL_COL + 24, "Add", 0));
    label(p, 18, "Group", 0);
    groups_dropdown = add(p, tb_new_dropdown(win, 18, PANEL_COL + 8, 14, ""));
    add_group_button = add(p, tb_new_button(win, 18, PANEL_COL + 24, "Add", 0));
    rights_label = label(p, 20, "", 0);
    apps_note = label(p, 21, "", TB_GREY);
    list_apps();
    panel_first[p] = apps_list;
}

static void run_list_failed(int err)
{
    char m[200];
    if (err == GS_ERR_DENIED)
        snprintf(m, sizeof(m), "You can't change who can run %s.", apps[tb_get_value(apps_list)].name);
    else
        snprintf(m, sizeof(m), "That couldn't be changed: %s.", gs_error_text(err));
    tb_alert(TB_STOP, m, "OK");
}

/* A button on the Apps panel. True if it was one. */
static bool apps_changed(tb_control *c)
{
    const char *path = app_count ? apps[tb_get_value(apps_list)].path : NULL;
    const char *name = app_count ? apps[tb_get_value(apps_list)].name : "";
    char who[GS_RUN_NAME_MAX], m[200];
    int err = GS_OK;
    if (!path)
        return c == remove_button || c == open_button || c == owner_button ||
               c == add_person_button || c == add_group_button;
    if (c == add_person_button || c == add_group_button) {
        bool person = c == add_person_button;
        tb_dropdown_name(person ? people_dropdown : groups_dropdown, who, sizeof(who));
        if (who[0])
            err = gs_run_list_add(path, person, who);
    } else if (c == remove_button) {
        int r = tb_get_value(runs_list);
        if (r < run.group_count + run.people_count)
            err = gs_run_list_remove(path, run_row_person[r], run_row_name[r]);
    } else if (c == open_button) {
        snprintf(m, sizeof(m), "Let anyone with X run \xe2\x80\x9c%s\xe2\x80\x9d?", name);
        if (tb_alert(TB_CAUTION, m, "Anyone Can Run It|Cancel") != 0)    /* Cancel is the default */
            return true;
        err = gs_run_list_open(path);
    } else if (c == owner_button) {
        snprintf(m, sizeof(m), "Only the owner and owner group may run \xe2\x80\x9c%s\xe2\x80\x9d?", name);
        if (tb_alert(TB_CAUTION, m, "Owner Only|Cancel") != 0)
            return true;
        err = gs_run_list_close(path);
    } else {
        return false;
    }
    if (err && err != GS_ERR_EXISTS)
        run_list_failed(err);
    show_app();
    return true;
}

/* The preview in the chosen colour. */
static void update(void)
{
    tb_set_colour(preview, TB_GREEN + tb_get_value(colour_radio));
}

static void show_panel(int panel)
{
    if (panel == shown)
        return;
    shown = panel;
    tb_set_info(win, panel == PANEL_APPS ? "Apps: who may run each one, for everyone."
                     : panel == PANEL_STORAGE ? "Storage settings for this computer."
                     : "Your own settings: other people have theirs.");
    for (int p = 0; p < PANELS; p++)
        for (int i = 0; i < panel_count[p]; i++)
            tb_show_control(panel_controls[p][i], p == panel);
    update();
    if (panel == PANEL_APPS)
        show_app();             /* tb_show_control showed the run list too */
    if (panel == PANEL_STORAGE)
        update_swap();
}

/* ---- Saving ---- */

static bool unsaved;                     /* changes not written yet */
static bool tell_ws;                     /* among them, ones the window server shows */

/* Save and its menu item: greyed with nothing to save. Try It Now too
 * is greyed while there are changes, as it shows the saved saver. */
static void mark(bool changes)
{
    unsaved = changes;
    tb_enable(save_button, changes);
    tb_set_item(file_menu, save_item, changes ? 0 : TB_ITEM_DISABLED);
    tb_enable(try_button, !changes && tb_get_value(saver_dropdown) > 0);
}

/* True if it was saved. */
static bool save(void)
{
    if (!unsaved)
        return true;
    int err = gs_settings_save(cfg);
    if (err == GS_ERR_BAD_FILE) {
        tb_alert(TB_STOP, "Your settings file couldn't be read, so it wasn't changed.", "OK");
        return false;
    }
    if (err != GS_OK) {
        char m[200];
        snprintf(m, sizeof(m), "Your settings couldn't be saved: %s.", gs_error_text(err));
        tb_alert(TB_STOP, m, "OK");
        return false;
    }
    if (tell_ws)
        tell_window_server(WINDOWSERVER_SETTINGS);
    tell_ws = false;
    int pick = tb_get_value(size_radio);
    if (tb_is_enabled(size_radio) && pick != saved_size) {
        if (!save_screen_size(pick)) {
            tb_alert(TB_STOP, "The screen size wasn't changed: it needs an admin's name and password.",
                     "OK");
            mark(true);                  /* still to save */
            return false;
        }
        saved_size = pick;
    }
    mark(false);
    return true;
}

/* Before closing or quitting: true if it's all right to go (saved, or
 * not wanted). Cancel is last, so Return keeps you here. */
static bool ask_save(void)
{
    if (!unsaved)
        return true;
    int b = tb_alert(TB_CAUTION, "Save the changes to your settings?", "Save|Don't Save|Cancel");
    if (b == 0)
        return save();
    return b == 1;
}

static void changed(tb_control *c)
{
    if (apps_changed(c))
        return;
    if (c == swap_enable) {
        enable_swap();
        return;
    }
    if (c == swap_size)
        return;
    if (c == colour_radio) {
        gs_settings_set_colour(cfg, GS_SET_COLOUR, tb_get_value(c));
        tell_ws = true;                  /* the window server's glow, and apps' controls */
    } else if (c == theme_dropdown || c == light_dropdown || c == bar_dropdown || c == pointer_dropdown ||
               c == blink_dropdown) {
        int i = tb_get_value(c);
        if (c == theme_dropdown && i >= 0 && i < theme_count)
            gs_settings_set_text(cfg, GS_SET_CONTROLS_THEME, theme_names[i]);
        else if (c == bar_dropdown && i >= 0 && i < bar_count) {
            gs_settings_set_text(cfg, GS_SET_TITLE_BAR_THEME, bar_names[i]);
            /* The pointers move to the matching set, if there is one; the
             * person can change them back (theme-format-spec.md). */
            for (int j = 0; j < pointer_count; j++)
                if (strcmp(pointer_names[j], bar_names[i]) == 0) {
                    tb_set_value(pointer_dropdown, j);
                    gs_settings_set_text(cfg, GS_SET_POINTER_THEME, pointer_names[j]);
                }
        } else if (c == pointer_dropdown && i >= 0 && i < pointer_count)
            gs_settings_set_text(cfg, GS_SET_POINTER_THEME, pointer_names[i]);
        else if (c == light_dropdown)
            gs_settings_set_text(cfg, GS_SET_LIGHT_DARK, i == 1 ? "light" : "dark");
        else if (c == blink_dropdown && i >= 0 && i < BLINK_CHOICES)
            gs_settings_set_number(cfg, GS_SET_CURSOR_BLINK, blink_ms[i]);
        else
            return;
        tell_ws = true;
        mark(true);
        return;
    } else if (c == picture_dropdown) {
        int i = tb_get_value(c);
        if (i < 0 || i >= picture_count)
            return;
        gs_settings_set_text(cfg, GS_SET_PICTURE, picture_names[i]);
    } else if (c == backdrop_dropdown || c == saver_dropdown || c == after_dropdown) {
        int i = tb_get_value(c);
        if (c == backdrop_dropdown && i >= 0 && i < backdrop_count)
            gs_settings_set_text(cfg, GS_SET_DESKTOP_PICTURE, backdrops[i]);
        else if (c == saver_dropdown && i >= 0 && i < saver_count)
            gs_settings_set_text(cfg, GS_SET_SCREEN_SAVER, savers[i]);
        else if (c == after_dropdown && i >= 0 && i < AFTER_CHOICES)
            gs_settings_set_number(cfg, GS_SET_SAVER_AFTER, after_minutes[i]);
        else
            return;
        tell_ws = true;
        mark(true);
        return;
    } else if (c == gpu_check || c == times_check) {
        bool on = tb_get_value(c) != 0;
        if (c == gpu_check && !on &&
            tb_alert(TB_CAUTION, "Without the GPU, the CPU draws every window, so moving "
                                 "windows will be slower and less smooth.", "Turn Off|Keep On") != 0) {
            tb_set_value(c, 1);
            return;
        }
        gs_settings_set_on(cfg, c == gpu_check ? GS_SET_DRAW_WITH_GPU : GS_SET_FRAME_TIMES, on);
        tell_ws = true;
        mark(true);
        return;
    } else if (c == save_button) {
        save();
        return;
    } else if (c == try_button) {
        tell_window_server(WINDOWSERVER_SAVER_NOW);
        return;
    } else if (c == size_radio) {
        mark(true);
        return;
    } else if (c == text_radio) {
        int v = tb_get_value(c);
        gs_settings_set_text(cfg, GS_SET_TEXT_SIZE, v == 2 ? "larger" : v == 1 ? "large" : "normal");
        tell_ws = true;
        mark(true);
        return;
    } else if (c == pointer_radio) {
        gs_settings_set_text(cfg, GS_SET_POINTER_SIZE, tb_get_value(c) == 1 ? "large" : "normal");
        tell_ws = true;
        mark(true);
        return;
    } else if (c == mode_radio)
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
    mark(true);
    if (c == type_colour_radio || c == defaults_button)
        show_file_colours();
    update();
}

/* ---- The window ---- */

static void make_window(void)
{
    win = tb_new_window("System Settings", 0, 0, TB_WINDOW_CLOSE);
    tb_set_info(win, "Your own settings: other people have theirs.");
    tb_set_key_bar(win, "Up Down  Panels   Tab  Into a panel   ^S Save   ^Q Quit");

    file_menu = tb_new_menu("File");
    save_item = tb_add_item(file_menu, "Save", 'S', TB_ITEM_DISABLED);
    close_item = tb_add_item(file_menu, "Close", 'W', 0);
    tb_set_menu_bar(win, &file_menu, 1);

    static const int widths[] = { SIDEBAR_COLS, 0 };
    sidebar = tb_new_list(win, 1, 1, PANELS, SIDEBAR_COLS, NULL, widths);
    tb_list_set_count(sidebar, PANELS);
    for (int i = 0; i < PANELS; i++)
        tb_list_set_row(sidebar, i, panel_names[i]);

    /* A line between the sidebar and the panel. */
    for (int r = 0; r < WINDOW_ROWS; r++)
        tb_set_colour(tb_new_label(win, r, SIDEBAR_COLS + 2, 1, "\xe2\x94\x82"), TB_DARK_GREY);  /* │ */

    save_button = tb_new_button(win, TB_BUTTON_ROW, 0, "Save", 0);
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
    build_desktop();
    build_display();
    build_graphics();
    build_storage();
    build_startup(strcmp(mode, "desktop") == 0);
    build_file_colours();
    build_apps();
    show_panel(PANEL_APPEARANCE);
    mark(false);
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
            else if (e.control == apps_list)
                show_app();
            break;
        case TB_EVENT_CONTROL:
            if (e.control == sidebar)
                tb_focus(panel_first[shown]);       /* Return: into the panel */
            else if (e.control == types_list)
                tb_focus(type_colour_radio);        /* Return: on to its colour */
            else if (e.control == apps_list)
                tb_focus(tb_is_enabled(people_dropdown) ? people_dropdown : runs_list);
            else if (e.control == people_dropdown || e.control == groups_dropdown ||
                     e.control == runs_list)
                ;                                   /* a choice: nothing saved yet */
            else
                changed(e.control);
            break;
        case TB_EVENT_KEY:
            if (GS_KEY_BASE(e.key) == GS_KEY_RIGHT && tb_get_focus(win) == sidebar)
                tb_focus(panel_first[shown]);
            break;
        case TB_EVENT_MENU:
            if (e.item == save_item)
                save();
            else if (e.item == close_item && ask_save())
                tb_quit();
            break;
        case TB_EVENT_CLOSE:
            if (ask_save())
                tb_quit();
            break;
        case TB_EVENT_QUIT:     /* logout or shutdown: Cancel calls it off */
            if (ask_save())
                tb_quit();
            else
                tb_cancel_quit();
            break;
        }
    }
    tb_end();
    gs_settings_close(cfg);
    return 0;
}
