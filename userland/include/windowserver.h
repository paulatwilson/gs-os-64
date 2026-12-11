/* What other programs and the window server tell each other, through
 * letterboxes.
 *
 * Borrowing the screen. The window server owns the screen, the keyboard
 * and the pointer, and lends the screen to one system program at a time:
 * the login screen (loginwindow) and the screen savers. (GS/Term is an
 * ordinary Toolbox program, a window for each shell: desktop-spec,
 * "Stage 8".)
 *
 *   1. The borrower opens a letterbox of its own and calls
 *      gs_borrow_screen, which posts WINDOWSERVER_LEND_SCREEN.
 *   2. The window server steps aside as soon as the screen is free (at
 *      start-up, the startup screen still has it) and posts
 *      WINDOWSERVER_LENT back. Only then does the borrower open the
 *      screen, so the two never race for it.
 *   3. Keys and clicks are posted to the borrower's letterbox as
 *      WINDOWSERVER_EVENTS. The window server keeps showing and moving
 *      the pointer (hidden for a screen saver).
 *   4. When the borrower closes the screen or ends, the window server
 *      takes it back. */
#ifndef WINDOWSERVER_H
#define WINDOWSERVER_H

#include "types.h"
#include "gs_api.h"

#define WINDOWSERVER_BOX "windowserver"

typedef struct gs_menus gs_menus;   /* a menu bar's description (Menus, below) */

#define WINDOWSERVER_LEND_SCREEN 1     /* borrower -> window server */
#define WINDOWSERVER_LENT        2     /* window server -> borrower: open it now */
#define WINDOWSERVER_EVENTS      3     /* window server -> borrower: keys and clicks */

struct windowserver_message {
    u32  kind;                         /* WINDOWSERVER_... */
    char box[GS_BOX_NAME];             /* LEND_SCREEN: the borrower's letterbox */
};

/* 37 to 40 were CLI mode's GS/Term borrowing the screen as a picture
 * (WINDOWSERVER_TERMINAL, _PICTURE_SHOW, _PICTURE_SHOWN, _PASTE), gone
 * with stage 8's bit 5: not to be used again. */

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
 * programs' windows. It draws each window's frame (title bar, close,
 * full-screen and tuck boxes); the program draws only the inside, into two pictures
 * (double buffering), each a share given to the window server read-only.
 *
 *   1. The program opens a letterbox for its events, makes the two
 *      pictures and posts WINDOWSERVER_NEW_WINDOW (gs_window_new).
 *   2. It draws into a free picture and posts WINDOWSERVER_SHOW naming it
 *      (gs_window_show). The window appears at its first SHOW.
 *   3. The window server shows that picture from then on and gives the
 *      one it showed before back (a WS_FREE event), so the program never
 *      draws into a picture that's on the screen. It gives it back once
 *      the screen has been drawn with the new one, so a program drawing
 *      as soon as a picture is free is paced by the screen.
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
#define WINDOWSERVER_PONG         45   /* program -> window server: struct ws_window: its WS_PING was
                                          read (libgs sends it, gs_window_events) */
#define WINDOWSERVER_BRING_BACK   44   /* program -> window server: struct ws_window: forward, out of the
                                         switcher too: the person asked (opened it again) */
#define WINDOWSERVER_SET_TEXT     15   /* program -> window server: struct ws_window_text */
#define WINDOWSERVER_MENUS        16   /* program -> window server: struct ws_menus */
#define WINDOWSERVER_MENU_ITEM    17   /* program -> window server: struct ws_menu_item_flags */
#define WINDOWSERVER_OPEN_MENUS   18   /* program -> window server: struct ws_window (Ctrl-Space) */
#define WINDOWSERVER_SIZE_RULES   19   /* program -> window server: struct ws_size_rules */
#define WINDOWSERVER_PICTURES     21   /* program -> window server: struct ws_pictures (a new size) */
#define WINDOWSERVER_TUCK         22   /* program -> window server: struct ws_window (the Window menu's Tuck Away) */
#define WINDOWSERVER_DRAG         23   /* program -> window server: struct ws_drag (Drag and drop, below) */
#define WINDOWSERVER_DRAG_ANSWER  24   /* program -> window server: struct ws_drag_answer */
#define WINDOWSERVER_CONTEXT_MENU 25   /* program -> window server: struct ws_context_menu */
#define WINDOWSERVER_TEXT_AREAS   26   /* program -> window server: struct ws_text_areas */
#define WINDOWSERVER_SCROLL_STRIPS 36  /* program -> window server: struct ws_text_areas (Scroll strips) */
#define WINDOWSERVER_DROP_PICTURE  37  /* program -> window server: struct ws_picture (Spare pictures) */
#define WINDOWSERVER_NEW_PICTURE   38  /* program -> window server: struct ws_picture (Spare pictures) */
#define WINDOWSERVER_SET_FILE      39  /* program -> window server: struct ws_window_file */
#define WINDOWSERVER_SET_KEEP      40  /* program -> window server: struct ws_window_keep */
#define WINDOWSERVER_WINDOW_EVENTS 20  /* window server -> program: struct ws_window_events */
#define WINDOWSERVER_DESKTOP      30   /* login -> window server: struct ws_desktop */
#define WINDOWSERVER_DESKTOP_END  31   /* login -> window server: the session is over */
#define WINDOWSERVER_KEYBOARD     32   /* system -> window server: struct ws_keyboard */
#define WINDOWSERVER_SETTINGS     33   /* the person -> window server: read my settings again */
#define WINDOWSERVER_SAVER_NOW    34   /* the person -> window server: start the screen saver now */
#define WINDOWSERVER_UNLOCKED     35   /* login -> window server: the password was right */
#define WINDOWSERVER_END_SESSION  41   /* the person -> window server: struct ws_end_session */
#define WINDOWSERVER_FULL_SCREEN  42   /* program -> window server: struct ws_full_screen */
#define WINDOWSERVER_RUN_IN_TERM  43   /* the person -> window server: struct ws_run_in_term */
#define WINDOWSERVER_HOST         46   /* program -> window server: struct ws_host */

