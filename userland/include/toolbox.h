/* The GS/OS 64 Toolbox: windows, menus, controls and dialogs.
 *
 * A program is written once against the Toolbox. Run from a shell it
 * appears in text; run on the desktop (Phase 4) it will appear as real
 * windows. The name and the split into managers come from the Apple
 * IIgs Toolbox. See docs/toolbox-spec.md for the whole design.
 *
 * Built so far: the Event Manager and the text screen it draws through
 * (step 1), windows (step 2), menus (step 3), and what the task menu
 * needs (step 5, brought forward): floating windows, tabs, lists, bars,
 * labels and alerts. Then TextEdit (step 6), and buttons, check boxes,
 * radio buttons, text fields and dialogs (step 4).
 *
 *     #include "toolbox.h"
 *     int main(void)
 *     {
 *         if (!tb_start())
 *             return 1;
 *         tb_event e;
 *         while (tb_next_event(&e, TB_FOREVER)) {
 *             if (e.kind == TB_EVENT_KEY && e.key == 'q')
 *                 tb_quit();
 *         }
 *         tb_end();
 *         return 0;
 *     }
 *
 * Positions and sizes are in text cells: rows and columns, counted from
 * 0 at the top left. The graphics version turns them into pixels. */
#ifndef TOOLBOX_H
#define TOOLBOX_H

#include "gs.h"

/* ---- Starting and ending ----
 *
 * tb_start takes over the screen. Only one Toolbox program can run in
 * each shell: if another already has the screen, tb_start says so
 * (open another shell with Ctrl-E) and returns false.
 * tb_end gives the screen back; the shell's screen reappears. */
bool tb_start(void);
void tb_end(void);

/* For system pop-ups such as the task menu: takes the screen over
 * whatever is showing, in any shell, until tb_end. Use floating windows.
 * Returns false if another pop-up has the screen. */
bool tb_start_popup(void);

/* ---- Colours ----
 * The six rainbow colours, greys, black and white. The graphics version
 * uses the exact palette; text uses the nearest the terminal has. */
enum {
    TB_DEFAULT = 0,                 /* the screen's own colour */
    TB_BLACK, TB_DARK_GREY, TB_GREY, TB_LIGHT_GREY, TB_WHITE,
    TB_GREEN, TB_YELLOW, TB_ORANGE, TB_RED, TB_PURPLE, TB_BLUE,
    TB_DARKER_GREY,                 /* behind fields and greyed-out controls */
    TB_DIM_GREY,                    /* the words of greyed-out controls */
    TB_COLOURS
};

/* Text styles, added together. In text, bold shows as bright. */
#define TB_BOLD        1
#define TB_UNDERLINE   2
#define TB_REVERSE     4

/* ---- Event Manager ---- */

#define TB_FOREVER     GS_FOREVER

typedef struct tb_window  tb_window;
typedef struct tb_menu    tb_menu;
typedef struct tb_control tb_control;
typedef struct tb_text    tb_text;

enum {
    TB_EVENT_NONE,      /* the time given to tb_next_event ran out */
    TB_EVENT_KEY,       /* a key nothing else used: see `key` */
    TB_EVENT_MENU,      /* a menu item was chosen: `menu`, `item`, `window` */
    TB_EVENT_CONTROL,   /* a control changed or was pressed: `control` (step 4) */
    TB_EVENT_TEXT,      /* the text in a text area changed: `text` */
    TB_EVENT_CLOSE,     /* the user asked to close `window` */
    TB_EVENT_RESIZE,    /* text: the screen changed size; desktop: `window` was
                           resized. `rows`, `columns`: the new size (on the
                           desktop, of the window's content; 0 for a points
                           window: see tb_content_size_at) */
    TB_EVENT_QUIT,      /* the system asks the program to end: see tb_cancel_quit */
    TB_EVENT_TIMER,     /* a timer went off: `timer` */
    TB_EVENT_MOUSE,     /* graphics only, in a window with a painter: the button
                           pressed where no control is (`how` TB_MOUSE_DOWN), the
                           pointer moved while it's held (TB_MOUSE_MOVED), or let
                           go (TB_MOUSE_UP); `x`, `y` say where (see below);
                           on TB_MOUSE_DOWN `key` has the GS_MOD_ keys held
                           (keyboard.h: Shift is 1) */
    TB_EVENT_FRONT,     /* the user brought `window` to the front (the Window
                           menu); not sent for the program's own tb_show_window */
    TB_EVENT_SELECT,    /* a list's highlight moved: `control`, `item` = the row
                           (Return on the row still gives TB_EVENT_CONTROL) */
    TB_EVENT_COLUMN,    /* a list heading was clicked: `control`, `item` = the column */
    /* Drag and drop (desktop only; see "Drag and drop" below): */
    TB_EVENT_DRAG_START,/* the picked rows of `control` are being dragged: call
                           tb_start_drag now, or do nothing to say no */
    TB_EVENT_DRAG_OVER, /* a drag is over `window`: `control` and `item` the list
                           and row under the pointer (NULL, -1: none); `flip` the
                           system key held. Answer with tb_drag_answer */
    TB_EVENT_DROP,      /* it was dropped there: as DRAG_OVER, `how` TB_DRAG_MOVE,
                           _COPY or _OPEN (the answer given); tb_drag_file gives the files */
    TB_EVENT_CONTEXT,      /* secondary click, control and item under pointer */
    TB_EVENT_CONTEXT_CHOICE, /* item indexes the names passed to tb_context_menu */
    TB_EVENT_RENAME,       /* tb_list_rename ended: control the list, item the row,
                              how 1 if the name was kept (Return, a click away), 0 (Esc) */
    TB_EVENT_DRAG_DONE, /* a drag this program started, from `control`, has ended:
                           `how` TB_DRAG_NO (nobody took it), _MOVE, _COPY or _OPEN */
    TB_EVENT_OPEN,      /* desktop: `open` (or a drop on the app in Scout) gave this
                           running copy a file: `path`, where it is now. It may not
                           exist yet (open gsedit new.txt). Files given at the
                           first launch still come in argv (step 5, bit 5) */
    TB_EVENT_TYPED,     /* a key in a TB_WINDOW_TERMINAL window: `bytes` and
                           `count`, as a terminal sends it (Ctrl-C is 3, Up is
                           ESC [ A); `window` the window */
    TB_EVENT_OPTION,    /* desktop: `open` gave this running copy an option, a
                           word starting with '-', as it'd come in argv: `path`
                           (good until the next event). Before any files given
                           with it (desktop-spec, question 116) */
    TB_EVENT_FRAME,     /* desktop, after tb_want_frames: `window` can take its
                           next frame now (see "Games: frames" below) */
    TB_EVENT_PLACED,    /* tb_list_free_places: the picked tiles of `control`
                           were dragged to new places (tb_list_place_of says
                           where), `x`, `y` how far, in points */
    TB_EVENT_INFO,      /* desktop: a part of `window`'s info bar was clicked: `item`
                           (see tb_set_info) */
    TB_EVENT_MARGIN,    /* a text area's line numbers were clicked: `control`, `text`,
                           `item` = the line, from 1 (an editor's stop points) */
};

