/* desktop: switch from CLI mode to the desktop, with Scout (Paul, 8 Dec 2026).
 *
 * Login ends the session as Log Out does (programs are asked to quit, so
 * they can save), then starts it again in Desktop mode without asking for
 * the password. Your Start In setting doesn't change: next login is as
 * before. The badge menu's Switch to CLI goes back.
 *
 * It goes through the window server (gs_end_session), which only takes it
 * from the session's own person, as with Log Out.
 *
 * Its package.info (read by the Makefile):
 *   description = Switch from CLI mode to the desktop
 */

#include "gs.h"
#include "windowserver.h"

int main(int argc, char **argv)
{
    (void)argv;
    if (argc > 1) {
        printf("Usage: desktop\n");
        return 1;
    }
    struct gs_screen_info screen;
    if (gs_display_size(&screen) != GS_OK) {
        printf(C_RED "  There's no desktop here: it needs a screen." C_RESET "\n");
        return 1;
    }
    int err = gs_end_session(WS_END_DESKTOP);
    if (err) {
        printf(C_RED "  Couldn't switch to the desktop: %s" C_RESET "\n", gs_error_text(err));
        return 1;
    }
    printf("  Switching to the desktop...\n");
    return 0;
}
