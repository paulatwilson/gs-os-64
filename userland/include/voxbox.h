/* voxbox.h: VoxBox, Music Shop's voice (Paul's name, 10 Dec 2026). A
 * small speech synthesiser in the spirit of S.A.M. (1982), written
 * afresh: words become phonemes (voxtext.h), phonemes become a few
 * numbers every millisecond (where the mouth's resonances are, how much
 * buzz and hiss), and those become sound. British by default: rounded
 * vowels, and an R only where a vowel follows it (Paul's choice).
 *
 * How the sound is made (a formant synthesiser, after Klatt, 1980):
 *
 *   buzz  a glottal pulse each period, at the pitch: a voice
 *   hiss  noise, for breath (H) and for the hissing sounds (S, SH, F)
 *
 * The buzz is a Liljencrants-Fant pulse (1985): the folds part slowly,
 * snap shut, and a little air still leaks as they settle. The buzz and
 * breath go through the nose's pair first (a resonance and an
 * anti-resonance, which cancel until a nasal pulls them apart), then
 * five resonators in a row, the mouth's formants: F1 to F3 from each
 * sound, F4 and F5 following F2. Hiss for S and its kind goes through a
 * band of its own; the bursts of P, T and K through formants of their
 * own, side by side, each as loud as its place in the mouth asks (Klatt's
 * parallel branch). A vowel is three numbers: where F1, F2 and F3 are.
 *
 * Phonemes are written as codes, each one or two capital letters, with a
 * 1 after a vowel for its stress (vox_phonemes below): "HH AX L OW1" is
 * "hello". A voice is a number from 0 (deep, a man's) to 1 (high, a
 * woman's): its pitch and the size of its mouth (formants up to 18%).
 * Robot from 0 (pitch moves as in speech) to 1 (one pitch, buzzing).
 *
 * Everything is in this header, as gmsynth.h is, so Music Shop and the
 * Linux tests share it. The includer gives u8 to u64, bool, memset,
 * sin, cos, exp, sqrt and pow (or the libgs equivalents). */
#ifndef VOXBOX_H
#define VOXBOX_H

/* Not every includer uses every function here. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

enum { VX_PAUSE, VX_VOWEL, VX_DIPH, VX_LIQUID, VX_NASAL, VX_FRIC, VX_STOP, VX_AFFRIC, VX_ASPIR };

/* A phoneme: its code, kind, voiced or not, how long (ms, at speed 1),
 * its formants (a man's voice; a diphthong's start, then its end), and
 * for hissing sounds where the hiss is, how wide, how loud (of 100).
 * A stop's F2 is its locus: where the next vowel's F2 comes from, the
 * cue that tells P, T and K apart. */
struct vox_phoneme {
    char code[3];
    u8 kind;
    bool voiced;
    u16 ms;
    u16 f1, f2, f3;
    u16 e1, e2, e3;                 /* a diphthong's end; 0 for none */
    u16 hiss_f, hiss_bw;
    u8 hiss;
};

/* Standard Southern British English: the vowels from Deterding's
 * measures (1997, "The formants of monophthong vowels in Standard
 * Southern British English pronunciation"), rounded where RP rounds
 * them (LOT, THOUGHT), GOOSE and FOOT a little forward, NURSE with no
 * R in it. */
