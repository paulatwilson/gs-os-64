/* Chip tunes for games: tunes and sound effects on the game's own Ensoniq
 * chip, through Music Shop (musicshop-spec.md). Shared, so a game only
 * writes its notes. Rex Rocket uses it; Ratbags and Oceanus have older
 * copies of the same code that could move here.
 *
 * Four waves are loaded into the chip: 0 pulse 25%, 1 pulse 50%,
 * 2 triangle, 3 noise. Voices 0 to 3 play the tune's parts, 4 and 5 the
 * effects (a new effect takes the older voice), 6 a jingle (a short tune
 * that plays once, over the music).
 *
 * Notes are MIDI pitches (60 = middle C), 0 a rest, with a length in
 * ticks. On the noise wave, pitch 1 is a hi-hat tick and 2 a snare. In an
 * effect step, a noise pitch is its rate in hundreds of Hz. */
#ifndef GAME_CHIPTUNE_H
#define GAME_CHIPTUNE_H

#include "gs.h"
#include "musicshop.h"
#include "ensoniq.h"

#define CHIP_COUNT(a) (int)(sizeof(a) / sizeof((a)[0]))

struct chip_note { u8 pitch, len; };
struct chip_step { u8 wave, pitch; u16 ms; };

struct chip_part {
    const struct chip_note *notes;
    int length, wave, volume;
    int index;                          /* the player's own: */
    u64 next, off;
};

enum { CHIP_PARTS = 4, CHIP_EFFECTS = 2, CHIP_JINGLE_VOICE = 6 };

static struct {
    struct chip_part parts[CHIP_PARTS];
    int part_count, tick_ms;
    struct chip_part jingle;
    struct { const struct chip_step *steps; int left; u64 next; } effects[CHIP_EFFECTS];
    unsigned effect_turn;
} chip;

static const u8 chip_pages[] = {0x10, 0x12, 0x11, 0x20};

static void chip_tone(int voice, int wave, int pitch, int volume)
{
    double hz = 440;
    for (int i = 69; i < pitch; i++)
        hz *= 1.05946309436;
    for (int i = pitch; i < 69; i++)
        hz /= 1.05946309436;
    if (wave == 3)
        hz = pitch * 100;
    double f = hz * 131072.0 * 9 / DOC_CLOCK / (wave == 3 ? 16 : 1);
    int resolution = 0;
    while (resolution < 7 && f < 32767) {
        f *= 2;
        resolution++;
    }
    unsigned freq = f > 65535 ? 65535 : (unsigned)(f + .5);
    u8 regs[][2] = {{0xa0 + voice, 1},
                    {0x80 + voice, chip_pages[wave]},
                    {0xc0 + voice, (wave == 3 ? 32 : 0) + resolution},
                    {0x40 + voice, volume},
                    {voice, freq},
                    {0x20 + voice, freq >> 8},
                    {0xa0 + voice, pitch ? 0 : 1}};
    gs_sound_chip(regs, CHIP_COUNT(regs), false);
}

/* Load the waves. Call at the start, and again when the game comes back
 * to the front (gs_sound_quiet in between is fine). */
static void chip_start(void)
{
    static u8 wave[4096];
    for (int w = 0; w < 4; w++) {
        int size = w == 3 ? 4096 : 256;
        if (w == 3)
            gs_random(wave, size);
        for (int i = 0; i < size; i++) {
            if (w == 3) {
                if (!wave[i])
                    wave[i] = 1;            /* 0 stops a voice on the chip */
            } else if (w == 2)
                wave[i] = i < 128 ? 1 + 2 * i : 255 - 2 * (i - 128);
            else
                wave[i] = i < (w ? 128 : 64) ? 220 : 36;
        }
        gs_sound_chip_memory(chip_pages[w] * 256, wave, size);
    }
    u8 conf[][2] = {{0xe1, 12}};            /* 7 voices */
    gs_sound_chip(conf, 1, false);
    gs_sound_chip_volume(15);
}

/* The tune: up to four parts, all `tick_ms` a tick. Starts from the top. */
static void chip_tune(const struct chip_part *parts, int count, int tick_ms)
{
    chip.part_count = count > CHIP_PARTS ? CHIP_PARTS : count;
    for (int i = 0; i < chip.part_count; i++) {
        chip.parts[i] = parts[i];
        chip.parts[i].index = 0;
        chip.parts[i].next = chip.parts[i].off = 0;
    }
    chip.tick_ms = tick_ms;
}

/* Everything off, and the tune back to its start. */
static void chip_silence(void)
{
    u8 stop[7][2];
    for (int i = 0; i < 7; i++) {
        stop[i][0] = 0xa0 + i;
        stop[i][1] = 1;
    }
    gs_sound_chip(stop, 7, false);
    memset(chip.effects, 0, sizeof chip.effects);
    chip.jingle.length = 0;
    for (int i = 0; i < chip.part_count; i++) {
        chip.parts[i].index = 0;
        chip.parts[i].next = chip.parts[i].off = 0;
    }
}

static void chip_effect(const struct chip_step *steps, int n)
{
    int i = chip.effect_turn++ % CHIP_EFFECTS;
    chip.effects[i].steps = steps;
    chip.effects[i].left = n;
    chip.effects[i].next = 0;
}

static void chip_jingle(const struct chip_note *notes, int n, int wave, int volume)
{
    chip.jingle = (struct chip_part){notes, n, wave, volume, 0, 0, 0};
}

static void chip_play_part(struct chip_part *t, int voice, u64 now, bool loop)
{
    if (!t->length)
        return;
    if (t->off && now >= t->off) {
        chip_tone(voice, t->wave, 0, 0);
        t->off = 0;
    }
    if (now < t->next)
        return;
    if (t->index == t->length) {
        if (!loop) {
            t->length = 0;
            return;
        }
        t->index = 0;
    }
    struct chip_note n = t->notes[t->index++];
    int duration = n.len * chip.tick_ms;
    int pitch = n.pitch;
    if (t->wave == 3 && pitch)
        pitch = pitch == 1 ? 60 : 18;
    if (pitch)
        chip_tone(voice, t->wave, pitch, t->volume);
    t->off = now + (t->wave == 3 ? (n.pitch == 1 ? 30 : 90) : duration * 85 / 100);
    t->next = now + duration;
}

/* Call often (every frame). `music`: play the tune; effects and jingles
 * play either way. */
static void chip_tick(u64 now, bool music)
{
    if (music)
        for (int i = 0; i < chip.part_count; i++)
            chip_play_part(&chip.parts[i], i, now, true);
    chip_play_part(&chip.jingle, CHIP_JINGLE_VOICE, now, false);
    for (int i = 0; i < CHIP_EFFECTS; i++) {
        typeof(chip.effects[0]) *e = &chip.effects[i];
        if (!e->steps || now < e->next)
            continue;
        if (!e->left) {
            chip_tone(4 + i, 0, 0, 0);
            e->steps = NULL;
            continue;
        }
        struct chip_step s = *e->steps++;
        chip_tone(4 + i, s.wave, s.pitch, 85);
        e->next = now + s.ms;
        e->left--;
    }
}

#endif
