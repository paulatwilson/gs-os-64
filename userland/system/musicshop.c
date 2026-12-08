/* Music Shop (System/musicshop): plays every program's sound (musicshop.h;
 * Paul's choices, 6 Dec 2026). The only program that calls the kernel's sound call.
 *
 * Each program that asks gets a "client": its own Ensoniq chip (made the
 * first time it's used), its Apple II speaker, and the WAVs it's playing.
 * All of them are mixed together, in front or not (Paul's choice), into
 * pieces of 20 ms, stereo at 48,000 a second, and handed to the kernel
 * with GS_SOUND_MORE, keeping about AHEAD ms waiting so there's no gap.
 * A client goes when its program ends (a bell from GS_BELL_ON_END).
 * A client may also have a song: a MIDI file played with General MIDI's
 * instruments, on a chip of the song's own (gmsynth.h). Each 20 ms piece
 * moves it on a millisecond at a time, so its notes land to the ms.
 *
 * The chip and speaker came from GS/Term, which used to make GS/BASIC's
 * sound from escape codes in its output; that route is gone. */

#include "gs.h"
#include "math.h"
#include "musicshop.h"
#include "ensoniq.h"
#include "midi.h"
#include "gmsynth.h"

#define RATE        48000
#define PIECE       (RATE / 50)                /* 20 ms */
#define AHEAD       120                        /* ms kept waiting at the kernel */
#define CLIENTS     16
#define WAVS        8                          /* playing at once, per client */
#define CLICKS_MOST (RATE * 10)                /* click samples that may wait: 10 s */

#define BELL_BOX    0
#define BELL_ENDED  1

struct wav {
    int share;                                 /* 0 when free */
    const short *samples;
    u32 frames, channels;
    double at, step;                           /* where we are, and frames a sample of ours */
};

struct client {
    int task;                                  /* 0 when free */
    struct doc *chip;
    u8 volume;
    double phase;                              /* chip steps owed */
    int last;                                  /* the chip's last output */
    struct {                                   /* the speaker */
        short *samples;                          /* waiting: from r to n */
        u32 r, n;
        bool ended, in_burst, playing;
        double t;                              /* µs since the burst started */
        u64 made;
        float level, in, out;                  /* where it's pushed, and where it is */
    } spk;
    struct wav wavs[WAVS];
    struct gm_song *song;                      /* NULL when none */
    bool song_held;                            /* paused */
};

static struct client clients[CLIENTS];
static bool no_card;

static struct client *client_for(int task, bool make)
{
    struct client *free_one = NULL;
    for (int i = 0; i < CLIENTS; i++) {
        if (clients[i].task == task)
            return &clients[i];
        if (!clients[i].task && !free_one)
            free_one = &clients[i];
    }
    if (!make || !free_one)
        return NULL;
    memset(free_one, 0, sizeof(*free_one));
    free_one->task = task;
    free_one->volume = 15;
    gs_bell_on_end(task, BELL_ENDED);          /* so we know when it's gone */
    return free_one;
}

static void wav_stop(struct wav *w)
{
    if (w->share)
        gs_share_drop(w->share);
    memset(w, 0, sizeof(*w));
}

static void song_stop(struct client *c)
{
    if (c->song) {
        free(c->song->midi.events);
        free(c->song);
        c->song = NULL;
    }
    c->song_held = false;
}

static void client_quiet(struct client *c)
{
    song_stop(c);
    for (int i = 0; i < WAVS; i++)
        wav_stop(&c->wavs[i]);
    c->spk.r = c->spk.n = 0;
    c->spk.playing = c->spk.in_burst = false;
    if (c->chip)
        doc_reset(c->chip);
}

static void client_free(struct client *c)
{
    client_quiet(c);
    free(c->chip);
    free(c->spk.samples);
    memset(c, 0, sizeof(*c));
}

/* ---- The speaker, as GS/Term had it ---- */

static void speaker_make(struct client *c, u64 upto)   /* samples to time upto */
{
    if (!c->spk.samples)
        c->spk.samples = malloc(CLICKS_MOST * sizeof(short));
    if (c->spk.n == CLICKS_MOST && c->spk.r) {
        memmove(c->spk.samples, c->spk.samples + c->spk.r, (c->spk.n - c->spk.r) * sizeof(short));
        c->spk.n -= c->spk.r;
        c->spk.r = 0;
    }
    for (; c->spk.made < upto; c->spk.made++) {
        c->spk.out = c->spk.level - c->spk.in + 0.995f * c->spk.out;   /* drifts back to the middle */
        c->spk.in = c->spk.level;
        if (c->spk.samples && c->spk.n < CLICKS_MOST)
            c->spk.samples[c->spk.n++] = (short)(c->spk.out * 6000);
    }
}

