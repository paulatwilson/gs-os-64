/* Inside the Toolbox only: what the managers share.
 *
 * How drawing works: the managers keep what's on screen (windows,
 * menus, controls) and, when something changes, paint the whole screen
 * into a grid of cells, each a character with its colours. The back end
 * then compares the grid with what it last sent and sends only the
 * cells that changed. Over a serial line that's the difference between
 * a few bytes and several kilobytes for each key press.
 *
 * Programs never use these: they use toolbox.h. (The step 1 demo does,
 * because there are no windows to draw with yet.) */
#ifndef TB_PRIVATE_H
#define TB_PRIVATE_H

#include "toolbox.h"

struct tbx_input;                   /* below, with the back ends */
struct ink_picture;                 /* a list row's icon (ink.h) */

/* ---- The screen, in cells ---- */

/* How many rows and columns the managers lay things out in. */
void tbx_size(int *rows, int *columns);

/* ---- Drawing calls (desktop-spec, stage 6: Paul's choice A) ----
 *
 * The managers say *what* to draw, in cells, and the back end in use
 * draws it its own way: the text back end as blocks of colour and
 * characters in the grid (text_draw.c), the graphics back end with Ink.
 * Only the back ends know about colours of blocks, symbols, cells or
 * dots. Positions are rows and columns from the top left; a `max` or
 * `cols` clips. Calls that put down text return the columns used. */

/* States for buttons, drop-downs and choices (added together). */
#define TBP_LIT      1               /* it has the keys */
#define TBP_DEFAULT  2               /* the default button (Return) */
#define TBP_GREYED   4               /* greyed out */
#define TBP_NONE     8               /* a drop-down with no choices */
/* Rows of a list. */
#define TBP_LINK_BADGE 0x100
#define TBP_PRESSED  0x200               /* a button held down with the pointer over it */
#define TBP_HOVER    0x400               /* the pointer over a button */
#define TBP_STRIP    0x800               /* a radio choice drawn as a slot in its set's strip */
#define TBP_GO       0x1000              /* a button in the go style (TB_BUTTON_STYLE_GO) */
#define TBP_TOOL     0x2000              /* a toolbar button (TB_BUTTON_STYLE_TOOL) */
enum { TBP_ROW_HEADING, TBP_ROW_PLAIN, TBP_ROW_CHOSEN, TBP_ROW_CHOSEN_AWAY,
       TBP_ROW_GREY, TBP_ROW_GREY_CHOSEN,
       TBP_ROW_TARGET };                /* graphics: a drag would drop on it */
/* Text areas (added together): a one-line field, with the keys, greyed. */
#define TBP_FIELD    1
#define TBP_KEYS     2
#define TBP_AREA_GREYED 4
#define TBP_COMBO    8               /* a combo box: the drop-down mark in its right end */
#define TBP_SEARCH   16              /* a search box: a magnifying glass in its left end */
#define TBP_CLEAR    32              /* a search box with words in: its clear button, right */
/* Characters in a text area. */
enum { TBP_CHAR_PLAIN, TBP_CHAR_CONTROL, TBP_CHAR_SELECTED,
       /* Code (TB_TEXT_CODE): */
       TBP_CHAR_KEYWORD, TBP_CHAR_CALL, TBP_CHAR_STRING, TBP_CHAR_NUMBER, TBP_CHAR_COMMENT,
       TBP_CHAR_NOTE /* a line's note (tb_text_set_note), after its end */ };

struct ink_canvas *tbgd_canvas(void);   /* the canvas being painted on, NULL when summing */