static const struct vox_phoneme vox_phonemes[] = {
    { "_",  VX_PAUSE,  false, 200,    0,    0,    0,   0,    0,    0,    0,    0,  0 },
    /* Vowels: FLEECE, KIT, DRESS, TRAP, STRUT, BATH and PALM, LOT, THOUGHT, FOOT, GOOSE, NURSE, the schwa. */
    { "IY", VX_VOWEL,  true,  130,  280, 2250, 2950,   0,    0,    0,    0,    0,  0 },
    { "IH", VX_VOWEL,  true,   80,  380, 1950, 2650,   0,    0,    0,    0,    0,  0 },
    { "EH", VX_VOWEL,  true,   90,  560, 1750, 2600,   0,    0,    0,    0,    0,  0 },
    { "AE", VX_VOWEL,  true,  110,  780, 1450, 2500,   0,    0,    0,    0,    0,  0 },
    { "AH", VX_VOWEL,  true,   85,  620, 1180, 2550,   0,    0,    0,    0,    0,  0 },
    { "AA", VX_VOWEL,  true,  150,  660, 1050, 2550,   0,    0,    0,    0,    0,  0 },
    { "OH", VX_VOWEL,  true,   90,  560,  880, 2550,   0,    0,    0,    0,    0,  0 },
    { "AO", VX_VOWEL,  true,  150,  420,  720, 2500,   0,    0,    0,    0,    0,  0 },
    { "UH", VX_VOWEL,  true,   80,  400, 1200, 2450,   0,    0,    0,    0,    0,  0 },
    { "UW", VX_VOWEL,  true,  130,  300, 1450, 2350,   0,    0,    0,    0,    0,  0 },
    { "ER", VX_VOWEL,  true,  150,  500, 1400, 2500,   0,    0,    0,    0,    0,  0 },
    { "AX", VX_VOWEL,  true,   55,  500, 1450, 2550,   0,    0,    0,    0,    0,  0 },
    /* Diphthongs: FACE, PRICE, CHOICE, MOUTH, GOAT (British, from the middle), NEAR, SQUARE, CURE. */
    { "EY", VX_DIPH,   true,  170,  480, 1900, 2600, 340, 2150, 2750,    0,    0,  0 },
    { "AY", VX_DIPH,   true,  190,  720, 1250, 2550, 400, 1950, 2600,    0,    0,  0 },
    { "OY", VX_DIPH,   true,  200,  450,  760, 2500, 380, 1950, 2650,    0,    0,  0 },
    { "AW", VX_DIPH,   true,  190,  720, 1300, 2550, 430,  900, 2400,    0,    0,  0 },
    { "OW", VX_DIPH,   true,  170,  520, 1300, 2500, 410, 1050, 2350,    0,    0,  0 },
    { "IA", VX_DIPH,   true,  180,  380, 2000, 2650, 520, 1500, 2550,    0,    0,  0 },
    { "EA", VX_DIPH,   true,  180,  580, 1750, 2600, 560, 1500, 2550,    0,    0,  0 },
    { "UA", VX_DIPH,   true,  180,  400, 1150, 2400, 520, 1400, 2500,    0,    0,  0 },
    /* Liquids and glides. R is soft: its F3 only dips a little. L is clear. */
    { "R",  VX_LIQUID, true,   60,  360, 1150, 1900,   0,    0,    0,    0,    0,  0 },
    { "L",  VX_LIQUID, true,   60,  380, 1100, 2650,   0,    0,    0,    0,    0,  0 },
    { "W",  VX_LIQUID, true,   55,  300,  700, 2300,   0,    0,    0,    0,    0,  0 },
    { "Y",  VX_LIQUID, true,   55,  280, 2200, 3000,   0,    0,    0,    0,    0,  0 },
    /* Nasals. */
    { "M",  VX_NASAL,  true,   70,  260, 1000, 2300,   0,    0,    0,    0,    0,  0 },
    { "N",  VX_NASAL,  true,   65,  260, 1650, 2600,   0,    0,    0,    0,    0,  0 },
    { "NG", VX_NASAL,  true,   75,  260, 2000, 2600,   0,    0,    0,    0,    0,  0 },
    /* Hissing sounds. */
    { "F",  VX_FRIC,   false,  90,  300, 1100, 2400,   0,    0,    0, 5500, 5000, 34 },
    { "V",  VX_FRIC,   true,   65,  300, 1100, 2400,   0,    0,    0, 5500, 5000, 18 },
    { "TH", VX_FRIC,   false,  90,  300, 1600, 2600,   0,    0,    0, 6000, 5000, 28 },
    { "DH", VX_FRIC,   true,   50,  300, 1600, 2600,   0,    0,    0, 6000, 5000, 10 },
    { "S",  VX_FRIC,   false, 100,  300, 1700, 2600,   0,    0,    0, 5800, 1600, 36 },
    { "Z",  VX_FRIC,   true,   75,  300, 1700, 2600,   0,    0,    0, 5800, 1600, 20 },
    { "SH", VX_FRIC,   false, 100,  300, 1900, 2500,   0,    0,    0, 3000, 1400, 50 },
    { "ZH", VX_FRIC,   true,   75,  300, 1900, 2500,   0,    0,    0, 3000, 1400, 28 },
    { "HH", VX_ASPIR,  false,  60,    0,    0,    0,   0,    0,    0,    0,    0,  0 },
    /* Stops: closed, then a burst; F2 is the locus. */
    { "P",  VX_STOP,   false,  85,  300,  900, 2300,   0,    0,    0,  900, 2500, 60 },
    { "B",  VX_STOP,   true,   65,  300,  900, 2300,   0,    0,    0,  900, 2500, 32 },
    { "T",  VX_STOP,   false,  80,  300, 1750, 2700,   0,    0,    0, 4800, 1800, 65 },
    { "D",  VX_STOP,   true,   60,  300, 1750, 2700,   0,    0,    0, 4800, 1800, 24 },
    { "K",  VX_STOP,   false,  90,  300, 2100, 2500,   0,    0,    0, 2100,  900, 85 },
    { "G",  VX_STOP,   true,   70,  300, 2100, 2500,   0,    0,    0, 2100,  900, 48 },
    { "CH", VX_AFFRIC, false, 110,  300, 1900, 2500,   0,    0,    0, 3000, 1400, 50 },
    { "JH", VX_AFFRIC, true,   90,  300, 1900, 2500,   0,    0,    0, 3000, 1400, 30 },
};
#define VOX_PHONEMES ((int)(sizeof(vox_phonemes) / sizeof(vox_phonemes[0])))

/* A phoneme's number from its code ("AA"), or -1. */
static int vox_find(const char *code, int len)
{
    for (int i = 0; i < VOX_PHONEMES; i++)
        if ((int)strlen(vox_phonemes[i].code) == len && !memcmp(vox_phonemes[i].code, code, (usize)len))
            return i;
    return -1;
}

static bool vox_is_vowel(int p)
{
    return p >= 0 && (vox_phonemes[p].kind == VX_VOWEL || vox_phonemes[p].kind == VX_DIPH);
}

/* Levels, each measured (tools/voxbox, docs/voxbox-spec.md). */
#ifndef VOX_BREATH
#define VOX_BREATH  0.13f           /* H, and the breath after P, T and K */
#define VOX_BREATHY 0.012f           /* breath in the voice itself */
#define VOX_HISS    0.4f            /* S, F and the rest */
#define VOX_BRIGHT  2.0f            /* how much the top (2 kHz up) is lifted, for clear consonants */
#define VOX_TILT    1900.0f         /* Hz: above this a deep voice's buzz softens (a high voice's, 500 lower) */
#define VOX_OPEN_B1 300.0f          /* Hz wider F1 is while the voice box is open */
#define VOX_INERTIA 2.0f            /* ms: the tongue's weight */
#define VOX_JITTER  0.0015f
#define VOX_SHIMMER 0.02f
#define VOX_LF_GAIN 4.4f            /* the LF pulse as loud, through a sentence, as the old cosine one */
#define VOX_BURST   0.4f            /* P, T and K's bursts, through their formants */
#define VOX_NASAL_Z 450.0f          /* Hz: the nose's anti-resonance in M, N and NG (Klatt) */
#define VOX_NASAL_P 270.0f          /* Hz: the nose's resonance, and its anti-resonance elsewhere */
#define VOX_NASAL_Q 0.1f            /* how much quieter M, N and NG are */
#endif

/* ---- A line to say: phonemes, each with its stress, length and pitch ---- */

#define VOX_MOST 512                /* phonemes in one line */

struct vox_sound {
    u8 phoneme;
    u8 stress;                      /* 0, or 1 for stressed */
    u16 ms;                         /* how long, worked out by vox_plan */
    float pitch;                    /* a MIDI note (60 is middle C), as it starts */
    float peak, out;                /* spoken vowels: the pitch 40% through, and at the end */
    float loud;                     /* its voice's loudness, 1 as the table has it */
};

struct vox_line {
    struct vox_sound s[VOX_MOST];
    int count;
    bool question;                  /* the pitch rises at the end */
    bool sung;                      /* each sound holds its pitch, a note */
    float lead;                     /* sung: ms from the line's start to its first note */
};

/* Reads phoneme codes ("HH AX L OW1 _ W ER1 L D"): codes apart by
 * spaces, a 1 after a vowel for stress, _ for a pause. False for a code
 * VoxBox doesn't know, or too many. */