typedef struct tb_event {
    int kind;
    int key;            /* TB_EVENT_KEY: a GS_KEY_ value, with any
                           GS_KEY_SHIFT / CTRL / ALT bits (see gs.h) */
    int timer;          /* TB_EVENT_TIMER: the timer's number */
    int rows, columns;  /* TB_EVENT_RESIZE: the new size */
    tb_window *window;
    tb_menu *menu;
    int item;
    tb_control *control;
    tb_text *text;      /* TB_EVENT_TEXT: the text area */
    int how;            /* TB_EVENT_DROP, _DRAG_DONE: TB_DRAG_; TB_EVENT_MOUSE: TB_MOUSE_;
                           TB_EVENT_QUIT: TB_QUIT_SYSTEM or TB_QUIT_PERSON */
    bool flip;          /* TB_EVENT_DRAG_OVER, _DROP: the system key (or Ctrl-Alt)
                           is held, which flips move and copy */
    int x, y;           /* TB_EVENT_MOUSE, _CONTEXT, _DROP: the pointer, in points
                           from the top left of the window's surface (where a
                           painter's canvas starts) */
    const char *path;   /* TB_EVENT_OPEN: the file; TB_EVENT_OPTION: the word
                           (good until the next event) */
    const char *bytes;  /* TB_EVENT_TYPED */
    int count;
    int wheel_x, wheel_y; /* TB_EVENT_MOUSE, TB_MOUSE_WHEEL */
} tb_event;

/* TB_EVENT_MOUSE's `how`. The window server only tells of the pointer
 * moving while the button is held, so there's no hovering. */
#define TB_MOUSE_DOWN   1
#define TB_MOUSE_MOVED  2
#define TB_MOUSE_UP     3
#define TB_MOUSE_WHEEL  4   /* the wheel turned over the window's own drawing
                               (not over a list or text, which scroll):
                               `x`, `y` where; `wheel_x`, `wheel_y` its clicks
                               across and down (right and down +) */

/* Waits up to `timeout_ms` (or TB_FOREVER) for the next event. Redraws
 * are dealt with inside and never reach the program: Ctrl-L, and coming
 * back to the front after a shell switch. Returns false when the
 * program should end (after tb_quit). If the time runs out, the event
 * is TB_EVENT_NONE. */
bool tb_next_event(tb_event *e, u64 timeout_ms);

/* Makes the next tb_next_event return false. */
void tb_quit(void);

/* Polite quit. At logout, shutdown or restart the system asks Toolbox
 * programs to quit, and the program gets TB_EVENT_QUIT. It can ask the
 * user first (tb_alert: "Save changes?"), taking as long as needed while
 * an alert or dialog is up. Then:
 *   - to quit, do nothing more (or tb_quit): the next tb_next_event
 *     returns false, so the loop ends;
 *   - to say no, call tb_cancel_quit: the logout or shutdown is called
 *     off and the program carries on.
 * A program that goes quiet for 5 seconds without an alert or dialog up
 * is stopped. Ctrl-T's Stop doesn't ask: it always stops at once.
 *
 * Quit is the Toolbox's, the same in every program (Paul's choice,
 * 9 Dec 2026): the last item of the first menu on a window's bar, after
 * a line, with Q (Ctrl-Q in text, the system key and Q on the desktop).
 * A window with no menus gets a File menu holding only Quit. Choosing it
 * gives TB_EVENT_QUIT with `how` TB_QUIT_PERSON, handled as the system's
 * request is ("Save changes?", and tb_cancel_quit to stay), except that
 * the program's windows aren't kept to reopen at the next login. So a
 * program never adds a Quit of its own: Q is the Toolbox's, and an item
 * given it gets no shortcut (tb_end warns). */
#define TB_QUIT_SYSTEM 0        /* logout, shutdown or restart */
#define TB_QUIT_PERSON 1        /* the person chose Quit */
void tb_cancel_quit(void);
/* A program the person mustn't quit (Scout, when it's the desktop) says
 * so: no Quit item, and Q does nothing. Logout still asks it as usual. */
void tb_allow_quit(bool allow);

/* The file (or folder) a window shows, or NULL for none (Untitled). A
 * window that shows neither may give a word starting with -- that the
 * program understands as an argument (Scout's Apps view: --apps).
 * Say it when a window opens a file and when Save As gives it a new one.
 * The Toolbox keeps every desktop program's windows in the person's
 * Home/Settings/Reopen.ini as they change, so after a logout, restart,
 * shutdown or crash the program is opened again at the next login, given
 * these files as its arguments. Quitting takes it out of the list.
 *
 * The Toolbox also claims the file for the window (not folders or --
 * words), so no other program can change it while it's shown; the claim
 * goes when the window is disposed or given another file. Say the file
 * before reading it, so nobody can save over it in between. A file that
 * doesn't exist yet is claimed when it's given again after the first save.
 * Returns GS_ERR_BUSY if another program has the file: the window is read
 * only (Save greyed, Save As works; the Toolbox tells the person, once,
 * when the window is first shown), and stays so until it's given another
 * file. Otherwise GS_OK. */
int  tb_window_file(tb_window *w, const char *path);
bool tb_window_read_only(tb_window *w);   /* tb_window_file said GS_ERR_BUSY */
/* A program stopped from outside (the Task Manager's Stop) can't take
 * itself out of Reopen.ini, so the one that stopped it does, by task id. */
void tb_reopen_forget(int task);

/* Timers: TB_EVENT_TIMER after `ms`, once or repeating. Returns the
 * timer's number (1 or more), or 0 if there are too many. */
int  tb_set_timer(u64 ms, bool repeat);
void tb_stop_timer(int timer);

/* The screen's size in text cells. */
void tb_screen_size(int *rows, int *columns);
/* Dots for one point in the window: its screen's scale times Text Size,
 * as its painters' canvases have (ink_dots). 1 in text. So a picture
 * can be drawn ahead of time at the size it will be shown. */
float tb_window_dots(const tb_window *w);

/* ---- Window Manager ----
 *
 * In text, the front window fills the screen, and a floating window is
 * a centred box. For a floating window, rows and columns are the size
 * of its content; a full-screen window takes what the screen has
 * (tb_content_size says how much). Esc asks to close a floating window
 * that has TB_WINDOW_CLOSE: the program gets TB_EVENT_CLOSE.
 *
 * On the desktop every ordinary window can be resized with its grip, a
 * whole cell at a time, and the program gets TB_EVENT_RESIZE; controls
 * made with 0 rows or columns stretch to fill. It can't be made so small
 * that a control no longer fits (stretching ones keep about 4 rows by 10
 * columns), unless tb_set_size_limits says otherwise. TB_WINDOW_FIXED_SIZE
 * keeps a window the size it was made; floating windows and dialogs
 * always keep theirs. In text, the front window fills the screen as
 * before. */

#define TB_WINDOW_CLOSE      1
#define TB_WINDOW_FIXED_SIZE 2
#define TB_WINDOW_FLOATING   8
#define TB_WINDOW_AUTO_HIDE 16
/* A terminal (GS/Term): keys come as TB_EVENT_TYPED, the bytes a terminal
 * sends. Every Ctrl key is the program's, as on the serial line, Ctrl-Space
 * too; only the system key (Ctrl-Option on a Mac) works shortcuts and
 * menus (desktop-spec, "Stage 8", question 105). The pointer is an I-beam
 * over all of it, and presses there come as TB_EVENT_MOUSE, so the
 * program can let text be picked. Desktop only. */
#define TB_WINDOW_TERMINAL  64
/* Starts full-screen (desktop-spec, "Stage 8", questions 108 to 112):
 * the whole screen, menu bar and all, with no frame. Only a window that
 * resizes can be full-screen. Desktop only. */
#define TB_WINDOW_FULL_SCREEN 128
/* Mostly still (Scout's folders): lets its spare picture go a second
 * after it last drew, not five (windowserver.h, "Spare pictures"). */
#define TB_WINDOW_STILL     256

tb_window *tb_new_window(const char *title, int rows, int columns, int flags);
/* A fixed, frameless layer under ordinary windows. One per desktop session.
 * Its controls use the usual Toolbox layout and events. Text returns NULL. */
