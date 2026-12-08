/* A game's theme: Music/Theme.mid in its package, a MIDI file played by
 * Music Shop (musicshop.h, "Songs"; Paul's choice, 8 Dec 2026). Shared by
 * Rex Rocket, Oceanus and Ratbags.
 *
 *   theme_start("Rex Rocket")    once: which package
 *   theme_pick("Ratbags", "Attic")   or: another song, Music/Attic.mid (a
 *                                new one stops the old; the same, nothing)
 *   theme_wanted(on)             every frame: play or hold it
 *   theme_stop()                 the next time it's wanted, from the top
 *   theme_song_ms("Rex Rocket", "Shop1")   how long a song runs, in ms
 *                                (0 if it can't be read): to play another
 *                                when one ends, as Rex's record shop does
 *
 * Held, it waits where it is and carries on from there. */
#ifndef GAME_THEME_H
#define GAME_THEME_H

#include "gs.h"
#include "musicshop.h"
#include "midi.h"

static struct {
    char path[200];                     /* empty: missing or bad, not tried again */
    char picked[200];
    enum { THEME_STOPPED, THEME_PLAYING, THEME_HELD } state;
} game_theme;

static inline void theme_start(const char *package)
{
    struct gs_volume_info volume;
    gs_volume(&volume);
    snprintf(game_theme.path, sizeof game_theme.path, "/%s/Apps/Games/%s/Music/Theme.mid", volume.name, package);
    strlcpy(game_theme.picked, game_theme.path, sizeof game_theme.picked);
    game_theme.state = THEME_STOPPED;
}

static inline void theme_stop(void);
static inline void theme_pick(const char *package, const char *song)
{
    struct gs_volume_info volume;
    char path[200];
    gs_volume(&volume);
    snprintf(path, sizeof path, "/%s/Apps/Games/%s/Music/%s.mid", volume.name, package, song);
    if (!strcmp(path, game_theme.picked))
        return;
    theme_stop();
    strlcpy(game_theme.picked, path, sizeof game_theme.picked);
    strlcpy(game_theme.path, path, sizeof game_theme.path);
}

static inline void theme_wanted(bool on)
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

static inline void theme_stop(void)
{
    if (game_theme.state != THEME_STOPPED)
        gs_song_stop();
    game_theme.state = THEME_STOPPED;
}

/* How long Music/<song>.mid in a game's package runs, start to end, in
 * ms: its ticks timed by its tempo changes. 0 if it can't be read. */
static inline u32 theme_song_ms(const char *package, const char *song)
{
    struct gs_volume_info volume;
    struct gs_file_info info;
    char path[200];
    gs_volume(&volume);
    snprintf(path, sizeof path, "/%s/Apps/Games/%s/Music/%s.mid", volume.name, package, song);
    if (gs_info(path, &info) != GS_OK || !info.size || info.size > GS_MIDI_MAX_FILE)
        return 0;
    u8 *file = malloc((usize)info.size);
    int fd = file ? gs_open(path, GS_OPEN_READ, NULL) : -1;
    bool read = fd >= 0 && gs_read(fd, file, info.size) == (i64)info.size;
    if (fd >= 0)
        gs_close(fd);
    struct gs_midi m = {0};
    u64 us = 0;
    if (read && gs_midi_parse(file, info.size, &m) == GS_OK && m.count &&
        (m.events = malloc(sizeof *m.events * m.count))) {
        m.room = m.count;
        if (gs_midi_parse(file, info.size, &m) == GS_OK) {
            u32 tick = 0, tempo = 500000;            /* a quarter note, in µs: 120 a minute until told */
            for (u32 i = 0; i <= m.count; i++) {
                u32 to = i < m.count ? m.events[i].tick : m.end;
                us += (u64)(to - tick) * tempo / m.ticks_per_quarter;
                tick = to;
                if (i < m.count && m.events[i].kind == GS_MIDI_TEMPO)
                    tempo = m.events[i].tempo;
            }
        }
        free(m.events);
    }
    free(file);
    return (u32)(us / 1000);
}

#endif