static bool vox_read_phonemes(struct vox_line *line, const char *text)
{
    const char *at = text;
    while (*at) {
        while (*at == ' ')
            at++;
        if (!*at)
            break;
        int n = 0;
        while (at[n] && at[n] != ' ' && at[n] != '0' && at[n] != '1' && at[n] != '2')
            n++;
        int p = vox_find(at, n);
        if (p < 0 || line->count >= VOX_MOST)
            return false;
        at += n;
        u8 stress = 0;
        if (*at >= '0' && *at <= '2')
            stress = (u8)(*at++ != '0');
        line->s[line->count++] = (struct vox_sound){ (u8)p, stress, 0, 0, 0, 0, 1 };
    }
    return true;
}

/* ---- The voice ---- */

struct vox_voice {
    float voice;                    /* 0 deep (a man's) to 1 high (a woman's) */
    float robot;                    /* 0 speech's pitch, 1 one pitch and a harder buzz */
    float speed;                    /* 1 as written, 2 twice as fast */
    float pitch;                    /* a MIDI note to centre on; 0: the voice's own */
    float lively;                   /* how far the pitch swings: 1 as people speak, 0 flat, 2 excited */
};

/* The voice's own pitch, a MIDI note: 43 (98 Hz) deep, 55 between, 67 (196 Hz) high. */
static float vox_home_pitch(const struct vox_voice *v)
{
    return 43 + 24 * v->voice;
}

/* How long each sound lasts, how loud, and the line's tune, as English
 * is spoken (after Klatt's rules for MITalk, 1979 and 1987, the family
 * Stephen Hawking's voice came from):
 *
 *   - Each phrase (up to a pause) starts high and drifts down.
 *   - A stressed vowel rises above that line and is louder and longer;
 *     an unstressed one sits just under it, quieter and shorter.
 *   - A sentence's last stress falls away to the bottom of the voice;
 *     before a comma the pitch lifts, to say there's more; a question
 *     ends rising.
 *   - The last syllable before a pause is drawn out. Consonants side by
 *     side are shorter. A vowel is long before a voiced sound and
 *     clipped before a voiceless one ("code", "coat").
 *
 * The more robot the voice, the flatter the tune; the livelier, the
 * wider. One pause is a comma;
 * two or more, a full stop. */
static void vox_plan(struct vox_line *line, const struct vox_voice *v)
{
    float home = v->pitch > 0 ? v->pitch : vox_home_pitch(v);
    float speed = v->speed > 0.1f ? v->speed : 0.1f, feel = (1 - v->robot) * v->lively;
    for (int start = 0; start < line->count; ) {
        /* A phrase: start to end, then its pauses. */
        int end = start, pauses = 0, vowels = 0, last_vowel = -1, last_stress = -1;
        while (end < line->count && vox_phonemes[line->s[end].phoneme].kind != VX_PAUSE) {
            if (vox_is_vowel(line->s[end].phoneme)) {
                vowels++;
                last_vowel = end;
                if (line->s[end].stress)
                    last_stress = end;
            }
            end++;
        }
        while (end + pauses < line->count && vox_phonemes[line->s[end + pauses].phoneme].kind == VX_PAUSE)
            pauses++;
        bool last_phrase = end + pauses >= line->count;
        bool stop = pauses != 1, asks = last_phrase && line->question;
        if (last_stress < 0)
            last_stress = last_vowel;
        int seen = 0, accents = 0;
        for (int i = start; i < end; i++) {
            struct vox_sound *s = &line->s[i];
            const struct vox_phoneme *ph = &vox_phonemes[s->phoneme];
            bool vowel = vox_is_vowel(s->phoneme);
            float ms = ph->ms * 1.1f;           /* unhurried: clearer */
            if (vowel) {
                ms *= s->stress ? 1.25f : 0.8f;
                if (i == last_vowel)
                    ms *= 1.35f;
                if (i + 1 < end) {
                    const struct vox_phoneme *nx = &vox_phonemes[line->s[i + 1].phoneme];
                    if (nx->kind == VX_STOP || nx->kind == VX_FRIC || nx->kind == VX_AFFRIC)
                        ms *= nx->voiced ? 1.15f : 0.8f;
                }
            } else {
                bool before = i > start && !vox_is_vowel(line->s[i - 1].phoneme);
                bool after = i + 1 < end && !vox_is_vowel(line->s[i + 1].phoneme);
                if (before || after)
                    ms *= 0.85f;
                if (last_vowel >= 0 && i > last_vowel)
                    ms *= 1.2f;
            }
            s->ms = (u16)(ms / speed + 0.5f);

            /* The tune, in semitones round the voice's own pitch. */
            float k = vowels > 1 ? (float)seen / (float)(vowels - 1) : 0.5f;
            float base = 2.0f - 4.5f * k;
            bool tail = last_stress >= 0 && i > last_stress;     /* after the last stress */
            if (stop && !asks && tail)
                base = -5.5f;                   /* the fall's been made: stay down */
            float from = base, peak = base, out = base;
            s->loud = 1;
            if (vowel) {
                float lift = s->stress ? (accents ? 2.5f : 3.5f) : -0.5f;
                accents += s->stress;
                from = base + 0.3f * lift;
                peak = base + lift;
                out = base + 0.2f * lift;
                s->loud = s->stress ? 1.1f : 0.8f;
                if (i == last_stress && !tail) {
                    if (asks) {
                        peak = base - 1;        /* low, then up */
                        out = base + (i == last_vowel ? 7 : 2);
                    } else if (stop) {
                        peak = base + 3;        /* the sentence's fall */
                        out = i == last_vowel ? -6.0f : -3.0f;
                    }
                }
                if (i == last_vowel) {
                    if (asks)
                        out = base + 7;
                    else if (!stop)
                        out = base + 3;         /* a comma: more to come */
                    else
                        s->loud *= 0.8f;        /* dying away */
                }
                seen++;
            }
            s->pitch = home + from * feel;
            s->peak = home + peak * feel;
            s->out = home + out * feel;
        }
        for (int i = end; i < end + pauses; i++) {
            /* A comma's pause is short; a full stop's two make a longer one. */
            line->s[i].ms = (u16)(vox_phonemes[0].ms / speed + 0.5f);
            line->s[i].pitch = line->s[i].peak = line->s[i].out = home;
            line->s[i].loud = 1;
        }
        start = end + pauses;
    }
}

/* ---- Making the sound ----
 *
 * Two things change through a line, at different speeds, as in a real
 * mouth. Its shape (the formants, and the pitch) glides from one sound
 * to the next over tens of milliseconds. What sounds (buzz, breath or
 * hiss) switches in a few: an S stops and the voice starts, while the
 * mouth is still on its way to the vowel. Gliding the two together
 * smears hiss across the vowels either side. */