tb_window *tb_new_desktop(void);
/* Paint a desktop window's picture with Ink. Request another frame after
 * changing its contents. The canvas is valid only during the callback. */
struct ink_canvas;
void tb_set_painter(tb_window *w, void (*paint)(struct ink_canvas *));
/* A window's own drawing under its controls: panels, headings, tiles.
 * Called each time the window is drawn whole (tb_redraw_window). */
void tb_set_back_painter(tb_window *w, void (*paint)(tb_window *, struct ink_canvas *));
/* A title bar 28 points high and `width` wide at (x, y), drawn as the
 * window server draws one, with the person's title bar theme: for a
 * picture of a window inside another (Tinker Workshop's Live pane). */
void tb_draw_title_bar(struct ink_canvas *c, float x, float y, float width, const char *title, bool resizable);
void tb_redraw_window(tb_window *w);
/* For a painter that draws every dot of its window itself (no controls):
 * only this part (in the canvas's dots) has changed, so only it is drawn
 * and shown. In the painter, tb_painting_part says which part of the
 * canvas to draw now: the parts changed since this picture was last
 * shown, or the whole canvas, and returns the window being painted (so
 * one painter can serve several windows). */
void tb_redraw_part(tb_window *w, int x, int y, int width, int height);
/* A painter's own text (an address bar it draws, say): where it is, so the
 * pointer is an I-beam over it, as over the Toolbox's text. `spots` holds
 * x, y, width, height for each, in points of the window's surface (as
 * TB_EVENT_MOUSE's x, y); up to 8, count 0 for none. Each call replaces
 * the last. Desktop only. */
void tb_set_text_spots(tb_window *w, const int (*spots)[4], int count);
tb_window *tb_painting_part(int *x, int *y, int *width, int *height);

/* ---- The text cursor (toolbox-spec, "The text cursor") ----
 *
 * GS/OS's one text cursor, for a program that draws its own text: the
 * Apple IIe's checkerboard, U+F814, in the text's font and size (Ada.64's
 * if the font hasn't one). Lit while typing, then blinking, as the
 * person's "cursor blink" setting says; every cursor everywhere blinks
 * together. The Toolbox's own text areas and fields draw it themselves.
 *
 * The program says where: x is where the next letter would start, y the
 * text's baseline, as for ink_text. Draw it only where the keys go.
 * tb_draw_cursor draws it if it's lit now and gives back its width, lit
 * or not. Called from a painter, the Toolbox draws that window again as
 * it blinks: no timer needed. In text it draws nothing (the terminal
 * shows its own).
 *
 * A program that draws a cursor of its own can keep it in step: call
 * tb_cursor_typed when text is typed or arrives, and draw it while
 * tb_cursor_lit; tb_cursor_wait says when that next changes. */
struct ink_font;
float tb_draw_cursor(struct ink_canvas *c, float x, float y, struct ink_font *font, float size, u32 colour);
float tb_cursor_width(struct ink_font *font, float size);
void  tb_cursor_typed(void);
bool  tb_cursor_lit(void);
u64   tb_cursor_wait(void);          /* milliseconds; TB_FOREVER if it never blinks */

/* ---- Games: drawing with the GPU (docs/gpu-spec.md, step 4) ----
 *
 * A game window can be drawn by the GPU, through Foundry (foundry.h).
 * The Toolbox runs each frame: it starts it on the window's own picture
 * (lent to the window server, so nothing is copied), calls the GPU
 * painter, then sends the frame and shows it. It still needs its Ink
 * painter (tb_set_painter): that one draws whenever the GPU can't (no
 * GPU, or the window server drawing with the CPU), so draw the same
 * picture in both.
 *
 * Layers are window-sized pictures the game draws into with Ink, which
 * the GPU stacks. Each is split into 64-dot tiles, and only tiles that
 * were drawn into are sent to the GPU (a redrawn layer also skips the
 * ones that came out the same), so a layer costs only what moves. How to
 * choose what goes where: docs/gpu-spec.md, "Games on the GPU". Kinds:
 *   - kept (TB_LAYER_KEPT): keeps its dots from frame to frame. Draw
 *     only what changed, and say where with tb_layer_changed. For a
 *     background that rarely changes.
 *   - redrawn (the usual): cleared wherever it was drawn the frame
 *     before, so draw all of it each frame, saying where with
 *     tb_layer_changed. For moving parts and panels.
 * TB_LAYER_SOLID: no see-through dots (a bottom layer: quicker).
 *
 *     static tb_layer *ground, *top;
 *     static void paint_gpu(const struct tb_gpu_frame *f)
 *     {
 *         if (f->fresh || ground_moved) { draw the ground into
 *             tb_layer_canvas(ground); tb_layer_changed(ground, ...); }
 *         tb_draw_layer(ground, 1.0f);
 *         foundry_draw_kept(&sprite, &where, 1.0f);     sprites, straight from the GPU
 *         draw the panels into tb_layer_canvas(top); tb_layer_changed(top, ...);
 *         tb_draw_layer(top, 1.0f);
 *     }
 *     ground = tb_new_layer(window, TB_LAYER_KEPT | TB_LAYER_SOLID);
 *     top = tb_new_layer(window, 0);
 *     tb_set_gpu_painter(window, paint_gpu);            false: no GPU, Ink only
 *
 * In the painter, Foundry draws into the window's picture: foundry_fill,
 * foundry_picture, foundry_draw_kept, foundry_clip. Kept pictures are
 * premultiplied: call foundry_premultiplied(true) first. Ask for frames
 * with tb_redraw_window, as with Ink. Everything is in dots.
 *
 * Ink on the GPU (step 7). The frame's `ink` is an Ink canvas the size
 * of the window that draws with the GPU, straight into the frame: any
 * ink_ call (shapes, lines, words, SVG pictures, gradients), in the
 * order called, in among Foundry's drawing and 3D, and cut by
 * foundry_clip. The picture comes out as Ink draws it in memory. Shapes
 * drawn again the same way each frame (panels, words that didn't
 * change) are kept on the GPU, so they cost only a draw; so no layers
 * are needed for them:
 *
 *     static void paint_gpu(const struct tb_gpu_frame *f)
 *     {
 *         draw the ground (a kept layer or kept pictures)
 *         foundry_draw_kept(&sprite, &where, 1.0f);
 *         ink_round_rect(f->ink, ...);  ink_text(f->ink, ...);   the panels
 *     }
 *
 * Positions on it are in points, as on any canvas (ink_dots(f->ink) dots
 * each: f->scale times Text Size).
 * It has no dots to read: ink_dim does nothing on it. */
typedef struct tb_layer tb_layer;
struct tb_gpu_frame {
    u32  width, height;                /* the window's inside, in dots */
    u32  scale;                        /* dots per point */
    bool fresh;                        /* the layers are new (first frame, or a new size):
                                          draw everything again */
    struct ink_canvas *ink;            /* Ink, drawn by the GPU into this frame (step 7), its
                                          points the window's own (Text Size, as tb_set_painter's) */
    tb_window *window;                 /* the window being painted */
};
#define TB_LAYER_KEPT  1
#define TB_LAYER_SOLID 2
/* A scrolling layer: a view onto a picture much bigger than the window
 * (a map), in that picture's own dots ("world" dots). Each frame, say
 * where the view is on the window and which world dot is at its top
 * left; then draw the parts tb_layer_part hands out (only the strips
 * that came into view, and what tb_layer_changed marked; everything
 * the first time and at a new view size), then tb_draw_layer:
 *
 *     tb_scroll_layer(ground, &view, cam_x, cam_y);
 *     if (zoomed) tb_layer_changed(ground, view.x, view.y, view.width, view.height);
 *     struct tb_layer_part p;
 *     while (tb_layer_part(ground, &p))
 *         draw world dots p.x to p.x + p.width (and y) into p.canvas, at its 0, 0
 *     tb_draw_layer(ground, 1.0f);
 *
 * Each part is handed out clear. tb_scroll_layer gives false if the
 * layer has no dots (no memory, or no GPU): then nothing is handed out.
 * tb_layer_changed takes window dots, as for other layers. Use it with
 * TB_LAYER_SOLID for a ground; tb_layer_canvas gives NULL. */
