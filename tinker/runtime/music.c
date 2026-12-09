/* MusicShop.tnkl's functions (docs/tinker-spec.md, milestone 3): sound,
 * through Music Shop, GS/OS's sound server (musicshop.h), in text and on
 * the desktop alike. Each gives back an error, as reading a file does:
 * a file that can't be played ("Notes.wav: ..."), or Music Shop itself
 * ("Music Shop: ...", when there's no sound). A program's sounds stop
 * when it ends. */

#include "runtime.h"
#include "musicshop.h"
#include <string.h>

static const char music_shop[] = "Music Shop";

/* An error from Music Shop about a file, or none. */
static struct tk_string *about_file(const struct tk_string *file, int err)
{
    return err == GS_OK ? NULL : tk_rt_gs_error(file->bytes, (usize)file->len, err);
}

/* An error from Music Shop itself, or none. */
static struct tk_string *about_server(int err)
{
    if (err == GS_ERR_NO_MEMORY)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    return err == GS_OK ? NULL : tk_rt_error_about(music_shop, sizeof(music_shop) - 1, gs_error_text(err));
}

/* A WAV file, played alongside whatever else is playing. */
struct tk_string *tinker_playSound(struct tk_string *file)
{
    return about_file(file, gs_play_sound(file->bytes, NULL));
}

/* A song, a MIDI file: one at a time, a new one taking over; with loop
 * it goes round for ever. */
struct tk_string *tinker_playSong(struct tk_string *file, i64 loop)
{
    return about_file(file, gs_play_song(file->bytes, loop != 0));
}

struct tk_string *tinker_pauseSong(i64 paused)
{
    return about_server(gs_song_pause(paused != 0));
}

struct tk_string *tinker_stopSong(void)
{
    return about_server(gs_song_stop());
}

/* Every sound of this program's playing now stops (its song goes on:
 * stopSong stops that). */
struct tk_string *tinker_stopSounds(void)
{
    return about_server(gs_sound_quiet());
}
