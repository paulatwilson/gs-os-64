/* Seven Music Shop oscillators share the game's own DOC. */
#include "musicshop.h"
#include "ensoniq.h"
#include "score.h"

#define COUNT(a) (int)(sizeof(a) / sizeof((a)[0]))
static const u8 pages[] = {0x10, 0x12, 0x11, 0x20};
static void tone(int voice, int wave, int pitch, int volume)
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
                    {0x80 + voice, pages[wave]},
                    {0xc0 + voice, (wave == 3 ? 32 : 0) + resolution},
                    {0x40 + voice, volume},
                    {voice, freq},
                    {0x20 + voice, freq >> 8},
                    {0xa0 + voice, pitch ? 0 : 1}};
    gs_sound_chip(regs, COUNT(regs), false);
}
static void audio_init(void)
{
    u8 wave[4096];
    for (int w = 0; w < 4; w++) {
        int size = w == 3 ? 4096 : 256;
        if (w == 3)
            gs_random(wave, size);
        for (int i = 0; i < size; i++) {
            if (w == 3) {
                if (!wave[i])
                    wave[i] = 1;
            } else if (w == 2)
                wave[i] = i < 128 ? 1 + 2 * i : 255 - 2 * (i - 128);
            else
                wave[i] = i < (w ? 128 : 64) ? 220 : 36;
        }
        gs_sound_chip_memory(pages[w] * 256, wave, size);
    }
    u8 conf[][2] = {{0xe1, 12}};
    gs_sound_chip(conf, 1, false);
    gs_sound_chip_volume(15);
}
struct track {
    const struct note *notes;
    int length, wave, volume, index;
    u64 next, off;
};
static struct track tracks[] = {{rb_lead, COUNT(rb_lead), 0, 80, 0, 0, 0},
                                {rb_bass, COUNT(rb_bass), 2, 96, 0, 0, 0},
                                {rb_plink, COUNT(rb_plink), 1, 48, 0, 0, 0},
                                {rb_hats, COUNT(rb_hats), 3, 40, 0, 0, 0}};
struct effect {
    const struct sfx_step *steps;
    int left;
    u64 next;
};
static struct effect effects[2];
static unsigned effect_index;
static struct track jingle;
static void sound(const struct sfx_step *steps, int n)
{
    effects[effect_index++ % 2] = (struct effect){steps, n, 0};
}
#define FX(name) sound(rb_sfx_##name, COUNT(rb_sfx_##name))
#define JINGLE(name) (jingle = (struct track){rb_jingle_##name, COUNT(rb_jingle_##name), 0, 80, 0, 0, 0})
static void silence(void)
{
    u8 stop[7][2];
    for (int i = 0; i < 7; i++) {
        stop[i][0] = 0xa0 + i;
        stop[i][1] = 1;
    }
    gs_sound_chip(stop, 7, false);
    memset(effects, 0, sizeof effects);
    jingle.length = 0;
    for (int i = 0; i < 4; i++) {
        tracks[i].index = 0;
        tracks[i].next = tracks[i].off = 0;
    }
}
static void play_track(struct track *t, int voice, u64 now, bool loop)
{
    if (!t->length)
        return;
    if (t->off && now >= t->off) {
        tone(voice, t->wave, 0, 0);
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
    struct note n = t->notes[t->index++];
    int duration = n.len * RB_TICK_MS;
    int pitch = n.pitch;
    if (t->wave == 3 && pitch)
        pitch = pitch == 1 ? 60 : 18;
    tone(voice, t->wave, pitch, t->volume);
    t->off = now + (t->wave == 3 ? (n.pitch == 1 ? 30 : 90) : duration * 85 / 100);
    t->next = now + duration;
}
static void audio_tick(u64 now, bool music)
{
    if (music)
        for (int i = 0; i < 4; i++)
            play_track(&tracks[i], i, now, true);
    play_track(&jingle, 6, now, false);
    for (int i = 0; i < 2; i++) {
        struct effect *e = &effects[i];
        if (!e->steps || now < e->next)
            continue;
        if (!e->left) {
            tone(4 + i, 0, 0, 0);
            e->steps = NULL;
            continue;
        }
        struct sfx_step s = *e->steps++;
        tone(4 + i, s.wave, s.pitch, 85);
        e->next = now + s.ms;
        e->left--;
    }
}