struct vox_shape { float f1, f2, f3, b1, b2, b3, f4, f5, fnz; };
#define VOX_SHAPE_N ((int)(sizeof(struct vox_shape) / sizeof(float)))
/* The pitch at a moment: glided between, then eased, as a voice can't jump. */
struct vox_pitch_key { float ms, pitch; };
struct vox_shape_key { float ms; struct vox_shape f; };
/* What sounds from `ms` on. place: a burst's, 1 the lips (P, B), 2 the
 * tongue's tip (T, D), 3 its back (K, G); 0 for none. */
struct vox_source { float ms, buzz, breath, hiss, hiss_f, hiss_bw, nasal, place; };

/* The sharp noises, made with the tongue (S, Z, SH, ZH, CH, J, and T,
 * D, K and G's bursts): all in one band, with nothing below. The rest,
 * made at the lips and teeth (F, V, TH, and P and B's bursts), are soft
 * noise spread wide. It's how the ear tells K from P. */
static bool vox_sharp(float hiss_f, float hiss_bw)
{
    return hiss_f >= 1500 && hiss_bw < 2500;
}

#define VOX_KEYS (VOX_MOST * 4 + 4)
#define VOX_SOURCES (VOX_MOST * 3 + 4)
#define VOX_PITCHES (VOX_MOST * 3 + 2)

struct vox_resonator { float a, b, c, y1, y2; };

static void vox_tune(struct vox_resonator *r, float f, float bw, float rate)
{
    float t = 1.0f / rate;
    r->c = -(float)exp(-2 * 3.14159265 * bw * t);
    r->b = 2 * (float)exp(-3.14159265 * bw * t) * (float)cos(2 * 3.14159265 * f * t);
    r->a = 1 - r->b - r->c;
}

static float vox_ring(struct vox_resonator *r, float x)
{
    float y = r->a * x + r->b * r->y1 + r->c * r->y2;
    r->y2 = r->y1;
    r->y1 = y;
    return y;
}

/* An anti-resonance (Klatt's): a resonator turned inside out, a dip at
 * its frequency. Tuned with vox_tune; y1 and y2 keep its last inputs. */
static float vox_unring(struct vox_resonator *r, float x)
{
    float y = (x - r->b * r->y1 - r->c * r->y2) / r->a;
    r->y2 = r->y1;
    r->y1 = x;
    return y;
}

/* The buzz, one period of it: a Liljencrants-Fant pulse, worked out once
 * a line. The air's flow (0 shut, 1 fully open) and its change, which is
 * what's heard. tp: when the flow peaks; te: when the folds snap shut
 * (both of a period); ta: how long the air still leaks after (shorter
 * is harder, a robot's). */
#define VOX_GLOT 256
static void vox_lf(float *flow, float *change, float tp, float te, float ta)
{
    float wg = 3.14159265f / tp;
    float eps = 1 / ta;                     /* how fast the leak dies: e*ta = 1 - exp(-e(1-te)) */
    for (int i = 0; i < 30; i++)
        eps = (1 - (float)exp(-eps * (1 - te))) / ta;
    float lo = -20, hi = 80, alpha = 0;
    for (int it = 0; it < 50; it++) {       /* the swell that leaves no air over: the flow ends where it began */
        alpha = (lo + hi) / 2;
        float ee = -(float)exp(alpha * te) * (float)sin(wg * te), area = 0;
        for (int n = 0; n < VOX_GLOT; n++) {
            float t = (n + 0.5f) / VOX_GLOT;
            area += t < te ? (float)exp(alpha * t) * (float)sin(wg * t)
                           : -ee / (eps * ta) * ((float)exp(-eps * (t - te)) - (float)exp(-eps * (1 - te)));
        }
        if (area > 0)
            lo = alpha;
        else
            hi = alpha;
    }
    float ee = -(float)exp(alpha * te) * (float)sin(wg * te), f = 0, top = 0;
    for (int n = 0; n <= VOX_GLOT; n++) {
        float t = (float)n / VOX_GLOT;
        change[n] = t < te ? (float)exp(alpha * t) * (float)sin(wg * t)
                           : -ee / (eps * ta) * ((float)exp(-eps * (t - te)) - (float)exp(-eps * (1 - te)));
        flow[n] = f;
        f += change[n] / VOX_GLOT;
        if (flow[n] > top)
            top = flow[n];
    }
    float power = 0;
    for (int n = 0; n < VOX_GLOT; n++)
        power += change[n] * change[n];
    float even = 1 / (float)sqrt(power / VOX_GLOT);
    for (int n = 0; n <= VOX_GLOT; n++) {   /* the flow's peak made 1; its change as strong whatever its shape */
        flow[n] = flow[n] > 0 ? flow[n] / top : 0;
        change[n] *= even;
    }
}

/* A band-pass filter (after Bristow-Johnson's "Audio EQ Cookbook"): full
 * strength at f, falling away both sides, nothing at 0 Hz. For hiss:
 * a resonator (above) lets everything below it through too, which put a
 * "shh" from 0 to 4 kHz under every S. */
struct vox_band { float b, a1, a2, x1, x2, y1, y2; };

static void vox_band_tune(struct vox_band *f, float hz, float bw, float rate)
{
    if (hz > rate * 0.45f)
        hz = rate * 0.45f;
    float w = 2 * 3.14159265f * hz / rate, alpha = (float)sin(w) * bw / (2 * hz);
    f->b = alpha / (1 + alpha);
    f->a1 = -2 * (float)cos(w) / (1 + alpha);
    f->a2 = (1 - alpha) / (1 + alpha);
}

static float vox_band_pass(struct vox_band *f, float x)
{
    float y = f->b * (x - f->x2) - f->a1 * f->y1 - f->a2 * f->y2;
    f->x2 = f->x1;
    f->x1 = x;
    f->y2 = f->y1;
    f->y1 = y;
    return y;
}