/* Hosting (Tinker Workshop's Live pane): a program shows another's
 * window inside its own. Only the program that started it, with
 * GS_SPAWN_KEEP_OUTPUT, may (gs_task_info.starter): an access rule, no
 * new kernel call. The guest's first ordinary window (not a dialog or an
 * alert) loses its frame, sits in the rectangle (points, from the host
 * window's inside top left) and is resized to it (WS_RESIZED); clicks and
 * keys there go to it. Sent before the guest has a window, it waits for
 * it. w or h 0 lets it go: it gets its frame back. libgs:
 * gs_window_host. */
struct ws_host {
    u32  kind;                         /* WINDOWSERVER_HOST */
    u32  window;                       /* the host's own window */
    i32  guest_task;
    i32  x, y, w, h;                   /* points */
    u32  design;                       /* 1: Design, the program frozen; WS_HOSTED's code 2.
                                        * 2: hidden, kept in its pane but not shown,
                                        * till the next ws_host with a size */
};

/* Log Out, Restart or Shut Down, asked by any program of the desktop's
 * person (Scout's Special menu; desktop-spec, "Stage 7", bit 2). The
 * window server tells login, as for the badge menu's own items, so the
 * session's programs are asked to quit first. Not while the screen is
 * locked. libgs: gs_end_session. */
#define WS_END_LOG_OUT    0
#define WS_END_RESTART    1
#define WS_END_SHUT_DOWN  2
/* Restart and Shut Down are asked about first (System/endsession, which
 * sends these once you say yes; loginwindow.h, LOGIN_RESTART_SURE). */
#define WS_END_RESTART_SURE    3
#define WS_END_SHUT_DOWN_SURE  4
/* Switch the session's mode (the desktop command; the badge menu's
 * Switch to CLI and Switch to Desktop): login ends the session as for
 * Log Out, then starts it again in the other mode, without the password. */
#define WS_END_DESKTOP         5
#define WS_END_CLI             6
struct ws_end_session {
    u32 kind;                          /* WINDOWSERVER_END_SESSION */
    u32 how;                           /* WS_END_... */
};

/* A text app opened on the desktop (Scout's double-click): it has no
 * window of its own, so login runs it in a new GS/Term window (Paul's
 * choice, 9 Dec 2026). The window server passes it on, as for
 * ws_end_session, because only system programs may write to login. */
struct ws_run_in_term {
    u32  kind;                         /* WINDOWSERVER_RUN_IN_TERM */
    char path[248];                    /* the APP's full path */
};
int gs_run_in_term(const char *app);

/* ---- The desktop picture and the screen saver (desktop-spec.md,
 * "Desktop pictures and screen savers") ----
 *
 * Each person chooses them in System Settings (settings.h: desktop
 * picture, screen saver, screen saver after). The window server draws
 * the picture once, behind everything, and draws from that copy (Ink
 * takes about 50 ms to draw one). After that many minutes with no key,
 * click or move, it starts the saver, System/Screen Savers/<name>, a
 * system program, given the person's name as its argument.
 *
 *   1. The saver borrows the screen (WINDOWSERVER_SEND_EVENTS) with its
 *      letterbox SCREENSAVER_BOX. The pointer is hidden. What was on the
 *      screen is still there when it opens it: savers play on top of it.
 *   2. From then the desktop is locked (Paul's choice: waking always asks
 *      for the password). A key, a click or a move wakes the saver, which
 *      asks for the password and posts LOGIN_UNLOCK to login.
 *   3. Login, the only one that checks passwords, answers the saver
 *      (LOGIN_OK or LOGIN_WRONG) and posts WINDOWSERVER_UNLOCKED here.
 *   4. The saver ends; the window server takes the screen back. If the
 *      saver ends while still locked (it crashed, or was stopped), the
 *      window server starts it again, so the desktop can't be reached
 *      without the password. After three quick failures in a row it gives
 *      up and unlocks, saying so on the system console.
 *   5. When the session ends, the window server posts SCREENSAVER_STOP
 *      to the saver, which ends at once. */
