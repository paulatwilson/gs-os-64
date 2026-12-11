/* song: a song written in Tinker, played on the Mac into a WAV file, as
 * Music Shop plays it in GS/OS: the same General MIDI chip (gmsynth.h)
 * and the same VoxBox singing its lines in time (voxbox.h, voxtext.h),
 * mixed the same way, 48,000 a second in 20 ms pieces (one side kept:
 * Music Shop plays the song the same on both). For the promo
 * preview (tools/promo/preview.sh), so the film can be heard without
 * GS/OS.
 *
 *   song OUT.wav WORDS SONG [SYLLABLES]
 *
 * SYLLABLES, if given, is written with each line's words and how many
 * syllables VoxBox sings in each word (vox_syllables), a tab between:
 *   I am a little code person\t1 1 1 2 1 2
 * for the film's sung words, as MusicShop's syllables gives them in GS/OS.
 * WORDS is VoxBox's word list (build/voxbox/Words, made by make). SONG
 * is the song as text, one thing a line, made from Tinker's Song record
 * by tools/promo/song.js:
 *   tempo 118
 *   beats 304
 *   voice 0.3 0.6 1 0 1          (voice robot speed pitch lively)
 *   part 38                      (an instrument, or 128 for drums)
 *   note 0 45 0.5 0.95           (at pitch length loudness, in beats)
 *   line I am a little code person
 *   sung 80 0.5 57               (at length pitch: a note of the line)
 *
 * The MIDI events are made as Tinker's playMusic makes them
 * (tinker/runtime/music.c, song_file), and the lines started as Music
 * Shop starts them (userland/system/musicshop.c, sung_due). */
#include "gs.h"
#include "ensoniq.h"
#include "midi.h"
#include "gmsynth.h"
#include "voxbox.h"
#include "voxtext.h"

#define RATE   48000
#define PIECE  (RATE / 50)
#define TICKS  960
#define DRUMS  128
#define SUNG   2

struct line {
    char words[256];
    struct vox_note notes[VOX_MOST];
    int count;
    struct vox_line sung;
    double tick;
};

static struct gs_midi_event events[GS_MIDI_MAX_EVENTS];
static struct line lines[256];
static struct gm_song song;
static struct vox_say *says[SUNG];
static int waits[SUNG];

static u32 ticks(double beats) { return (u32)(beats * TICKS + 0.5); }

static int earlier(const void *a, const void *b)
{
    const struct gs_midi_event *x = a, *y = b;
    if (x->tick != y->tick)
        return x->tick < y->tick ? -1 : 1;
    /* At one tick, as playMusic orders them: the tempo and instruments,
     * notes ending, then notes starting. */
    int ox = x->kind == GS_MIDI_NOTE_OFF ? 1 : x->kind == GS_MIDI_NOTE_ON ? 2 : 0;
    int oy = y->kind == GS_MIDI_NOTE_OFF ? 1 : y->kind == GS_MIDI_NOTE_ON ? 2 : 0;
    return ox - oy;
}

static void put32(FILE *f, u32 v) { fputc(v & 255, f); fputc(v >> 8 & 255, f); fputc(v >> 16 & 255, f); fputc(v >> 24, f); }
static void put16(FILE *f, u32 v) { fputc(v & 255, f); fputc(v >> 8 & 255, f); }