struct tbp_drawing {
    /* The whole screen, empty, with no text cursor. */
    void (*clear)(void);
    /* Where the text cursor shows; a row of -1 hides it. */
    void (*cursor)(int row, int col);
    /* Window frames. A full-screen window: the rainbow, the title on a
     * rule, the info line and the key bar (a row of -1: none). A floating
     * one: a box with the rainbow inside its top. */
    void (*full_frame)(int rows, int cols, int title_row, const char *title,
                       const char *info, int keys_row, const char *keys);
    void (*floating_frame)(int top, int left, int height, int width, int title_row,
                           const char *title, const char *info, int keys_row, const char *keys);
    /* Menus: the bar, its titles, an open menu's box, separators and items.
     * `shortcut` is the letter shown, or 0. */
    void (*menu_bar)(int row, int cols);
    int  (*menu_title)(int row, int col, int max, const char *title, bool open);
    void (*menu_box)(int top, int left, int rows, int width);
    void (*menu_separator)(int row, int left, int width);
    void (*menu_item)(int row, int left, int width, const char *text, bool ticked,
                      int shortcut, bool lit, bool disabled);
    /* "More above" or "more below" marks on a menu, list or drop-down menu. */
    void (*more)(int row, int col, bool down, bool on_dropdown);
    /* An alert's box with its coloured strip and sign (TB_NOTE...), and a
     * line of its message. */
    void (*alert_box)(int top, int left, int height, int width, int kind);
    int  (*message)(int row, int col, int max, const char *text);
    /* Controls. */
    int  (*label)(int row, int col, int max, const char *text, int colour, bool greyed);
    int  (*tab)(int row, int col, int max, const char *name, bool current, bool greyed);
    void (*bar)(int row, int col, int cols, int value, int colour);
    int  (*button)(int row, int col, int cols, const char *name, int state);
    /* Graphics only (NULL in text): a label and a button in a box of
     * their own, in points (a points window, tb_new_window_at). */
    void (*label_at)(float x, float y, float w, float h, const char *text, int colour, bool greyed);
    void (*button_at)(float x, float y, float w, float h, const char *name, int state);
    /* Where the cells of the calls that follow count from, in points (a
     * points window's control: its origin, tb_control's ox and oy); 0, 0
     * after. Text: nothing, as its controls all count from 0, 0. */
    void (*origin)(float x, float y);
    /* An edge tab (TB_BUTTON_EDGE): one cell wide, `rows` tall, its arrow
     * pointing left when `open`. */
    void (*edge_tab)(int row, int col, int rows, bool open);
    int  (*choice)(int row, int col, int cols, bool radio, bool on, const char *name, int state);
    /* Graphics only (NULL in text): a radio set's strip behind its
     * choices, from the controls theme's radio-set piece; false if the
     * theme hasn't one (then each choice is a mark beside its name). */
    bool (*radio_set)(int row, int col, int rows, int cols, int state);
    /* Graphics only (NULL in text): the frame round a plain list, from
     * the controls theme's list piece (nothing without one). */
    void (*list_frame)(int row, int col, int rows, int cols);
    void (*dropdown)(int row, int col, int cols, const char *name, int state);
    void (*dropdown_item)(int row, int left, int width, const char *name, bool ticked, bool lit);
    void (*list_row)(int row, int col, int cols, int look);
    int  (*list_cell)(int row, int col, int max, const char *text, int colour, int look);
    /* A row's icon (NULL: none, just the room) at the start of its first
     * column, in a list with icons on. Returns the columns it takes: none
     * in text, so text is laid out as before. */
    int  (*list_icon)(int row, int col, const struct ink_picture *icon, int look);
    void (*grid_item)(int row, int col, int width, const char *name,
                      const struct ink_picture *icon, int look);
    /* Graphics only (NULL in text): a tile anywhere, its top left at
     * `x`, `y` and `w` wide, in points (tb_list_free_places). */
    void (*grid_item_at)(float x, float y, float w, const char *name,
                         const struct ink_picture *icon, int look);
    /* Text areas: the area, the ends of a field, line numbers and
     * characters (`ch` 0: blank, as for a tab). */
    void (*text_area)(int row, int col, int rows, int cols, int look);
    void (*field_ends)(int row, int col, int cols, int look);
    /* `mark`: TBP_MARK_STOP, a stop point's red dot; TBP_MARK_LIT, the
     * line lit right across (`text_cols` more columns after the numbers). */
    void (*line_number)(int row, int col, int width, const char *number, int mark, int text_cols);
    void (*character)(int row, int col, int span, u32 ch, int look);
    /* Graphics: the scroll pill, in points in the window's surface;
     * `alpha` 1 to 255 as it fades; `glow` 0, or the person's colour
     * (0xRRGGBB) to glow in while the system key is held. Text: nothing. */
    void (*scroll_pill)(float x, float y, float w, float h, int alpha, u32 glow);
};
#define TBP_MARK_STOP 1
#define TBP_MARK_LIT  2
extern const struct tbp_drawing *tbp;    /* the back end in use */
extern const struct tbp_drawing tbp_text_drawing;

/* ---- The text back end's grid (text_screen.c, text_draw.c only) ---- */

/* Fills the whole grid with spaces in this background colour. */
void tbx_clear(int background);

/* Writes UTF-8 text at a row and column, clipped to `max_columns` (and
 * to the screen). Wide characters (emoji, Chinese) take two cells.
 * Returns the number of columns used. */
int  tbx_text(int row, int column, int max_columns, const char *text,
              int colour, int background, int style);

/* Fills a rectangle with one character (a code point). */
void tbx_fill(int row, int column, int rows, int columns, u32 ch,
              int colour, int background, int style);

/* Where the cursor shows after drawing; a row of -1 hides it. */
void tbx_cursor(int row, int column);

/* How many columns a character takes: 1, or 2 for wide ones. */
int  tbx_char_width(u32 ch);

/* Reads one character from UTF-8, moving *s past it. */
u32  tbx_utf8_next(const char **s);

/* ---- Painting ----
 * The painter draws the whole screen into the grid. It's called before
 * the Toolbox waits for the next key, if anything asked for a paint. */
typedef void (*tbx_painter)(void);
void tbx_set_painter(tbx_painter p);
void tbx_invalidate(void);

/* ---- Windows and controls (window.c, controls.c, alert.c) ---- */

enum { TBC_LABEL, TBC_TABS, TBC_LIST, TBC_BAR, TBC_TEXT,
       TBC_BUTTON, TBC_CHECK, TBC_RADIO, TBC_DROPDOWN };
/* What a one-line field (TBC_TEXT) is for. */
enum { TBC_ROLE_FIELD, TBC_ROLE_COMBO, TBC_ROLE_SEARCH };

struct list_row {
    char *text;                     /* cells, separated by | */
    u8 colour[8];
    const struct ink_picture *icon; /* the program's; NULL for none */
    bool link_badge;
    bool picked;                    /* tb_list_pick_several: one of the rows picked */
    bool placed;                    /* tb_list_place: has a place of its own... */
    int px, py;                     /* ...in points from the list's top left */
};

