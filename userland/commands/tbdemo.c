/* tbdemo: tries out the Toolbox as it's built. Temporary: not in help.
 *
 * Steps 2 and 3 show the Window and Menu Managers:
 *   - two full-screen windows, each with a menu bar, title, info bar
 *     and key bar; the Window menu switches between them
 *   - Ctrl-Space opens the menus; shortcuts like Ctrl-Q work without
 *   - View has ticked items, and Edit's Undo is disabled
 *   - Copy asks for Ctrl-C, which is reserved, so tb_end warns about it
 *   - ^B opens a floating window over it; Esc closes that
 *   - step 6: a third window, "notes.txt", is a TextEdit area. Edit,
 *     Search and View work on it. `tbdemo FILE` opens a file in it
 *   - a clock from a once-a-second timer, the last key by name, and how
 *     many bytes the last screen update sent (only changes are sent)
 *   - Ctrl-L redraws everything; resize the terminal, then press Ctrl-L
 *   - step 4: window 1 has a button, a check box and a radio set (Tab
 *     moves between them); Search has Find… (^F) and Go to Line… (^G)
 *     dialogs, and View has Text Settings…, which uses every control
 *   - step 7: File > Open… (^O), Save (^S) and Save As… use Standard
 *     File, and open into or save from window 3
 *   - Q quits
 *
 * Its package.info (read by the Makefile):
 *   description = Try out the Toolbox (temporary)
 */

#include "toolbox.h"
#include "tb_private.h"         /* only for tbx_bytes_sent */

static void name_key(int key, char *out, usize max)
{
    out[0] = '\0';
    if (key & GS_KEY_CTRL)  strlcat(out, "Ctrl-", max);
    if (key & GS_KEY_ALT)   strlcat(out, "Alt-", max);
    if (key & GS_KEY_SHIFT) strlcat(out, "Shift-", max);
    int k = GS_KEY_BASE(key);
    static const char *const special[] = {
        "Up", "Down", "Left", "Right", "Home", "End", "Page Up", "Page Down",
        "Insert", "Delete", "Ctrl-Space",
    };
    char one[8];
    const char *name = one;
    if (k >= GS_KEY_UP && k <= GS_KEY_CTRL_SPACE)
        name = special[k - GS_KEY_UP];
    else if (k == GS_KEY_RETURN)    name = "Return";
    else if (k == GS_KEY_TAB)       name = "Tab";
    else if (k == GS_KEY_BACKSPACE) name = "Backspace";
    else if (k == GS_KEY_ESCAPE)    name = "Esc";
    else if (k == ' ')              name = "Space";
    else if (k < 32)
        snprintf(one, sizeof(one), "Ctrl-%c", 'A' + k - 1);
    else if (k < 127) {
        one[0] = (char)k;
        one[1] = '\0';
    } else
        name = "(other)";
    strlcat(out, name, max);
}

/* A grey name on the left and a value beside it, which is returned. */
static tb_control *field(tb_window *w, int row, const char *name, int colour)
{
    tb_set_colour(tb_new_label(w, row, 2, 14, name), TB_GREY);
    tb_control *c = tb_new_label(w, row, 16, 70, "");
    tb_set_colour(c, colour);
    return c;
}

/* Window 3's text: a file named on the command line, or a sample. */
static const char sample[] =
    "Shopping\n"
    "- bread\n"
    "- milk\n"
    "- tea, the strong kind\n"
    "- apples (the green ones, not the red ones, which nobody in this house ever eats, so don't buy those)\n"
    "\n"
    "Wide ones take two cells: \xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e \xf0\x9f\x8c\x88 and \xc2\xa3 \xc3\xa9 take one.\n"
    "\tA tab, then text.\n"
    "A very long line to show word wrap at work: the quick brown fox jumps over the lazy dog, again and again, until the line is far wider than any terminal is likely to be, and then a little more for luck.\n";

static char *load(const char *path, usize *len)
{
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return NULL;
    usize room = 4096, n = 0;
    char *b = malloc(room);
    for (;;) {
        if (!b)
            break;
        if (n == room) {
            char *bigger = realloc(b, room * 2);
            if (!bigger) {
                free(b);
                b = NULL;
                break;
            }
            b = bigger;
            room *= 2;
        }
        i64 got = gs_read(fd, b + n, room - n);
        if (got <= 0)
            break;
        n += (usize)got;
    }
    gs_close(fd);
    *len = n;
    return b;
}