struct vox_say {
    struct vox_shape_key key[VOX_KEYS];
    struct vox_source src[VOX_SOURCES];
    struct vox_pitch_key tune[VOX_PITCHES];
    int keys, next, sources, src_at, pitches, tune_at;
    float f0;                       /* the pitch now, a MIDI note */
    bool sung;                      /* a singer's vibrato on held notes, not speech's flutter */
    float clock;                    /* seconds, for the flutter */
    float hz;                       /* the pitch now, worked out each millisecond */
    float ms_at, total_ms;
    struct vox_voice voice;
    float scale;                    /* the mouth's size: formants times this */
    struct vox_resonator r[5], nose, unnose;   /* the formants; the nose's resonance and anti-resonance */
    struct vox_band burst[5];       /* a burst's formants: F2 to F5, and F6 */
    float place;                    /* the burst's place, kept while it dies away */
    struct vox_band hiss[2];        /* one after the other, for steep sides */
    float hiss_gain;
    bool hiss_sharp;
    float phase, last;              /* the buzz: where in its period, and the last sample */
    u32 noise;
    float jitter, shimmer;          /* this period's small wobble in pitch and loudness */
    float buzz, breath, hiss_amp, nasal;    /* loudnesses, eased sample by sample */
    float n1, n2, o1, o2;           /* the noise's and the output's low-pass filters */
    float bright;                   /* the last sample, for the lift */
    float tilt;                     /* the buzz, softened */
    struct vox_resonator open1;     /* F1 while the voice box is open */
    float sm[2][VOX_SHAPE_N];       /* the shape, smoothed twice */
    float flow[VOX_GLOT + 1], change[VOX_GLOT + 1];     /* one period of the buzz (vox_lf) */
    bool moving;                    /* the smoothing has somewhere to start from */
};

static void vox_key_at(struct vox_say *s, float ms, struct vox_shape f)
{
    if (s->keys < VOX_KEYS)
        s->key[s->keys++] = (struct vox_shape_key){ ms, f };
}

static void vox_pitch_at(struct vox_say *s, float ms, float pitch)
{
    if (s->pitches < VOX_PITCHES)
        s->tune[s->pitches++] = (struct vox_pitch_key){ ms, pitch };
}

static void vox_source_at(struct vox_say *s, struct vox_source src)
{
    if (s->sources < VOX_SOURCES)
        s->src[s->sources++] = src;
}

/* A phoneme's shape (`end`: a diphthong's end). */
static struct vox_shape vox_shape_of(int p, bool end)
{
    const struct vox_phoneme *ph = &vox_phonemes[p];
    bool diph_end = end && ph->kind == VX_DIPH;
    struct vox_shape f = { diph_end ? ph->e1 : ph->f1, diph_end ? ph->e2 : ph->f2, diph_end ? ph->e3 : ph->f3,
                           80, 80, 110, 0, 0, VOX_NASAL_P };
    /* F4 and F5 follow F2: higher for a tongue forward (EE), lower for one
     * back and lips rounded (OO, AW); R and W lower again. */
    float up = 3400 + 0.25f * (f.f2 - 1450);
    if (ph->kind == VX_LIQUID && (ph->code[0] == 'R' || ph->code[0] == 'W'))
        up -= 150;
    if (f.f2 == 0)                          /* H: no shape of its own */
        up = 3400;
    f.f4 = up < 3200 ? 3200 : up > 3700 ? 3700 : up;
    f.f5 = f.f4 + 800;
    if (ph->kind == VX_NASAL) {
        f.b1 = 120; f.b2 = 300; f.b3 = 400;
        f.fnz = VOX_NASAL_Z;                /* the nose's pair pulled apart */
    } else if (ph->kind == VX_STOP || ph->kind == VX_AFFRIC) {
        /* Shut: F1 right down (it rises as the mouth opens, a stop's
         * sign), and what voice there is, B, D and G's, a low hum only. */
        f.f1 = 200;
        f.b2 = 250;
        f.b3 = 350;
    }
    return f;
}

/* What a phoneme sounds with (a stop: while it's shut). */
static struct vox_source vox_source_of(int p, float ms)
{
    const struct vox_phoneme *ph = &vox_phonemes[p];
    struct vox_source o = { ms, 0, 0, 0, ph->hiss_f, ph->hiss_bw, 0, 0 };
    switch (ph->kind) {
    case VX_PAUSE:  break;
    case VX_VOWEL:
    case VX_DIPH:   o.buzz = 1; break;
    case VX_LIQUID: o.buzz = 0.75f; break;
    case VX_NASAL:  o.buzz = 0.8f; o.nasal = 1; break;
    case VX_FRIC:   o.buzz = ph->voiced ? 0.5f : 0; o.hiss = ph->hiss / 100.0f; break;
    case VX_ASPIR:  o.breath = 1; break;
    case VX_STOP:   o.buzz = ph->voiced ? 0.35f : 0; o.place = ph->hiss_f < 1500 ? 1 : ph->hiss_f >= 2600 ? 2 : 3; break;
    case VX_AFFRIC: o.buzz = ph->voiced ? 0.35f : 0; break;
    }
    return o;
}

/* The line laid out: each phoneme's shape held through its middle and
 * glided between, and what sounds switched at its start. */
/* The breath after P, T or K before a vowel, while the mouth opens and
 * before the voice starts: short after P, longer after T, longest after
 * K (ms, at speed 1). Spoken, it's time of its own after the stop; sung,
 * it comes out of the vowel's time, and vox_sing starts the syllable
 * early by as much. 0 for anything else. */
static float vox_breath_ms(int phoneme, int next)
{
    const struct vox_phoneme *ph = &vox_phonemes[phoneme];
    if (ph->voiced || ph->kind != VX_STOP || !vox_is_vowel(next))
        return 0;
    return ph->hiss_f < 1500 ? 25 : ph->hiss_f < 2600 ? 50 : 38;
}

