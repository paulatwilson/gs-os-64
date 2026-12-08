/* Ratbags: sound, through Music Shop only. The theme, "Tiptoe Heist", is
 * a MIDI file, Music/Theme.mid in the package (disk/ratbags/music), which
 * Music Shop plays (common/theme.h); the jingles and effects are the
 * game's own chip, with the shared player (common/chiptune.h). */
#include "../common/chiptune.h"
#include "../common/theme.h"
#include "score.h"

#define FX(name) chip_effect(rb_sfx_##name, CHIP_COUNT(rb_sfx_##name))
#define JINGLE(name) chip_jingle(rb_jingle_##name, CHIP_COUNT(rb_jingle_##name), 0, 80)

/* The waves into the chip (again when the game comes back to the front). */
static void audio_init(void)
{
    chip_start();
    chip_tune(NULL, 0, RB_TICK_MS);     /* no parts: the jingles' tick */
    if (!game_theme.path[0] && game_theme.state == THEME_STOPPED)
        theme_start("Ratbags");
}

/* The effects and jingles stop, and the theme starts again from the top
 * when it's next wanted (caught, cleared, a new house). */
static void silence(void)
{
    chip_silence();
    theme_stop();
}

static void audio_tick(u64 now, bool music)
{
    chip_tick(now, false);
    theme_wanted(music);
}