#define SCREENSAVER_BOX         "screensaver"
#define SCREENSAVER_STOP        1      /* window server -> saver: a bare u32 */
#define SCREEN_SAVERS_FOLDER    "System/Screen Savers"
#define CONTROLS_THEMES_FOLDER  "System/Themes/Controls"   /* docs/theme-format-spec.md */
#define TITLE_BAR_THEMES_FOLDER "System/Themes/Title Bars"
#define POINTER_THEMES_FOLDER   "System/Themes/Pointers"
#define DESKTOP_PICTURES_FOLDER "System/Pictures/Desktop"

/* Use another keyboard layout from now on (first-time setup, System
 * Settings). Only system programs may ask. An empty name means the
 * computer's own, from the system settings (gs_keyboard_chosen). A layout
 * that can't be opened leaves the old one in use. */
struct ws_keyboard {
    u32  kind;                         /* WINDOWSERVER_KEYBOARD */
    char name[64];
};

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
#define WS_WINDOW_DESKTOP 4            /* one frameless layer behind all regular windows */
#define WS_DESKTOP_BAR_POINTS 24

struct ws_new_window {
    u32  kind;                         /* WINDOWSERVER_NEW_WINDOW */
    u32  window;                       /* the program's own number for it */
    u32  width, height;                /* the inside, in points */
    u32  place;                        /* WS_PLACE_... */
    i32  x, y;                         /* WS_PLACE_AT, in points */
    i32  shares[2];                    /* its two pictures, given to the window server */
    char box[GS_BOX_NAME];             /* the program's letterbox, for its events */
    char title[WS_TITLE_MAX];
    i32  parent;                       /* the window it belongs to (its number), or -1 */
    u32  flags;                        /* WS_WINDOW_MODAL */
    char keep[36];                     /* "": its place is kept as the program's; else under
                                          "program: keep" in Windows.ini, so each window with
                                          its own key (a folder in Scout) keeps its own */
};
_Static_assert(sizeof(struct ws_new_window) <= GS_MESSAGE_MAX, "ws_new_window fits a letter");

struct ws_show {
    u32  kind;                         /* WINDOWSERVER_SHOW */
    u32  window;
    u32  which;                        /* the picture just drawn: 0 or 1 */
    i32  x, y, w, h;                   /* what changed, in dots from the inside's top left */
};

/* ---- Resizing (desktop-spec, piece 3 step 4; questions 11, 12, 38 to 40) ----
 *
 *   1. The program says how its window may be resized, with
 *      WINDOWSERVER_SIZE_RULES (gs_window_size_rules), at any time. With
 *      no rules (or a step of 0) the window keeps its size and has no grip.
 *   2. The window server draws the resize grip and, while it's dragged,
 *      rounds the inside to `base` plus whole steps, within the smallest
 *      and largest size and the screen. The frame follows the pointer.
 *   3. Each time the size changes it tells the program with a WS_RESIZED
 *      event (x, y: the inside's new width and height, in dots).
 *   4. The program makes two pictures at the new size and posts
 *      WINDOWSERVER_PICTURES (gs_window_resize), lets go of the old pair,
 *      then draws and shows as usual. The window server keeps showing the
 *      old picture, pinned to the inside's top left (new space filled
 *      with the window's colour, extra cropped), until the first SHOW of
 *      the new pair; then it lets go of the old pair, which is freed.
 *
 * Sizes in the rules are the inside's, in points. A window with cells
 * (the Toolbox: 8 by 16) gives its cell as the step and the room round
 * the cells as `base`; a window with none gives a step of 1.
 *
 * Tuck: the green tuck box or WINDOWSERVER_TUCK tucks the window away
 * into the switcher at the bottom of the screen.
 * Choosing it there brings it back. Full Screen is the separate blue box,
 * below. The program's size and place stay as they were while tucked.
 * Home/Settings/Windows.ini keeps each program's place and size
 * (`GS Edit = 420, 300, 100, 40`: points, then steps, and a last `1` if
 * it was tucked away); its first window reopens at that size once its
 * rules come.
 * A window made with a key (ws_new_window's `keep`) has a line of its own,
 * `Scout: 0a1b... = ...`, and reopens there whenever no other window
 * with that key is open. */