struct tb_control {
    int kind;
    int made;                       /* 1 for the program's first control, and so on */
    tb_window *window;
    tb_control *next;               /* the window's controls, in order made */
    int row, column, rows, columns;
    int x, y, width, height;        /* in a points window: its box, in points */
    /* Where its cells count from, in points in the window's surface: a
     * cell window's control 0, 0 (its cells are the window's); a points
     * window's control its box's left, and down so its lines sit in the
     * middle of the box (tb_move_at). */
    int ox, oy;
    bool hidden;
    bool disabled;                  /* greyed out (tb_enable) */
    int value;
    int flags;                      /* TB_BUTTON_DEFAULT, TB_RADIO_DOWN */
    int colour;
    int style;                      /* a button's TB_BUTTON_STYLE_ */
    char *text;                     /* label text; tab names "a|b|c" */
    /* lists */
    char *headings;
    int widths[8], ncolumns;
    struct list_row *items;
    int count, room, top;
    int left;                       /* graphics: columns slid off the left (the wheel across) */
    bool by_hand;                   /* scrolled by the wheel: top stays put until... */
    int hand_value;                 /* ...the highlight moves from this row */
    bool icons;                     /* tb_list_icons */
    bool icon_grid;                 /* tb_list_icon_grid */
    bool free_places;               /* tb_list_free_places: tiles where they're put */
    bool clickable_headers;
    bool double_click;
    bool several;                   /* tb_list_pick_several */
    bool drags;                     /* tb_list_drags */
    int anchor;                     /* several: where a Shift-click's range starts */
    int target;                     /* graphics: the row lit under a drag, or -1 */
    u64 last_click, click_time;
    int click_row;
    int sort_column;                /* -1 when no sort indicator is shown */
    bool sort_descending;
    /* text areas (textedit.c) */
    tb_text *te;
    /* where it was last painted, so a drop-down's menu opens under it and a
     * click can find it (in the cells of the window's own surface) */
    int at_row, at_column, at_rows, at_columns;
    bool fit;                       /* made with 0 columns: fits its names */
    /* graphics: the scroll pill of a list or text area (tbc_pill_alpha) */
    bool pill_seen;                 /* painted before */
    u64 pill_at;                    /* when its view last moved (gs_uptime) */
    u64 pill_view, pill_content;    /* what it showed then */
    int pill_row, pill_col, pill_rows, pill_cols;   /* where it was last painted (0 rows: not) */
    u64 pill_total, pill_first, pill_shown;         /* rows in all, above, shown (0 total: unknown) */
    bool pill_hover;                /* the pointer is over its strip */
    /* graphics: the pill along the bottom, for sliding sideways
     * (tbc_xpill_alpha; desktop-spec, "Sideways scrolling") */
    bool xpill_seen;
    u64 xpill_at, xpill_view, xpill_content;
    int xpill_row, xpill_col, xpill_rows, xpill_cols;
    u64 xpill_total, xpill_first, xpill_shown;      /* columns (cells) in all, off the left, shown */
    bool xpill_hover;               /* the pointer is over its strip along the bottom */
    /* combo boxes and search boxes: fields (TBC_TEXT) with a role */
    int role;                       /* TBC_ROLE_ */
    char *names;                    /* a combo box's names, "a|b|c" */
    tb_control *buddy;              /* a search box's list, and that list's search box */
    /* a list narrowed by its search box: `items` holds copies of the rows
     * shown (sharing their text), `full` all of them, and map[i] is where
     * shown row i is in `full`. NULL `full`: not narrowed. */
    struct list_row *full;
    int full_count, full_room;
    int full_value;                 /* one-pick list, narrowed: the chosen row in `full`
                                       (value is -1 while that row isn't shown) */
    int *map, map_room;
    char *matching;                 /* what the shown rows hold */
};

struct tb_window {
    void (*paint)(struct ink_canvas *);
    void (*paint_behind)(tb_window *, struct ink_canvas *);   /* tb_set_back_painter, or NULL */
    bool hosted;                    /* shown in its starter's window (WS_HOSTED): clicks are reported */
    bool design;                    /* and in Design: the program frozen, controls moved (event.c) */
    u64 frame;
    int part[4];                    /* tb_redraw_part: changed since the last paint (dots:
                                       x0, y0, x1, y1), empty if x1 <= x0 */
    bool whole;                     /* tb_redraw_window: all of it */
    int  full_want;                 /* full-screen to ask for once its rules are sent: 1, 0; -1 none */
    bool full_screen;               /* the window server says it is */
    bool background;
    char *title, *info, *keys;
    int rows, columns, flags;
    /* A points window (tb_new_window_at): its inside, in points, as made
     * and as resized; and tb_set_size_limits_at's (0 min: no grip). */
    bool points;
    int width, height;
    int min_width, min_height, max_width, max_height;
    bool shown;
    tb_control *controls, *focus;
    tb_window *next;                /* all windows, back to front */
    tb_window *made_next;           /* all windows, in the order made */
    tb_menu **menus;                /* the menu bar */
    int nmenus;
    bool dialog;                    /* made by tb_new_dialog */
    int desk_rows, desk_columns;    /* desktop: its content's size once resized; 0 as made */
    int min_rows, min_columns, max_rows, max_columns;   /* tb_set_size_limits; 0 the usual */
    char *keep;                     /* tb_keep_place_as, or NULL */
    char *file;                     /* tb_window_file, or NULL */
    bool pills_glow;                /* the system key is held over it: every pill shows */
    char *claimed;                  /* the file claimed for it, as given, or NULL */
    bool held;                      /* the file is another program's: read only */
    bool tell_held;                 /* say so once, when it's first shown */
    struct tbg_window *gfx;         /* graphics: its window on the desktop, or NULL */
    void (*gpu_paint)(const struct tb_gpu_frame *);   /* tb_set_gpu_painter, or NULL */
    tb_layer *layers;               /* tb_new_layer's, newest first */
    bool want_frames;               /* tb_want_frames */
    bool frame_due;                 /* a picture came back since its last TB_EVENT_FRAME */
    u64  frame_at;                  /* when its last TB_EVENT_FRAME was sent */
    int  text_spots[8][4];          /* tb_set_text_spots: x, y, w, h in points */
    int  text_spot_count;
    int  cursor_box[4];             /* tb_draw_cursor's in its last paint (dots: x0, y0,
                                       x1, y1), empty if x1 <= x0; cursor.c redraws it */
};

