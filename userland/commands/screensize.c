/* screensize: the computer's screen size (Paul, 8 Dec 2026).
 *
 *   screensize           the screen now, and the setting
 *   screensize 1080p     1920 by 1080 dots
 *   screensize 2K        2560 by 1440
 *   screensize 4K        3840 by 2160
 *
 * It's the computer's, for everyone, so changing it needs admin on:
 * addo screensize 2K (System Settings' Display panel does that for you).
 * It counts from the next restart: the kernel reads it at start-up, and
 * QEMU's window takes the new size. Dots per point don't change, so
 * everything stays the same size and as sharp; a bigger screen just has
 * more room.
 *
 * Its package.info (read by the Makefile):
 *   description = Show or set the screen size
 */

#include "gs.h"
#include "settings.h"
#include <string.h>

static const char *const sizes[] = { "1080p", "2K", "4K" };
#define SIZES 3

int main(int argc, char **argv)
{
    if (argc > 2) {
        printf("Usage: screensize [1080p | 2K | 4K]\n");
        return 1;
    }
    int pick = -1;
    if (argc == 2) {
        for (int i = 0; i < SIZES; i++)
            if (strcasecmp(argv[1], sizes[i]) == 0)
                pick = i;
        if (pick < 0) {
            printf("Usage: screensize [1080p | 2K | 4K]\n");
            return 1;
        }
    }
    gs_settings *s = gs_settings_open_system();
    if (!s) {
        printf(C_RED "  Couldn't read the computer's settings." C_RESET "\n");
        return 1;
    }
    char now[16];
    gs_settings_text(s, GS_SET_SCREEN_SIZE, now, sizeof(now), "");

    if (pick < 0) {
        struct gs_screen_info screen;
        if (gs_display_size(&screen) == GS_OK)
            printf("  The screen is %u by %u, %u dot%s a point.\n", screen.width, screen.height,
                   screen.scale, screen.scale == 1 ? "" : "s");
        else
            printf("  There's no screen here.\n");
        if (now[0])
            printf("  Screen size setting: %s.\n", now);
        else
            printf("  No screen size setting: the display's own size.\n");
        gs_settings_close(s);
        return 0;
    }

    gs_settings_set_text(s, GS_SET_SCREEN_SIZE, sizes[pick]);
    int err = gs_settings_save(s);
    gs_settings_close(s);
    if (err == GS_ERR_DENIED) {
        printf(C_RED "  Only an admin can change the screen size. Type: addo screensize %s" C_RESET "\n",
               sizes[pick]);
        return 1;
    }
    if (err) {
        printf(C_RED "  Couldn't save it: %s" C_RESET "\n", gs_error_text(err));
        return 1;
    }
    printf("  The screen will be %s from the next restart.\n", sizes[pick]);
    return 0;
}
