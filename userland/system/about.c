/* about: About GS/OS 64, from the badge menu (Paul, 8 Dec 2026).
 *
 * Login starts it, as the person and on the desktop. It shows the
 * version and the computer's memory, and closes with OK.
 *
 * The version is "major.minor.build stage", such as 0.2.103 alpha. The
 * major and minor numbers and the stage are set by hand in VERSION, at
 * the top of the source; the build is the number of commits, counted by
 * the Makefile into gs_version.h. */

#include "toolbox.h"
#include "gs_version.h"

int main(void)
{
    if (!tb_start())
        return 1;
    tb_window *w = tb_new_window("About GS/OS 64", 7, 34, TB_WINDOW_CLOSE | TB_WINDOW_FIXED_SIZE);
    if (!w) {
        tb_end();
        return 1;
    }
    char line[64];
    tb_new_label(w, 1, 2, 30, "GS/OS 64");
    snprintf(line, sizeof(line), "Version %s", GS_VERSION);
    tb_new_label(w, 2, 2, 30, line);
    struct gs_system_info sys;
    if (gs_system(&sys) == GS_OK) {
        snprintf(line, sizeof(line), "Memory  %lu MB", (unsigned long)(sys.memory_total >> 20));
        tb_new_label(w, 4, 2, 30, line);
    }
    tb_control *ok = tb_new_button(w, TB_BUTTON_ROW, 0, "OK", TB_BUTTON_DEFAULT);
    tb_show_window(w);
    tb_event e;
    while (tb_next_event(&e, TB_FOREVER)) {
        if (e.kind == TB_EVENT_CLOSE || e.kind == TB_EVENT_QUIT || (e.kind == TB_EVENT_CONTROL && e.control == ok))
            break;
    }
    tb_end();
    return 0;
}
