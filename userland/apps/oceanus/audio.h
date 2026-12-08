/* Oceanus: sound, through Music Shop only. The theme is a MIDI file,
 * Music/Theme.mid in the package (disk/oceanus/music), which Music Shop
 * plays (common/theme.h); the jingle and the effects are the
 * game's own chip, with the shared player (common/chiptune.h). */
#include "../common/chiptune.h"
#include "../common/theme.h"
#include "score.h"

#define FX(name) chip_effect(oc_sfx_##name, CHIP_COUNT(oc_sfx_##name))
#define JINGLE(name) chip_jingle(oc_jingle_##name, CHIP_COUNT(oc_jingle_##name), 2, 80)

/* The waves into the chip (again when the game comes back to the front);
 * the theme is started the first time only, so it carries on from there. */
static void audio_init(void)
{
    static bool started;
    chip_start();
    chip_tune(NULL, 0, OC_TICK_MS);     /* no parts: the jingle's tick */
    if (!started) {
        theme_start("Oceanus");
        started = true;
    }
}

/* The effects and jingle stop; the theme carries on. */
static void silence(void)
{
    chip_silence();
}

/* Away from the front: quiet, the theme held where it is. */
static void audio_away(void)
{
    chip_silence();
    theme_wanted(false);
}

static void audio_tick(u64 now, bool music)
{
    chip_tick(now, false);
    theme_wanted(music);
}