static void clicks(struct client *c, const struct sound_letter *l, u32 data)
{
    if (!c->spk.in_burst) {
        c->spk.in_burst = true;
        c->spk.ended = false;
        c->spk.t = 0;
        c->spk.made = 0;
        c->spk.level = 1;
        c->spk.in = c->spk.out = 0;
    }
    for (u32 i = 0; i < l->count && (i + 1) * 8 <= data; i++) {
        u32 gap, count;
        memcpy(&gap, l->data + i * 8, 4);
        memcpy(&count, l->data + i * 8 + 4, 4);
        for (u32 k = 0; k < count && c->spk.n < CLICKS_MOST; k++) {
            c->spk.t += gap;
            speaker_make(c, (u64)(c->spk.t * RATE / 1e6));
            c->spk.level = -c->spk.level;
        }
    }
    if (!l->arg) {
        speaker_make(c, c->spk.made + RATE / 50);      /* let the speaker settle */
        c->spk.in_burst = false;
        c->spk.ended = true;
    }
}

/* ---- Letters ---- */

static void wav_start(struct client *c, const struct sound_letter *l)
{
    struct gs_share_info info;
    int share = (int)l->arg;
    if (gs_share_open(share, &info) != GS_OK)
        return;
    const u8 *file = (const u8 *)(usize)info.address;
    u64 size = l->count < info.bytes ? l->count : info.bytes;
    const u8 *samples;
    u32 bytes, rate, channels;
    struct wav *w = NULL;
    for (int i = 0; i < WAVS && !w; i++)
        if (!c->wavs[i].share)
            w = &c->wavs[i];
    if (!w || gs_wav_parse(file, size, &samples, &bytes, &rate, &channels) != GS_OK ||
        ((usize)samples & 1)) {
        gs_share_drop(share);
        return;
    }
    w->share = share;
    w->samples = (const short *)samples;
    w->channels = channels;
    w->frames = bytes / (channels * 2);
    w->at = 0;
    w->step = (double)rate / RATE;
}

/* A song: read again here (never trusted), its events kept, the share
 * let go. A new song takes the place of the one playing. */
static void song_start(struct client *c, const struct sound_letter *l, u32 data)
{
    struct gs_share_info info;
    int share = (int)l->arg;
    if (gs_share_open(share, &info) != GS_OK)
        return;
    const u8 *file = (const u8 *)(usize)info.address;
    u64 size = l->count < info.bytes ? l->count : info.bytes;
    struct gs_midi m = { 0 };
    struct gm_song *s = NULL;
    if (gs_midi_parse(file, size, &m) == GS_OK && (s = malloc(sizeof(*s))) &&
        (m.events = malloc((m.count ? m.count : 1) * sizeof(*m.events)))) {
        m.room = m.count;
        if (gs_midi_parse(file, size, &m) == GS_OK) {
            song_stop(c);
            gm_start(s, &m, data >= 1 && l->data[0]);
            c->song = s;
            s = NULL;
            m.events = NULL;
        }
    }
    free(m.events);
    free(s);
    gs_share_drop(share);
}

static bool song_sounding(const struct client *c)
{
    if (!c->song || c->song_held)
        return false;
    if (c->song->playing)
        return true;
    for (int o = 0; o < GM_VOICES; o++)
        if (c->song->v[o].on)
            return true;
    return false;
}

static bool chip_ready(struct client *c)
{
    if (!c->chip) {
        if (!(c->chip = malloc(sizeof(struct doc))))
            return false;
        doc_reset(c->chip);
    }
    return true;
}

static void letter(const struct gs_message *m)
{
    const struct sound_letter *l = (const void *)m->data;
    u32 head = (u32)(sizeof(*l) - sizeof(l->data));
    if (m->length < head)
        return;
    u32 data = m->length - head;
    struct client *c = client_for(m->from_task, l->kind != SOUND_QUIET);
    if (!c)
        return;
    switch (l->kind) {
    case SOUND_CHIP:
        if (!chip_ready(c))
            return;
        for (u32 i = 0; i < l->count && (i + 1) * 2 <= data; i++)
            doc_write(c->chip, l->data[2 * i], l->data[2 * i + 1], !l->arg);
        break;
    case SOUND_CHIP_MEMORY:
        if (!chip_ready(c))
            return;
        for (u32 i = 0; i < l->count && i < data; i++)
            c->chip->ram[(l->arg + i) & 0xffff] = l->data[i];
        break;
    case SOUND_CHIP_VOLUME:
        c->volume = (u8)(l->arg & 15);
        break;
    case SOUND_CLICKS:
        clicks(c, l, data);
        break;
    case SOUND_WAV:
        wav_start(c, l);
        break;
    case SOUND_QUIET:
        client_quiet(c);
        break;
    case SOUND_SONG:
        song_start(c, l, data);
        break;
    case SOUND_SONG_PAUSE:
        if (c->song)
            c->song_held = l->arg != 0;
        break;
    case SOUND_SONG_STOP:
        song_stop(c);
        break;
    }
}

/* ---- Mixing ---- */