#define TB_LAYER_SCROLL 4
struct tb_layer_part {
    i32 x, y;                          /* its top left, in world dots */
    u32 width, height;
    struct ink_canvas *canvas;         /* its dots; (0, 0) is world dot (x, y). Until the next part */
};
bool tb_scroll_layer(tb_layer *l, const struct gs_rect *view, i32 x, i32 y);
bool tb_layer_part(tb_layer *l, struct tb_layer_part *p);
bool tb_set_gpu_painter(tb_window *w, void (*paint)(const struct tb_gpu_frame *f));
bool tb_window_on_gpu(const tb_window *w);       /* is its next frame drawn by the GPU? */

/* ---- Games: frames ----
 *
 * A game draws each frame as soon as the screen can take it, not on a
 * timer. After tb_want_frames(window, true), TB_EVENT_FRAME comes for the
 * window whenever one of its two pictures is free: the window server
 * hands one back once the screen has been drawn with the other, so frames
 * come as fast as the screen shows them, and none is drawn for nothing.
 * Answer each with tb_redraw_window. If a frame isn't answered (paused,
 * in the background), they come 10 times a second until one is.
 *
 * Keep the game's clock apart from frames: move it on by the real time
 * since the last frame (gs_uptime), so the game runs at the same speed
 * however many frames a second there are.
 *
 *     tb_want_frames(window, true);      false: no desktop, use a timer
 *     while (tb_next_event(&e, TB_FOREVER)) {
 *         if (e.kind == TB_EVENT_FRAME && e.window == window) {
 *             u64 now = gs_uptime();
 *             move the game on by now - last; last = now;
 *             tb_redraw_window(window);
 *         }
 *         ...
 *     }
 *
 * Works the same with or without a GPU painter. */
bool tb_want_frames(tb_window *w, bool on);
tb_layer *tb_new_layer(tb_window *w, int flags);
void tb_dispose_layer(tb_layer *l);
/* The layer's dots to draw into with Ink: only in the GPU painter (a
 * layer made during a frame gets them then). NULL if it has none. */
struct ink_canvas *tb_layer_canvas(tb_layer *l);
void tb_layer_changed(tb_layer *l, i32 x, i32 y, i32 width, i32 height);   /* dots */
/* Send what changed, then stack the layer over the frame so far. */
void tb_draw_layer(tb_layer *l, float opacity);
bool tb_window_background(const tb_window *w);
/* Is this key held down now? `usb` is the key's USB number (GS_USB_... in
 * keyboard.h; letters are 0x04 for A to 0x1d for Z), so it's the same key
 * whatever the keyboard layout. For games. The front window's keys only;
 * all are let go when it goes to the back. Always false in text. */
bool tb_key_held(int usb);
void tb_set_title(tb_window *w, const char *title);
void tb_set_info(tb_window *w, const char *text);      /* the info bar under the title */
/* On the desktop, an info bar split by TB_INFO_PART shows its parts as a
 * path ("Main Drive ▸ Users"), each one clickable: TB_EVENT_INFO. A tab
 * puts what follows on the right, as always. */
#define TB_INFO_PART "\x1f"
void tb_set_key_bar(tb_window *w, const char *keys);   /* "^S Save  ^O Open  ^Q Quit" */
void tb_show_window(tb_window *w);                     /* show it, at the front */
void tb_close_window(tb_window *w);                     /* hide it; it can be shown again */
/* Disposing gives the memory back, as the IIgs Toolbox's Dispose calls
 * did. A window or dialog goes with all its controls and text areas
 * (their text and undo too); its menus stay, since other windows may
 * share them. Pointers to anything disposed must not be used again.
 * Events still waiting that name it are dropped. */
void tb_dispose_window(tb_window *w);
void tb_content_size(tb_window *w, int *rows, int *columns);
/* The smallest and largest size of a window's content on the desktop, in
 * cells, replacing the one worked out from its controls. 0: the usual
 * (smallest: what its controls need; largest: the screen). Ignored in text. */
void tb_set_size_limits(tb_window *w, int min_rows, int min_columns, int max_rows, int max_columns);
/* Full-screen, or back where it was (as its blue box, the Window menu's
 * Full Screen and the system key and Return do); and whether it is. The
 * program gets TB_EVENT_RESIZE with its new size. */
void tb_set_full_screen(tb_window *w, bool on);
bool tb_window_full_screen(const tb_window *w);
/* Keep this window's place and size on the desktop under its own key (up
 * to 35 characters) rather than the program's name, so it reopens where
 * the last window with that key was left: each folder in Scout keeps its
 * own. Call it before the window is first drawn (straight after making
 * it). Ignored in text. */
void tb_keep_place_as(tb_window *w, const char *key);
tb_window *tb_front_window(void);                      /* the one keys go to, or NULL */

/* ---- Windows placed in points (desktop only; toolbox-spec, "Windows
 * placed in points", Paul's choices 9 Dec 2026) ----
 *
 * A window made with tb_new_window_at is placed in points, not cells:
 * its inside is `width` by `height` points, and its controls are made
 * with the _at calls, each with its own box (x, y from the inside's top
 * left, width, height). A points window takes only _at controls, and a
 * cell window only the others: the wrong kind gives NULL. The same
 * program can't run in text with one: in text tb_new_window_at gives
 * NULL (and the Note below, during a menu choice), and so does each _at
 * call given NULL. Flags as tb_new_window's.
 *
 * It keeps the size it was made, with no grip, until the program gives
 * it limits with tb_set_size_limits_at; then it resizes a point at a
 * time, and on TB_EVENT_RESIZE the program reads tb_content_size_at and
 * moves its controls with tb_move_at (a text area through tb_text_control).
 *
 * Every control has the same _at call as its cell one, with a box (x, y
 * from the inside's top left, width, height, in points) in place of its
 * row, column and size; the rest is as the cell call's. Inside its box a
 * control's lines and letters sit on the Toolbox's own cells (8 by 16
 * points), counted from the box's left: one line in the middle of the
 * box, or, for a list or text area, as many as fit, and a radio set's
 * choices one to a line with TB_RADIO_DOWN. A field's box takes its
 * ends. A list's column widths are in points too, each down to whole
 * cells. A click anywhere in the box is on it. */
tb_window *tb_new_window_at(const char *title, int width, int height, int flags);
tb_control *tb_new_label_at(tb_window *w, int x, int y, int width, int height, const char *text);
tb_control *tb_new_button_at(tb_window *w, int x, int y, int width, int height,
                             const char *name, int flags);
tb_control *tb_new_tabs_at(tb_window *w, int x, int y, int width, int height, const char *names);
tb_control *tb_new_bar_at(tb_window *w, int x, int y, int width, int height);
tb_control *tb_new_list_at(tb_window *w, int x, int y, int width, int height,
                           const char *headings, const int *widths);
tb_control *tb_new_check_at(tb_window *w, int x, int y, int width, int height, const char *name);
tb_control *tb_new_radio_at(tb_window *w, int x, int y, int width, int height,
                            const char *names, int flags);
