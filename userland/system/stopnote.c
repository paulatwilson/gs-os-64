/* stopnote: says that a program opened on the desktop has stopped
 * (docs/system-log-spec.md, "Programs that stop"; Paul's choices, 9 Dec
 * 2026).
 *
 *   stopnote PROGRAM REASON REPORT
 *
 * Login starts it, as the person and on the desktop, when the kernel
 * keeps a report of one of their programs that crashed or gave up
 * (gs_give_up). A Stop alert names the program and the reason. For
 * someone in the admin group it has Show Report, which opens Log Viewer
 * on the report (Crash Log <date> <time> <program>, which logkeeper has
 * saved in System/Logs): Log Viewer asks for the password itself, as
 * reading the logs needs admin on. Anyone else gets OK alone, since they
 * can't read System/Logs. */

#include "toolbox.h"
#include "systemlog.h"
#include "names.h"

int main(int argc, char **argv)
{
    if (argc != 4 || !tb_start())
        return 1;
    char message[GS_LOG_TEXT_MAX + 64];
    snprintf(message, sizeof(message), "%s stopped: %s", argv[1], argv[2]);
    struct gs_user_info me;
    bool admin = gs_get_user(&me) == GS_OK && (me.who & GS_WHO_CAN_ADMIN);
    int b = tb_alert(TB_STOP, message, admin ? "Show Report|OK" : "OK");
    tb_end();
    if (admin && b == 0) {
        char app[GS_PATH_MAX], report[GS_PATH_MAX];
        struct gs_names_trouble trouble;
        int err = gs_names_find("Log Viewer", app, sizeof(app), &trouble);
        if (err == GS_OK) {
            gs_log_path(argv[3], report, sizeof(report));
            char *args[] = { "Log Viewer", report, NULL };
            err = gs_spawn_on_desktop(app, 2, args);
        }
        if (err < 0)
            gs_log_warning("Couldn't open Log Viewer on %s: %s", argv[3], gs_error_text(err));
        return err < 0;
    }
    return 0;
}