static void vox_start(struct vox_say *s, const struct vox_line *line, const struct vox_voice *v)
{
    memset(s, 0, sizeof(*s));
    s->voice = *v;
    s->scale = 1 + 0.18f * v->voice;
    s->noise = 0x1234567;
    s->sung = line->sung;
    /* The buzz's shape. Human (robot 0): a real man's, measured (CMU
     * ARCTIC's bdl, his vocal folds recorded beside his voice, 390
     * periods of steady vowels, fitted): the flow peaks a third of the
     * way in and the folds shut at 60%. The leak after is 3%: the fit
     * said about 5, but 3 sits nearer a real voice's spectrum (VCTK's
     * p254), and the fit can't tell them apart well. Robot 1: the old
     * hard buzz, open less, snapping shut. */
    vox_lf(s->flow, s->change, 0.33f + 0.03f * v->robot, 0.60f - 0.18f * v->robot, 0.03f - 0.022f * v->robot);
    float speed = v->speed > 0.1f ? v->speed : 0.1f;
    float t = 0;
    float owed = 0;                         /* sung: a breath's time, taken from the next sound */
    struct vox_shape held = vox_shape_of(line->count ? line->s[0].phoneme : 0, false);
    for (int i = 0; i < line->count; i++) {
        const struct vox_sound *sd = &line->s[i];
        const struct vox_phoneme *ph = &vox_phonemes[sd->phoneme];
        float d = sd->ms - owed;
        if (d < 1)
            d = 1;
        owed = 0;
        int next = i + 1 < line->count ? line->s[i + 1].phoneme : 0;
        if (line->sung) {                   /* a note: held */
            vox_pitch_at(s, t + (d < 20 ? d / 2 : 10), sd->pitch);
            vox_pitch_at(s, t + d, sd->pitch);
        } else if (vox_is_vowel(sd->phoneme)) {     /* speech: the tune runs from vowel to vowel */
            vox_pitch_at(s, t, sd->pitch);
            vox_pitch_at(s, t + d * 0.4f, sd->peak);
            vox_pitch_at(s, t + d, sd->out);
        }
        if (ph->kind == VX_PAUSE) {         /* silence: the mouth stays where it was */
            vox_source_at(s, vox_source_of(0, t));
            t += d;
            vox_key_at(s, t, held);
            continue;
        }
        struct vox_shape a = vox_shape_of(sd->phoneme, false);
        struct vox_shape b = vox_shape_of(sd->phoneme, true);
        if (ph->kind == VX_ASPIR && vox_is_vowel(next)) {   /* H: breath through the next vowel's mouth */
            a = b = vox_shape_of(next, false);
        }
        bool after_quiet = i == 0 || vox_phonemes[line->s[i - 1].phoneme].kind == VX_PAUSE;
        if (after_quiet)
            vox_key_at(s, t, a);            /* out of silence, the mouth is already in place */
        float glide = d * 0.3f > 35 ? 35 : d * 0.3f;
        if (ph->kind == VX_STOP || ph->kind == VX_AFFRIC) {
            /* K and G are made where the next vowel's tongue is: further
             * forward before EE than before OO, so their burst and locus
             * follow that vowel's F2. */
            float hiss_f = ph->hiss_f;
            if (ph->hiss_f >= 1500 && ph->hiss_f < 2600 && vox_is_vowel(next)) {
                float f2 = vox_phonemes[next].f2;
                a.f2 = f2 > 1200 ? f2 : 1200;
                hiss_f = f2 > 1500 ? f2 * 1.2f : 1800;
            }
            /* Shut (silent, or a low hum if voiced), then the burst; after
             * P, T and K a breath while the mouth opens to the vowel. */
            float burst_ms = ph->kind == VX_AFFRIC ? d * 0.5f : (ph->hiss_f < 1500 ? 8 : ph->hiss_f < 2600 ? 22 : 14);
            /* Before a pause or another stop ("code person"), a stop is hardly let go. */
            int nk = vox_phonemes[next].kind;
            bool released = !(nk == VX_PAUSE || nk == VX_STOP || nk == VX_AFFRIC || nk == VX_NASAL);
            if (ph->kind == VX_STOP && ph->voiced && ph->hiss_f >= 2600)
                burst_ms *= 0.5f;           /* D: a short tap, not a hiss */
            vox_key_at(s, t + 8, a);
            vox_key_at(s, t + d, a);
            struct vox_source shut = vox_source_of(sd->phoneme, t);
            vox_source_at(s, shut);
            struct vox_source burst = shut;
            burst.ms = t + d - burst_ms;
            burst.hiss = ph->hiss / 100.0f * (released ? 1 : 0.25f);
            burst.hiss_f = hiss_f;
            vox_source_at(s, burst);
            t += d;
            float breathe = vox_breath_ms(sd->phoneme, next) / speed;
            if (breathe > 0) {
                struct vox_source breath = { t, 0, 0.7f, 0, 0, 0, 0, 0 };
                vox_source_at(s, breath);
                t += breathe;
                /* Sung, every sound keeps its place in time: the breath
                 * comes out of the vowel after it (vox_sing starts the
                 * syllable early by as much, so the voice is on the note). */
                if (line->sung)
                    owed = breathe;
            }
            held = a;
            continue;
        }
        struct vox_source sounds = vox_source_of(sd->phoneme, t);
        sounds.buzz *= sd->loud > 0 ? sd->loud : 1;
        vox_source_at(s, sounds);
        if (ph->kind == VX_DIPH) {
            vox_key_at(s, t + glide, a);
            vox_key_at(s, t + d * 0.25f, a);
            vox_key_at(s, t + d * 0.85f, b);
        } else {
            vox_key_at(s, t + glide, a);
            vox_key_at(s, t + d - glide, b);
        }
        held = b;
        t += d;
    }
    vox_source_at(s, vox_source_of(0, t));
    s->total_ms = t + 60;
    s->f0 = s->pitches ? s->tune[0].pitch : vox_home_pitch(v);
}

/* The shape at `ms`: between the moments either side. */
static struct vox_shape vox_shape_at(struct vox_say *s, float ms)
{
    while (s->next + 1 < s->keys && s->key[s->next + 1].ms <= ms)
        s->next++;
    const struct vox_shape_key *a = &s->key[s->next];
    if (s->next + 1 >= s->keys || ms <= a->ms)
        return a->f;
    const struct vox_shape_key *b = &s->key[s->next + 1];
    float k = b->ms > a->ms ? (ms - a->ms) / (b->ms - a->ms) : 1;
    k = k * k * (3 - 2 * k);                /* eased: a tongue doesn't start or stop at once */
    struct vox_shape f;
    const float *x = &a->f.f1, *y = &b->f.f1;
    float *o = &f.f1;
    for (usize i = 0; i < sizeof(f) / sizeof(float); i++)
        o[i] = x[i] + (y[i] - x[i]) * k;
    return f;
}

static float vox_noise(struct vox_say *s)
{
    s->noise = s->noise * 1664525u + 1013904223u;
    return (float)(s->noise >> 8) / 8388608.0f - 1;
}

/* Adds n samples, at `rate` a second, to out (-1 to 1, about). False
 * once the line has been said. */