tb_control *tb_new_field_at(tb_window *w, int x, int y, int width, int height, const char *text);
tb_control *tb_new_password_field_at(tb_window *w, int x, int y, int width, int height);
tb_control *tb_new_dropdown_at(tb_window *w, int x, int y, int width, int height, const char *names);
tb_control *tb_new_combo_at(tb_window *w, int x, int y, int width, int height, const char *names);
tb_control *tb_new_search_at(tb_window *w, int x, int y, int width, int height, tb_control *list);
tb_text *tb_new_text_at(tb_window *w, int x, int y, int width, int height, int flags);
void tb_move_at(tb_control *c, int x, int y, int width, int height);
void tb_content_size_at(tb_window *w, int *width, int *height);
/* Its smallest and largest inside, in points; a largest of 0 is the
 * screen. A smallest of 0 (as made) keeps it the size it is. */
void tb_set_size_limits_at(tb_window *w, int min_width, int min_height,
                           int max_width, int max_height);
/* Shows program `task`'s window inside w, at (x, y), width x height
 * points, with no frame; clicks and keys there go to it. Only for a
 * program w's own program started with gs_spawn_kept (Tinker Workshop's
 * Live pane; windowserver.h, ws_host). Call again when the place
 * changes; a width of 0 lets it go. False if w isn't open yet. */
bool tb_show_program_in(tb_window *w, int task, int x, int y, int width, int height, bool design);
/* Its window kept in the pane but not shown, till tb_show_program_in again. */
bool tb_hide_program_in(tb_window *w, int task);
/* design: the program is frozen; dragging a control moves it, its
 * corner resizes it, and each change is reported to the starter as a
 * line of output (Tab "workshop-moved" Tab, number, x, y, width, height). */

/* ---- Desktop-only calls in text ----
 * tb_set_painter, tb_set_size_limits, tb_set_full_screen,
 * tb_keep_place_as, tb_start_drag and the points calls above only work on the desktop. Made in text while the
 * program handles a menu choice, the Toolbox shows a Note, "This needs
 * the desktop.", and greys that item for the rest of the run; made at any
 * other time, they're quietly ignored (desktop-spec, "GUI-only features
 * in text"). Programs needn't check. */

/* ---- Menu Manager ----
 *
 * A full-screen window can have a menu bar. In text it sits under the
 * rainbow strip:
 *
 *     File  Edit  Search  Window
 *
 * Ctrl-Space opens it. Left and Right move between menus, Up and Down
 * between items, Return chooses, and Esc or Ctrl-Space closes. A menu's
 * first letter jumps to it. Choosing an item, or pressing its shortcut,
 * gives TB_EVENT_MENU with `menu`, `item` (the number tb_add_item gave)
 * and `window`. Disabled items can't be chosen; ticked ones show a tick.
 *
 * Shortcuts are a letter. In text they're Ctrl and the letter, shown as
 * ^S; on the desktop they'll use the system key. These are reserved in
 * text, so an item using one gets no shortcut there (it still will on
 * the desktop), and tb_end prints a warning about it:
 *   Ctrl-T, N, E   the system's (task menu, next shell, new shell)
 *   Ctrl-L         redraw
 *   Ctrl-H, I, J, M   a terminal sends these for Backspace, Tab, Return
 *
 * In text a Window menu is added at the end of the bar when a program
 * has more than one full-screen window shown: it lists them, ticks the
 * front one, and choosing one brings it forward. The program gets
 * TB_EVENT_FRONT (`window`), so it can update its menus for that window;
 * tb_front_window also says which is in front. */

#define TB_ITEM_DISABLED  1
#define TB_ITEM_TICKED    2

tb_menu *tb_new_menu(const char *title);
int  tb_add_item(tb_menu *m, const char *text, int shortcut, int flags);  /* returns the item number */
void tb_add_separator(tb_menu *m);
void tb_set_item(tb_menu *m, int item, int flags);      /* TB_ITEM_ flags, replacing the old ones */
int  tb_get_item(tb_menu *m, int item);                 /* its flags */
void tb_set_menu_bar(tb_window *w, tb_menu **menus, int count);
/* Frees a menu and its items, and takes it off every window's bar. */
void tb_dispose_menu(tb_menu *m);

/* ---- Control Manager ----
 *
 * Controls sit in a window's content, placed by row and column. A row
 * of TB_TITLE_BAR puts the control in the title bar, on the right
 * (the task menu's tabs sit there).
 *
 * Keys: Up, Down, Page Up, Page Down, Home and End move a list's
 * highlight (TB_EVENT_SELECT, `item` = the row), and Return picks the
 * row (TB_EVENT_CONTROL, `item` = the row). Left and Right change tabs (TB_EVENT_CONTROL, `item` = the new
 * tab). Tab moves between controls that take keys, and Shift-Tab goes
 * back; if there's only one, Tab changes tabs instead. In a text area
 * Tab types, so Shift-Tab moves on out of it. Keys no control uses come
 * as TB_EVENT_KEY.
 *
 * Buttons, check boxes and radio buttons (step 4):
 *
 *     [ Cancel ]  [< Find >]      the default button has < >
 *     [x] Match case              a check box
 *     (•) Down  ( ) Up            a radio set: one control, one choice on
 *
 * Space presses the button that has the focus, ticks or unticks a check
 * box, and moves a radio set on to its next choice; the arrows move a
 * radio set too. Return presses the button with the focus, or else the
 * default button. In a window each gives TB_EVENT_CONTROL (`control`;
 * for a radio set `item` is the new choice). In a dialog, buttons end
 * tb_run_dialog instead, and check boxes and radio sets just change.
 *
 * A text field is a one-line TextEdit area: [notes.txt____]. It has
 * selection, undo, cut, copy and paste; Return and Tab pass on to the
 * window. Tabbing into one selects what's in it. Each change gives
 * TB_EVENT_TEXT in a window. */

#define TB_TITLE_BAR  (-1)
#define TB_BUTTON_ROW (-2)     /* buttons: in a row along the bottom, right-aligned */

tb_control *tb_new_label(tb_window *w, int row, int column, int columns, const char *text);
tb_control *tb_new_tabs(tb_window *w, int row, int column, const char *names);   /* "Tasks|Shells" */
tb_control *tb_new_bar(tb_window *w, int row, int column, int columns);          /* value 0 to 100 */
/* A list. `headings` is "Task|State|CPU" (or NULL for none); `widths`
 * gives each column's width, ending with 0, and the last column takes
 * what's left. */
tb_control *tb_new_list(tb_window *w, int row, int column, int rows, int columns,
                        const char *headings, const int *widths);

/* A button. With TB_BUTTON_DEFAULT, Return presses it. At row
 * TB_BUTTON_ROW it goes in the row of buttons at the bottom of the
 * window (the column is then ignored). In a dialog with no default set,
 * the last button made is the default, as in alerts. */
#define TB_BUTTON_DEFAULT  1
/* An edge tab: a narrow handle on the window's left edge (made at column
 * -1 on the desktop: flush with the frame), as tall as tb_place_control
 * makes it, with an arrow: name "<" points in (open), anything else out.
 * Desktop only. A click gives TB_EVENT_CONTROL; it never takes the keys. */
#define TB_BUTTON_EDGE     2
tb_control *tb_new_button(tb_window *w, int row, int column, const char *name, int flags);
/* A button's look: plain (as made), go (green, for Run) or toolbar (flat
 * until the pointer's over it, greyed out by its words only). */
#define TB_BUTTON_STYLE_PLAIN 0
#define TB_BUTTON_STYLE_GO    1
#define TB_BUTTON_STYLE_TOOL  2
void tb_set_button_style(tb_control *c, int style);