static void update_edit_menu(tb_menu *edit, int undo, int redo, tb_text *t)
{
    tb_set_item(edit, undo, tb_text_can_undo(t) ? 0 : TB_ITEM_DISABLED);
    tb_set_item(edit, redo, tb_text_can_redo(t) ? 0 : TB_ITEM_DISABLED);
}

/* File > Dispose Test: makes and disposes 2,000 dialogs, each with a
 * text area, a list and a field, and shows free memory before and
 * after. Without disposing, memory would drop by several MB. */
static u64 free_kb(void)
{
    struct gs_system_info si;
    return gs_system(&si) < 0 ? 0 : si.memory_free / 1024;
}

static void dispose_test(void)
{
    u64 before = free_kb();
    for (int i = 0; i < 2000; i++) {
        tb_window *d = tb_new_dialog("Test", 8, 40);
        tb_text *t = tb_new_text(d, 0, 0, 4, 40, 0);
        tb_text_set(t, sample, sizeof(sample) - 1);
        tb_text_insert(t, "typed ", 6);
        tb_control *l = tb_new_list(d, 5, 0, 3, 40, "Name", NULL);
        tb_list_set_count(l, 20);
        for (int r = 0; r < 20; r++)
            tb_list_set_row(l, r, "a row");
        tb_new_field(d, 7, 0, 20, "a field");
        tb_new_button(d, TB_BUTTON_ROW, 0, "OK", 0);
        tb_dispose_window(d);
    }
    u64 after = free_kb();
    char m[200];
    snprintf(m, sizeof(m), "2,000 dialogs made and disposed. Free memory: %lu KB before, %lu KB after.",
             (unsigned long)before, (unsigned long)after);
    tb_alert(TB_NOTE, m, "OK");
}

/* Saves the text to `file_path`, asking for a name first if there's none
 * yet or `ask` is set. False if it wasn't saved. */
static bool save_text(tb_text *text, tb_window *three, char *file_path, usize max, bool ask)
{
    char path[512];
    strlcpy(path, file_path, sizeof(path));
    if ((ask || !path[0]) &&
        !tb_save_file(NULL, file_path[0] ? file_path : "notes.txt", path, sizeof(path)))
        return false;
    usize n = tb_text_length(text);
    char *all = malloc(n + 1);
    int fd = all ? gs_open(path, GS_OPEN_WRITE, "TXT") : -1;
    if (fd < 0) {
        char m[160];
        snprintf(m, sizeof(m), "It couldn't be saved: %s.",
                 gs_error_text(fd < 0 ? fd : GS_ERR_NO_MEMORY));
        tb_alert(TB_STOP, m, "OK");
        free(all);
        return false;
    }
    tb_text_get(text, all, n + 1);
    gs_write(fd, all, n);
    gs_close(fd);
    free(all);
    tb_text_saved(text);
    strlcpy(file_path, path, max);
    tb_set_title(three, path_name(path));
    return true;
}

