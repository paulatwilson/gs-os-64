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
 *     (nothing is saved)
 *   - a clock from a once-a-second timer, the last key by name, and how
 *     many bytes the last screen update sent (only changes are sent)
 *   - Ctrl-L redraws everything; resize the terminal, then press Ctrl-L
 *   - Q quits */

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

int main(int argc, char **argv)
{
    if (!tb_start())
        return 1;

    tb_menu *file = tb_new_menu("File");
    int open_item = tb_add_item(file, "Open\xe2\x80\xa6", 'O', 0);
    int save_item = tb_add_item(file, "Save", 'S', 0);
    tb_add_separator(file);
    int float_item = tb_add_item(file, "Floating Window", 'B', 0);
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
    int find_item = tb_add_item(search, "Find Next", 'F', 0);
    int back_item = tb_add_item(search, "Find Previous", 'R', 0);
    int replace_item = tb_add_item(search, "Replace All tea with coffee", 0, 0);
    int line_item = tb_add_item(search, "Go to Line 3", 'G', 0);
    tb_menu *view = tb_new_menu("View");
    int wrap_item = tb_add_item(view, "Word Wrap", 'W', TB_ITEM_TICKED);
    int numbers_item = tb_add_item(view, "Line Numbers", 0, TB_ITEM_TICKED);
    int read_only_item = tb_add_item(view, "Read Only", 0, 0);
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

    if (argc > 1)
        tb_show_window(three);
    else
        tb_show_window(one);

    /* A floating window, opened with F. */
    tb_window *box = tb_new_window("Floating", 3, 36, TB_WINDOW_FLOATING | TB_WINDOW_CLOSE);
    tb_new_label(box, 0, 0, 36, "A box over the front window.");
    tb_new_label(box, 2, 0, 36, "Esc closes it.");
    tb_close_window(box);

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
                /* Find what's selected, if it's short, or the last thing. */
                char sel[64];
                usize n = tb_text_get_selected(text, sel, sizeof(sel));
                if (n > 0 && n < sizeof(sel))
                    strlcpy(find_what, sel, sizeof(find_what));
                if (e.item == find_item || e.item == back_item) {
                    bool found = tb_text_find(text, find_what, e.item == back_item ? TB_FIND_BACKWARDS : 0);
                    if (!found)
                        tb_alert(TB_NOTE, "Not found.", "OK");
                } else if (e.item == replace_item) {
                    usize n = tb_text_replace_all(text, "tea", "coffee", 0);
                    snprintf(b, sizeof(b), "Replaced %lu.", n);
                    tb_alert(TB_NOTE, b, "OK");
                } else if (e.item == line_item) {
                    tb_text_go_to_line(text, 3);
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
            (void)open_item; (void)save_item;
        } else if (e.kind == TB_EVENT_CLOSE && e.window == box) {
            tb_close_window(box);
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