/* A check box: value 0 or 1. */
tb_control *tb_new_check(tb_window *w, int row, int column, const char *name);

/* A radio set: "Spaces|Tabs". Its value is the choice that's on, from 0.
 * Across the row, or with TB_RADIO_DOWN one choice to a row. */
#define TB_RADIO_DOWN  1
tb_control *tb_new_radio(tb_window *w, int row, int column, const char *names, int flags);

/* A text field `columns` wide, brackets included, holding `text`. */
tb_control *tb_new_field(tb_window *w, int row, int column, int columns, const char *text);
/* The same for a password: what's typed shows as dots (TB_TEXT_HIDDEN).
 * Clear it with tb_set_text(c, "") once it's been read. */
tb_control *tb_new_password_field(tb_window *w, int row, int column, int columns);

/* A drop-down: a block showing the chosen name, like the IIgs drop-down menus
 * (Paul's choice, 5 Dec 2026). With the keys, Space, Return or Down opens
 * a small menu of the choices under it ("sam|bob"); Up and Down move,
 * typing a letter jumps to the next name starting with it, Return or
 * Space picks (TB_EVENT_CONTROL, `item` = the choice, if it changed), Esc
 * or Tab closes it with nothing changed. `columns` 0 fits the widest name. With no choices ("")
 * it shows "none" and doesn't open. tb_set_text changes the choices;
 * tb_get_value is the choice; tb_dropdown_name gives its name. */
tb_control *tb_new_dropdown(tb_window *w, int row, int column, int columns, const char *names);
void tb_context_menu(const tb_event *click, const char *names);
void tb_dropdown_name(tb_control *c, char *out, usize max);

/* The person's look, as Appearance chose it (Paul, 11 Dec 2026), for a
 * program that draws its own and wants to match: the chosen theme of a
 * kind, its name in System/Themes (Controls, Title Bars or Pointers), or
 * "None" for the built-in look; and whether Light or Dark is Light. Read
 * fresh each call, so it's right after Appearance saves. */
enum { TB_THEME_CONTROLS, TB_THEME_TITLE_BAR, TB_THEME_POINTERS };
void tb_theme_name(int kind, char *out, usize size);
bool tb_look_light(void);

/* A combo box (Paul, 10 Dec 2026): a text field with the drop-down mark
 * in its right end and a list of names ("Keycap|Keys|Phosphor"). Typing
 * opens the list narrowed to the names holding what's typed, case
 * ignored, those letters lit; Down or a click on the mark opens it with
 * every name (as narrowed). Up and Down move in it, Return or a click
 * picks a name, which becomes the field's words (TB_EVENT_CONTROL,
 * `item` = the name's place in the names); Esc or Tab shuts it. Anything
 * at all can still be typed: tb_get_text reads it, and each change gives
 * TB_EVENT_TEXT, as a field. tb_combo_names changes the names. */
tb_control *tb_new_combo(tb_window *w, int row, int column, int columns, const char *names);
void tb_combo_names(tb_control *c, const char *names);

/* A search box over a list (Paul, 10 Dec 2026): a text field with a
 * magnifying glass in its left end. As words are typed the list shows
 * only the rows holding them (in any column, case ignored), those letters
 * lit; a clear button in its right end, or Esc, empties it and every row
 * comes back. Up, Down, Page Up, Page Down and Return in the box work
 * the list, so a row can be found and opened without leaving the words.
 *
 * Row numbers don't change while it's narrowed: tb_get_value, events'
 * `item`, tb_list_picked and the tb_list_set_ calls all count every row,
 * shown or not, so a program needn't know. (Drag and drop's rows and
 * free places aren't counted this way yet: use it on plain lists.) Each
 * change of words gives TB_EVENT_TEXT. One search box to a list; NULL if
 * `list` isn't a list or already has one. */
tb_control *tb_new_search(tb_window *w, int row, int column, int columns, tb_control *list);

int  tb_get_value(tb_control *c);              /* list: the row; tabs: the tab; bar: percent;
                                                  check box: 0 or 1; radio set, drop-down: the choice */
void tb_set_value(tb_control *c, int value);
void tb_set_text(tb_control *c, const char *text);  /* labels, buttons, check boxes, text fields */
/* A text field's text (or a label's), as tb_text_get: copies up to
 * `max` bytes, adding a 0 if there's room, and returns the whole length. */
usize tb_get_text(tb_control *c, char *out, usize max);
/* Which control has the keys; tb_focus moves them (a text field's text
 * is then selected). */
void tb_focus(tb_control *c);
/* Greys a control out (false) or back (true). A greyed-out control is
 * drawn in dim grey, Tab skips it, and keys never reach it; if it had
 * the keys, the next control gets them. A greyed-out default button
 * means Return does nothing. Controls start enabled. */
void tb_enable(tb_control *c, bool enabled);
bool tb_is_enabled(tb_control *c);
/* Frees one control and what it holds (a list's rows, a field's text).
 * If it had the keys, the next control that takes keys gets them. */
void tb_dispose_control(tb_control *c);
tb_control *tb_get_focus(tb_window *w);
void tb_set_colour(tb_control *c, int colour);  /* a TB_ colour */
void tb_show_control(tb_control *c, bool show);
/* Moves a control and gives it a new size, in cells, as tb_new_ makes
 * them (0 rows or columns: stretch to the window's edge). A button keeps
 * its own width. For panels that come and go beside a list. */
void tb_place_control(tb_control *c, int row, int column, int rows, int columns);

/* List rows: the cells of one row as "shell|Waiting|0%". */
void tb_list_set_count(tb_control *list, int rows);
void tb_list_set_row(tb_control *list, int row, const char *cells);
void tb_list_set_colour(tb_control *list, int row, int column, int colour);

/* Clickable headings are opt-in. A click reports the zero-based column.
 * The program sorts its data and sets the indicator. Use column -1 to
 * clear it. */
void tb_list_clickable_headers(tb_control *list, bool on);
void tb_list_set_sort(tb_control *list, int column, bool descending);

/* Opt in to mouse activation by double-click. A single click selects;
 * two clicks on the same item within 500 ms give TB_EVENT_CONTROL.
 * Return still activates the selected item. This also applies in Icon view. */
void tb_list_double_click(tb_control *list, bool on);

/* Row icons, for lists that ask for them (Scout's List view). With
 * tb_list_icons on, the graphics version draws each row's icon at the
 * start of its first column, a row high and two cells wide, and moves
 * that column's text along to make room (its heading too). Text shows no
 * icons and its layout doesn't change. A row with no icon gets the
 * room, empty. The program keeps each picture (from ink_open_picture)
 * for as long as the list shows it: the list only points to it. */
struct ink_picture;
void tb_list_icons(tb_control *list, bool on);
void tb_list_link_badge(tb_control *list, int row, bool on);
/* Renames in place, as in the Mac's Finder: a text field over the row's
 * name (its first column), all of it selected. Return or a click away
 * ends it with TB_EVENT_RENAME, how 1; Esc with how 0. The words typed
 * are then read with tb_list_renamed. One at a time. */
bool  tb_list_rename(tb_control *list, int row);
usize tb_list_renamed(char *out, usize size);
bool  tb_list_renaming(void);
void tb_list_set_icon(tb_control *list, int row, const struct ink_picture *icon);

/* Show the same items as an icon grid on the desktop. Each tile uses the
 * row's picture and first column as its label. Selection, row numbers
 * and events carry across views. Text keeps the list layout. */
void tb_list_icon_grid(tb_control *list, bool on);

