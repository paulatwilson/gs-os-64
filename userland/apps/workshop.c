/* Tinker Workshop: an early, interactive visual workspace for Tinker. */
#include "toolbox.h"
#include "ink.h"

#define MAX_OBJECTS 24
#define PATH_SIZE 512
#define C(hex) INK_HEX(hex)

struct object { int kind, x, y, w, h; char name[48]; };
static struct object objects[MAX_OBJECTS] = {
    {0, 32, 38, 220, 34, "Welcome to your app"},
    {1, 32, 94, 132, 38, "Get started"},
    {2, 32, 154, 240, 36, "Your name"},
};
static int count = 3, selected = 1, drag = -1, dx, dy;
static int canvas_x, canvas_y, canvas_w, canvas_h, inspector_x;
static ink_font *font;
static tb_window *workspace, *editor;
static tb_text *source;
static char source_path[PATH_SIZE];
static bool design_changed;
static const char *const kinds[] = {"Label", "Button", "Text field", "Panel"};
static const char starter[] = "// Tinker Workshop\n// Your program starts here.\n\nprint(\"Hello from Tinker!\");\n";

static void text(ink_canvas *c, float x, float y, float size, const char *s, u32 colour)
{
    if (font) ink_text(c, font, size, x, y, s, C(colour));
}
static void box(ink_canvas *c, float x, float y, float w, float h, float r, u32 colour)
{
    if (w > 0 && h > 0) ink_round_rect(c, x, y, w, h, r, C(colour));
}
/* The same greys and blue used by the Toolbox and window server. */
static void tool(ink_canvas *c, int index, const char *caption)
{
    int x = 12 + (index % 2) * 55, y = 78 + (index / 2) * 61;
    box(c, x, y, 47, 40, 4, index == 0 ? 0x009ddc : 0x4a4a5c);
    box(c, x + 1, y + 1, 45, 38, 3, index == 0 ? 0x275b70 : 0x383848);
    switch (index) {
    case 0: /* pointer */
        text(c, x + 15, y + 26, 20, "\xe2\x86\x96", 0xffffff); break;
    case 1:
        text(c, x + 12, y + 27, 19, "Aa", 0xe6e6ee); break;
    case 2:
        box(c, x + 7, y + 11, 33, 19, 4, 0x696979);
        box(c, x + 8, y + 12, 31, 17, 3, 0x505060);
        ink_rect(c, x + 15, y + 19, 17, 2, C(0xe6e6ee)); break;
    case 3:
        box(c, x + 6, y + 10, 35, 20, 3, 0x17171f);
        ink_rect(c, x + 12, y + 15, 1, 10, C(0xe6e6ee));
        ink_rect(c, x + 17, y + 19, 17, 2, C(0x8a8a96)); break;
    case 4:
        box(c, x + 7, y + 8, 32, 25, 3, 0x777787);
        box(c, x + 9, y + 10, 28, 21, 2, 0x2c2c38);
        ink_rect(c, x + 9, y + 10, 28, 5, C(0x505060)); break;
    }
    float tw = ink_text_width(font, 10, caption);
    text(c, x + (47 - tw) / 2, y + 54, 10, caption, 0xc8c8d4);
}