struct ws_size_rules {
    u32  kind;                         /* WINDOWSERVER_SIZE_RULES */
    u32  window;
    u32  step_w, step_h;               /* grows and shrinks by these; 0: not resizable */
    u32  base_w, base_h;               /* the inside is base + whole steps */
    u32  min_w, min_h;                 /* smallest inside (0: one step) */
    u32  max_w, max_h;                 /* largest inside (0: the screen) */
};

struct ws_pictures {
    u32  kind;                         /* WINDOWSERVER_PICTURES */
    u32  window;
    u32  width, height;                /* the new pictures' size, in dots */
    i32  shares[2];                    /* given to the window server, as for a new window */
};

/* ---- Spare pictures ----
 *
 * A window that sits still needs only the picture on the screen. Its
 * other one, once free (its WS_FREE has come), may be let go: the program
 * posts WINDOWSERVER_DROP_PICTURE and drops its share, and the window
 * server drops its hold too, so the pages go back to the system. Before
 * the program next draws, it makes that picture again (fresh, the same
 * size), gives it and posts WINDOWSERVER_NEW_PICTURE, then draws into it
 * and shows it as usual. The picture on the screen is never let go, and
 * a letter about an older pair (`pair`, WS_FREE's x) is ignored. */
struct ws_picture {
    u32  kind;                         /* WINDOWSERVER_DROP_PICTURE or _NEW_PICTURE */
    u32  window;
    u32  which;                        /* 0 or 1 */
    u32  pair;
    i32  share;                        /* NEW_PICTURE: the fresh picture, given to the window server */
};

struct ws_window {
    u32  kind;                         /* WINDOWSERVER_CLOSE_WINDOW, _SET_TITLE, _FRONT or _TUCK */
    u32  window;
    char title[WS_TITLE_MAX];          /* SET_TITLE */
};

enum { WS_WINDOW_FILE_NONE, WS_WINDOW_FILE_PATH, WS_WINDOW_FILE_APPS };
struct ws_window_file {
    u32  kind;                         /* WINDOWSERVER_SET_FILE */
    u32  window;
    u32  file_kind;                    /* WS_WINDOW_FILE_... */
    char path[GS_MESSAGE_MAX - 12];    /* current file/folder, when FILE_PATH */
};
_Static_assert(sizeof(struct ws_window_file) <= GS_MESSAGE_MAX, "ws_window_file fits a letter");
struct ws_window_keep {
    u32  kind;                         /* WINDOWSERVER_SET_KEEP */
    u32  window;
    char keep[36];
};
_Static_assert(sizeof(struct ws_window_keep) <= GS_MESSAGE_MAX, "ws_window_keep fits a letter");

/* Full-screen windows (desktop-spec, "Stage 8", questions 108 to 112).
 * A window that resizes can fill the whole screen, menu bar and all,
 * with no frame. It stacks like any other window: another brought
 * forward sits over it, with the bar. Its blue box (between the title
 * and the tuck box), the system key and Return, or WINDOWSERVER_FULL_SCREEN
 * (gs_window_full_screen) switch it; switching back puts it where it was,
 * at the size it was. While it's in front the bar is hidden: the system
 * key and Space brings it up, and with the pointer resting at the top
 * edge the window's own title bar slides down, its blue box taking it
 * back. The program is told its new size (WS_RESIZED) and WS_FULL_SCREEN
 * (code 1 on, 0 off). The inside is the whole screen, whatever the
 * window's steps; dots past the program's picture take its edge's colour. */