/* Icons where they're put (Paul's choice, 7 Dec 2026: as every desktop
 * does). An icon grid on the desktop whose tiles each have a place of
 * their own, in points from the list's top left, rather than following
 * on in order. Dragging the list's own picked tiles to an empty spot (or
 * onto one of them) moves them there and gives TB_EVENT_PLACED; the
 * program keeps the places if they're to last. tb_list_place puts a row
 * (a place outside the list is drawn just inside it); tb_list_place_under
 * puts it under a point in the window (TB_EVENT_DROP's or _CONTEXT's
 * `x`, `y`), its icon centred there; tb_list_place_of says where a row
 * is (false: no place given yet); tb_list_free_spot gives the first spot,
 * across then down, that no tile covers. A row with no place is given
 * the first free spot when the list is drawn. Text keeps the list. */
void tb_list_free_places(tb_control *list, bool on);
void tb_list_place(tb_control *list, int row, int x, int y);
void tb_list_place_under(tb_control *list, int row, int x, int y);
bool tb_list_place_of(tb_control *list, int row, int *x, int *y);
bool tb_list_free_spot(tb_control *list, int *x, int *y);
void tb_list_clear_places(tb_control *list);     /* every row back to none */

/* Picking several rows (Paul's choice, 6 Dec 2026: as on macOS, Linux
 * and Windows). With tb_list_pick_several on, on the desktop: a click
 * picks one row; Shift-click picks every row from the last one clicked
 * to this one; the system key (or Ctrl-Alt) and a click picks or unpicks
 * one row, keeping the rest. Each gives TB_EVENT_SELECT. tb_get_value is
 * the row last clicked or moved to; tb_set_value, and the arrows, pick
 * just that row. A click on a row already picked keeps the others picked
 * until the button's let go, so they can be dragged together. From the
 * keyboard, in text and on the desktop, Shift with Up, Down, Page Up,
 * Page Down, Home or End stretches the pick from where it started, as a
 * Shift-click does (Paul's choice, 7 Dec 2026). Fewer rows than before
 * (tb_list_set_count) picks just the value's row again.
 * tb_list_picked works on every list: without several, only the value's
 * row is picked. */
void tb_list_pick_several(tb_control *list, bool on);
bool tb_list_picked(tb_control *list, int row);
void tb_list_pick(tb_control *list, int row, bool on);   /* several only */
int  tb_list_picked_count(tb_control *list);

/* ---- Drag and drop ----
 *
 * Desktop only (desktop-spec, "Drag and drop"); nothing here happens in
 * text. A drag holds files: each a path and a file id.
 *
 * Starting: with tb_list_drags on, pressing on a picked row (or tile)
 * and moving 4 points before letting go gives TB_EVENT_DRAG_START, once
 * a press. The program then calls tb_start_drag with the picked rows'
 * files (tb_list_picked says which); the Toolbox draws them, faded, with
 * a count when there are several, and the window server carries them.
 * When it ends the program gets TB_EVENT_DRAG_DONE.
 *
 * Taking: any window may be dropped on. As a drag moves over it, the
 * program gets TB_EVENT_DRAG_OVER each time the row under the pointer
 * changes (or the system key goes down or up), and answers with
 * tb_drag_answer: no, move, copy or open, and the row to light (a folder
 * or app that would take it), or -1 to light none (the drop goes to the
 * window). The pointer shows a "no" sign or a + to match. Not answering
 * is no. Open is an app taking files to open them: nothing moves, so the
 * system key doesn't flip it and there's no + (Paul's answer, 6 Dec 2026).
 * Let go over a yes: TB_EVENT_DROP. The program that takes the files
 * moves, copies or opens them itself.
 *
 * tb_drag_count and tb_drag_file give the files: in TB_EVENT_DROP, the
 * ones dropped; in TB_EVENT_DRAG_OVER, the ones being dragged if this
 * program started the drag (0 if another did). Good until the next
 * tb_next_event. */
#define TB_DRAG_NO    0
#define TB_DRAG_MOVE  1
#define TB_DRAG_COPY  2
#define TB_DRAG_OPEN  3
void tb_list_drags(tb_control *list, bool on);
/* `ids`: `count` file ids of 16 bytes (gs_file_info.id), or NULL. False
 * if it can't start: not on the desktop, no press held, or no memory. */
bool tb_start_drag(tb_control *list, int count, const char *const *paths, const u8 (*ids)[16]);
void tb_drag_answer(int how, int row);
int  tb_drag_count(void);
const char *tb_drag_file(int i, u8 id[16]);   /* NULL past the end; `id` may be NULL */

/* ---- Dialog Manager ----
 *
 * An alert: a message and buttons, "Stop|Keep". Returns the number of the
 * button pressed, from 0, or -1 if Esc cancelled it. The last button is
 * the default: Return presses it (so put the safe choice last). Left,
 * Right and Tab move between buttons, and a button's first letter
 * presses it. Note is blue with an i, Caution yellow with !, Stop red
 * with x. In text it beeps. */

enum { TB_NOTE, TB_CAUTION, TB_STOP };
int tb_alert(int kind, const char *message, const char *buttons);

/* Get Info and About <App Name> (names-spec, "About the app"): `details`
 * (or NULL), then for an app package (or NULL) its description, copyright
 * and a drop-down of its licences with Read Licence. */
int tb_app_info(const char *title, const char *details, const char *app);
/* Get Info on an item: its details (name, type, size, dates, owner,
 * access...) and, for an app, all of the above. Get Info and About <App
 * Name> both use it. */
int tb_get_info(const char *title, const char *path);

/* A dialog: a centred box, like a floating window, with controls added
 * by the program. `rows` and `columns` are the size of its content; a
 * row of buttons at TB_BUTTON_ROW goes below that.
 *
 *     tb_window *d = tb_new_dialog("Find", 3, 40);
 *     tb_control *what = tb_new_field(d, 0, 0, 40, "");
 *     tb_control *cs = tb_new_check(d, 2, 0, "Match case");
 *     tb_new_button(d, TB_BUTTON_ROW, 0, "Cancel", 0);
 *     tb_new_button(d, TB_BUTTON_ROW, 0, "Find", TB_BUTTON_DEFAULT);
 *     if (tb_run_dialog(d) == 1) { ... tb_get_text(what, ...) ... }
 *
 * tb_run_dialog shows it and handles keys until a button is pressed. It
 * returns that button's number, from 0 in the order the buttons were
 * made, or -1 if Esc cancelled it. The dialog is then hidden but keeps
 * its values, so it can be run again (Find Next, say). Timers wait
 * while it's up. There's no call to free a dialog yet: make each one
 * once and reuse it. */
tb_window *tb_new_dialog(const char *title, int rows, int columns);
int tb_run_dialog(tb_window *d);

/* ---- Standard File ----
 *
 * The Open and Save dialogs, the same in every program. Like macOS:
 * places down the left (Home, Documents, Desktop, Apps, the disk), the
 * folder's contents on the right, folders first. Return or Right goes
 * into a folder; Left or Backspace goes up; typing a name's first
 * letters jumps to it. Each starts in the folder the program last
 * used, or the shell's current folder the first time.
 *
 *     char path[512];
 *     if (tb_open_file("Open which file?", "TXT,MD", path, sizeof(path)))
 *         ... open path ...
 *
 * tb_open_file shows folders and only files of the listed types ("TXT,MD",
 * any case; NULL or "" for all). tb_save_file starts with `suggested` in
 * its name field ("notes.txt"); a suggested path with a folder in it
 * ("/Main Drive/Users/paul/notes.txt", for Save As) starts in that folder.
 * Save has a New Folder button, and asks before replacing a file (a
 * Caution alert); it refuses a locked file, a folder's name, or a folder
 * you can't add to. Neither makes or opens the file: the program does.
 *
 * Both put the full path ("/Main Drive/Users/paul/notes.txt") into `path`,
 * which has room for `max` bytes, and return true; or false for Cancel
 * or Esc. Prompts of NULL give "Open which file?" and "Save as:". */