static bool vox_render(struct vox_say *s, float *out, int n, float rate)
{
    if (s->ms_at >= s->total_ms || !s->sources)
        return false;
    float step = 1000.0f / rate;
    struct vox_shape f = vox_shape_at(s, s->ms_at);
    int tune_every = (int)(rate / 1000), since = tune_every;
    float ease_buzz = 1 - (float)exp(-1000.0 / (5 * rate));     /* voicing: about 5 ms */
    float ease_pitch = 1 - (float)exp(-1.0 / 20);          /* a millisecond's worth of 20 ms */
    float soft = (VOX_TILT - 500 * s->voice.voice) + s->voice.robot * 9000;
    float ease_tilt = 1 - (float)exp(-2 * 3.14159265 * soft / rate);
    float ease_hiss = 1 - (float)exp(-1000.0 / (2 * rate));     /* noise: about 2 ms */
    float lp = 1 - (float)exp(-2 * 3.14159265 * 7000 / rate);
    float olp = 1 - (float)exp(-2 * 3.14159265 * 10000 / rate);
    float human = 1 - s->voice.robot;
    for (int i = 0; i < n; i++) {
        if (since++ >= tune_every) {        /* each millisecond: where everything is */
            since = 1;
            f = vox_shape_at(s, s->ms_at);
            /* A tongue has weight: the shape is smoothed (twice, VOX_INERTIA ms each),
             * so it never holds dead still and then sets off, as a machine's
             * would, and a short sound doesn't quite reach its place. */
            float inertia = 1 - (float)exp(-1.0 / VOX_INERTIA);
            float *want = &f.f1;
            for (int j = 0; j < VOX_SHAPE_N; j++) {
                if (!s->moving)
                    s->sm[0][j] = s->sm[1][j] = want[j];
                s->sm[0][j] += (want[j] - s->sm[0][j]) * inertia;
                s->sm[1][j] += (s->sm[0][j] - s->sm[1][j]) * inertia;
                want[j] = s->sm[1][j];
            }
            s->moving = true;
            while (s->src_at + 1 < s->sources && s->src[s->src_at + 1].ms <= s->ms_at)
                s->src_at++;
            float k = s->scale;
            vox_tune(&s->r[0], f.f1 * k, f.b1, rate);
            /* While the voice box is open, the windpipe below soaks up F1's
             * ringing: each buzz dies away quicker, less like a bell. */
            vox_tune(&s->open1, f.f1 * k, f.b1 + VOX_OPEN_B1 * human, rate);
            vox_tune(&s->r[1], f.f2 * k, f.b2, rate);
            vox_tune(&s->r[2], f.f3 * k, f.b3, rate);
            vox_tune(&s->r[3], f.f4 * k, 300, rate);
            vox_tune(&s->r[4], f.f5 * k, 450, rate);
            if (s->src[s->src_at].hiss > 0) {   /* kept while a hiss dies away */
                /* A narrow band lets less noise through: made up for, so
                 * each sound is as loud as its table says. */
                s->hiss_gain = (float)sqrt(1600.0 / s->src[s->src_at].hiss_bw);
                s->hiss_sharp = vox_sharp(s->src[s->src_at].hiss_f, s->src[s->src_at].hiss_bw);
                for (int h = 0; h < 2; h++)
                    vox_band_tune(&s->hiss[h], s->src[s->src_at].hiss_f * k, s->src[s->src_at].hiss_bw, rate);
                s->place = s->src[s->src_at].place;
            }
            if (s->place > 0) {             /* a burst's formants, where the mouth is opening to */
                float at[5] = { f.f2, f.f3, f.f4, f.f5, 4900 }, bw[5] = { 200, 300, 400, 500, 600 };
                for (int h = 0; h < 5; h++)
                    vox_band_tune(&s->burst[h], at[h] * k, bw[h], rate);
            }
            vox_tune(&s->nose, VOX_NASAL_P, 100, rate);
            vox_tune(&s->unnose, f.fnz, 100, rate);
            /* The pitch: along the tune, eased over about 20 ms. Speech
             * wavers a little all the time, never evenly (Klatt's flutter:
             * three slow waves that don't line up); a sung note has a
             * singer's even vibrato instead. */
            while (s->tune_at + 1 < s->pitches && s->tune[s->tune_at + 1].ms <= s->ms_at)
                s->tune_at++;
            float aim = s->pitches ? s->tune[s->tune_at].pitch : s->f0;
            if (s->pitches && s->tune_at + 1 < s->pitches && s->ms_at > s->tune[s->tune_at].ms) {
                const struct vox_pitch_key *a = &s->tune[s->tune_at], *b = a + 1;
                aim = a->pitch + (b->pitch - a->pitch) * (s->ms_at - a->ms) / (b->ms - a->ms);
            }
            s->f0 += (aim - s->f0) * ease_pitch;
            s->clock += 0.001f;
            float c = 2 * 3.14159265f * s->clock;
            float wobble = s->sung ? 0.15f * (float)sin(c * 5.5f)
                                           : human * 0.12f * ((float)sin(c * 12.7f) + (float)sin(c * 7.1f) + (float)sin(c * 4.7f));
            s->hz = 440 * (float)pow(2, (s->f0 + wobble - 69) / 12.0);
        }
        const struct vox_source *src = &s->src[s->src_at];
        s->buzz += (src->buzz - s->buzz) * ease_buzz;
        s->nasal += (src->nasal - s->nasal) * ease_buzz;
        s->breath += (src->breath - s->breath) * ease_hiss;
        s->hiss_amp += (src->hiss - s->hiss_amp) * ease_hiss;

        /* The buzz: a glottal pulse each period, opening then shutting,
         * shorter and harder the more robot it is. A natural voice
         * wobbles a very little from one period to the next. */
        float hz = s->hz * (1 + s->jitter);
        float dp = hz / rate;
        s->phase += dp;
        if (s->phase >= 1) {
            s->phase -= 1;
            s->jitter = vox_noise(s) * VOX_JITTER * human;
            s->shimmer = vox_noise(s) * VOX_SHIMMER * human;
        }
        float at = s->phase * VOX_GLOT, frac = at - (int)at;
        int n0 = (int)at;
        float g = s->flow[n0] + (s->flow[n0 + 1] - s->flow[n0]) * frac;
        /* What the lips let out: the flow's change, this sample's share of it. */
        float pulse = (s->change[n0] + (s->change[n0 + 1] - s->change[n0]) * frac) * dp * VOX_LF_GAIN;
        /* A real voice box doesn't snap shut: its buzz is softer above a
         * kilohertz or two (the more robot, the harder the snap). */
        s->tilt += (pulse - s->tilt) * ease_tilt;
        pulse = s->tilt;

        /* Breath: noise softened above 7 kHz (white noise all the way up is
         * a machine's hiss, not a mouth's). Hiss has its own band. */
        float white = vox_noise(s);
        s->n1 += (white - s->n1) * lp;
        s->n2 += (s->n1 - s->n2) * lp;
        float noise = s->n2 * 2.2f;
        /* A pulse's change is bigger the faster it comes: evened out, so a
         * high voice is no louder than a deep one. */
        float source = pulse * (150 / hz) * s->buzz * 6 * (1 + s->shimmer) +
                       noise * (s->breath * VOX_BREATH + g * s->buzz * VOX_BREATHY * human);
        /* The nose: its resonance and anti-resonance, cancelling until a
         * nasal pulls them apart; a nasal is quieter, the mouth shut. */
        float y = vox_ring(&s->nose, vox_unring(&s->unnose, source)) * (1 - VOX_NASAL_Q * s->nasal);
        if (g > 0.05f) {                    /* open: F1 damped (the same ringing, carried on) */
            struct vox_resonator shut = s->r[0];
            s->r[0].a = s->open1.a;
            s->r[0].b = s->open1.b;
            s->r[0].c = s->open1.c;
            y = vox_ring(&s->r[0], y);
            s->r[0].a = shut.a;
            s->r[0].b = shut.b;
            s->r[0].c = shut.c;
        } else {
            y = vox_ring(&s->r[0], y);
        }
        for (int r = 1; r < 5; r++)
            y = vox_ring(&s->r[r], y);
        /* A voiced hiss (Z, V) comes in puffs, with the voice. */
        float puffs = s->buzz > 0.05f ? 0.3f + 0.7f * g : 1;
        if (s->place > 0 && s->hiss_amp > 0.0001f) {
            /* A burst, through its own formants, each as loud as its place
             * asks: the lips' flat and soft (much of it straight through),
             * the tip's high, the back's in one lump at F2 and F3. */
            static const float loud[3][6] = {
                { 0.05f, 0.035f, 0.02f, 0, 0, 0.25f },    /* F2 F3 F4 F5 F6, then straight through */
                { 0, 0.15f, 0.40f, 0.70f, 0.90f, 0 },
                { 1.60f, 0.90f, 0.36f, 0.09f, 0, 0 },
            };
            const float *a = loud[(int)s->place - 1];
            float b = a[5] * noise;
            for (int h = 0; h < 5; h++)
                b += a[h] * vox_band_pass(&s->burst[h], white);
            y += b * s->hiss_amp * VOX_BURST * puffs;
        } else if (s->place == 0) {
            float hiss = vox_band_pass(&s->hiss[0], white);
            if (s->hiss_sharp)
                hiss = vox_band_pass(&s->hiss[1], hiss);    /* twice: steep sides, nothing below */
            y += hiss * s->hiss_amp * s->hiss_gain * puffs * VOX_HISS;
        }
        /* Five formants leave little above 4 kHz, where a real mouth has
         * more of them: the top is lifted to make up for it. */
        float lifted = y + VOX_BRIGHT * (y - s->bright);
        s->bright = y;
        y = lifted;
        s->o1 += (y - s->o1) * olp;
        s->o2 += (s->o1 - s->o2) * olp;
        out[i] += s->o2;
        s->ms_at += step;
    }
    return true;
}

