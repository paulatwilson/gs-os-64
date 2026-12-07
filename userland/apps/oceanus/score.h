/* Oceanus: our own music and sounds. A slow, cold theme in D minor: a
 * soft triangle lead over a drone bass, with a few high plinks like ice
 * cracking far off. Notes are MIDI numbers (60 is middle C), 0 a rest;
 * lengths in ticks. */
#define OC_TICK_MS 160
struct note { u8 pitch, len; };

/* lead: triangle, quiet. 128 ticks. */
static const struct note oc_lead[] = {
    {74,8},{77,4},{81,4},{79,8},{76,8},
    {0,4},{72,4},{74,8},{69,8},{0,8},
    {74,8},{77,4},{81,4},{84,8},{81,4},{79,4},
    {77,8},{76,4},{74,4},{74,16},
    {0,8},{81,6},{79,2},{77,8},{0,8},
    {76,6},{74,2},{72,8},{69,16},
};
/* bass: triangle drone, a bar of 16 ticks each. 64 ticks. */
static const struct note oc_bass[] = { {38,16},{34,16},{41,16},{36,16} };
/* plinks: pulse, very quiet. 32 ticks. */
static const struct note oc_plink[] = { {86,1},{0,5},{81,1},{0,9},{89,1},{0,3},{86,1},{0,11} };

static const struct note oc_jingle_landed[] = { {62,2},{69,2},{74,2},{77,2},{81,8} };

struct sfx_step { u8 wave, pitch; u16 ms; };  /* wave: 0 pulse25, 1 pulse50, 2 triangle, 3 noise; noise pitch = Hz / 100 */
static const struct sfx_step oc_sfx_build[] = { {0,72,40},{0,79,70} };
static const struct sfx_step oc_sfx_demolish[] = { {3,30,60},{3,18,90} };
static const struct sfx_step oc_sfx_denied[] = { {1,50,70},{1,47,120} };
static const struct sfx_step oc_sfx_settler[] = { {2,76,70},{2,81,70},{2,88,140} };
static const struct sfx_step oc_sfx_alarm[] = { {1,84,130},{1,79,130},{1,84,130},{1,79,130} };
static const struct sfx_step oc_sfx_click[] = { {0,96,25} };
static const struct sfx_step oc_sfx_saved[] = { {2,72,50},{2,84,100} };
static const struct sfx_step oc_sfx_blast[] = { {3,14,90},{3,9,160},{3,6,260},{3,4,320} };
static const struct sfx_step oc_sfx_mend[] = { {0,67,40},{0,74,40},{0,79,90} };
static const struct sfx_step oc_sfx_season[] = { {2,69,90},{2,74,90},{2,78,90},{2,81,200} };