struct ws_full_screen {
    u32  kind;                         /* WINDOWSERVER_FULL_SCREEN */
    u32  window;
    u32  on;                           /* 1 full-screen, 0 back */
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

/* ---- Menus (desktop-spec, piece 3 step 3; Paul's choices, questions 18
 * and 32 to 35) ----
 *
 * One menu bar along the top of the screen, the window server's: the
 * badge, then the front window's menus. The window server draws the bar
 * and opens the menus; the program only describes them, per window:
 *
 *   1. The whole description goes in a share (it can be bigger than a
 *      letter): the program makes it, gives it to the window server,
 *      posts WINDOWSERVER_MENUS and drops it at once. The window server
 *      opens it, copies what it needs and drops it too, so the program
 *      never writes to one the window server is reading.
 *   2. After that, a tick or a greyed item changing is one small letter,
 *      WINDOWSERVER_MENU_ITEM. libgs works out which to send
 *      (gs_window_menus), so programs never think about it.
 *   3. A choice comes back as a WS_MENU event for the window: `code` the
 *      menu, `x` the item (both from 0), `y` the description's number,
 *      so a choice made from a description since replaced can be told.
 *   4. WINDOWSERVER_OPEN_MENUS (Ctrl-Space in a Toolbox program) asks the
 *      window server to open the bar from the keyboard, if the window is
 *      at the front.
 *
 * While a program has a dialog or alert up, its menus stay in the bar,
 * greyed out, and nothing in them can be chosen (question 34).
 *
 * The share holds, in order: struct ws_menus_head, `menus` struct
 * ws_menu_entry, `items` struct ws_menu_entry_item (every menu's items,
 * one after another), then the words, each ending in a 0 byte. Word
 * places are counted from the share's start. */
#define WS_MENUS_MAGIC     0x554e454du   /* "MENU" */
#define WS_MENUS_MAX       16            /* menus on one bar */
#define WS_MENU_ITEMS_MAX  128           /* items in one menu */
#define WS_MENUS_BYTES_MAX 65536
#define WS_MENU_TEXT_MAX   64            /* bytes in a title or an item, with its 0 */

#define WS_ITEM_DISABLED   1             /* greyed out */
#define WS_ITEM_TICKED     2
#define WS_ITEM_SEPARATOR  4             /* a line; its words are "" */

struct ws_menus_head {
    u32  magic;                          /* WS_MENUS_MAGIC */
    u32  bytes;                          /* all of it */
    u32  menus, items;
};
struct ws_menu_entry {
    u32  title;                          /* where its title is */
    u32  first, count;                   /* its items */
};
struct ws_menu_entry_item {
    u32  text;                           /* where its words are */
    u8   shortcut;                       /* 'A' to 'Z' (shown with the badge), or 0 */
    u8   flags;                          /* WS_ITEM_... */
    u16  unused;
};

struct ws_menus {
    u32  kind;                           /* WINDOWSERVER_MENUS */
    u32  window;
    i32  share;                          /* the description; 0: no menus */
    u32  number;                         /* the description's number, echoed in WS_MENU */
};
struct ws_menu_item_flags {
    u32  kind;                           /* WINDOWSERVER_MENU_ITEM */
    u32  window;
    u32  menu, item;
    u32  flags;                          /* WS_ITEM_DISABLED, WS_ITEM_TICKED */
};

/* A right-click menu (desktop-spec, "Right-click menus"). The window
 * server tells the window about a secondary click as WS_BUTTON_DOWN with
 * code 2; the program may answer with WINDOWSERVER_CONTEXT_MENU, and the
 * window server opens the menu at the place of that click, drawn and
 * worked as the bar's menus are. The choice comes back as WS_MENU with
 * code WS_CONTEXT_MENU, x the item, y the program's number for the menu.
 * Names are split by '|'; "-" is a separator. Bit n of `disabled` greys
 * item n. A press held from the click and let go on an item chooses it,
 * as on the Mac. */
#define WS_CONTEXT_MENU        0xffff
#define WS_CONTEXT_ITEMS_MAX   24
#define WS_CONTEXT_NAMES_MAX   200
struct ws_context_menu {
    u32  kind;                           /* WINDOWSERVER_CONTEXT_MENU */
    u32  window;
    u32  number;                         /* echoed in WS_MENU's y */
    u32  disabled;                       /* bit n: item n greyed */
    char names[WS_CONTEXT_NAMES_MAX];
};

/* Where there's text (a text area or field, a label's words, an alert's
 * message, a terminal): over these the pointer is an I-beam instead of
 * the arrow, as on the Mac, and stays one while a press that started
 * there is held (selecting). In points, measured from the inside's top
 * left. Each letter replaces the last; count 0 means none. Sent by the
 * Toolbox when they change. 30 fills a letter (GS_MESSAGE_MAX). */
#define WS_TEXT_AREAS_MAX 30
struct ws_text_area { u16 x, y, w, h; };
struct ws_text_areas {
    u32  kind;                           /* WINDOWSERVER_TEXT_AREAS */
    u32  window;
    u32  count;
    struct ws_text_area areas[WS_TEXT_AREAS_MAX];
};

/* Scroll strips (Paul's choices, 7 Dec 2026): the right edges of a
 * window's lists and text areas, where their scroll pills are, sent as
 * text areas are (struct ws_text_areas, kind WINDOWSERVER_SCROLL_STRIPS).
 * When the pointer comes over one, the window hears WS_HOVER with code
 * the strip's number from 1 (x, y where); when it leaves, WS_HOVER with
 * code 0. Not while a press is held. Up to WS_TEXT_AREAS_MAX. */

/* Building a description (libgs): add menus and their items in order,
 * then hand it to gs_window_menus. Words longer than WS_MENU_TEXT_MAX
 * are cut short; past the limits, adding fails (-1). */
gs_menus *gs_menus_new(void);
int  gs_menus_add_menu(gs_menus *b, const char *title);       /* its number, or -1 */
int  gs_menus_add_item(gs_menus *b, const char *text, int shortcut, u32 flags);
void gs_menus_free(gs_menus *b);

/* ---- Drag and drop (desktop-spec, "Drag and drop: decisions";
 * questions 58 to 62) ----
 *
 * The window server carries a drag; programs decide what it means.
 *
 *   1. While a press inside one of its windows is still held, a program
 *      starts a drag (gs_window_drag): a share holding the picture to
 *      show under the pointer and the list of files, given read-only,
 *      named by WINDOWSERVER_DRAG. A drag asked for at any other time is
 *      refused (WS_DRAG_DONE, WS_DRAG_NO), as is one while another is on.
 *   2. The window server draws the picture above every window, following
 *      the pointer. The window under it (any program's, the starter's
 *      own and the desktop layer included) gets WS_DRAG_OVER each time
 *      the pointer moves or a key like the system key changes, and
 *      WS_DRAG_LEFT when it leaves. It answers with WINDOWSERVER_DRAG_ANSWER
 *      (gs_window_drag_answer): WS_DRAG_NO, _MOVE, _COPY or _OPEN, which
 *      sets the pointer's sign (a "no" sign, the plain arrow, a +, or the
 *      plain arrow: an app opening the files, never moving them). Until it
 *      answers, the answer is no. Frames, the menu bar and a program
 *      with a dialog up never take drops.
 *   3. Letting go over a window that said move, copy or open: it gets WS_DROP
 *      with a copy of the list, in a share of its own (gs_drop_open). It
 *      does the moving or copying itself, with its own rights. The
 *      starter gets WS_DRAG_DONE with the answer, then its press's
 *      WS_BUTTON_UP. Esc, or letting go anywhere else, ends it with
 *      WS_DRAG_NO, and the picture slides back to where it started.
 *
 * The share holds, in order: struct ws_drag_head, `count` struct
 * ws_drag_item, the paths (each ending in a 0 byte, placed from the
 * share's start), then at `picture` the picture: `width` by `height`
 * dots, 0xAARRGGBB premultiplied as Ink draws it (fresh dots are
 * see-through), drawn already faded. The pointer holds it at hot_x,
 * hot_y. The copy dropped holds everything before the picture, with
 * width and height 0. */
#define WS_DRAG_MAGIC         0x47415244u  /* "DRAG" */
#define WS_DRAG_FILES         1            /* the only kind so far (question 59) */
#define WS_DRAG_LIST_BYTES    (256 * 1024) /* the head, items and paths; the picture follows */
#define WS_DRAG_PICTURE_MAX   1024         /* dots across and down, at most */
#define WS_DRAG_NO            0
#define WS_DRAG_MOVE          1
#define WS_DRAG_COPY          2
#define WS_DRAG_OPEN          3            /* an app opens them: nothing moves */

struct ws_drag_head {
    u32  magic;                          /* WS_DRAG_MAGIC */
    u32  bytes;                          /* all of it */
    u32  kind;                           /* WS_DRAG_FILES */
    u32  count;                          /* items */
    u32  picture;                        /* where the picture starts */
    u32  width, height;                  /* the picture, in dots */
    i32  hot_x, hot_y;                   /* where the pointer holds it, in dots from its top left */
};
struct ws_drag_item {
    u8   id[16];                         /* the file's id (gs_file_info.id) */
    u32  path;                           /* where its path is */
};

struct ws_drag {
    u32  kind;                           /* WINDOWSERVER_DRAG */
    u32  window;                         /* the window the press is in */
    i32  share;
};
struct ws_drag_answer {
    u32  kind;                           /* WINDOWSERVER_DRAG_ANSWER */
    u32  window;
    u32  drag;                           /* the drag's number, from WS_DRAG_OVER's code */
    u32  answer;                         /* WS_DRAG_NO, _MOVE, _COPY or _OPEN */
};

struct ws_desktop {
    u32  kind;                         /* WINDOWSERVER_DESKTOP */
    gs_id uid, group;
    char name[32];
    char home[184];                    /* so it fits in a letter */
    u32  cli;                          /* 1 in CLI mode: the badge menu offers Switch to Desktop */
};
_Static_assert(sizeof(struct ws_desktop) <= GS_MESSAGE_MAX, "ws_desktop fits a letter");

/* Window events, besides WS_KEY and the buttons (code: the picture for WS_FREE). */
#define WS_CLOSE       5               /* the close box was clicked */
#define WS_FRONT       6               /* it came to the front (keys come to it now); code
                                          WS_FRONT_ASKED if the program asked (showing a new
                                          window, WINDOWSERVER_FRONT), 0 if the person did */
#define WS_FRONT_ASKED 1
#define WS_BACK        7               /* another window came in front of it */
#define WS_FREE        8               /* picture `code` may be drawn into again
                                          (x: which pair, counting resizes, so a
                                          note about the old pair is ignored;
                                          y: WS_FREE_GPU if the window server is
                                          drawing with the GPU, so a program's own
                                          GPU pictures are what it shows) */
#define WS_FREE_GPU    1
#define WS_REFUSED     9               /* the window can't be shown: no desktop, too big, too many,
                                          or its pictures weren't given; gs_window_close it */
#define WS_MENU        10              /* a menu item was chosen: code the menu, x the item,
                                          y the description's number (see Menus above) */
#define WS_RESIZED     11              /* the inside is now x by y dots (see Resizing above) */
#define WS_FOCUS_CLICK 12              /* click that raised a window; only starts a click pair */
#define WS_DRAG_OVER   13              /* a drag is over the inside at x, y: answer it (code: the drag) */
#define WS_DRAG_LEFT   14              /* the drag has left it, or ended there (code: the drag) */
#define WS_DROP        15              /* dropped at x, y (code: the drag; chars[0] the share holding
                                          the list, given read-only; chars[1] WS_DRAG_MOVE or _COPY) */
