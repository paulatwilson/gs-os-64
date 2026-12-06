/* What other system programs and the window server tell each other,
 * through letterboxes (only system programs may post to the window
 * server's).
 *
 * Borrowing the screen. The window server owns the screen, the keyboard
 * and the pointer, and lends the screen to one system program at a time:
 * GS/Term (the CLI on the screen) and the login screen (loginwindow).
 *
 *   1. The borrower opens a letterbox of its own and calls
 *      gs_borrow_screen, which posts WINDOWSERVER_LEND_SCREEN.
 *   2. The window server steps aside as soon as the screen is free (at
 *      start-up, the startup screen still has it) and posts
 *      WINDOWSERVER_LENT back. Only then does the borrower open the
 *      screen, so the two never race for it.
 *   3. Keys and clicks go to the borrower one of two ways (`how`):
 *        WINDOWSERVER_TYPE_KEYS: typed into the front console, as if
 *          from the serial line (GS/Term). The pointer is hidden.
 *        WINDOWSERVER_SEND_EVENTS: posted to the borrower's letterbox as
 *          WINDOWSERVER_EVENTS (the login screen). The window server
 *          keeps showing and moving the pointer.
 *   4. When the borrower closes the screen or ends, the window server
 *      takes it back. */
#ifndef WINDOWSERVER_H
#define WINDOWSERVER_H

#include "types.h"
#include "gs_api.h"

#define WINDOWSERVER_BOX "windowserver"

#define WINDOWSERVER_LEND_SCREEN 1     /* borrower -> window server */
#define WINDOWSERVER_LENT        2     /* window server -> borrower: open it now */
#define WINDOWSERVER_EVENTS      3     /* window server -> borrower: keys and clicks */

#define WINDOWSERVER_TYPE_KEYS   0     /* how: keys into the front console (GS/Term) */
#define WINDOWSERVER_SEND_EVENTS 1     /* how: keys and clicks to the borrower's letterbox */

struct windowserver_message {
    u32  kind;                         /* WINDOWSERVER_... */
    u32  how;                          /* LEND_SCREEN: WINDOWSERVER_TYPE_KEYS or _SEND_EVENTS */
    char box[32];                      /* LEND_SCREEN: the borrower's letterbox */
};

/* One key or click, as the window server sends it. Positions are in
 * dots, as on the screen. */
#define WS_KEY         1               /* a key went down, or repeated */
#define WS_BUTTON_DOWN 2
#define WS_BUTTON_UP   3
#define WS_MOVED       4               /* the pointer moved (only the latest is sent) */

struct ws_event {
    u8   kind;                         /* WS_... */
    u8   count;                        /* WS_KEY: characters it typed (0 to 2) */
    u16  code;                         /* WS_KEY: the USB key number; buttons: 1 left, 2 right, 3 middle */
    u32  mods;                         /* GS_MOD_... held */
    u32  chars[2];                     /* WS_KEY: what it typed, from the keyboard layout */
    i32  x, y;                         /* where the pointer is */
};

#define WS_EVENTS_MAX 10
struct windowserver_events {           /* fits a letter (GS_MESSAGE_MAX) */
    u32  kind;                         /* WINDOWSERVER_EVENTS */
    u32  count;
    struct ws_event events[WS_EVENTS_MAX];
};