/* ---- Menus (menu.c) ---- */

struct tbm_item {
    char *text;
    int shortcut;                   /* 'A' to 'Z', or 0 */
    bool text_shortcut;             /* false if the letter is reserved in text */
    int flags;                      /* TB_ITEM_ */
    bool separator;
};

struct tb_menu {
    char *title;
    struct tbm_item *items;
    int count, room;
};

tb_window *tbw_base_window(void);   /* the front full-screen window, or NULL */
tb_window *tbw_first_made(void);    /* the first window made; then ->made_next */
bool tbm_has_bar(tb_window *w);     /* does this window show a menu bar? */
void tbm_paint_bar(tb_window *w, int row, int columns);
void tbm_paint_open(void);          /* the open menu, if any, over everything */
int  tbm_key(int key, tb_event *e); /* as tbw_key */
void tbm_end(void);                 /* tb_end: closes menus, prints warnings */

tb_control *tbc_new(tb_window *w, int kind, int row, int col, int rows, int cols);
tb_control *tbc_new_at(tb_window *w, int kind);   /* in a points window: then tb_move_at */
tb_control *tbw_focus(tb_window *w); /* the control that gets keys, or NULL */
tb_control *tbw_default_button(tb_window *w);  /* the one Return presses, or NULL */
int  tbc_button_width(tb_control *c);
int  tbc_button_number(tb_control *c);          /* from 0, in the order made */
bool tbc_field(tb_control *c);                  /* a one-line text field? */
/* Drop-downs (controls.c): keys while one is open come here first; its menu
 * is painted over everything but menus and alerts. */
int  tbc_dropdown_key(int key, tb_event *e);       /* as tbw_key; 0 if none is open */
/* Combo boxes and search boxes (controls.c). */
void tbc_text_changed(tb_control *f);              /* its words changed: narrow */
int  tbc_combo_open(tb_control *c);                /* Down, or a click on its mark */
bool tbc_field_click(tb_control *c, int dc);       /* its mark or clear button: used */
bool tbc_search_clear(tb_control *c);              /* Esc: false if it was empty */
void tbc_map_event(tb_event *e);                   /* a narrowed list's rows, as the program counts them */
int  tbc_field_button_cells(const tb_control *c);  /* cells at its end that are a button */
tb_window *tbc_dropdown_window(void);              /* the window a drop-down's list is open over */
/* A list's rows as shown, narrowed or not. The tb_list_ calls and
   tb_set_value count every row, as the program does: inside the Toolbox,
   where rows come from the screen, use these. */
bool tbc_row_picked(tb_control *l, int row);
void tbc_row_pick(tb_control *l, int row, bool on);
int  tbc_rows_picked(tb_control *l);
void tbc_row_choose(tb_control *l, int row);       /* as tb_set_value */
/* While painting a combo box's list or a narrowed list: the letters to
   light (NULL: none). tbx_find_match finds them in s, case ignored. */
extern const char *tbx_match;
const char *tbx_find_match(const char *s, const char *m);
int  tbc_dropdown_open(tb_control *c, tb_event *e);/* a key on a closed one that opens it */
void tbc_paint_dropdown_menu(tb_window *w);
void tbc_close_dropdown(void);
bool tbc_context_choosable(int item);   /* not a separator or greyed */
int  tbc_rename_key(tb_window *w, int key, tb_event *e);   /* as tbw_key */
int  tbc_rename_click(tb_window *w, int row, int col, int x, int y, tb_event *e);  /* 2: ended, e set */
void tbc_rename_forget(tb_window *w, tb_control *c);
tb_control *tbw_list_at(tb_window *w, int row, int col, int x, int y, int *item);

/* ---- Dialogs with hooks (dialog.c), for Standard File ----
 * `started` runs once the dialog is showing. `key` sees each key first
 * and returns true if it used it. `after` sees what each other key did:
 * an event (a button pressed, a list row picked), or TB_EVENT_NONE if
 * the key was used without one (the list highlight moved, say). It
 * returns TBD_GO_ON to carry on, or the number tbd_run should return.
 * Esc always ends the dialog with -1. */
#define TBD_GO_ON  (-100)
struct tbd_hooks {
    void (*started)(void *data);
    bool (*key)(int key, void *data);
    int  (*after)(tb_event *e, void *data);
    void *data;
};
int tbd_run(tb_window *d, const struct tbd_hooks *h);

/* ---- Text areas (textedit.c) ---- */
int  tbt_key(tb_text *t, int key, tb_event *e);   /* as tbw_key */
void tbt_paint(tb_text *t, int row, int column, int rows, int columns);
/* The mouse (graphics): a click at a cell of the area (from its top
 * left; `mods` GS_MOD_ keys, `right` on the cell's right half), and the
 * pointer moving there while the press is held. */
void tbt_click(tb_text *t, int row, int column, int mods, bool right);
usize tbt_margin_line(tb_text *t, int row, int column);
void tbt_drag(tb_text *t, int row, int column, bool right);
/* A right click at a cell: the cursor goes there, unless it's on the selection. */
void tbt_right_click(tb_text *t, int row, int column, bool right);
bool tbt_scrap_has_text(void);                 /* for greying Paste */
/* The right-click menu for text (question 88; window.c): Cut, Copy,
 * Paste, Select All, for whichever text area or field was clicked. The
 * Toolbox does the choice; the program never sees either. tbw_text_menu
 * is true if it opened one; tbw_text_menu_choice is true if the choice
 * was for it, filling *e with TB_EVENT_TEXT if the text changed. */
