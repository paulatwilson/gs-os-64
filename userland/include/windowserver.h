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

/* Borrow the screen (libgs, userland/lib/windowserver.c). `box` is the
 * caller's own open letterbox and `box_name` its name; nothing else
 * should be posted to it until this returns. Fills in `info` as
 * gs_screen_open does. GS_ERR_NOT_FOUND if there's no screen. If no
 * window server is running at all, it opens the screen itself. */
int gs_borrow_screen(int box, const char *box_name, u32 how, struct gs_screen_info *info);

#endif