/* ---- Windows (Phase 4 stage 6; desktop-spec.md, "Stage 6") ----
 *
 * In a desktop session the window server keeps the screen and stacks
 * programs' windows. It draws each window's frame (title bar, close and
 * zoom boxes); the program draws only the inside, into two pictures
 * (double buffering), each a share given to the window server read-only.
 *
 *   1. The program opens a letterbox for its events, makes the two
 *      pictures and posts WINDOWSERVER_NEW_WINDOW (gs_window_new).
 *   2. It draws into a free picture and posts WINDOWSERVER_SHOW naming it
 *      (gs_window_show). The window appears at its first SHOW.
 *   3. The window server shows that picture from then on and gives the
 *      one it showed before back (a WS_FREE event), so the program never
 *      draws into a picture that's on the screen.
 *   4. Keys go to the front window; clicks inside the front window go to
 *      its program, with x and y measured from the inside's top left, in
 *      dots. A click inside a window at the back only brings it forward.
 *   5. The close box sends WS_CLOSE: the program decides (it may ask
 *      "Save changes?"), and posts WINDOWSERVER_CLOSE_WINDOW to go.
 *   6. When the program ends, its windows go too.
 *   7. A window that can't be shown (no desktop session, too big, too
 *      many) is refused with a WS_REFUSED event.
 *
 * Only the desktop's own person (and the system) may open windows, and
 * only while there's a desktop session (login posts WINDOWSERVER_DESKTOP
 * and _DESKTOP_END). */
#define WINDOWSERVER_NEW_WINDOW   10   /* program -> window server: struct ws_new_window */
#define WINDOWSERVER_SHOW         11   /* program -> window server: struct ws_show */
#define WINDOWSERVER_CLOSE_WINDOW 12   /* program -> window server: struct ws_window */
#define WINDOWSERVER_SET_TITLE    13   /* program -> window server: struct ws_window */
#define WINDOWSERVER_FRONT        14   /* program -> window server: struct ws_window: bring it forward */
#define WINDOWSERVER_SET_TEXT     15   /* program -> window server: struct ws_window_text */
#define WINDOWSERVER_WINDOW_EVENTS 20  /* window server -> program: struct ws_window_events */
#define WINDOWSERVER_DESKTOP      30   /* login -> window server: struct ws_desktop */
#define WINDOWSERVER_DESKTOP_END  31   /* login -> window server: the session is over */

#define WS_PLACE_ANY    0              /* the window server chooses: where it was last, or cascaded */
#define WS_PLACE_AT     1              /* x, y (points): where the inside's top left should go */
#define WS_PLACE_CENTRE 2              /* centred (dialogs) */

#define WS_TITLE_MAX    64

/* A dialog or alert (Paul's choice, 6 Dec 2026): centred over the window
 * it belongs to (`parent`, the program's own number for it), and while
 * it's up, a click on any of that program's other windows only brings
 * it forward. Every other program carries on. */
#define WS_WINDOW_MODAL 1
#define WS_WINDOW_ALERT 2              /* an alert: no title bar, as in the designs */

struct ws_new_window {
    u32  kind;                         /* WINDOWSERVER_NEW_WINDOW */
    u32  window;                       /* the program's own number for it */
    u32  width, height;                /* the inside, in points */
    u32  place;                        /* WS_PLACE_... */
    i32  x, y;                         /* WS_PLACE_AT, in points */
    i32  shares[2];                    /* its two pictures, given to the window server */
    char box[32];                      /* the program's letterbox, for its events */
    char title[WS_TITLE_MAX];
    i32  parent;                       /* the window it belongs to (its number), or -1 */
    u32  flags;                        /* WS_WINDOW_MODAL */
};

struct ws_show {
    u32  kind;                         /* WINDOWSERVER_SHOW */
    u32  window;
    u32  which;                        /* the picture just drawn: 0 or 1 */
    i32  x, y, w, h;                   /* what changed, in dots from the inside's top left */
};

struct ws_window {
    u32  kind;                         /* WINDOWSERVER_CLOSE_WINDOW, _SET_TITLE or _FRONT */
    u32  window;
    char title[WS_TITLE_MAX];          /* SET_TITLE */
};

/* The words the frame shows for a window: the info bar under the title
 * (a tab splits it: the part after goes on the right) and the key bar
 * along the bottom. Empty: no bar. */
#define WS_INFO_BAR     0
#define WS_KEY_BAR      1
#define WS_TEXT_MAX     160
struct ws_window_text {
    u32  kind;                         /* WINDOWSERVER_SET_TEXT */
    u32  window;
    u32  which;                        /* WS_INFO_BAR or WS_KEY_BAR */
    char text[WS_TEXT_MAX];
};