#define WS_DRAG_DONE   16              /* to the window a drag started from: it's over
                                          (code: the drag; x: WS_DRAG_NO, _MOVE or _COPY) */
#define WS_KEY_UP      17              /* a key was let go (code: the USB key number), to the
                                          front window, so games can tell which keys are held */
#define WS_HOVER       19              /* the pointer came over scroll strip `code` (from 1),
                                          or left them all (code 0): see Scroll strips */
#define WS_INFO_CLICK  22              /* a part of the info bar was clicked (code: which, from 0):
                                          an info bar split by WS_INFO_PART shows its parts as a
                                          path, "Main Drive ▸ Users", each one clickable */
#define WS_INFO_PART   "\x1f"
#define WS_PING        25              /* are you there? libgs answers (WINDOWSERVER_PONG) and keeps it
                                          from the program; unanswered for 2 seconds, the pointer over
                                          its windows is the wait watch */
#define WS_POINTER     24              /* the pointer is over the inside at x, y (code 0), or has left it
                                          (code 1): for controls that light up under it */
#define WS_LOOK_CHANGED 23             /* Appearance's settings were saved: read the controls theme
                                          again and redraw (theme-format-spec.md) */
#define WS_HOSTED      26              /* it's shown inside its starter's window (code 1; 2 in
                                          Design) or let go (code 0): ws_host. The Toolbox then
                                          reports picks, and in Design moves controls itself */