bool tbw_text_menu(tb_window *w, int row, int col, int x, int y);
bool tbw_text_menu_choice(int item, tb_event *e);
bool tbt_wheel(tb_text *t, int rows);          /* scroll by hand; true if it moved */
bool tbc_list_wheel(tb_control *list, int rows);
bool tbc_list_wheel_across(tb_control *l, int steps);   /* a column at a time (question 76) */
/* The pill along the bottom's drag and paging: the column nearest `cells`
 * across at the left edge; `dir` (-1, 1) moves at least a column that way. */
bool tbc_list_left_cells(tb_control *l, u64 cells, int dir);
/* The scroll pill (controls.c). tbc_pill_alpha: how strongly a list's or
 * text area's pill shows now (0: not at all), noting its view and
 * content (with its size); it shows for a second after either changes, or after it's
 * first painted, then fades. tbc_pill_draw: draws it if there's more
 * than shows. The event loops wait no longer than tbc_pill_wait, and
 * tbc_pill_tick asks for the paint when it's due. */
int  tbc_pill_alpha(tb_control *c, u64 view, u64 content);
void tbc_pill_draw(tb_control *c, int row, int col, int rows, int cols, u64 total, u64 first,
                   u64 shown, int alpha);
/* The same for the pill along the bottom: `total`, `first` and `shown`
 * are cells across (desktop-spec, "Sideways scrolling"). */
int  tbc_xpill_alpha(tb_control *c, u64 view, u64 content);
void tbc_xpill_draw(tb_control *c, int row, int col, int rows, int cols, u64 total, u64 first,
                    u64 shown, int alpha);
u64  tbc_pill_wait(void);
void tbc_pill_tick(void);

/* The text cursor's flashing: the same, for graphics_draw.c. */
u64  tbgd_blink_wait(void);
void tbgd_blink_tick(void);
bool tbgd_blink_hidden(void);
/* The text cursor (cursor.c): painters' cursors, drawn again as they
 * blink; and the window whose painter draws now (graphics.c, gpu.c). */
u64  tbcur_wait(void);
void tbcur_tick(void);
void tbcur_reread(void);           /* the blink setting again (WS_LOOK_CHANGED) */
tb_window *tbg_painting_window(void);
tb_window *tbgpu_painting_window(void);
/* Design (tb_show_program_in): the control picked, and its frame drawn. */
tb_control *tbe_design_pick(void);
void tbe_design_forget(tb_control *c);   /* it's going */
void tbgd_design(tb_window *w);
/* Where a control's pill is, in points (pill.c); false if it has none
 * now (nothing to scroll). `big` while glowing. */
struct tbc_pill_place { float x, w, track_y, track, y, len; };
bool tbc_pill_place(tb_control *c, bool big, struct tbc_pill_place *p);
/* The pill along the bottom: its top `y` and height `h`, the track it
 * runs along (from `track_x`, `track` long), and its left `x` and length. */
struct tbc_xpill_place { float y, h, track_x, track, x, len; };
bool tbc_xpill_place(tb_control *c, bool big, struct tbc_xpill_place *p);
/* The pill and its strip, with the mouse (pill.c). tbs_input takes the
 * input it uses (a press on a strip, the drag that follows, hover and
 * the system key) and returns true; tbs_wait and tbs_tick keep paging
 * while the button is held. tbs_strips lists a window's strips for the
 * window server. */
struct ws_text_area;
bool tbs_input(struct tbx_input *in);
u32  tbs_glow_colour(void);         /* the person's colour, 0xRRGGBB */
u64  tbs_wait(void);
void tbs_tick(void);
int  tbs_strips(tb_window *w, struct ws_text_area *out, int max);
void tbs_forget(tb_control *c, tb_window *w);   /* going away: let go of it */
/* Text areas, for the pill: its rows counted (pill_total and so on
 * filled in), and putting row `n` at the top. */
void tbt_pill_count(tb_text *t);
void tbt_top_row(tb_text *t, u64 n);
/* Wrap off: `n` cells off the left (the pill along the bottom), or
 * `cells` more (the wheel across); the view then stays put, as with the
 * wheel. True if it moved. */
bool tbt_left_to(tb_text *t, u64 n);
bool tbt_wheel_across(tb_text *t, int cells);
/* Lists: put row (or row of icons) `n` at the top. */
void tbc_list_top_line(tb_control *l, u64 n);
bool tbw_wheel(tb_window *w, int row, int col, int x, int y, int across, int down);   /* what's under the pointer scrolls */

void tbw_paint(void);               /* windows, then any alert, into the grid */
int  tbw_key(int key, tb_event *e); /* 0 not used, 1 used, 2 used and *e filled */
void tbw_content_origin(tb_window *w, int *row, int *column, int *rows, int *columns);
void tbc_paint(tb_control *c, int row, int column, int rows, int columns);
void tbc_paint_at(tb_control *c);   /* a points window's control, in its own box */
bool tbc_takes_keys(tb_control *c);
int tbc_list_column_at(const tb_control *list, int offset);
enum { TBC_TILE_ROWS = 4, TBC_TILE_COLUMNS = 12 };
enum { TBC_TILE_W = TBC_TILE_COLUMNS * 8, TBC_TILE_H = TBC_TILE_ROWS * 16 };   /* in points */
/* tb_list_free_places, on the desktop: tiles where they're put. */
bool tbc_free_places(const tb_control *l);
/* Where row `n`'s tile is drawn, its top left in points in the window's
 * surface (kept inside the list, which a smaller screen may need). */