struct ws_desktop {
    u32  kind;                         /* WINDOWSERVER_DESKTOP */
    u32  uid, group;
    char name[32];
    char home[200];
};

/* Window events, besides WS_KEY and the buttons (code: the picture for WS_FREE). */
#define WS_CLOSE       5               /* the close box was clicked */
#define WS_FRONT       6               /* it came to the front (keys come to it now) */
#define WS_BACK        7               /* another window came in front of it */
#define WS_FREE        8               /* picture `code` may be drawn into again */
#define WS_REFUSED     9               /* the window can't be shown: no desktop, too big, too many,
                                          or its pictures weren't given; gs_window_close it */

#define WS_WINDOW_EVENTS_MAX 9
struct ws_window_events {              /* fits a letter (GS_MESSAGE_MAX) */
    u32  kind;                         /* WINDOWSERVER_WINDOW_EVENTS */
    u32  window;
    u32  count;
    struct ws_event events[WS_WINDOW_EVENTS_MAX];
};

/* A window from the program's side (libgs, userland/lib/windowserver.c). */
struct gs_window {
    u32  number;                       /* the program's own number for it */
    u32  width, height;                /* the inside, in dots */
    u32  scale;                        /* dots per point */
    u32 *pictures[2];
    int  shares[2];
    int  showing;                      /* the picture on the screen, -1 before the first */
    bool is_free[2];                   /* may be drawn into */
};

/* Opens a window: makes its two pictures (fresh, so see-through black),
 * gives them to the window server and asks for the window. `box_name`
 * is the program's own open letterbox, where its events will come.
 * It appears at the first gs_window_show. */
int  gs_window_new(struct gs_window *w, const char *box_name, u32 number, const char *title,
                   u32 width, u32 height, u32 place, i32 x, i32 y);
/* The same for a dialog or alert: centred over window `parent` (the
 * program's number for it), and modal (WS_WINDOW_MODAL). */
int  gs_window_new_dialog(struct gs_window *w, const char *box_name, u32 number, const char *title,
                          u32 width, u32 height, u32 parent);
/* The same for an alert: modal, and with no title bar. */
int  gs_window_new_alert(struct gs_window *w, const char *box_name, u32 number,
                         u32 width, u32 height, u32 parent);
/* The picture to draw into next, or -1 if neither is free yet (wait for
 * a WS_FREE). Each picture is width by height dots, width dots a row. */
int  gs_window_back(struct gs_window *w);
/* Picture `which` is drawn: show it. (x, y, wide, high: what changed.) */
int  gs_window_show(struct gs_window *w, int which, i32 x, i32 y, i32 wide, i32 high);
int  gs_window_title(struct gs_window *w, const char *title);
/* The info bar or key bar's words (WS_INFO_BAR, WS_KEY_BAR); "" for none. */
int  gs_window_text(struct gs_window *w, u32 which, const char *text);
/* Takes it off the screen and lets go of its pictures. */
int  gs_window_close(struct gs_window *w);
/* A letter from the window server: if it's window events, copies them
 * into `events` (up to WS_WINDOW_EVENTS_MAX), sets *window, and returns
 * how many; otherwise -1. */
int  gs_window_events(const struct gs_message *m, u32 *window, struct ws_event *events);
/* Call for each event of a window: it notes WS_FREE (and says true). */
bool gs_window_note(struct gs_window *w, const struct ws_event *e);

/* Borrow the screen (libgs, userland/lib/windowserver.c). `box` is the
 * caller's own open letterbox and `box_name` its name; nothing else
 * should be posted to it until this returns. Fills in `info` as
 * gs_screen_open does. GS_ERR_NOT_FOUND if there's no screen. If no
 * window server is running at all, it opens the screen itself. */
int gs_borrow_screen(int box, const char *box_name, u32 how, struct gs_screen_info *info);

#endif
