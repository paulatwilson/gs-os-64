/* gmsynth.h: playing a MIDI song (midi.h) on an Ensoniq chip of its own
 * (ensoniq.h), with General MIDI's instruments built in (Paul's choice,
 * 8 Dec 2026). Music Shop plays songs with it; kept in a header, as the
 * chip is, so the same code can be tested on Linux.
 *
 * The chip has six waves in its memory: pulse 25%, pulse 50% (square),
 * triangle, saw, sine and an organ (sine with its octave and twelfth),
 * 256 bytes each, and 4 KB of noise. Each of General MIDI's 128
 * instruments is one of them with an envelope (how fast it comes in,
 * falls to the level it holds, and dies away when let go). Channel 10
 * is the drums, by the standard's drum notes. The standard's sound
 * effects play as ours: Seashore is wind, Helicopter a rocket rising,
 * Gunshot a laser, Bird Tweet an ice plink.
 *
 * Time moves a millisecond at a time: the events due are played, each
 * voice's envelope and slide moved on and its registers written, then
 * the chip makes that millisecond's samples. So notes land to the
 * millisecond, wherever the song is played from.
 *
 * The includer gives u8 to u64, memset, sinf and pow (or the libgs
 * equivalents), and has included ensoniq.h and midi.h. */
#ifndef GMSYNTH_H
#define GMSYNTH_H

#define GM_VOICES 16                    /* on the song's chip */
#define GM_DRUMS  9                     /* channel 10 */

enum { GW_PULSE25, GW_PULSE50, GW_TRIANGLE, GW_SAW, GW_SINE, GW_ORGAN, GW_NOISE };
static const u8 gm_wave_page[] = { 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x20 };

/* An instrument: its wave; attack, decay and release in ms; the level it
 * holds (of 100); how loud (of 100); octaves up or down; a slide in
 * semitones a second (for noise: brightness a second). */
struct gm_inst { u8 wave; u16 attack, decay; u8 sustain; u16 release; u8 gain; signed char octave; short slide; };

/* By General MIDI's families of eight. */
static const struct gm_inst gm_family[16] = {
    { GW_PULSE25,   2, 600,  30, 200,  80, 0, 0 },    /* 0 piano */
    { GW_SINE,      1, 500,   0, 400, 100, 0, 0 },    /* 8 bells: celesta, glockenspiel, vibes */
    { GW_ORGAN,    10,   0, 100,  80,  70, 0, 0 },    /* 16 organ */
    { GW_PULSE25,   2, 400,  40, 150,  75, 0, 0 },    /* 24 guitar */
    { GW_TRIANGLE,  3, 300,  85,  60, 100, 0, 0 },    /* 32 bass */
    { GW_SAW,     120,   0, 100, 300,  55, 0, 0 },    /* 40 strings */
    { GW_SAW,     150,   0, 100, 400,  50, 0, 0 },    /* 48 ensemble */
    { GW_PULSE50,  30, 200,  85, 100,  65, 0, 0 },    /* 56 brass */
    { GW_PULSE25,  20,   0, 100,  80,  70, 0, 0 },    /* 64 reed */
    { GW_TRIANGLE, 40,   0, 100, 120,  90, 0, 0 },    /* 72 pipe: flute, ocarina */
    { GW_PULSE50,   2,   0, 100,  60,  70, 0, 0 },    /* 80 synth lead */
    { GW_TRIANGLE,200,   0, 100, 600,  80, 0, 0 },    /* 88 synth pad */
    { GW_SINE,    100, 400,  70, 800,  80, 0, 0 },    /* 96 synth effects */
    { GW_PULSE25,   2, 300,  20, 150,  75, 0, 0 },    /* 104 ethnic: banjo, sitar */
    { GW_SINE,      1, 250,   0, 150, 100, 0, 0 },    /* 112 percussive */
    { GW_NOISE,    20,   0, 100, 200,  50, 0, 0 },    /* 120 sound effects (below) */
};

