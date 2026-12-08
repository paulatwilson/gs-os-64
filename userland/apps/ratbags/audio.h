/* Ratbags: sound, through Music Shop only.
 *
 * Music: MIDI files in the package's Music folder (disk/ratbags/music),
 * played by Music Shop (common/theme.h). The title has the theme,
 * "Tiptoe Heist"; each house has a soft mood piece under the play, by
 * what kind of house it is (house_music).
 *
 * Effects and jingles: WAV files in the package's Sounds folder, built
 * by tools/build-sounds.py from their recipes in sounds/ratbags/: plucks,
 * bells, squeaks, crunches, a slide whistle, a cat. Music Shop mixes up
 * to eight of them at once, over the music. */
#include "../common/theme.h"

static const char *const house_music[6] = {
    "Larder",                           /* 1 The Larder: tiptoe on the shelves */
    "Wiring",                           /* 2 Copper Run: humming copper */
    "Creep",                            /* 3 The Stud Wall: creeping along */
    "Wiring",                           /* 4 Live Wiring */
    "Creep",                            /* 5 Trapdoors */
    "Attic",                            /* 6 The Attic: a music box under the rafters */
};

static char sounds_at[200];

static void play(const char *name)
{
    char path[240];
    snprintf(path, sizeof path, "%s/%s.wav", sounds_at, name);
    gs_play_sound(path, NULL);
}
#define FX(name) play(#name)
#define JINGLE(name) play("jingle-" #name)

static void audio_init(void)
{
    struct gs_volume_info volume;
    gs_volume(&volume);
    snprintf(sounds_at, sizeof sounds_at, "/%s/Apps/Games/Ratbags/Sounds", volume.name);
}

/* Everything stops: effects, jingles and music. The music starts again
 * from the top when it's next wanted (caught, cleared, a new house). */
static void silence(void)
{
    theme_stop();
    gs_sound_quiet();
}

/* Every frame: the song for where we are (the title's, or this house's),
 * playing or held. */
static void audio_tick(bool title_scene, int house, bool music)
{
    theme_pick("Ratbags", title_scene || house < 1 || house > 6 ? "Theme" : house_music[house - 1]);
    theme_wanted(music);
}
