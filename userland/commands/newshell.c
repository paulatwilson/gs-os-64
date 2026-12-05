/* newshell: open another shell and switch to it.
 *
 * Each shell has its own console, so programs in one keep running while
 * you use another. Login starts the shell; this just asks for it.
 * Ctrl-E does the same from anywhere, Ctrl-N goes to the next shell, and
 * the task menu (Ctrl-T) has a Shells tab.
 *
 * Its package.info (read by the Makefile):
 *   aliases = new
 *   description = Open another shell (or Ctrl-E); Ctrl-N goes to the next
 */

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
    /* Wait (briefly) for login to open it, so this shell's next prompt
     * already knows there's more than one. */
    int before = gs_console(GS_CONSOLE_STATUS, 0);
    for (int i = 0; i < 40; i++) {
        gs_sleep(50);
        if (GS_CONSOLE_OPEN(gs_console(GS_CONSOLE_STATUS, 0)) != GS_CONSOLE_OPEN(before))
            break;
    }
    return 0;
}