static void paint(ink_canvas *c)
{
    int w = (int)ink_width(c), h = (int)ink_height(c);
    int right = w - 210; inspector_x = right;
    canvas_x = 150; canvas_y = 101;
    canvas_w = right - canvas_x - 24; if (canvas_w > 600) canvas_w = 600;
    canvas_h = h - canvas_y - 65; if (canvas_h > 390) canvas_h = 390;
    ink_fill(c, C(0x2c2c38));

    /* A compact two-column palette, like a traditional graphics toolbox. */
    ink_rect(c, 0, 0, 130, h - 25, C(0x30303c));
    ink_rect(c, 129, 0, 1, h - 25, C(0x4a4a5c));
    text(c, 13, 29, 13, "Toolbox", 0xe6e6ee);
    ink_rect(c, 13, 41, 103, 1, C(0x4a4a5c));
    text(c, 13, 63, 10, "CONTROLS", 0x8a8a96);
    tool(c, 0, "Select"); tool(c, 1, "Label");
    tool(c, 2, "Button"); tool(c, 3, "Field"); tool(c, 4, "Panel");
    text(c, 13, 286, 10, "Click to add", 0x8a8a96);
    text(c, 13, 303, 10, "Drag to move", 0x8a8a96);

    /* The tabs and inspector follow the native Toolbox's dark controls. */
    text(c, 150, 30, 14, "Main window", 0xffffff);
    text(c, 150, 64, 13, "Design", 0xffffff);
    ink_round_rect(c, 150, 72, 42, 2, 1, C(0x009ddc));
    text(c, 220, 64, 13, "Code", 0x8a8a96);
    ink_rect(c, 130, 82, right - 130, 1, C(0x4a4a5c));
    ink_rect(c, right, 0, 1, h - 25, C(0x4a4a5c));
    text(c, right + 18, 29, 13, "Inspector", 0xe6e6ee);
    ink_rect(c, right + 18, 41, 174, 1, C(0x4a4a5c));
    if (selected >= 0 && selected < count) {
        struct object *o = &objects[selected]; char value[80];
        text(c, right + 18, 70, 14, o->name, 0xffffff);
        text(c, right + 18, 92, 12, kinds[o->kind], 0x8a8a96);
        ink_rect(c, right + 18, 110, 174, 1, C(0x4a4a5c));
        text(c, right + 18, 138, 11, "POSITION", 0x8a8a96);
        snprintf(value, sizeof(value), "X  %d       Y  %d", o->x, o->y);
        text(c, right + 18, 163, 13, value, 0xe6e6ee);
        text(c, right + 18, 196, 11, "SIZE", 0x8a8a96);
        snprintf(value, sizeof(value), "%d  x  %d", o->w, o->h);
        text(c, right + 18, 221, 13, value, 0xe6e6ee);
        box(c, right + 18, 252, 174, 34, 4, 0x4a4a5c);
        box(c, right + 19, 253, 172, 32, 3, 0x383848);
        text(c, right + 34, 274, 12, "Edit label...", 0xe6e6ee);
        box(c, right + 18, 295, 174, 34, 4, 0x4a4a5c);
        box(c, right + 19, 296, 172, 32, 3, 0x383848);
        text(c, right + 34, 317, 12, "Remove object", 0xe6e6ee);
    } else text(c, right + 18, 70, 13, "Select an object", 0x8a8a96);

    /* The designed window uses GS/OS's own title bar and control colours. */
    box(c, canvas_x - 1, canvas_y - 1, canvas_w + 2, canvas_h + 2, 7, 0x5c5c6c);
    box(c, canvas_x, canvas_y, canvas_w, canvas_h, 6, 0x2c2c38);
    box(c, canvas_x, canvas_y, canvas_w, 35, 6, 0x383848);
    ink_rect(c, canvas_x, canvas_y + 28, canvas_w, 7, C(0x383848));
    box(c, canvas_x + 12, canvas_y + 12, 10, 10, 1, 0xe03a3e);
    box(c, canvas_x + 27, canvas_y + 12, 10, 10, 1, 0xfdb827);
    box(c, canvas_x + 42, canvas_y + 12, 10, 10, 1, 0x61bb46);
    text(c, canvas_x + 70, canvas_y + 23, 12, "Main window", 0xe6e6ee);
    for (int i = 0; i < count; i++) {
        struct object *o = &objects[i]; int x = canvas_x + o->x, y = canvas_y + 35 + o->y;
        if (i == selected) box(c, x - 3, y - 3, o->w + 6, o->h + 6, 5, 0x009ddc);
        if (o->kind == 1) box(c, x, y, o->w, o->h, 4, 0x505060);
        else if (o->kind == 2) box(c, x, y, o->w, o->h, 4, 0x1c1c24);
        else if (o->kind == 3) box(c, x, y, o->w, o->h, 4, 0x383848);
        else if (i == selected) box(c, x, y, o->w, o->h, 2, 0x2c2c38);
        text(c, x + 10, y + o->h / 2 + 5, 13, o->name, 0xe6e6ee);
    }
    ink_rect(c, 0, h - 25, w, 25, C(0x383848));
    ink_rect(c, 0, h - 25, w, 1, C(0x4a4a5c));
    text(c, 13, h - 8, 11, "Designer preview", 0xc8c8d4);
    text(c, 150, h - 8, 11, "Visual layouts are temporary; source files can be saved", 0x8a8a96);
}