bool tb_open_file(const char *prompt, const char *types, char *path, usize max);
bool tb_save_file(const char *prompt, const char *suggested, char *path, usize max);
/* Save with a choice of type, as a "Type:" drop-down under the name.
 * `names` are the choices ("Text|BASIC source|JSON data") and
 * `extensions` their endings, in the same order ("txt|bas|json").
 * *choice is the one to start with, and the one chosen after a Save.
 * Choosing one changes the name's ending to match; a name typed with
 * one of the endings picks its choice; a name with no ending gets the
 * chosen one's. */
bool tb_save_file_typed(const char *prompt, const char *suggested, const char *names,
                        const char *extensions, int *choice, char *path, usize max);

/* ---- TextEdit ----
 *
 * An editing area in a window: typing, moving, selecting, undo, find,
 * and cut, copy and paste. In text it looks like this, with line numbers
 * on:
 *
 *      3  - milk and some bread
 *      4  - apples (the green
 *         ones)                    a wrapped line shows its number once
 *
 * Keys it uses (others come through as TB_EVENT_KEY or reach the menus):
 *   arrows, Home, End, Page Up, Page Down   move
 *   Ctrl-Left, Ctrl-Right                   a word at a time
 *   Ctrl-Home, Ctrl-End                     the start and end of the text
 *   Shift with any of those                 select
 *   Backspace, Delete, Return, Tab          as you'd expect
 * Typing replaces the selection. Each change to the text gives
 * TB_EVENT_TEXT (`text`), so the program can mark its file as edited.
 * Undo, cut, copy, paste and find aren't keys here: the program puts
 * them in its Edit and Search menus and calls tb_text_undo and so on.
 *
 * Positions are byte offsets into the UTF-8 text. Lines and columns
 * count from 1, in characters (é is one). The text should use newlines
 * (LF) only: a program that loads a file with CR LF line endings turns
 * them into LF and back when it saves. A stray CR shows as ␍. */

#define TB_TEXT_WRAP          1    /* word wrap */
#define TB_TEXT_LINE_NUMBERS  2
#define TB_TEXT_READ_ONLY     4    /* move, select and copy only */
#define TB_TEXT_TAB_SPACES    8    /* Tab puts in spaces to the next tab stop */
#define TB_TEXT_AUTO_INDENT  16    /* Return keeps the line's indent */
#define TB_TEXT_INFO_BAR     32    /* keep the window's info bar showing
                                      "Line 3 of 13 · Column 7", or what's selected */
#define TB_TEXT_SINGLE_LINE  64    /* one line, as in a text field: newlines put in
                                      become spaces; Return, Tab, Up and Down pass on */
#define TB_TEXT_HIDDEN      128    /* a password: shown as dots, and never cut or
                                      copied to the Scrap */
#define TB_TEXT_CODE        256    /* Tinker code, coloured: keywords, calls, text,
                                      numbers and comments (Tinker Workshop, GS/Edit) */

/* `rows` or `columns` of 0 take the rest of the window, following its
 * size. The area starts empty. */
tb_text *tb_new_text(tb_window *w, int row, int column, int rows, int columns, int flags);
/* The control a text area is, for the calls every control takes
 * (tb_set_text, tb_get_text, tb_enable, tb_move_at...): a text field is
 * already one. */
tb_control *tb_text_control(tb_text *t);
/* The other way: the text area a control is (a text area or field), or
 * NULL for any other control. */
tb_text *tb_control_text(tb_control *c);
/* Frees a text area, its text and its undo (tb_dispose_window does this
 * for every area in a window). */
void tb_dispose_text(tb_text *t);

/* Replaces all the text (a file just opened, say). Undo starts afresh and
 * the text counts as unchanged. False if there wasn't the memory. */
bool  tb_text_set(tb_text *t, const char *text, usize len);
usize tb_text_length(tb_text *t);                    /* in bytes */
/* Copies up to `max` bytes, adding a 0 if there's room. Returns the
 * whole length, so tb_text_get(t, buf, tb_text_length(t)) gets it all. */
usize tb_text_get(tb_text *t, char *out, usize max);
/* Puts in text at the cursor, replacing the selection. Undoes as one step. */
bool  tb_text_insert(tb_text *t, const char *text, usize len);

void  tb_text_cursor(tb_text *t, usize *line, usize *column);   /* from 1 */
usize tb_text_lines(tb_text *t);
usize tb_text_selected(tb_text *t);                  /* characters selected, or 0 */
/* The selected text, as tb_text_get; returns its length in bytes. */
usize tb_text_get_selected(tb_text *t, char *out, usize max);
void  tb_text_select(tb_text *t, usize from, usize to);   /* byte offsets */
void  tb_text_select_all(tb_text *t);
void  tb_text_go_to_line(tb_text *t, usize line);
/* Marks beside the line numbers, for an editor's stop points: a red dot
 * by each line given (from 1; up to 256, a new list each call), and one
 * line lit (yellow, where a program is paused), 0 for none. Shown only
 * with TB_TEXT_LINE_NUMBERS. A click on the numbers is TB_EVENT_MARGIN. */
void  tb_text_set_marks(tb_text *t, const usize *lines, int count);
void  tb_text_set_lit_line(tb_text *t, usize line);
/* The marks now: they move with their lines as text is typed above them
 * (a mark on a line deleted joins the line before). Gives the count. */
int   tb_text_get_marks(tb_text *t, usize *lines, int room);
/* A note after one line's end, dimmed (an editor's values beside a
 * paused line: who = "Ada"); a new line or "" takes the last away. */
void  tb_text_set_note(tb_text *t, usize line, const char *note);

/* Options: TB_TEXT_ flags, and the tab width (4 to start with). */
int   tb_text_get_flags(tb_text *t);
void  tb_text_set_flags(tb_text *t, int flags);
void  tb_text_set_tab_width(tb_text *t, int columns);

/* The Scrap: one clipboard for the program, shared by its text areas.
 * (One that works between programs comes later.) */
void tb_text_cut(tb_text *t);
void tb_text_copy(tb_text *t);
void tb_text_paste(tb_text *t);

/* Undo and redo, many levels, grouped by word. */
void tb_text_undo(tb_text *t);
void tb_text_redo(tb_text *t);
bool tb_text_can_undo(tb_text *t);           /* to grey out the menu items */
bool tb_text_can_redo(tb_text *t);

/* Changed since tb_text_set or tb_text_saved? Undoing back to the saved
 * text counts as unchanged again. */
bool tb_text_changed(tb_text *t);
void tb_text_saved(tb_text *t);              /* call after saving the file */

/* Find: selects the next match after the selection (or the cursor),
 * going round to the start; false if there's none. Not matching case
 * means A to Z only, for now. */
#define TB_FIND_MATCH_CASE  1
#define TB_FIND_BACKWARDS   2
bool  tb_text_find(tb_text *t, const char *what, int flags);
/* Replaces every match; returns how many. Undoes as one step. */
usize tb_text_replace_all(tb_text *t, const char *what, const char *with, int flags);

/* ---- What this version can do ----
 * A program never has to ask, but it can. In text these are all false. */
enum {
    TB_FEATURE_PICTURES = 1,
    TB_FEATURE_MOUSE,
    TB_FEATURE_FONTS,
    TB_FEATURE_SIDE_BY_SIDE,    /* several windows on screen at once */
};
bool tb_has(int feature);

#endif