/* Where an instrument differs from its family. */
static const struct { u8 program; struct gm_inst inst; } gm_special[] = {
    { 81,  { GW_SAW,       2,   0, 100,  60,  60, 0, 0 } },        /* saw lead */
    { 82,  { GW_TRIANGLE,  2,   0, 100,  60,  90, 0, 0 } },        /* calliope lead */
    { 83,  { GW_PULSE25,   2,   0, 100,  60,  70, 0, 0 } },        /* chiff lead */
    { 84,  { GW_PULSE25,   2, 300,  70,  80,  75, 0, 0 } },        /* charang */
    { 87,  { GW_PULSE25,   2,   0, 100,  60,  70, 0, 0 } },        /* bass and lead */
    { 38,  { GW_PULSE25,   2, 250,  70,  60,  70, 0, 0 } },        /* synth bass 1 */
    { 39,  { GW_SAW,       2, 250,  70,  60,  60, 0, 0 } },        /* synth bass 2 */
    { 29,  { GW_PULSE50,   2, 300,  70, 100,  65, 0, 0 } },        /* overdriven guitar */
    { 30,  { GW_PULSE50,   2, 300,  80, 100,  65, 0, 0 } },        /* distortion guitar */
    { 120, { GW_NOISE,     1,  60,   0,  40,  40, 0, 0 } },        /* fret noise: a scratch */
    { 121, { GW_NOISE,   200,   0,  80, 400,  35, 0, 0 } },        /* breath */
    { 122, { GW_NOISE,   600,   0, 100, 900,  45, 0, 3 } },        /* seashore: wind */
    { 123, { GW_SINE,      1, 120,   0,  60, 100, 1, 0 } },        /* bird tweet: an ice plink */
    { 124, { GW_PULSE50,   1,   0, 100,  20,  70, 0, 0 } },        /* telephone: a robot's bleep */
    { 125, { GW_NOISE,    30,   0, 100, 200,  45, 0, 30 } },       /* helicopter: a rocket rising */
    { 126, { GW_NOISE,    60,   0, 100, 300,  40, 0, 0 } },        /* applause: a hiss */
    { 127, { GW_PULSE25,   1, 160,   0,  20,  85, 0, -120 } },     /* gunshot: a laser zap */
    /* Plucked and blown, as their names say (Ratbags' mood music): */
    { 10,  { GW_SINE,      1, 900,   0, 500, 100, 1, 0 } },        /* music box: a high ting, long */
    { 32,  { GW_TRIANGLE,  2, 500,   0, 120, 100, 0, 0 } },        /* acoustic bass: plucked, not bowed */
    { 45,  { GW_TRIANGLE,  1, 220,   0,  80, 100, 0, 0 } },        /* pizzicato strings: a pluck */
    { 71,  { GW_PULSE50,  30,   0, 100, 100,  55, 0, 0 } },        /* clarinet: square, its odd partials */
};

/* The drums, by note (35 to 81): a wave, a note (for noise, how bright),
 * how long it rings (ms), how loud, and a slide (semitones a second). */
struct gm_drum { u8 wave, pitch; u16 ring; u8 gain; short slide; };
static struct gm_drum gm_drum_for(int note)
{
    switch (note) {
    case 35: case 36: return (struct gm_drum){ GW_TRIANGLE, 50, 90, 100, -300 };   /* kick: drops */
    case 37:          return (struct gm_drum){ GW_NOISE, 40, 25, 60, 0 };          /* side stick: a crack */
    case 38: case 40: return (struct gm_drum){ GW_NOISE, 22, 110, 70, -60 };       /* snare */
    case 39:          return (struct gm_drum){ GW_NOISE, 30, 70, 60, 0 };          /* clap */
    case 41: case 43: return (struct gm_drum){ GW_TRIANGLE, 45, 160, 90, -60 };    /* low toms */
    case 45: case 47: return (struct gm_drum){ GW_TRIANGLE, 52, 140, 90, -60 };    /* mid toms */
    case 48: case 50: return (struct gm_drum){ GW_TRIANGLE, 59, 120, 90, -60 };    /* high toms */
    case 42: case 44: return (struct gm_drum){ GW_NOISE, 60, 30, 45, 0 };          /* closed hi-hat */
    case 46:          return (struct gm_drum){ GW_NOISE, 70, 160, 40, 0 };         /* open hi-hat */
    case 49: case 52: case 55: case 57:
                      return (struct gm_drum){ GW_NOISE, 48, 600, 45, -20 };       /* crashes */
    case 51: case 53: case 59:
                      return (struct gm_drum){ GW_NOISE, 52, 250, 35, 0 };         /* rides */
    case 54: case 69: case 70: case 82:
                      return (struct gm_drum){ GW_NOISE, 16, 70, 40, 0 };          /* shakers: soft, dark */
    default:          return (struct gm_drum){ GW_NOISE, 30, 60, 45, 0 };
    }
}