int main(int argc, char **argv)
{
    /* No stdin or stderr: built with GS/OS's own headers first, whose
     * stdio.h has them where the Mac's libc doesn't. */
    if (argc != 4 && argc != 5) {
        printf("usage: song OUT.wav WORDS SONG [SYLLABLES]\n");
        return 2;
    }
    FILE *in = fopen(argv[3], "rb");
    if (!in) {
        printf("song: can't read %s\n", argv[3]);
        return 1;
    }
    static char list[1 << 22];
    FILE *lf = fopen(argv[2], "rb");
    if (!lf) {
        printf("song: can't read %s\n", argv[2]);
        return 1;
    }
    vox_use_words(list, fread(list, 1, sizeof list, lf));
    fclose(lf);

    double tempo = 120, beats = 0;
    struct vox_voice voice = { 0.3f, 0.2f, 1, 0, 1 };
    u32 n = 0, nlines = 0;
    int channel = 9, next_channel = 0;
    char buf[1024];
    while (fgets(buf, sizeof buf, in)) {
        buf[strcspn(buf, "\n")] = 0;
        if (!strncmp(buf, "tempo ", 6)) {
            tempo = strtod(buf + 6, NULL);
            events[n++] = (struct gs_midi_event){ .kind = GS_MIDI_TEMPO, .tempo = (u32)(60e6 / tempo + 0.5) };
        } else if (!strncmp(buf, "beats ", 6)) {
            beats = strtod(buf + 6, NULL);
        } else if (!strncmp(buf, "voice ", 6)) {
            sscanf(buf + 6, "%f %f %f %f %f", &voice.voice, &voice.robot, &voice.speed, &voice.pitch, &voice.lively);
        } else if (!strncmp(buf, "part ", 5)) {
            int instrument = atoi(buf + 5);
            channel = 9;
            if (instrument != DRUMS) {
                channel = next_channel++;
                if (channel >= 9)
                    channel++;              /* past the drums' */
                events[n++] = (struct gs_midi_event){ 0, GS_MIDI_PROGRAM, (u8)channel, (u8)instrument, 0, 0 };
            }
        } else if (!strncmp(buf, "note ", 5)) {
            double at, length, loud;
            int pitch;
            sscanf(buf + 5, "%lf %d %lf %lf", &at, &pitch, &length, &loud);
            u8 velocity = (u8)(loud * 127 < 1 ? 1 : (int)(loud * 127 + 0.5));
            if (n + 2 >= GS_MIDI_MAX_EVENTS)
                return 1;
            events[n++] = (struct gs_midi_event){ ticks(at), GS_MIDI_NOTE_ON, (u8)channel, (u8)pitch, velocity, 0 };
            events[n++] = (struct gs_midi_event){ ticks(at + length), GS_MIDI_NOTE_OFF, (u8)channel, (u8)pitch, 0, 0 };
        } else if (!strncmp(buf, "line ", 5) && nlines < 256) {
            snprintf(lines[nlines++].words, sizeof lines[0].words, "%s", buf + 5);
        } else if (!strncmp(buf, "sung ", 5) && nlines) {
            struct line *l = &lines[nlines - 1];
            double at, length, pitch;
            sscanf(buf + 5, "%lf %lf %lf", &at, &length, &pitch);
            double beat = 60000.0 / tempo;
            if (l->count < VOX_MOST)
                l->notes[l->count++] = (struct vox_note){ (float)(at * beat), (float)(length * beat), (float)pitch };
        }
    }
    qsort(events, n, sizeof(events[0]), earlier);
    struct gs_midi m = { .ticks_per_quarter = TICKS, .end = ticks(beats), .loop_start = 0, .loop_end = ticks(beats),
                         .count = n, .events = events, .room = n };
    double beat = 60000.0 / tempo;
    for (u32 k = 0; k < nlines; k++) {
        struct line *l = &lines[k];
        if (!vox_sing(&l->sung, l->words, l->notes, l->count, &voice)) {
            printf("song: can't sing \"%s\"\n", l->words);
            return 1;
        }
        /* It starts its first consonants' length before its first note. */
        double start = (l->notes[0].at - l->sung.lead) / beat * TICKS;
        l->tick = start > 0 ? (u32)start : 0;
        l->sung.lead = 0;
    }

    if (argc == 5) {
        FILE *sf = fopen(argv[4], "wb");
        if (!sf) {
            printf("song: can't write %s\n", argv[4]);
            return 1;
        }
        for (u32 k = 0; k < nlines; k++) {
            int counts[64];
            int words = vox_syllables(lines[k].words, counts, 64);
            fprintf(sf, "%s\t", lines[k].words);
            for (int i = 0; i < words; i++)
                fprintf(sf, i ? " %d" : "%d", counts[i]);
            fprintf(sf, "\n");
        }
        fclose(sf);
    }
    FILE *out = fopen(argv[1], "wb");
    if (!out) {
        printf("song: can't write %s\n", argv[1]);
        return 1;
    }
    fwrite("RIFF\0\0\0\0WAVEfmt ", 1, 16, out);
    put32(out, 16); put16(out, 1); put16(out, 1); put32(out, RATE); put32(out, RATE * 2); put16(out, 2); put16(out, 16);
    fwrite("data\0\0\0\0", 1, 8, out);
    u32 frames = 0;
    gm_start(&song, &m, false);
    static int sum[PIECE * 2], tune[PIECE];
    static float voice_out[PIECE];
    bool playing = true;
    for (;;) {
        memset(sum, 0, sizeof sum);
        bool any = false;
        if (playing) {
            memset(tune, 0, sizeof tune);
            double before = song.tick;
            playing = gm_render(&song, tune, PIECE, RATE);
            if (playing) {
                any = true;
                double after = song.tick, a_ms = song.ticks_a_ms;
                for (u32 k = 0; k < nlines; k++) {
                    if (!(lines[k].tick >= before && lines[k].tick < after))
                        continue;
                    int slot = 0;                   /* a free one, else the one furthest on */
                    for (int i = 0; i < SUNG; i++)
                        if (!says[i] || (says[slot] && says[i]->ms_at > says[slot]->ms_at))
                            slot = i;
                    free(says[slot]);
                    says[slot] = malloc(sizeof(struct vox_say));
                    vox_start(says[slot], &lines[k].sung, &voice);
                    int samples = (int)((lines[k].tick - before) / a_ms * RATE / 1000);
                    waits[slot] = samples < 0 ? 0 : samples >= PIECE ? PIECE - 1 : samples;
                }
                for (int i = 0; i < PIECE; i++) {
                    sum[2 * i] += tune[i];
                    sum[2 * i + 1] += tune[i];
                }
            }
        }
        for (int j = 0; j < SUNG; j++) {
            if (!says[j])
                continue;
            any = true;
            memset(voice_out, 0, sizeof voice_out);
            vox_render(says[j], voice_out + waits[j], PIECE - waits[j], RATE);
            for (int i = waits[j]; i < PIECE; i++) {
                int v = vox_level(voice_out[i]);
                sum[2 * i] += v;
                sum[2 * i + 1] += v;
            }
            waits[j] = 0;
            if (says[j]->ms_at >= says[j]->total_ms) {
                free(says[j]);
                says[j] = NULL;
            }
        }
        if (!any)
            break;
        for (int i = 0; i < PIECE * 2; i += 2)         /* both sides are the same: one is kept */
            put16(out, (u32)(u16)(short)(sum[i] > 32767 ? 32767 : sum[i] < -32768 ? -32768 : sum[i]));
        frames += PIECE;
    }
    fseek(out, 4, SEEK_SET);
    put32(out, 36 + frames * 2);
    fseek(out, 40, SEEK_SET);
    put32(out, frames * 2);
    fclose(out);
    printf("%s: %.1f seconds\n", argv[1], frames / (double)RATE);
    return 0;
}
