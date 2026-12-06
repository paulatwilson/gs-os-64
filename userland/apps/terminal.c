/* GS Term: a new shell in a window (System/Utilities/GS Term).
 *
 * On the desktop, opening GS Term from Apps asks login for another shell,
 * and login opens it in a GS/Term window of its own (desktop-spec, piece 4
 * step 7; Paul's choices, questions 64 and 65). GS/Term itself is a system
 * program (System/gsterm), started by login; this only asks, as newshell
 * and Ctrl-E do. In the CLI it opens another shell the same way.
 *
 * Launched on the desktop it has no console, so its messages go nowhere;
 * from a shell they show there. */

#include "gs.h"

int main(void)
{
    int err = gs_console(GS_CONSOLE_REQUEST, 0);
    if (err == GS_ERR_TOO_MANY) {
        printf(C_RED "  You have %d shells open, which is the most there can be." C_RESET "\n",
               GS_CONSOLES - 1);
        return 1;
    }
    if (err) {
        printf(C_RED "  Couldn't open a shell: %s" C_RESET "\n", gs_error_text(err));
        return 1;
    }
    return 0;
}
