/* The person's look, as Appearance chose it (Paul, 11 Dec 2026): which
 * theme of each kind, and light or dark. Read from System Settings, as
 * the window server and the Toolbox read them (settings.h), so a program
 * that draws its own controls or pictures can match them. */

#include "tb_private.h"
#include "settings.h"
#include <string.h>
#include <strings.h>

void tb_theme_name(int kind, char *out, usize size)
{
    if (!out || !size)
        return;
    const char *key, *fallback;
    switch (kind) {
    case TB_THEME_CONTROLS:  key = GS_SET_CONTROLS_THEME;  fallback = GS_DEFAULT_CONTROLS_THEME;  break;
    case TB_THEME_TITLE_BAR: key = GS_SET_TITLE_BAR_THEME; fallback = GS_DEFAULT_TITLE_BAR_THEME; break;
    case TB_THEME_POINTERS:  key = GS_SET_POINTER_THEME;   fallback = GS_DEFAULT_POINTER_THEME;   break;
    default:
        out[0] = '\0';
        return;
    }
    gs_settings *s = gs_settings_open(GS_SYSTEM_SETTINGS);
    gs_settings_text(s, key, out, size, fallback);
    gs_settings_close(s);
}

bool tb_look_light(void)
{
    char mode[16];
    gs_settings *s = gs_settings_open(GS_SYSTEM_SETTINGS);
    gs_settings_text(s, GS_SET_LIGHT_DARK, mode, sizeof(mode), "dark");
    gs_settings_close(s);
    return strcasecmp(mode, "light") == 0;
}