void tbc_tile_at(tb_control *l, int n, int *x, int *y);
/* The row whose tile is at a point in the surface (the one on top), or -1. */
int  tbc_free_row_at(tb_control *l, int x, int y);
/* The nearest tile from row `from` in an arrow's direction, or `from`. */
int  tbc_free_step(tb_control *l, int from, int base);
/* A drag of the list's own tiles let go at `dx`, `dy` points from where
 * it started: the picked rows move by that much. */
void tbc_free_move_picked(tb_control *l, int dx, int dy);
#define TBW_DESKTOP_LAYER 32
int tbc_grid_columns(const tb_control *list);
void tba_paint(void);               /* the alert, if one is up */
void tbx_paint_and_send(void);
void tbe_redraw(void);              /* Ctrl-L: send everything, note a resize */
/* Disposing (window.c, menu.c): queued events naming any of these go. */
void tbe_forget(tb_window *w, tb_control *c, tb_text *t, tb_menu *m);
/* The files of the windows shown (not dialogs), in the order made. */
int  tbw_shown_files(const char **out, int max);
/* Reopening after a restart (reopen.c): this program's line in
 * Home/Settings/Reopen.ini, kept up to date as its windows change. */
void tbr_start(void);               /* desktop programs only */
void tbr_changed(void);             /* a window shown, hidden, gone, or given a file */
void tbw_tell_held(void);           /* "open in GS Edit, so read only", once a window */
void tbr_hold(bool hold);           /* the system asked to quit: keep the line as it is */
void tbr_end(bool keep);            /* keep: ended by the system, so reopen it */
void tbm_forget_window(tb_window *w); /* closes a menu open on its bar */
void tbc_free(tb_control *c);         /* a control and all it owns */
void tbt_free(tb_text *t);            /* a text area's buffer and undo */
/* Alerts and dialogs: around their key loop, so a polite quit waits
 * while they're up and is handed out afterwards (event.c). */
void tbe_modal_start(void);
bool tbe_quit_allowed(void);        /* tb_allow_quit */
int  tbe_person_quit(tb_event *e);  /* Quit chosen: TB_EVENT_QUIT, TB_QUIT_PERSON (2: an event) */
void tbe_modal_end(void);
/* Input for an alert or dialog: as tbx_wait, but a quit request is held
 * (TBX_NOTHING) and handed out once the last one closes. */
void tbe_modal_wait(u64 wait, struct tbx_input *in);
char *tbx_strdup(const char *s);

/* Picking plain text, labels and alert messages (pick.c). A line is
 * where a piece of the text was painted: its cell, its room in cells, and
 * its bytes in the text. Positions and x, y are in the surface's own
 * points. */
#define TBK_LINES 32
struct tbk_line { int row, col, cols, start, len; };
struct ws_text_area;
bool tbk_press(const void *owner, const char *text, const struct tbk_line *lines, int count,
               int x, int y, int mods);
bool tbk_right_click(const void *owner, const char *text, const struct tbk_line *lines,
                     int count, int x, int y);
bool tbk_held(void);
void tbk_drag(int x, int y);
void tbk_let_go(void);
bool tbk_any(void);
bool tbk_owns(const void *owner);
void tbk_clear(void);
void tbk_forget(const void *owner);
void tbk_select_all(void);
void tbk_copy(void);
bool tbk_key(int key);
int  tbk_areas(const char *text, const struct tbk_line *lines, int count,
               struct ws_text_area *out, int room);
/* Painting: call before a label's or message line's back-end call; the
 * back end highlights bytes [tbx_pick_from, tbx_pick_to) of the line. */
void tbk_paint_line(const void *owner, int start, int len);
extern int tbx_pick_from, tbx_pick_to;
/* Text's width in points as labels are drawn (graphics_draw.c; in text,
 * 8 a cell). */
float tbg_text_width(const char *text, usize bytes);
/* Alerts (alert.c): their message's lines, last painted. */
int  tba_lines(const char **text, struct tbk_line *lines, int room);
/* Labels (window.c): a press or right click on one's words; the menu's
 * choice; where the I-beam goes. */
bool tbw_label_press(tb_window *w, int row, int x, int y, int mods);
bool tbw_label_menu(tb_window *w, int row, int col, int x, int y);
bool tbw_label_menu_choice(int item);
int  tbw_label_areas(tb_window *w, struct ws_text_area *out, int room);
void tbx_box(int row, int column, int rows, int columns, int colour);   /* a frame (text back end) */

/* ---- The back ends ----
 * Text (text_screen.c, text_draw.c) or graphics (graphics.c,
 * graphics_draw.c), chosen at tb_start: graphics when the program was
 * launched on the desktop (desktop-spec, stage 6, Paul's choice A). */
extern bool tbx_graphics;

/* Text Size (Paul, 8 Dec 2026): the person's choice, read once when the
 * Toolbox starts (tbx_read_text_size). The graphics Toolbox still lays
 * out in its own points, cells of 8 by 16, and Ink draws them tbx_zoom
 * times bigger (ink_canvas.zoom): 1, 1.25 or 1.5, so a cell is 8 by 16,
 * 10 by 20 or 12 by 24 real points, whole at each. Where it meets the
 * window server (window sizes, size steps, text areas, strips, events)
 * it changes between the two. Text mode doesn't use it. */
