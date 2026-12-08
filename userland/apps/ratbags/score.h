/* Ratbags: our own jingles and sounds, for chiptune.h. The theme, "Tiptoe
 * Heist", is a MIDI file, Music/Theme.mid in the package (disk/ratbags/music),
 * played by Music Shop. Notes are MIDI numbers (60 is middle C), 0 a rest. */
#define RB_TICK_MS 100                  /* a jingle's tick, a sixteenth at 150 a minute */

static const struct chip_note rb_jingle_start[] = { {72,1},{76,1},{79,1},{84,2},{0,1},{81,1},{84,3} };
static const struct chip_note rb_jingle_clear[] = { {76,1},{79,1},{84,2},{0,1},{79,1},{84,1},{88,6} };
static const struct chip_note rb_jingle_over[] = { {76,3},{75,3},{74,3},{73,3},{64,8} };

/* Steps: wave (0 pulse 25%, 1 pulse 50%, 2 triangle, 3 noise), pitch
 * (for noise, how bright: see chiptune.h), ms. */
static const struct chip_step rb_sfx_gnaw[] = { {3,24,40},{3,0,20},{3,17,40},{3,0,20},{3,11,60} };
static const struct chip_step rb_sfx_cheese[] = { {0,88,50},{0,95,90} };
static const struct chip_step rb_sfx_trap[] = { {1,100,30},{1,103,30},{1,98,70} };
static const struct chip_step rb_sfx_bury[] = { {2,60,60},{2,55,60},{2,48,160} };
static const struct chip_step rb_sfx_zap[] = { {3,90,40},{1,30,40},{3,90,40},{1,30,90} };
static const struct chip_step rb_sfx_fall[] = { {0,86,35},{0,84,35},{0,82,35},{0,80,35},{0,78,35},{0,76,35} };
static const struct chip_step rb_sfx_caught[] = { {0,76,90},{0,75,90},{0,74,90},{0,73,90},{0,64,320} };
static const struct chip_step rb_sfx_vent[] = { {0,69,55},{0,72,55},{0,76,55},{0,81,55},{0,84,55},{0,88,55},{0,93,240} };
static const struct chip_step rb_sfx_respawn[] = { {2,72,40},{2,79,60} };