static bool busy(struct client *c)
{
    if (!c->task)
        return false;
    if (!c->spk.playing && c->spk.n > c->spk.r && (c->spk.ended || c->spk.n - c->spk.r >= RATE / 8))
        c->spk.playing = true;                 /* a burst waits until it ends, or 1/8 s is ready */
    if (c->spk.playing || (c->chip && doc_running(c->chip)) || song_sounding(c))
        return true;
    for (int i = 0; i < WAVS; i++)
        if (c->wavs[i].share)
            return true;
    return false;
}

static bool anything_playing(void)
{
    bool any = false;
    for (int i = 0; i < CLIENTS; i++)
        any |= busy(&clients[i]);
    return any;
}

static void mix_piece(short *out)
{
    static int sum[PIECE * 2];
    memset(sum, 0, sizeof(sum));
    for (int k = 0; k < CLIENTS; k++) {
        struct client *c = &clients[k];
        if (!busy(c))
            continue;
        bool chip = c->chip && doc_running(c->chip);
        double steps = chip ? (double)doc_rate(c->chip) / RATE : 0;
        for (int i = 0; i < PIECE; i++) {
            int v = 0;
            if (c->spk.playing && c->spk.r < c->spk.n)
                v = c->spk.samples[c->spk.r++];
            if (chip) {
                for (c->phase += steps; c->phase >= 1; c->phase--)
                    c->last = doc_step(c->chip);
                v += c->last * c->volume / 15 / 4;
            }
            sum[2 * i] += v;
            sum[2 * i + 1] += v;
        }
        if (c->spk.r >= c->spk.n) {
            c->spk.r = c->spk.n = 0;
            c->spk.playing = false;
        }
        if (song_sounding(c)) {
            static int song[PIECE];
            memset(song, 0, sizeof(song));
            if (!gm_render(c->song, song, PIECE, RATE))
                song_stop(c);                  /* played once, and rung out */
            for (int i = 0; i < PIECE; i++) {
                int v = song[i] * c->volume / 15;
                sum[2 * i] += v;
                sum[2 * i + 1] += v;
            }
        }
        for (int j = 0; j < WAVS; j++) {
            struct wav *w = &c->wavs[j];
            if (!w->share)
                continue;
            for (int i = 0; i < PIECE; i++) {
                u32 f = (u32)w->at;
                if (f >= w->frames) {
                    wav_stop(w);
                    break;
                }
                int l = w->samples[f * w->channels], r = w->samples[f * w->channels + w->channels - 1];
                sum[2 * i] += l;
                sum[2 * i + 1] += r;
                w->at += w->step;
            }
        }
    }
    for (int i = 0; i < PIECE * 2; i++)
        out[i] = (short)(sum[i] > 32767 ? 32767 : sum[i] < -32768 ? -32768 : sum[i]);
}

/* Keeps about AHEAD ms waiting at the kernel while anything plays. */
static void feed(void)
{
    if (no_card || !anything_playing())
        return;
    i64 left = gs_sound_left();
    if (left < 0)
        left = 0;
    static short piece[PIECE * 2];
    for (; left < AHEAD && anything_playing(); left += 1000 * PIECE / RATE) {
        mix_piece(piece);
        int err = gs_sound_add(piece, sizeof(piece), RATE, 2);
        if (err == GS_ERR_NOT_FOUND || err == GS_ERR_DENIED) {
            no_card = true;                    /* nothing to play on: stay quiet */
            for (int i = 0; i < CLIENTS; i++)
                if (clients[i].task)
                    client_quiet(&clients[i]);
            return;
        }
        if (err)
            break;
    }
}

/* Clients whose programs have ended. */
static void sweep(void)
{
    struct gs_task_info list[64];
    int n = gs_tasks(list, 64);
    if (n < 0)
        return;
    for (int i = 0; i < CLIENTS; i++) {
        if (!clients[i].task)
            continue;
        bool alive = false;
        for (int k = 0; k < n; k++)
            if (list[k].id == clients[i].task && strcmp(list[k].state, "Done") != 0)
                alive = true;
        if (!alive)
            client_free(&clients[i]);
    }
}

int main(void)
{
    int box = gs_box_open(MUSICSHOP_BOX, GS_POST_ANYONE);
    if (box < 0) {
        gs_log_printf(GS_LOG_WARNING, "  [musicshop] can't open its letterbox: %s\n", gs_error_text(box));
        return 1;
    }
    gs_box_bell(box, BELL_BOX);
    for (;;) {
        u32 rang = gs_bell_wait(GS_BELL(BELL_BOX) | GS_BELL(BELL_ENDED),
                                anything_playing() ? 1000 * PIECE / RATE : GS_FOREVER);
        struct gs_message m;
        while (gs_box_collect(box, &m, 0) >= 0)
            letter(&m);
        if (rang & GS_BELL(BELL_ENDED))
            sweep();
        feed();
    }
}