static void add_object(int kind)
{
    if (count == MAX_OBJECTS) { tb_alert(TB_NOTE, "This preview is full.", "OK"); return; }
    struct object *o = &objects[count];
    o->kind = kind; o->x = 40 + (count % 5) * 18; o->y = 42 + (count % 5) * 45;
    o->w = kind == 3 ? 210 : kind == 2 ? 200 : 140; o->h = kind == 3 ? 80 : 36;
    strlcpy(o->name, kinds[kind], sizeof(o->name)); selected = count++; design_changed = true;
    tb_redraw_window(workspace);
}
static void edit_label(void)
{
    if (selected < 0 || selected >= count) return;
    tb_window *d = tb_new_dialog("Edit object", 3, 36);
    if (!d) return;
    tb_new_label(d, 0, 0, 36, "Label");
    tb_control *f = tb_new_field(d, 1, 0, 36, objects[selected].name);
    tb_new_button(d, TB_BUTTON_ROW, 0, "Cancel", 0);
    tb_new_button(d, TB_BUTTON_ROW, 0, "Apply", TB_BUTTON_DEFAULT);
    if (tb_run_dialog(d) == 1) {
        tb_get_text(f, objects[selected].name, sizeof(objects[selected].name));
        design_changed = true; tb_redraw_window(workspace);
    }
    tb_dispose_window(d);
}
static bool save_source(bool as)
{
    char path[PATH_SIZE]; strlcpy(path, source_path, sizeof(path));
    if ((as || !path[0]) && !tb_save_file("Save Tinker source", path[0] ? path : "Main.tnkr", path, sizeof(path))) return false;
    usize n = tb_text_length(source); char *buf = malloc(n + 1);
    if (!buf) { tb_alert(TB_STOP, "Not enough memory to save.", "OK"); return false; }
    tb_text_get(source, buf, n + 1);
    int fd = gs_open(path, GS_OPEN_WRITE, "TNKR"), err = fd < 0 ? fd : GS_OK;
    usize at = 0;
    while (err == GS_OK && at < n) { i64 put = gs_write(fd, buf + at, n - at); if (put <= 0) err = put < 0 ? (int)put : GS_ERR_IO; else at += (usize)put; }
    if (fd >= 0) { int e = gs_close(fd); if (!err) err = e; }
    free(buf);
    if (err) { tb_alert(TB_STOP, gs_error_text(err), "OK"); return false; }
    strlcpy(source_path, path, sizeof(source_path)); tb_text_saved(source); tb_set_title(editor, path); return true;
}
static bool discard_source(void)
{
    if (!tb_text_changed(source)) return true;
    int choice = tb_alert(TB_CAUTION, "Save changes to the source file?", "Save|Discard|Cancel");
    return choice == 0 ? save_source(false) : choice == 1;
}
static void open_source(const char *path)
{
    if (!discard_source()) return;
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0) { tb_alert(TB_STOP, gs_error_text(fd), "OK"); return; }
    usize n = 0, cap = 4096; char *buf = malloc(cap); int err = buf ? 0 : GS_ERR_NO_MEMORY;
    while (!err) {
        if (n == cap) { if (cap >= 1024 * 1024) { err = GS_ERR_TOO_BIG; break; } cap *= 2; char *p = realloc(buf, cap); if (!p) { err = GS_ERR_NO_MEMORY; break; } buf = p; }
        i64 got = gs_read(fd, buf + n, cap - n); if (got < 0) { err = (int)got; break; } if (!got) break; n += (usize)got;
    }
    gs_close(fd);
    if (!err && !tb_text_set(source, buf, n)) err = GS_ERR_NO_MEMORY;
    free(buf);
    if (err) { tb_alert(TB_STOP, gs_error_text(err), "OK"); return; }
    strlcpy(source_path, path, sizeof(source_path)); tb_set_title(editor, path); tb_show_window(editor);
}
int main(int argc, char **argv)
{
    if (!gs_on_desktop()) { print("Tinker Workshop needs the desktop.\n"); return 1; }
    if (!tb_start()) return 1;
    struct gs_volume_info v; char path[300], why[120];
    if (gs_volume(&v) == GS_OK) { snprintf(path, sizeof(path), "/%s/System/Fonts/Ada.64", v.name); font = ink_open_font(path, why, sizeof(why)); }
    if (!font) { tb_alert(TB_STOP, "Couldn't open the desktop font.", "OK"); tb_end(); return 1; }
    tb_menu *file = tb_new_menu("File"), *edit = tb_new_menu("Edit"), *view = tb_new_menu("View"), *build = tb_new_menu("Build"), *templates = tb_new_menu("Templates");
    int open = tb_add_item(file, "Open Source...", 'O', 0), save = tb_add_item(file, "Save Source", 'S', 0);
    int saveas = tb_add_item(file, "Save Source As...", 0, 0); tb_add_separator(file); int quit = tb_add_item(file, "Quit", 'Q', 0);
    int undo = tb_add_item(edit, "Undo", 'Z', 0), redo = tb_add_item(edit, "Redo", 'Y', 0); tb_add_separator(edit);
    int cut = tb_add_item(edit, "Cut", 'X', 0), copy = tb_add_item(edit, "Copy", 'C', 0), paste = tb_add_item(edit, "Paste", 'V', 0), all = tb_add_item(edit, "Select All", 'A', 0);
    int design = tb_add_item(view, "Designer", '1', 0), code = tb_add_item(view, "Source Editor", '2', 0);
    tb_add_item(build, "Build Visual Project (coming later)", 0, TB_ITEM_DISABLED);
    int game = tb_add_item(templates, "Game scene example", 0, 0);
    tb_menu *bar[] = { file, edit, view, templates, build };
    workspace = tb_new_window("Tinker Workshop", 35, 110, TB_WINDOW_CLOSE);
    editor = tb_new_window("Main.tnkr - Tinker Workshop", 30, 90, TB_WINDOW_CLOSE);
    if (!workspace || !editor) { tb_end(); return 1; }
    tb_set_size_limits(workspace, 32, 100, 0, 0); tb_set_painter(workspace, paint); tb_set_menu_bar(workspace, bar, 5);
    tb_set_menu_bar(editor, bar, 5); tb_set_info(editor, "TINKER SOURCE  |  Save writes a TNKR file");
    source = tb_new_text(editor, 0, 0, 0, 0, TB_TEXT_LINE_NUMBERS | TB_TEXT_TAB_SPACES | TB_TEXT_AUTO_INDENT);
    if (!source || !tb_text_set(source, starter, sizeof(starter) - 1)) { tb_end(); return 1; }
    tb_show_window(workspace);
    if (argc > 1) open_source(argv[1]);
    tb_event e;
    while (true) {
        bool editing = tb_front_window() == editor;
        tb_set_item(file, save, editing ? 0 : TB_ITEM_DISABLED); tb_set_item(file, saveas, editing ? 0 : TB_ITEM_DISABLED);
        int flags = editing ? 0 : TB_ITEM_DISABLED;
        tb_set_item(edit, undo, flags); tb_set_item(edit, redo, flags); tb_set_item(edit, cut, flags); tb_set_item(edit, copy, flags); tb_set_item(edit, paste, flags); tb_set_item(edit, all, flags);
        if (!tb_next_event(&e, TB_FOREVER)) break;
        if (e.kind == TB_EVENT_QUIT || (e.kind == TB_EVENT_CLOSE && e.window == workspace) || (e.kind == TB_EVENT_MENU && e.menu == file && e.item == quit)) {
            if (!discard_source() || (design_changed && tb_alert(TB_CAUTION, "The visual layout is temporary and will be lost.", "Discard|Cancel") != 0)) { if (e.kind == TB_EVENT_QUIT) tb_cancel_quit(); continue; }
            break;
        }
        if (e.kind == TB_EVENT_CLOSE && e.window == editor) { tb_show_window(workspace); continue; }
        if (e.kind == TB_EVENT_OPEN) { open_source(e.path); continue; }
        if (e.kind == TB_EVENT_MENU) {
            if (e.menu == templates && e.item == game) {
                if (!design_changed || tb_alert(TB_CAUTION, "Replace the current visual layout?", "Replace|Cancel") == 0) {
                    objects[0] = (struct object){3, 25, 25, 330, 205, "Game scene"};
                    objects[1] = (struct object){0, 45, 45, 180, 34, "SCORE   0000"};
                    objects[2] = (struct object){1, 110, 155, 125, 38, "Start game"};
                    count = 3; selected = 2; design_changed = true;
                    tb_show_window(workspace); tb_redraw_window(workspace);
                }
            } else if (e.menu == view && e.item == design) tb_show_window(workspace);
            else if (e.menu == view && e.item == code) tb_show_window(editor);
            else if (e.menu == file && e.item == open) { if (tb_open_file("Open Tinker source", "TNKR,TNKL", path, sizeof(path))) open_source(path); }
            else if (e.menu == file && (e.item == save || e.item == saveas)) save_source(e.item == saveas);
            else if (e.menu == edit && editing) { if (e.item == undo) tb_text_undo(source); else if (e.item == redo) tb_text_redo(source); else if (e.item == cut) tb_text_cut(source); else if (e.item == copy) tb_text_copy(source); else if (e.item == paste) tb_text_paste(source); else if (e.item == all) tb_text_select_all(source); }
        }
        if (e.kind == TB_EVENT_MOUSE && e.window == workspace) {
            int x = e.x, y = e.y;
            if (e.how == TB_MOUSE_DOWN) {
                if (x >= 12 && x < 122 && y >= 78 && y < 240) {
                    int col = (x - 12) / 55, row = (y - 78) / 61;
                    int i = row * 2 + col;
                    if ((x - 12) % 55 < 47 && (y - 78) % 61 < 40 && i > 0 && i <= 4)
                        add_object(i - 1);
                }
                else if (x >= 210 && x < 270 && y >= 42 && y < 80) tb_show_window(editor);
                else if (x >= canvas_x && x < canvas_x + canvas_w && y >= canvas_y + 35 && y < canvas_y + canvas_h) {
                    selected = -1; for (int i = count - 1; i >= 0; i--) { struct object *o = &objects[i]; int ox = canvas_x + o->x, oy = canvas_y + 35 + o->y; if (x >= ox && x < ox + o->w && y >= oy && y < oy + o->h) { selected = drag = i; dx = x - ox; dy = y - oy; break; } }
                    tb_redraw_window(workspace);
                }
                if (x >= inspector_x + 18 && y >= 252 && y < 286) edit_label();
                else if (x >= inspector_x + 18 && y >= 295 && y < 329 && selected >= 0) { memmove(objects + selected, objects + selected + 1, (count - selected - 1) * sizeof(objects[0])); count--; selected = -1; design_changed = true; tb_redraw_window(workspace); }
            } else if (e.how == TB_MOUSE_MOVED && drag >= 0) {
                struct object *o = &objects[drag]; int nx = x - canvas_x - dx, ny = y - canvas_y - 35 - dy;
                if (nx < 0) nx = 0; if (ny < 0) ny = 0;
                if (nx > canvas_w - o->w) nx = canvas_w - o->w; if (ny > canvas_h - 35 - o->h) ny = canvas_h - 35 - o->h;
                if (nx < 0) nx = 0; if (ny < 0) ny = 0;
                o->x = nx; o->y = ny; design_changed = true; tb_redraw_window(workspace);
            } else if (e.how == TB_MOUSE_UP) drag = -1;
        }
    }
    tb_end(); ink_dispose_font(font); return 0;
}