#define WS_FULL_SCREEN 21              /* it went full-screen (code 1) or back (code 0) */
#define WS_SYSTEM_KEY  20              /* to the window under the pointer: the system key (or
                                          Ctrl-Alt) is held (code 1), or no longer, or the pointer
                                          has left (code 0), so it can show its scroll pills */
#define WS_WHEEL       18              /* the wheel turned over the inside at x, y, to the window
                                          under the pointer, at the back too (Paul's choice A,
                                          7 Dec 2026): chars[0] clicks across, chars[1] down
                                          (each an i32; down and right are +) */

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
    int  shares[2];                    /* -1: let go (Spare pictures) */
    int  showing;                      /* the picture on the screen, -1 before the first */
    bool is_free[2];                   /* may be drawn into */
    u32  pair;                         /* how many times it's been resized (WS_FREE's x) */
    gs_menus *menus_sent;              /* its menus as the window server has them (gs_window_menus) */
    u32  menus_number;                 /* that description's number */
};

/* Opens a window: makes its two pictures (fresh, so see-through black),
 * gives them to the window server and asks for the window. `box_name`
 * is the program's own open letterbox, where its events will come.
 * It appears at the first gs_window_show. */
int  gs_window_new(struct gs_window *w, const char *box_name, u32 number, const char *title,
                   u32 width, u32 height, u32 place, i32 x, i32 y);
/* The same, with its place and size kept in Windows.ini under its own
 * key (up to 35 characters) rather than the program's name: it reopens
 * where the last window with that key was left. */
int  gs_window_new_kept(struct gs_window *w, const char *box_name, u32 number, const char *title,
                        u32 width, u32 height, const char *keep);
int  gs_window_new_desktop(struct gs_window *w, const char *box_name, u32 number,
                           u32 width, u32 height);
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
int  gs_window_file(struct gs_window *w, const char *path);
int  gs_window_keep(struct gs_window *w, const char *key);
/* The info bar or key bar's words (WS_INFO_BAR, WS_KEY_BAR); "" for none. */
int  gs_window_text(struct gs_window *w, u32 which, const char *text);
/* Its menus: sends the window server only what changed since last time
 * (a new description, or the ticks and greys that differ). Keeps `b`
 * (the caller mustn't use or free it afterwards). NULL: no menus.
 * gs_window_menu_number gives the description's number now, to check a
 * WS_MENU against. */