enum { GM_ATTACK, GM_DECAY, GM_HOLD, GM_RELEASE };

struct gm_voice {
    bool on;                            /* sounding (or dying away) */
    bool held;                          /* the key's still down (drums: always) */
    u8 stage;                           /* GM_ATTACK... */
    u8 channel, note;
    struct gm_inst inst;
    float level;                        /* the envelope, 0 to 1 */
    float pitch;                        /* a note, or for noise how bright */
    float loud;                         /* velocity, 0 to 1 */
    u32 age;
};

struct gm_song {
    struct doc chip;
    struct gs_midi midi;
    u32 next;                           /* the next event */
    double tick, ticks_a_ms;
    u32 ms_at;                          /* ms played */
    int left;                           /* samples of this millisecond still to make */
    double phase;                       /* chip steps owed */
    bool loop, playing;
    struct { u8 program, volume, expression; float bend; } ch[16];
    struct gm_voice v[GM_VOICES];
    u32 age;
};

static void gm_waves(struct doc *d)
{
    for (int w = 0; w < GW_NOISE; w++)
        for (int i = 0; i < 256; i++) {
            float x = i / 256.0f, s;
            switch (w) {
            case GW_PULSE25:  s = x < .25f ? .8f : -.8f; break;
            case GW_PULSE50:  s = x < .5f ? .8f : -.8f; break;
            case GW_TRIANGLE: s = x < .5f ? 4 * x - 1 : 3 - 4 * x; break;
            case GW_SAW:      s = 2 * x - 1; break;
            case GW_SINE:     s = sinf(6.2831853f * x); break;
            default:          s = (sinf(6.2831853f * x) + .5f * sinf(12.566371f * x) +
                                   .3f * sinf(18.849556f * x)) / 1.45f; break;
            }
            int b = 128 + (int)(s * 126);
            d->ram[gm_wave_page[w] * 256 + i] = (u8)(b < 1 ? 1 : b > 255 ? 255 : b);
        }
    u32 r = 0x2545f491;                 /* the noise: never 0, which stops a voice */
    for (int i = 0; i < 4096; i++) {
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        u8 b = (u8)(r >> 24);
        d->ram[gm_wave_page[GW_NOISE] * 256 + i] = b ? b : 1;
    }
}

/* Starts `m` (its events are the song's own from now on). */
static void gm_start(struct gm_song *s, const struct gs_midi *m, bool loop)
{
    memset(s, 0, sizeof(*s));
    doc_reset(&s->chip);
    s->chip.reg[0xE1] = (GM_VOICES - 1) * 2;
    gm_waves(&s->chip);
    s->midi = *m;
    s->loop = loop;
    s->playing = true;
    s->ticks_a_ms = m->ticks_per_quarter / 500.0;    /* 120 a minute until told */
    for (int c = 0; c < 16; c++) {
        s->ch[c].volume = 100;
        s->ch[c].expression = 127;
    }
}

static struct gm_inst gm_instrument(int program)
{
    for (usize i = 0; i < sizeof(gm_special) / sizeof(gm_special[0]); i++)
        if (gm_special[i].program == program)
            return gm_special[i].inst;
    return gm_family[(program & 127) / 8];
}