/* ---- Lines on their way to Music Shop ----
 *
 * A program reads its words into lines itself (libgs, speech.c: the
 * word list and the rules stay out of Music Shop) and hands them over
 * in a share: a vox_wire, then each phrase's vox_wire_phrase and its
 * sounds. Music Shop trusts none of it: vox_wire_check. */

#define VOX_WIRE 0x42584F56u            /* "VOXB" */
/* A sample of the voice as one of the mix's (of 32,767). A voice is
 * spiky: a few tall peaks, and much quieter between. Turned up straight,
 * the peaks clip before the rest is loud enough to hear over a song. So
 * it's pressed gently: quiet parts come up about three times, and the
 * peaks lean over (never past VOX_LEVEL) rather than being cut off. */
#define VOX_LEVEL 22000.0f
static int vox_level(float x)
{
    float u = 3 * x;
    return (int)(VOX_LEVEL * u / (1 + (u < 0 ? -u : u)));
}

struct vox_wire {
    u32 magic, phrases;
    struct vox_voice voice;
};

struct vox_wire_phrase {
    u32 tick;                           /* sung with a song: where in it this starts, in its ticks */
    u32 count;                          /* sounds, straight after this */
    u8 sung, question, spare[2];
};

/* The n-th phrase, or NULL if it isn't all inside the data. */
static const struct vox_wire_phrase *vox_wire_phrase(const u8 *data, u64 size, u32 n)
{
    u64 at = sizeof(struct vox_wire);
    for (u32 i = 0; ; i++) {
        if (at + sizeof(struct vox_wire_phrase) > size)
            return NULL;
        const struct vox_wire_phrase *p = (const void *)(data + at);
        if (p->count > VOX_MOST || at + sizeof(*p) + (u64)p->count * sizeof(struct vox_sound) > size)
            return NULL;
        if (i == n)
            return p;
        at += sizeof(*p) + (u64)p->count * sizeof(struct vox_sound);
    }
}

static bool vox_within(float x, float low, float high)
{
    return x >= low && x <= high;       /* false for a NaN */
}

/* Whether the data is lines VoxBox can say: every length inside it,
 * every sound one it knows, every number in range. */
static bool vox_wire_check(const u8 *data, u64 size)
{
    if (size < sizeof(struct vox_wire))
        return false;
    const struct vox_wire *w = (const void *)data;
    const struct vox_voice *v = &w->voice;
    if (w->magic != VOX_WIRE || !vox_within(v->voice, 0, 1) || !vox_within(v->robot, 0, 1) ||
        !vox_within(v->speed, 0.25f, 4) || !vox_within(v->pitch, 0, 127) || !vox_within(v->lively, 0, 3))
        return false;
    for (u32 n = 0; n < w->phrases; n++) {
        const struct vox_wire_phrase *p = vox_wire_phrase(data, size, n);
        if (!p)
            return false;
        const struct vox_sound *sd = (const void *)(p + 1);
        for (u32 i = 0; i < p->count; i++)
            if (sd[i].phoneme >= VOX_PHONEMES || sd[i].ms > 20000 || !vox_within(sd[i].pitch, 0, 127) ||
                !vox_within(sd[i].peak, 0, 127) || !vox_within(sd[i].out, 0, 127) || !vox_within(sd[i].loud, 0, 4))
                return false;
    }
    return true;
}

/* A checked phrase as a line to say. */
static void vox_wire_line(const struct vox_wire_phrase *p, struct vox_line *line)
{
    memcpy(line->s, p + 1, (usize)p->count * sizeof(struct vox_sound));
    line->count = (int)p->count;
    line->question = p->question != 0;
    line->sung = p->sung != 0;
    line->lead = 0;
}

#pragma GCC diagnostic pop

#endif