int  gs_window_menus(struct gs_window *w, gs_menus *b);
u32  gs_window_menu_number(const struct gs_window *w);
/* Resizing (see Resizing above). Rules in points; `r`'s kind and window
 * are filled in. */
int  gs_window_size_rules(struct gs_window *w, struct ws_size_rules *r);
/* Tucks the window away into the switcher, as its tuck box does (see
 * Resizing). */
int  gs_window_tuck(struct gs_window *w);
/* Shows task `guest`'s window inside w, at (x, y) sized w x h points (ws_host). */
int  gs_window_host(struct gs_window *w, int guest, i32 x, i32 y, i32 width, i32 height, bool design);
int  gs_window_host_hide(struct gs_window *w, int guest);   /* kept in its pane, not shown */
int  gs_window_full_screen(struct gs_window *w, bool on);   /* see ws_full_screen */
/* After a WS_RESIZED: two new pictures, `width` by `height` dots, given
 * to the window server; the old pair is let go. Both new ones are free to
 * draw into. On failure the old pair is kept. */
int  gs_window_resize(struct gs_window *w, u32 width, u32 height);
/* Spare pictures (above): lets go of picture `which`, which must be free
 * and not on the screen; and makes it again, fresh, before drawing. */
int  gs_window_drop_picture(struct gs_window *w, int which);
int  gs_window_new_picture(struct gs_window *w, int which);
/* Ctrl-Space: asks the window server to open the bar from the keyboard. */
int  gs_window_open_menus(struct gs_window *w);
int  gs_end_session(u32 how);          /* WS_END_LOG_OUT, _RESTART, _SHUT_DOWN, _DESKTOP or _CLI */
int  gs_window_context_menu(struct gs_window *w, const char *names, u32 disabled, u32 number);
/* Where the pointer is an I-beam (ws_text_areas, above), in points. */
int  gs_window_text_areas(struct gs_window *w, const struct ws_text_area *areas, u32 count);
/* Where scroll pills are (Scroll strips, above), in points. */
int  gs_window_scroll_strips(struct gs_window *w, const struct ws_text_area *strips, u32 count);
/* Takes it off the screen and lets go of its pictures. */
int  gs_window_close(struct gs_window *w);
/* A letter from the window server: if it's window events, copies them
 * into `events` (up to WS_WINDOW_EVENTS_MAX), sets *window, and returns
 * how many; otherwise -1. */
int  gs_window_events(const struct gs_message *m, u32 *window, struct ws_event *events);
/* Call for each event of a window: it notes WS_FREE (and says true). */
bool gs_window_note(struct gs_window *w, const struct ws_event *e);

/* Drag and drop (see above). Build a drag with gs_drag_new (the picture
 * `width` by `height` dots, held by the pointer at hot_x, hot_y), draw
 * into gs_drag_picture (see-through to start with), add the files, then
 * gs_window_drag while the press is still held; it frees the drag
 * whatever happens. GS_ERR_TOO_BIG: the list is full. */
typedef struct gs_drag gs_drag;
gs_drag *gs_drag_new(u32 width, u32 height, i32 hot_x, i32 hot_y);
u32 *gs_drag_picture(gs_drag *d);
int  gs_drag_add_file(gs_drag *d, const char *path, const u8 id[16]);
void gs_drag_free(gs_drag *d);
int  gs_window_drag(struct gs_window *w, gs_drag *d);
/* The answer to a WS_DRAG_OVER (its code is the drag). */
int  gs_window_drag_answer(struct gs_window *w, u32 drag, u32 answer);

/* A WS_DROP's list: gs_drop_open opens it (and checks it), gs_drop_file
 * gives item `i`'s path (and its id, if `id` isn't NULL), NULL past the
 * end; gs_drop_close lets it go. Close every drop, even one not wanted. */
struct gs_drop {
    int  share;
    const u8 *base;
    u32  bytes, count;
    u32  how;                          /* WS_DRAG_MOVE, _COPY or _OPEN */
};
int  gs_drop_open(const struct ws_event *e, struct gs_drop *d);
const char *gs_drop_file(const struct gs_drop *d, u32 i, u8 id[16]);
void gs_drop_close(struct gs_drop *d);

/* Borrow the screen (libgs, userland/lib/windowserver.c). `box` is the
 * caller's own open letterbox and `box_name` its name; nothing else
 * should be posted to it until this returns. Fills in `info` as
 * gs_screen_open does. GS_ERR_NOT_FOUND if there's no screen. If no
 * window server is running at all, it opens the screen itself. */
int gs_borrow_screen(int box, const char *box_name, struct gs_screen_info *info);

#endif