/* The chip's frequency for a byte of the wave every 1/`rate` s. */
static void gm_frequency(struct doc *d, int o, double rate, int size)
{
    double f = 0;
    int res = 7;
    for (; res >= 0; res--) {
        f = rate * (double)(1u << (9 + res - size)) / doc_rate(d);
        if (f <= 65535)
            break;
    }
    if (res < 0) { res = 0; f = 65535; }
    unsigned n = (unsigned)(f + .5);
    d->reg[0xC0 + o] = (u8)(size << 3 | res);
    d->reg[o] = (u8)n;
    d->reg[0x20 + o] = (u8)(n >> 8);
}

static void gm_voice_write(struct gm_song *s, int o)
{
    struct gm_voice *v = &s->v[o];
    struct doc *d = &s->chip;
    if (!v->on) {
        d->reg[0xA0 + o] = 1;
        return;
    }
    bool noise = v->inst.wave == GW_NOISE;
    if (noise) {
        float b = v->pitch < 1 ? 1 : v->pitch > 80 ? 80 : v->pitch;
        gm_frequency(d, o, b * 1000.0, 4);           /* a byte of noise every 1/(1000 b) s */
    } else {
        float n = v->pitch + 12 * v->inst.octave + (v->channel == GM_DRUMS ? 0 : s->ch[v->channel].bend);
        gm_frequency(d, o, 440.0 * pow(2, (n - 69) / 12.0) * 256, 0);
    }
    d->reg[0x80 + o] = gm_wave_page[v->inst.wave];
    float vol = v->level * v->loud * v->inst.gain / 100.0f *
                s->ch[v->channel].volume / 127.0f * s->ch[v->channel].expression / 127.0f;
    int r = (int)(vol * 200);
    d->reg[0x40 + o] = (u8)(r > 255 ? 255 : r);
}

static void gm_note_off(struct gm_song *s, int channel, int note)
{
    if (channel == GM_DRUMS)
        return;                         /* drums ring out by themselves */
    for (int o = 0; o < GM_VOICES; o++)
        if (s->v[o].on && s->v[o].held && s->v[o].channel == channel && s->v[o].note == note)
            s->v[o].held = false;
}

static void gm_note_on(struct gm_song *s, int channel, int note, int velocity)
{
    gm_note_off(s, channel, note);
    int o = -1;                         /* a free voice, else the one dying away longest, else the oldest */
    for (int i = 0; i < GM_VOICES && o < 0; i++)
        if (!s->v[i].on)
            o = i;
    for (int i = 0; i < GM_VOICES && o < 0; i++)
        if (!s->v[i].held && (o < 0 || s->v[i].age < s->v[o].age))
            o = i;
    if (o < 0) {
        o = 0;
        for (int i = 1; i < GM_VOICES; i++)
            if (s->v[i].age < s->v[o].age)
                o = i;
    }
    struct gm_voice *v = &s->v[o];
    *v = (struct gm_voice){ .on = true, .held = true, .stage = GM_ATTACK, .channel = (u8)channel,
                            .note = (u8)note, .pitch = (float)note, .loud = velocity / 127.0f,
                            .age = ++s->age };
    if (channel == GM_DRUMS) {
        struct gm_drum dr = gm_drum_for(note);
        v->inst = (struct gm_inst){ dr.wave, 0, dr.ring, 0, 0, dr.gain, 0, dr.slide };
        v->pitch = dr.pitch;
    } else {
        v->inst = gm_instrument(s->ch[channel].program);
        if (v->inst.wave == GW_NOISE)   /* noise: higher notes brighter */
            v->pitch = 3 + (note - 36) * 0.95f;
    }
    s->chip.acc[o] = 0;
    s->chip.reg[0xA0 + o] = 0;          /* free-run */
    gm_voice_write(s, o);
}