int main(int argc, char **argv)
{
    if (!tb_start())
        return 1;

    tb_menu *file = tb_new_menu("File");
    int open_item = tb_add_item(file, "Open\xe2\x80\xa6", 'O', 0);
    int save_item = tb_add_item(file, "Save", 'S', 0);
    int save_as_item = tb_add_item(file, "Save As\xe2\x80\xa6", 0, 0);
    tb_add_separator(file);
    int float_item = tb_add_item(file, "Floating Window", 'B', 0);
    int dispose_item = tb_add_item(file, "Dispose Test", 0, 0);
    tb_add_separator(file);
    int quit_item = tb_add_item(file, "Quit", 'Q', 0);
    tb_menu *edit = tb_new_menu("Edit");
    int undo_item = tb_add_item(edit, "Undo", 'Z', TB_ITEM_DISABLED);
    int redo_item = tb_add_item(edit, "Redo", 'Y', TB_ITEM_DISABLED);
    tb_add_separator(edit);
    int cut_item = tb_add_item(edit, "Cut", 'X', 0);
    int copy_item = tb_add_item(edit, "Copy", 'C', 0);
    int paste_item = tb_add_item(edit, "Paste", 'V', 0);
    tb_add_separator(edit);
    int all_item = tb_add_item(edit, "Select All", 'A', 0);
    tb_add_item(edit, "Ticket", 'T', TB_ITEM_DISABLED);   /* Ctrl-T is reserved: a warning */
    tb_menu *search = tb_new_menu("Search");
    int find_item = tb_add_item(search, "Find\xe2\x80\xa6", 'F', 0);
    int again_item = tb_add_item(search, "Find Again", 'R', 0);
    int replace_item = tb_add_item(search, "Replace All tea with coffee", 0, 0);
    int line_item = tb_add_item(search, "Go to Line\xe2\x80\xa6", 'G', 0);
    tb_menu *view = tb_new_menu("View");
    int wrap_item = tb_add_item(view, "Word Wrap", 'W', TB_ITEM_TICKED);
    int numbers_item = tb_add_item(view, "Line Numbers", 0, TB_ITEM_TICKED);
    int read_only_item = tb_add_item(view, "Read Only", 0, 0);
    tb_add_separator(view);
    int settings_item = tb_add_item(view, "Text Settings\xe2\x80\xa6", 0, 0);
    tb_menu *bar[] = { file, edit, search, view };

    /* Window 1: facts about the screen and the keys. */
    tb_window *one = tb_new_window("Toolbox demo", 0, 0, TB_WINDOW_CLOSE);
    tb_set_info(one, "Window 1 of 3: step 2, the Window Manager");
    tb_set_key_bar(one, "Ctrl-Space Menus   ^B Floating window   ^L Redraw   ^Q Quit");
    tb_set_menu_bar(one, bar, 4);
    tb_control *size  = field(one, 1, "Screen", TB_DEFAULT);
    tb_control *room  = field(one, 2, "Content", TB_DEFAULT);
    tb_control *clock = field(one, 3, "Clock", TB_GREEN);
    tb_control *key   = field(one, 4, "Last key", TB_YELLOW);
    tb_control *bytes = field(one, 5, "Last update", TB_BLUE);
    tb_control *chose = field(one, 6, "Last menu", TB_ORANGE);
    tb_set_text(chose, "(none yet)");
    tb_set_text(field(one, 7, "Text test", TB_DEFAULT),
                "\xc2\xa3 \xc3\xa9 \xe6\x97\xa5\xe6\x9c\xac \xf0\x9f\x8c\x88 wide ones take two cells");
    /* Step 4: controls in a window. Each gives TB_EVENT_CONTROL. */
    tb_control *last_control = field(one, 9, "Last control", TB_PURPLE);
    tb_set_text(last_control, "(Tab to the controls below, then Space)");
    tb_control *beep = tb_new_button(one, 11, 2, "Beep", 0);
    tb_control *loud = tb_new_check(one, 11, 14, "Loud");
    tb_control *pet = tb_new_radio(one, 11, 26, "Cat|Dog|Hamster", 0);
    tb_control *grey = tb_new_check(one, 13, 2, "Others greyed out");
    tb_control *demo_field = tb_new_field(one, 15, 3, 24, "a text field");

    /* Window 2: a list, to show a different window's content. */
    tb_window *two = tb_new_window("Second window", 0, 0, TB_WINDOW_CLOSE);
    tb_set_info(two, "Window 2 of 3: Up and Down move the list");
    tb_set_key_bar(two, "Ctrl-Space Menus   ^Q Quit");
    tb_set_menu_bar(two, bar, 4);
    static const int widths[] = { 20, 0 };
    tb_control *list = tb_new_list(two, 1, 2, 8, 40, "Colour|Hex", widths);
    static const char *const colours[] = {
        "Green|#61BB46", "Yellow|#FDB827", "Orange|#F5821F",
        "Red|#E03A3E", "Purple|#963D97", "Blue|#009DDC",
    };
    static const int tb_colours[] = { TB_GREEN, TB_YELLOW, TB_ORANGE, TB_RED, TB_PURPLE, TB_BLUE };
    for (int i = 0; i < 6; i++) {
        tb_list_set_row(list, i, colours[i]);
        tb_list_set_colour(list, i, 0, tb_colours[i]);
    }

    /* Window 3: a TextEdit area filling the window. */
    const char *name = argc > 1 ? path_name(argv[1]) : "notes.txt";
    tb_window *three = tb_new_window(name, 0, 0, TB_WINDOW_CLOSE);
    tb_set_key_bar(three, "^Z Undo  ^X Cut  ^C Copy  ^V Paste  ^F Find next  ^Q Quit  ^Space Menus");
    tb_set_menu_bar(three, bar, 4);
    tb_control *edited = tb_new_label(three, TB_TITLE_BAR, 0, 8, "");
    tb_set_colour(edited, TB_YELLOW);
    tb_text *text = tb_new_text(three, 0, 0, 0, 0, TB_TEXT_WRAP | TB_TEXT_LINE_NUMBERS
                                | TB_TEXT_TAB_SPACES | TB_TEXT_AUTO_INDENT | TB_TEXT_INFO_BAR);
    usize len = 0;
    char *loaded = argc > 1 ? load(argv[1], &len) : NULL;
    if (loaded)
        tb_text_set(text, loaded, len);
    else if (argc <= 1)
        tb_text_set(text, sample, sizeof(sample) - 1);
    free(loaded);
    char find_what[64] = "the";
    /* Step 7: the file window 3 shows, for Save (empty until opened or saved). */
    char file_path[512] = "";
    if (argc > 1)
        strlcpy(file_path, argv[1], sizeof(file_path));

    if (argc > 1)
        tb_show_window(three);
    else
        tb_show_window(one);

    /* A floating window, opened with F. */
    tb_window *box = tb_new_window("Floating", 3, 36, TB_WINDOW_FLOATING | TB_WINDOW_CLOSE);
    tb_new_label(box, 0, 0, 36, "A box over the front window.");
    tb_new_label(box, 2, 0, 36, "Esc closes it.");
    tb_close_window(box);

    /* Step 4: dialogs, made once and run as often as needed. */
    tb_window *find = tb_new_dialog("Find", 3, 44);
    tb_control *find_field = tb_new_field(find, 0, 0, 44, "the");
    tb_control *find_case = tb_new_check(find, 2, 0, "Match case");
    tb_control *find_way = tb_new_radio(find, 2, 20, "Down|Up", 0);
    tb_new_button(find, TB_BUTTON_ROW, 0, "Cancel", 0);
    tb_new_button(find, TB_BUTTON_ROW, 0, "Find", TB_BUTTON_DEFAULT);

    tb_window *go = tb_new_dialog("Go to Line", 1, 30);
    tb_new_label(go, 0, 0, 6, "Line:");
    tb_control *go_field = tb_new_field(go, 0, 6, 10, "1");
    tb_new_button(go, TB_BUTTON_ROW, 0, "Cancel", 0);
    tb_new_button(go, TB_BUTTON_ROW, 0, "Go", 0);          /* the last: the default */

    tb_window *settings = tb_new_dialog("Text Settings", 7, 40);
    tb_control *set_wrap = tb_new_check(settings, 0, 0, "Word wrap");
    tb_control *set_numbers = tb_new_check(settings, 1, 0, "Line numbers");
    tb_new_label(settings, 3, 0, 10, "Tab key:");
    tb_control *set_tab = tb_new_radio(settings, 3, 11, "Puts in spaces|Puts in a tab", TB_RADIO_DOWN);
    tb_new_label(settings, 6, 0, 10, "Tab width:");
    tb_control *set_width = tb_new_field(settings, 6, 11, 6, "4");
    tb_control *help = tb_new_button(settings, TB_BUTTON_ROW, 0, "Help", 0);
    tb_enable(help, false);          /* there's no help yet: greyed out */
    tb_new_button(settings, TB_BUTTON_ROW, 0, "Cancel", 0);
    tb_new_button(settings, TB_BUTTON_ROW, 0, "OK", TB_BUTTON_DEFAULT);

    tb_set_timer(1000, true);
    tb_event e;
    char b[80];
    while (tb_next_event(&e, TB_FOREVER)) {
        if (e.kind == TB_EVENT_KEY) {
            name_key(e.key, b, sizeof(b));
            tb_set_text(key, b);
        } else if (e.kind == TB_EVENT_MENU) {
            snprintf(b, sizeof(b), "%s: %s (item %d)", e.menu->title,
                     e.menu->items[e.item].text, e.item);
            tb_set_text(chose, b);
            if (e.menu == file && e.item == quit_item)
                tb_quit();
            else if (e.menu == file && e.item == dispose_item)
                dispose_test();
            else if (e.menu == file && e.item == float_item)
                tb_show_window(box);
            else if (e.menu == edit) {
                if (e.item == undo_item)       tb_text_undo(text);
                else if (e.item == redo_item)  tb_text_redo(text);
                else if (e.item == cut_item)   tb_text_cut(text);
                else if (e.item == copy_item)  tb_text_copy(text);
                else if (e.item == paste_item) tb_text_paste(text);
                else if (e.item == all_item)   tb_text_select_all(text);
            } else if (e.menu == search) {
                bool look = e.item == again_item;
                if (e.item == find_item) {
                    /* Start from what's selected, if it's short. */
                    char sel[64];
                    usize n = tb_text_get_selected(text, sel, sizeof(sel));
                    if (n > 0 && n < sizeof(sel))
                        tb_set_text(find_field, sel);
                    look = tb_run_dialog(find) == 1;
                    tb_get_text(find_field, find_what, sizeof(find_what));
                }
                if (look) {
                    int how = (tb_get_value(find_case) ? TB_FIND_MATCH_CASE : 0)
                            | (tb_get_value(find_way) == 1 ? TB_FIND_BACKWARDS : 0);
                    tb_show_window(three);
                    if (!find_what[0] || !tb_text_find(text, find_what, how)) {
                        snprintf(b, sizeof(b), "\u201c%s\u201d wasn't found.", find_what);
                        tb_alert(TB_NOTE, b, "OK");
                    }
                } else if (e.item == replace_item) {
                    usize n = tb_text_replace_all(text, "tea", "coffee", 0);
                    snprintf(b, sizeof(b), "Replaced %lu.", n);
                    tb_alert(TB_NOTE, b, "OK");
                } else if (e.item == line_item && tb_run_dialog(go) == 1) {
                    char num[16];
                    tb_get_text(go_field, num, sizeof(num));
                    usize line = 0;
                    for (char *p = num; *p >= '0' && *p <= '9'; p++)
                        line = line * 10 + (usize)(*p - '0');
                    tb_show_window(three);
                    if (line < 1 || line > tb_text_lines(text)) {
                        snprintf(b, sizeof(b), "There's no line %s. Lines go from 1 to %lu.",
                                 num, tb_text_lines(text));
                        tb_alert(TB_CAUTION, b, "OK");
                    } else {
                        tb_text_go_to_line(text, line);
                    }
                }
            } else if (e.menu == view && e.item == settings_item) {
                int flags = tb_text_get_flags(text);
                tb_set_value(set_wrap, (flags & TB_TEXT_WRAP) != 0);
                tb_set_value(set_numbers, (flags & TB_TEXT_LINE_NUMBERS) != 0);
                tb_set_value(set_tab, (flags & TB_TEXT_TAB_SPACES) ? 0 : 1);
                int pressed;
                while ((pressed = tb_run_dialog(settings)) == 0)
                    tb_alert(TB_NOTE, "Tab and Shift-Tab move between the controls. "
                             "Space ticks a box or moves the radio buttons; "
                             "the arrows move them too. Return presses OK and Esc cancels.", "OK");
                if (pressed == 2) {
                    flags &= ~(TB_TEXT_WRAP | TB_TEXT_LINE_NUMBERS | TB_TEXT_TAB_SPACES);
                    if (tb_get_value(set_wrap))      flags |= TB_TEXT_WRAP;
                    if (tb_get_value(set_numbers))   flags |= TB_TEXT_LINE_NUMBERS;
                    if (tb_get_value(set_tab) == 0)  flags |= TB_TEXT_TAB_SPACES;
                    tb_text_set_flags(text, flags);
                    tb_set_item(view, wrap_item, (flags & TB_TEXT_WRAP) ? TB_ITEM_TICKED : 0);
                    tb_set_item(view, numbers_item, (flags & TB_TEXT_LINE_NUMBERS) ? TB_ITEM_TICKED : 0);
                    char num[8];
                    tb_get_text(set_width, num, sizeof(num));
                    int width = 0;
                    for (char *p = num; *p >= '0' && *p <= '9'; p++)
                        width = width * 10 + (*p - '0');
                    if (width >= 1)
                        tb_text_set_tab_width(text, width);
                }
            } else if (e.menu == view) {      /* tick or untick */
                int ticked = tb_get_item(view, e.item) ^ TB_ITEM_TICKED;
                tb_set_item(view, e.item, ticked);
                int flag = e.item == wrap_item ? TB_TEXT_WRAP
                         : e.item == numbers_item ? TB_TEXT_LINE_NUMBERS : TB_TEXT_READ_ONLY;
                int flags = tb_text_get_flags(text);
                tb_text_set_flags(text, (ticked & TB_ITEM_TICKED) ? flags | flag : flags & ~flag);
                (void)read_only_item;
            }
            if (e.menu == file && e.item == open_item) {
                char path[512];
                if (tb_open_file("Open which file?", "TXT,MD,C,H,INI", path, sizeof(path))) {
                    char *got = load(path, &len);
                    if (got) {
                        tb_text_set(text, got, len);
                        free(got);
                        strlcpy(file_path, path, sizeof(file_path));
                        tb_set_title(three, path_name(path));
                    } else {
                        tb_alert(TB_STOP, "That file couldn't be read.", "OK");
                    }
                }
                tb_show_window(three);
            } else if (e.menu == file && (e.item == save_item || e.item == save_as_item)) {
                save_text(text, three, file_path, sizeof(file_path), e.item == save_as_item);
                tb_show_window(three);
            }
        } else if (e.kind == TB_EVENT_QUIT) {
            /* Logout, shutdown or restart: ask about unsaved changes.
             * Doing nothing more means "fine to quit". */
            if (tb_text_changed(text)) {
                tb_show_window(three);
                char m[200];
                snprintf(m, sizeof(m), "Save changes to \u201c%s\u201d before quitting?",
                         file_path[0] ? path_name(file_path) : "notes.txt");
                int r = tb_alert(TB_CAUTION, m, "Don't Save|Cancel|Save");
                if (r == 1 || r < 0 ||
                    (r == 2 && !save_text(text, three, file_path, sizeof(file_path), false)))
                    tb_cancel_quit();
            }
        } else if (e.kind == TB_EVENT_CLOSE && e.window == box) {
            tb_close_window(box);
        } else if (e.kind == TB_EVENT_CONTROL && e.window == one) {
            if (e.control == beep)
                print(tb_get_value(loud) ? "\a\a\a" : "\a");
            if (e.control == grey) {
                bool on = !tb_get_value(grey);
                tb_enable(beep, on);
                tb_enable(loud, on);
                tb_enable(pet, on);
                tb_enable(demo_field, on);
            }
            static const char *const pets[] = { "Cat", "Dog", "Hamster" };
            snprintf(b, sizeof(b), "%s (Loud %s, pet %s)",
                     e.control == beep ? "Beep pressed" : e.control == loud ? "Loud changed"
                     : e.control == grey ? "Greyed out changed" : "Pet changed",
                     tb_get_value(loud) ? "on" : "off", pets[tb_get_value(pet)]);
            tb_set_text(last_control, b);
        }
        tb_set_text(edited, tb_text_changed(text) ? " edited " : "");
        update_edit_menu(edit, undo_item, redo_item, text);
        int rows, cols;
        tb_screen_size(&rows, &cols);
        snprintf(b, sizeof(b), "%d rows by %d columns", rows, cols);
        tb_set_text(size, b);
        tb_content_size(one, &rows, &cols);
        snprintf(b, sizeof(b), "%d rows by %d columns inside this window", rows, cols);
        tb_set_text(room, b);
        u64 s = gs_uptime() / 1000;
        snprintf(b, sizeof(b), "%lu:%02lu:%02lu since start-up", s / 3600, (s / 60) % 60, s % 60);
        tb_set_text(clock, b);
        snprintf(b, sizeof(b), "%u bytes", tbx_bytes_sent);
        tb_set_text(bytes, b);
    }
    tb_end();
    return 0;
}
