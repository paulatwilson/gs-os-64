/* A game's theme: Music/Theme.mid in its package, a MIDI file played by
 * Music Shop (musicshop.h, "Songs"; Paul's choice, 8 Dec 2026). Shared by
 * Rex Rocket, Oceanus and Ratbags.
 *
 *   theme_start("Rex Rocket")    once: which package
 *   theme_wanted(on)             every frame: play or hold it
 *   theme_stop()                 the next time it's wanted, from the top
 *
 * Held, it waits where it is and carries on from there. */
#ifndef GAME_THEME_H
#define GAME_THEME_H

#include "gs.h"
#include "musicshop.h"

static struct {
    char path[200];
    enum { THEME_STOPPED, THEME_PLAYING, THEME_HELD } state;
} game_theme;

static void theme_start(const char *package)
{
    struct gs_volume_info volume;
    gs_volume(&volume);
    snprintf(game_theme.path, sizeof game_theme.path, "/%s/Apps/Games/%s/Music/Theme.mid", volume.name, package);
    game_theme.state = THEME_STOPPED;
}

static void theme_wanted(bool on)
{
    if (on && game_theme.state == THEME_STOPPED) {
        if (game_theme.path[0] && gs_play_song(game_theme.path, true) == GS_OK)
            game_theme.state = THEME_PLAYING;
        else
            game_theme.path[0] = '\0';               /* missing or bad: not tried every frame */
    } else if (on && game_theme.state == THEME_HELD) {
        gs_song_pause(false);
        game_theme.state = THEME_PLAYING;
    } else if (!on && game_theme.state == THEME_PLAYING) {
        gs_song_pause(true);
        game_theme.state = THEME_HELD;
    }
}

static void theme_stop(void)
{
    if (game_theme.state != THEME_STOPPED)
        gs_song_stop();
    game_theme.state = THEME_STOPPED;
}

#endif