extern float tbx_zoom;
#define TBX_CELL_W 8                              /* a cell, in the Toolbox's own points */
#define TBX_CELL_H 16
#define TBX_CW ((int)(TBX_CELL_W * tbx_zoom + 0.5f))   /* a cell, in real points */
#define TBX_CH ((int)(TBX_CELL_H * tbx_zoom + 0.5f))
static inline int tbx_real(int own) { return (int)((float)own * tbx_zoom + 0.5f); }
void tbx_read_text_size(void);
/* The person's controls theme (graphics_draw.c): read when the Toolbox
 * starts and again when Appearance is saved (WS_LOOK_CHANGED). Without
 * one, or one that can't be used, controls are drawn as built in.
 * tbx_theme_generation counts each change, so a window repaints. */
void tbx_read_theme(void);
extern int tbx_theme_generation;
void tbx_needs_desktop(void);         /* a desktop-only call made in text (event.c) */
bool tbx_screen_start(bool popup);
void tbx_screen_end(void);
void tbx_flush(void);             /* send the cells that changed */
bool tbx_screen_redraw(void);     /* clear and send everything; true if the size changed */
extern u32 tbx_bytes_sent;        /* by the last flush, for testing */

/* What the loops wait for: a key, a click, or a window event. */
enum { TBX_NOTHING, TBX_KEY, TBX_REDRAW, TBX_QUIT, TBX_STOPPING,
       TBX_CONTEXT, TBX_CONTEXT_CHOICE, TBX_CLICK, TBX_CLOSE, TBX_FRONT, TBX_MENU, TBX_RESIZE, TBX_FOCUS_CLICK,
       /* graphics, drag and drop: */
       TBX_MOVED,                 /* the pointer moved while a press is held */
       TBX_LET_GO,                /* the press was let go */
       TBX_DRAG_OVER, TBX_DRAG_LEFT, TBX_DROP, TBX_DRAG_DONE,
       TBX_INFO,                  /* a part of `window`'s info bar was clicked: row */
       TBX_WHEEL,                 /* the wheel turned over `window`: row, col, wheel_x, wheel_y */
       TBX_HOVER,                 /* the pointer over a scroll strip of `window` (key 1, x, y) or off (0) */
       TBX_SYSTEM_KEY };          /* the system key held over `window` (key 1) or not (0) */
struct tbx_input {
    int kind;
    int key;                      /* TBX_KEY */
    tb_window *window;            /* TBX_CLICK, _CLOSE, _FRONT, _MENU, _RESIZE, the drags */
    int row, col;                 /* TBX_CLICK, _DRAG_OVER, _DROP: the cell, in the window's
                                     surface; TBX_MENU: the menu and the item (the desktop's bar) */
    int x, y;                     /* graphics: where the pointer is, in points in the surface */
    int mods;                     /* graphics: GS_MOD_ keys held */
    int how;                      /* TBX_DROP, _DRAG_DONE: TB_DRAG_ */
    int wheel_x, wheel_y;         /* TBX_WHEEL: clicks across and down (right and down +) */
};
/* The system key held, or Ctrl-Alt where it can't be used. */
#define TBX_COMMAND_MODS(m) (((m) & 8) || (((m) & 2) && ((m) & 4)))
/* Graphics: the system key (or Ctrl-Alt) and a letter, 'A' to 'Z': a
 * shortcut on the desktop, for any item, reserved letters too. If no menu
 * uses it, tbx_plain_key turns it into Ctrl and the letter, as in text
 * (0, dropped, for H, I, J and M: they'd be Backspace, Tab and Return). */
#define TBX_COMMAND   0x8000
/* Graphics: a key in a TB_WINDOW_TERMINAL window, its bytes waiting in
 * graphics.c (tbg_typed). */
#define TBX_TYPED     0x10000
/* Graphics: a plain Ctrl key (with no Option): the terminal's, never the
 * GUI's (desktop-spec, "Stage 8", question 105 and Paul's note after
 * question 113). It goes to the program as TB_EVENT_KEY, its control code
 * (Ctrl-Q is 17), passing by the menus and the controls. */
#define TBX_PLAIN_CTRL 0x20000
bool tbg_typed(const char **bytes, int *count, tb_window **w);
void tbx_rect_add(int *r, int x0, int y0, int x1, int y1);
int tbx_plain_key(int key);
/* Waits up to `wait` ms (or TB_FOREVER). */
void tbx_wait(u64 wait, struct tbx_input *in);
void tbx_set_size(int rows, int columns);   /* graphics: the surface being painted */

/* Menus on the desktop (menu.c, graphics.c): the menus a window's bar
 * shows (the Window menu last, if needed); a choice from the desktop's
 * bar (as tbw_key); and Ctrl-Space asking the window server to open it. */
int  tbm_bar_menus(tb_window *w, tb_menu **out, int max);
int  tbm_desktop_choice(tb_window *w, int menu, int item, tb_event *e);
void tbg_open_menus(void);
/* A right-click menu drawn by the window server: true if it was sent. */
bool tbg_context_menu(tb_window *w, const char *names, u32 disabled);
void tbg_tuck(tb_window *w);        /* the Window menu's Tuck Away: as its tuck box does */
void tbg_bring_back(tb_window *w);  /* shown again by the program: out of the switcher too */
void tbg_keep(tb_window *w, const char *key);
void tbg_full_screen(tb_window *w, bool on);   /* its Full Screen */
bool tbg_host(tb_window *w, int task, int x, int y, int width, int height, bool design);   /* tb_show_program_in */
bool tbg_host_hide(tb_window *w, int task);                                              /* tb_hide_program_in */