static void gm_event(struct gm_song *s, const struct gs_midi_event *e)
{
    switch (e->kind) {
    case GS_MIDI_NOTE_ON:  gm_note_on(s, e->channel, e->a, e->b); break;
    case GS_MIDI_NOTE_OFF: gm_note_off(s, e->channel, e->a); break;
    case GS_MIDI_PROGRAM:  s->ch[e->channel].program = e->a; break;
    case GS_MIDI_BEND:     s->ch[e->channel].bend = ((e->b << 7 | e->a) - 8192) / 4096.0f; break;
    case GS_MIDI_TEMPO:    s->ticks_a_ms = s->midi.ticks_per_quarter * 1000.0 / e->tempo; break;
    case GS_MIDI_CONTROL:
        if (e->a == 7)
            s->ch[e->channel].volume = e->b;
        else if (e->a == 11)
            s->ch[e->channel].expression = e->b;
        else if (e->a == 120 || e->a == 123)      /* all sound off, all notes off */
            for (int o = 0; o < GM_VOICES; o++)
                if (s->v[o].channel == e->channel && e->channel != GM_DRUMS)
                    s->v[o].held = false;
        break;
    }
}

/* One millisecond of the song: events, envelopes, registers. */
static void gm_ms(struct gm_song *s)
{
    const struct gs_midi *m = &s->midi;
    while (s->playing && s->next < m->count && m->events[s->next].tick <= s->tick)
        gm_event(s, &m->events[s->next++]);
    s->tick += s->ticks_a_ms;
    if (s->tick >= m->loop_end && s->playing) {
        if (s->loop && m->loop_end > m->loop_start) {
            for (int o = 0; o < GM_VOICES; o++)
                if (s->v[o].channel != GM_DRUMS)
                    s->v[o].held = false;
            s->tick -= m->loop_end - m->loop_start;
            for (s->next = 0; s->next < m->count && m->events[s->next].tick < m->loop_start; s->next++)
                ;
        } else if (s->tick >= m->end) {
            s->playing = false;         /* once through: it rings out */
        }
    }
    for (int o = 0; o < GM_VOICES; o++) {
        struct gm_voice *v = &s->v[o];
        if (!v->on)
            continue;
        const struct gm_inst *in = &v->inst;
        float hold = in->sustain / 100.0f;
        if (!v->held && v->stage != GM_RELEASE)
            v->stage = GM_RELEASE;
        switch (v->stage) {
        case GM_ATTACK:                 /* up to full */
            v->level += in->attack ? 1.0f / in->attack : 1;
            if (v->level >= 1) {
                v->level = 1;
                v->stage = GM_DECAY;
            }
            break;
        case GM_DECAY:                  /* down to the level it holds */
            v->level -= in->decay ? (1 - hold) / in->decay : 1;
            if (v->level <= hold) {
                v->level = hold;
                v->stage = GM_HOLD;
            }
            break;
        case GM_HOLD:
            break;
        default:                        /* let go: dies away */
            v->level -= in->release ? 1.0f / in->release : 1;
            break;
        }
        if (v->level <= 0 && v->stage != GM_ATTACK) {
            v->level = 0;
            v->on = false;
        }
        v->pitch += in->slide / 1000.0f;
        gm_voice_write(s, o);
    }
    s->ms_at++;
}

/* Adds `n` samples at `rate` a second to `out` (mono). False once it's
 * played through and every note has died away. */
static bool gm_render(struct gm_song *s, int *out, int n, int rate)
{
    bool sounding = false;
    for (int o = 0; o < GM_VOICES; o++)
        sounding |= s->v[o].on;
    if (!s->playing && !sounding)
        return false;
    double steps = (double)doc_rate(&s->chip) / rate;
    for (int i = 0; i < n; i++) {
        if (s->left <= 0) {
            gm_ms(s);
            s->left = rate / 1000;
        }
        s->left--;
        int v = 0;
        for (s->phase += steps; s->phase >= 1; s->phase--)
            v = doc_step(&s->chip);
        out[i] += v / 4;
    }
    return true;
}

#endif
