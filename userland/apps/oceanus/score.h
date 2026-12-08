/* Oceanus: our own jingle and sounds, for chiptune.h. The theme is a
 * MIDI file, Music/Theme.mid in the package (disk/oceanus/music), played
 * by Music Shop. Notes are MIDI numbers (60 is middle C), 0 a rest. */
#define OC_TICK_MS 160                  /* a jingle's tick */

static const struct chip_note oc_jingle_landed[] = { {62,2},{69,2},{74,2},{77,2},{81,8} };

/* Steps: wave (0 pulse 25%, 1 pulse 50%, 2 triangle, 3 noise), pitch
 * (for noise, how bright: see chiptune.h), ms. */
static const struct chip_step oc_sfx_build[] = { {0,72,40},{0,79,70} };
static const struct chip_step oc_sfx_demolish[] = { {3,30,60},{3,18,90} };
static const struct chip_step oc_sfx_denied[] = { {1,50,70},{1,47,120} };
static const struct chip_step oc_sfx_settler[] = { {2,76,70},{2,81,70},{2,88,140} };
static const struct chip_step oc_sfx_alarm[] = { {1,84,130},{1,79,130},{1,84,130},{1,79,130} };
static const struct chip_step oc_sfx_click[] = { {0,96,25} };
static const struct chip_step oc_sfx_saved[] = { {2,72,50},{2,84,100} };
static const struct chip_step oc_sfx_blast[] = { {3,14,90},{3,9,160},{3,6,260},{3,4,320} };
static const struct chip_step oc_sfx_mend[] = { {0,67,40},{0,74,40},{0,79,90} };
static const struct chip_step oc_sfx_season[] = { {2,69,90},{2,74,90},{2,78,90},{2,81,200} };