/* Graphics only (graphics.c). */
bool tbg_start(void);
void tbg_end(void);
void tbg_paint_and_send(void);      /* every window that changed */
void tbg_wait(u64 wait, struct tbx_input *in);
void tbg_forget(tb_window *w);      /* a window is being disposed */

/* Games drawing with the GPU (gpu.c; toolbox.h, "Games"). The window's
 * own two GPU pictures are made before its first show and after each
 * resize (lent to the window server), and dropped when it closes. */
struct gs_window;
bool tbgpu_wanted(const tb_window *w);           /* a GPU painter, and Foundry started */
void tbgpu_window_made(struct gs_window *gw, int pic[2]);
void tbgpu_window_gone(int pic[2]);
bool tbgpu_paint(tb_window *w, struct gs_window *gw, int pic);   /* false: it failed */
void tbgpu_forget(tb_window *w);                 /* being disposed: its layers go */
bool tbg_on_gpu(const tb_window *w);             /* graphics.c: is its next frame the GPU's? */
bool tbg_frame_free(const tb_window *w);         /* graphics.c: shown, with a picture free to draw */
bool tbgpu_frame(struct tb_event *e, u64 now, u64 *wait);   /* gpu.c: a TB_EVENT_FRAME due; else how
                                                    long until one may be (TB_FOREVER: none) */
/* A file handed to this running copy (step 5, bit 5): TB_EVENT_OPEN and
 * its path now; or an option (question 116): TB_EVENT_OPTION and the
 * word; 0 if nothing's waiting. */
int  tbg_next_open(char path[GS_PATH_MAX]);   /* TB_EVENT_OPEN, _OPTION or 0 */
/* A window's surface on the desktop, in the Toolbox's own points (a cell
 * window's is whole cells) (window.c). */
void tbw_surface(tb_window *w, int *width, int *height);
/* Desktop resizing: can it be resized; its rules for the window server,
 * in real points (struct ws_size_rules, windowserver.h; none if it can't
 * be); and its new size from the window server, in real points. */
struct ws_size_rules;
bool tbw_resizable(tb_window *w);
void tbw_size_rules(tb_window *w, struct ws_size_rules *r);
void tbw_set_desktop_size(tb_window *w, int width, int height);
extern const struct tbp_drawing tbp_graphics_drawing;
/* Painting one window's inside, into the current surface (window.c). */
void tbw_paint_one(tb_window *w);
/* Its controls only, with no clearing first: over a GPU painter's frame
 * (gpu.c, tbgpu_paint). */
void tbw_paint_controls(tb_window *w);
void tbgd_begin(struct ink_canvas *c, bool desktop_layer);
void tbgd_end(bool front);
/* A click in a window's surface (window.c): as tbw_key. */
/* `x`, `y`: the point, in points in the surface (a points window's
 * controls are found by it). */
int  tbw_click(tb_window *w, int row, int col, int x, int y, bool focus_only, tb_event *e);
/* The cell a point is in, counted from a control's origin (ox, oy): a
 * cell window's from its window's cell (`row`, `col`), a points
 * window's from the point (`x`, `y`, in points). */
void tbw_cell_from(const tb_control *c, int row, int col, int x, int y, int *r, int *k);
void tbw_cancel_click(void);
/* Drag and drop (window.c): a click's keys and point (before tbw_click),
 * the pointer moving and letting go while it's held (as tbw_key), and
 * the press, for tb_start_drag: its list and point in points. */
void tbw_press_at(int x, int y, int mods);
int  tbw_moved(int x, int y, tb_event *e);
int  tbw_let_go(tb_event *e);
/* Whether a button is held down with the pointer over it: it fires when
 * let go there, as on a Mac (Paul, 10 Dec 2026). */
bool tbw_button_held(const tb_control *c);
/* Where the pointer is (graphics.c, from WS_POINTER), in a window's own
 * points, and whether a button is under it. */
struct tbx_pointer { bool on, alert; tb_window *window; int x, y; };
extern struct tbx_pointer tbx_pointer;
bool tbw_button_hover(const tb_control *c);
/* Text selection held past an area's edge (window.c): ms until it
 * scrolls on, and scrolling on when that's due (true if it did). */
u64  tbw_scroll_wait(void);
bool tbw_scroll_tick(void);
bool tbw_press(tb_control **list, int *x, int *y);
/* A drag over a window (window.c): as tbw_key; and its end there. */
int  tbw_drag_over(tb_window *w, int row, int col, int x, int y, int mods, tb_event *e);
void tbw_drag_left(void);
int  tbw_drop(tb_window *w, int row, int col, int x, int y, int mods, int how, tb_event *e);
void tbw_drag_done(int how, tb_event *e);
/* Graphics (graphics.c): starting a drag, answering, and its files. */
bool tbg_start_drag(tb_control *list, int x, int y, int count, const char *const *paths,
                    const u8 (*ids)[16]);
void tbg_drag_answer(tb_window *w, int how);
int  tbg_drop_count(void);
const char *tbg_drop_file(int i, u8 id[16]);
/* A click while a drop-down's menu is open (controls.c): 0 if none is. */
int  tbc_dropdown_click(tb_window *w, int row, int col, int x, int y, tb_event *e);
/* Brings a window to the front without telling the window server (it
 * told us). */
void tbw_to_front(tb_window *w);
tb_window *tbw_back(void);          /* all windows, back to front (then ->next) */
/* The alert, if one is up (alert.c): its size, and a click on it. */
bool tba_up(void);
void tba_size(int *rows, int *columns);
int  tba_click(int row, int col);   /* the button clicked, or -1 */

#endif
