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
 *   - After first-time setup on serial, login posts LOGIN_PEOPLE_CHANGED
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

struct login_message {
    u32  kind;                     /* LOGIN_... */
    char name[32];                 /* LOGIN_CHECK */
    char password[64];             /* LOGIN_CHECK: cleared by both sides once used */
};

#endif
