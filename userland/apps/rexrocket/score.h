/* Rex Rocket's jingles and sound effects (our own), for chiptune.h.
 * The theme is a MIDI file, Music/Theme.mid in the package
 * (disk/rexrocket/music), played by Music Shop. */
#define RR_TICK_MS 100                  /* a jingle's tick, a sixteenth at 150 a minute */

static const struct chip_note rr_jingle_start[] = { {64,1},{67,1},{71,1},{76,3},{0,1},{74,1},{76,4} };
static const struct chip_note rr_jingle_clear[] = { {76,1},{79,1},{83,1},{88,2},{0,1},{83,1},{88,1},{91,6} };
static const struct chip_note rr_jingle_dead[] = { {71,2},{70,2},{69,2},{68,2},{59,8} };
static const struct chip_note rr_jingle_win[] = { {76,2},{79,2},{83,2},{88,4},{86,2},{88,2},{91,2},{95,8} };

static const struct chip_step rr_sfx_jump[] = { {2,60,25},{2,67,25},{2,72,35} };
static const struct chip_step rr_sfx_shot[] = { {3,80,15},{0,96,20},{0,91,20},{0,86,20} };
static const struct chip_step rr_sfx_hit[] = { {1,52,25},{3,40,25} };
static const struct chip_step rr_sfx_boom[] = { {3,40,40},{3,24,60},{3,14,80},{3,8,120} };
static const struct chip_step rr_sfx_pickup[] = { {0,84,40},{0,88,40},{0,91,70} };
static const struct chip_step rr_sfx_floppy[] = { {0,91,30},{0,96,50} };
static const struct chip_step rr_sfx_hurt[] = { {1,47,60},{1,42,100} };
static const struct chip_step rr_sfx_key[] = { {0,79,50},{0,83,50},{0,86,50},{0,91,100} };
static const struct chip_step rr_sfx_door[] = { {2,40,60},{2,47,60},{2,52,80} };
static const struct chip_step rr_sfx_crate[] = { {3,50,30},{2,55,30},{2,50,50} };
static const struct chip_step rr_sfx_shove[] = { {3,6,90},{3,5,90} };
static const struct chip_step rr_sfx_thud[] = { {3,3,40},{2,31,60} };
static const struct chip_step rr_sfx_zap[] = { {1,40,30},{1,35,40} };
static const struct chip_step rr_sfx_spring[] = { {2,55,20},{2,62,20},{2,69,20},{2,76,30} };
