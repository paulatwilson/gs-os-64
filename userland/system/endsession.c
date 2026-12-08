/* endsession: "Are you sure?" before the desktop restarts or shuts down
 * (Paul, 8 Dec 2026).
 *
 *   endsession restart
 *   endsession shutdown
 *
 * Restart and Shut Down in the badge menu and Scout's Special menu go to
 * the window server, then to login. In a session login doesn't act at
 * once: it starts this, as the person and on the desktop, to ask. Yes
 * sends WS_END_RESTART_SURE or WS_END_SHUT_DOWN_SURE back the same way,
 * and login goes ahead (asking programs to quit, so unsaved work can
 * still be saved). Cancel, the default, does nothing.
 *
 * Login screen's own Shut Down and Restart don't ask: nobody is logged
 * in, so nothing can be lost (desktop-spec). The shutdown and restart
 * commands ask in text. */

#include "toolbox.h"
#include "windowserver.h"

int main(int argc, char **argv)
{
    bool restart = argc == 2 && strcmp(argv[1], "restart") == 0;
    if (!restart && !(argc == 2 && strcmp(argv[1], "shutdown") == 0))
        return 1;
    if (!tb_start())
        return 1;
    int b = restart
        ? tb_alert(TB_CAUTION, "Are you sure you want to restart now?", "Restart|Cancel")
        : tb_alert(TB_CAUTION, "Are you sure you want to shut down now?", "Shut Down|Cancel");
    tb_end();
    if (b == 0)
        gs_end_session(restart ? WS_END_RESTART_SURE : WS_END_SHUT_DOWN_SURE);
    return 0;
}
