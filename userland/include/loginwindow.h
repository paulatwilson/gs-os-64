/* What login and the login screen (System/loginwindow) tell each other,
 * through letterboxes that only system programs may post to.
 *
 * Login (System/login) is the only one that checks passwords and starts
 * sessions, so the text login on serial and the login screen can never
 * disagree. Login starts the login screen; whichever is used first wins
 * (Paul's choice):
 *   - Someone picks a person on the screen and types a password: the
 *     login screen posts LOGIN_CHECK. Login answers LOGIN_WRONG (after
 *     the same second's wait as on serial) or LOGIN_OK, and starts the
 *     session. The login screen fades and ends.
 *   - Someone logs in on serial: login posts LOGIN_GO_AWAY, and the login
 *     screen fades and ends.
 *   - Shut Down or Restart from the badge menu: LOGIN_SHUT_DOWN or
 *     LOGIN_RESTART. Nobody is logged in, so login turns off at once
 *     (programs still running are asked to quit first, as for `shutdown`
 *     at the login prompt).
 *   - A brand new disk, with nobody yet: the login screen runs the setup
 *     assistant (Paul's choice, 7 Dec 2026). At the end it posts
 *     LOGIN_SETUP_COMPUTER, then LOGIN_SETUP_PERSON; login checks and
 *     saves it all (it stays the only program that writes accounts) and
 *     answers LOGIN_SETUP_DONE, or LOGIN_SETUP_FAILED with the reason.
 *     Setup can still be done on serial instead: Return there ends the
 *     login screen and asks the questions as text.
 *   - After first-time setup (either way), login posts LOGIN_PEOPLE_CHANGED
 *     and the login screen reads the list of people again.
 *   - Once it's on the screen, the login screen posts LOGIN_ON_SCREEN.
 *     Login then quietens the serial line (Paul's choice, 5 Dec 2026): it
 *     says GS/OS is on the screen, and Return typed there brings the
 *     serial login back. */
#ifndef LOGINWINDOW_H
#define LOGINWINDOW_H

#include "types.h"

#define LOGIN_BOX        "login"
#define LOGINWINDOW_BOX  "loginwindow"

/* The login screen to login */
#define LOGIN_CHECK          1     /* name and password */
#define LOGIN_SHUT_DOWN      2
#define LOGIN_RESTART        3
/* Login to the login screen */
#define LOGIN_OK             4     /* logged in: fade and end */
#define LOGIN_WRONG          5     /* the password doesn't match */
#define LOGIN_GO_AWAY        6     /* someone logged in on serial: fade and end */
#define LOGIN_PEOPLE_CHANGED 7     /* read the list of people again */
#define LOGIN_ON_SCREEN      8     /* the login screen is showing */
/* The window server to login, from the desktop's badge menu */
#define LOGIN_LOG_OUT        9     /* end the session (Restart and Shut Down use LOGIN_RESTART and _SHUT_DOWN) */
/* First-time setup on the screen */
#define LOGIN_SETUP_COMPUTER 10    /* the login screen to login: struct login_setup_computer */
#define LOGIN_SETUP_PERSON   11    /* the login screen to login: struct login_setup_person; do it */
#define LOGIN_SETUP_DONE     12    /* login to the login screen: all saved */
#define LOGIN_SETUP_FAILED   13    /* login to the login screen: struct login_setup_reply */
/* The screen saver to login (windowserver.h, "The desktop picture and the
 * screen saver"): the password, in a struct login_message (name unused:
 * it's always the session's own person). Login answers LOGIN_OK or
 * LOGIN_WRONG to SCREENSAVER_BOX, and on LOGIN_OK posts
 * WINDOWSERVER_UNLOCKED to the window server. */
#define LOGIN_UNLOCK         14

/* Restart and Shut Down on the desktop ask first (Paul, 8 Dec 2026).
 * The window server posts LOGIN_RESTART or LOGIN_SHUT_DOWN; in a session
 * login doesn't act on those, it starts System/endsession as the person,
 * which asks "Are you sure?". Only once they say yes does the window
 * server post one of these, and login goes ahead. */
#define LOGIN_RESTART_SURE   15
#define LOGIN_SHUT_DOWN_SURE 16
/* The window server, from the badge menu or gs_end_session: switch the
 * session to Desktop or CLI mode, and show About GS/OS 64. */
#define LOGIN_SWITCH_DESKTOP 17
#define LOGIN_SWITCH_CLI     18
#define LOGIN_ABOUT          19
/* The window server, from gs_run_in_term: open a text app (one whose
 * package.info says "text = yes", such as GS BASIC) in a new GS/Term
 * window. A struct login_run. */
#define LOGIN_RUN_IN_TERM    20
/* The window server, from the badge menu: About <App Name>. A struct
 * login_run with the app's package; login starts System/about --app. */
#define LOGIN_ABOUT_APP      21

struct login_run {
    u32  kind;                     /* LOGIN_RUN_IN_TERM */
    char path[248];                /* the APP's full path */
};

struct login_message {
    u32  kind;                     /* LOGIN_... */
    char name[32];                 /* LOGIN_CHECK */
    char password[64];             /* LOGIN_CHECK: cleared by both sides once used */
};

/* Each fits a letter (GS_MESSAGE_MAX, 256 bytes), so setup is two. */
struct login_setup_computer {
    u32  kind;                     /* LOGIN_SETUP_COMPUTER */
    char keyboard[64];             /* a layout in System/Keyboards */
    char computer[32];             /* the computer's name (GS_COMPUTER_NAME_MAX) */
    char drive[128];               /* drive 0's new name, or "" to keep it */
};

struct login_setup_person {
    u32  kind;                     /* LOGIN_SETUP_PERSON */
    char name[32];
    char password[64];             /* cleared by both sides once used */
    u32  colour;                   /* 0 to 5 */
    char picture[64];              /* in System/Pictures/People, or "" for one at random */
    char mode[8];                  /* "cli" or "desktop" */
};

struct login_setup_reply {
    u32  kind;                     /* LOGIN_SETUP_FAILED */
    i32  err;                      /* GS_ERR_... */
    char why[120];                 /* for people: "That name can't be used." */
};

#endif
