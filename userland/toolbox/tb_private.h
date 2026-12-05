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

/* ---- The screen grid ---- */

void tbx_size(int *rows, int *columns);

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
       TBC_BUTTON, TBC_CHECK, TBC_RADIO, TBC_POPUP };

struct list_row {
    char *text;                     /* cells, separated by | */
    u8 colour[8];
};

struct tb_control {
    int kind;
    tb_window *window;
    tb_control *next;               /* the window's controls, in order made */
    int row, column, rows, columns;
    bool hidden;
    bool disabled;                  /* greyed out (tb_enable) */
    int value;
    int flags;                      /* TB_BUTTON_DEFAULT, TB_RADIO_DOWN */
    int colour;
    char *text;                     /* label text; tab names "a|b|c" */
    /* lists */
    char *headings;
    int widths[8], ncolumns;
    struct list_row *items;
    int count, room, top;
    /* text areas (textedit.c) */
    tb_text *te;
    /* pop-ups: where it was last painted, so its menu opens under it */
    int at_row, at_column;
    bool fit;                       /* made with 0 columns: fits its names */
};

struct tb_window {
    char *title, *info, *keys;
    int rows, columns, flags;
    bool shown;
    tb_control *controls, *focus;
    tb_window *next;                /* all windows, back to front */
    tb_window *made_next;           /* all windows, in the order made */
    tb_menu **menus;                /* the menu bar */
    int nmenus;
    bool dialog;                    /* made by tb_new_dialog */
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
tb_control *tbw_focus(tb_window *w); /* the control that gets keys, or NULL */
tb_control *tbw_default_button(tb_window *w);  /* the one Return presses, or NULL */
int  tbc_button_width(tb_control *c);
int  tbc_button_number(tb_control *c);          /* from 0, in the order made */
bool tbc_field(tb_control *c);                  /* a one-line text field? */
/* Pop-ups (controls.c): keys while one is open come here first; its menu
 * is painted over everything but menus and alerts. */
int  tbc_popup_key(int key, tb_event *e);       /* as tbw_key; 0 if none is open */
int  tbc_popup_open(tb_control *c, tb_event *e);/* a key on a closed one that opens it */
void tbc_paint_popup_menu(void);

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
tb_control *tbt_control(tb_text *t);
void tbt_paint(tb_text *t, int row, int column, int rows, int columns);

void tbw_paint(void);               /* windows, then any alert, into the grid */
int  tbw_key(int key, tb_event *e); /* 0 not used, 1 used, 2 used and *e filled */
void tbw_content_origin(tb_window *w, int *row, int *column, int *rows, int *columns);
void tbc_paint(tb_control *c, int row, int column, int rows, int columns);
bool tbc_takes_keys(tb_control *c);
void tba_paint(void);               /* the alert, if one is up */
void tbx_paint_and_send(void);
void tbe_redraw(void);              /* Ctrl-L: send everything, note a resize */
/* Disposing (window.c, menu.c): queued events naming any of these go. */
void tbe_forget(tb_window *w, tb_control *c, tb_text *t, tb_menu *m);
void tbm_forget_window(tb_window *w); /* closes a menu open on its bar */
void tbc_free(tb_control *c);         /* a control and all it owns */
void tbt_free(tb_text *t);            /* a text area's buffer and undo */
/* Alerts and dialogs: around their key loop, so a polite quit waits
 * while they're up and is handed out afterwards (event.c). */
void tbe_modal_start(void);
void tbe_modal_end(void);
int  tbe_modal_key(u64 wait);         /* 0 = none; < 0 = being stopped */
char *tbx_strdup(const char *s);
void tbx_box(int row, int column, int rows, int columns, int colour);   /* a frame */

/* ---- The back end (text now; graphics in Phase 4) ---- */
bool tbx_screen_start(bool popup);
void tbx_screen_end(void);
void tbx_flush(void);             /* send the cells that changed */
bool tbx_screen_redraw(void);     /* clear and send everything; true if the size changed */
extern u32 tbx_bytes_sent;        /* by the last flush, for testing */

#endif
