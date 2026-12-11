/* MusicShop.tnkl's functions (docs/tinker-spec.md, milestone 3): sound,
 * through Music Shop, GS/OS's sound server (musicshop.h), in text and on
 * the desktop alike. Each gives back an error, as reading a file does:
 * a file that can't be played ("Notes.wav: ..."), or Music Shop itself
 * ("Music Shop: ...", when there's no sound). A program's sounds stop
 * when it ends. */

#include "runtime.h"
#include "musicshop.h"
#include "midi.h"
#include <stdlib.h>
#include <string.h>

static const char music_shop[] = "Music Shop";

/* An error from Music Shop about a file, or none. */
static struct tk_string *about_file(const struct tk_string *file, int err)
{
    return err == GS_OK ? NULL : tk_rt_gs_error(file->bytes, (usize)file->len, err);
}

/* An error from Music Shop itself, or none. */
static struct tk_string *about_server(int err)
{
    if (err == GS_ERR_NO_MEMORY)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    return err == GS_OK ? NULL : tk_rt_error_about(music_shop, sizeof(music_shop) - 1, gs_error_text(err));
}

/* A WAV file, played alongside whatever else is playing. */
struct tk_string *tinker_playSound(struct tk_string *file)
{
    return about_file(file, gs_play_sound(file->bytes, NULL));
}

/* A song, a MIDI file: one at a time, a new one taking over; with loop
 * it goes round for ever. */
struct tk_string *tinker_playSong(struct tk_string *file, i64 loop)
{
    return about_file(file, gs_play_song(file->bytes, loop != 0));
}

struct tk_string *tinker_pauseSong(i64 paused)
{
    return about_server(gs_song_pause(paused != 0));
}

struct tk_string *tinker_stopSong(void)
{
    return about_server(gs_song_stop());
}

/* Every sound of this program's playing now stops (its song goes on:
 * stopSong stops that). */
double tinker_songBeat(void)
{
    double beat;
    return gs_song_beat(&beat) == GS_OK ? beat : -1.0;
}

struct tk_string *tinker_stopSounds(void)
{
    return about_server(gs_sound_quiet());
}

/* ---- Music written in Tinker (MusicShop.tnkl's Song) ----
 *
 * A Song is turned into MIDI's events, written as a MIDI file in memory
 * (gs_midi_write), and played or saved as any MIDI file is: so Music
 * Shop has one kind of song, and a saved one opens anywhere. Records are
 * read by field place: the order of their names (runtime.h). Each part
 * not drums gets its own channel, its instrument set at the start; drums
 * are General MIDI's channel 10. */

enum note_field { N_AT, N_LENGTH, N_LOUDNESS, N_PITCH };
enum part_field { P_INSTRUMENT, P_NOTES };
enum song_field { S_BEATS, S_LINES, S_LOOP_FROM, S_PARTS, S_TEMPO, S_VOICE };
enum voice_field { V_LIVELY, V_PITCH, V_ROBOT, V_SPEED, V_VOICE };
enum line_field { L_NOTES, L_WORDS };

#define TICKS 960                   /* a beat: halves, thirds and fifths of it come out whole */
#define DRUMS 128                   /* MusicShop.tnkl's drums */

static double decimal(i64 bits)
{
    double d;
    memcpy(&d, &bits, sizeof(d));
    return d;
}

/* The nearest whole number to x, 0 or more. */
static u64 nearest(double x)
{
    return (u64)(x + 0.5);
}

/* Beats as ticks; a time that isn't one stops. */
static u32 ticks(double beats)
{
    if (!(beats >= 0 && beats * TICKS <= 0x0fffffff))
        tk_rt_stop_here(TK_STOP_NOT_A_SONG);
    return (u32)nearest(beats * TICKS);
}

/* At one tick: the tempo and instruments first, then notes ending, then
 * notes starting, so a note played again straight after itself sounds. */
static int order(const struct gs_midi_event *e)
{
    return e->kind == GS_MIDI_NOTE_OFF ? 1 : e->kind == GS_MIDI_NOTE_ON ? 2 : 0;
}

static int earlier(const void *a, const void *b)
{
    const struct gs_midi_event *x = a, *y = b;
    if (x->tick != y->tick)
        return x->tick < y->tick ? -1 : 1;
    return order(x) - order(y);
}

/* The song as a MIDI file, in memory the caller frees; GS_ERR_TOO_BIG
 * past what Music Shop plays. A song that isn't one stops. */
static int song_file(const struct tk_record *song, u8 **file, u64 *size)
{
    double tempo = decimal(song->fields[S_TEMPO]), beats = decimal(song->fields[S_BEATS]);
    double loop_from = decimal(song->fields[S_LOOP_FROM]);
    double us = tempo > 0 ? 60e6 / tempo : 0;
    if (!(us >= 0.5 && us < 0xffffff + 0.5) || !(beats > 0) || !(loop_from >= 0 && loop_from < beats))
        tk_rt_stop_here(TK_STOP_NOT_A_SONG);
    u32 end = ticks(beats), loop_start = ticks(loop_from);
    if (loop_start >= end)
        tk_rt_stop_here(TK_STOP_NOT_A_SONG);

    /* Counted first, and checked, so the events fit in one go. */
    const struct tk_list *parts = (const struct tk_list *)song->fields[S_PARTS];
    u64 count = 1, channels = 0;
    for (i64 p = 0; p < parts->len; p++) {
        const struct tk_record *part = (const struct tk_record *)parts->items[p];
        i64 instrument = part->fields[P_INSTRUMENT];
        if (instrument < 0 || instrument > DRUMS)
            tk_rt_stop_here(TK_STOP_NOT_A_SONG);
        if (instrument != DRUMS) {
            if (++channels > 15)
                tk_rt_stop_here(TK_STOP_NOT_A_SONG);
            count++;
        }
        count += 2 * (u64)((const struct tk_list *)part->fields[P_NOTES])->len;
    }
    if (count > GS_MIDI_MAX_EVENTS)
        return GS_ERR_TOO_BIG;
    struct gs_midi_event *events = malloc(count * sizeof(*events));
    if (!events)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);

    u32 n = 0;
    events[n++] = (struct gs_midi_event){ .kind = GS_MIDI_TEMPO, .tempo = (u32)nearest(us) };
    u8 next_channel = 0;
    for (i64 p = 0; p < parts->len; p++) {
        const struct tk_record *part = (const struct tk_record *)parts->items[p];
        i64 instrument = part->fields[P_INSTRUMENT];
        u8 channel = 9;
        if (instrument != DRUMS) {
            channel = next_channel++;
            if (channel >= 9)
                channel++;              /* past the drums' */
            events[n++] = (struct gs_midi_event){ 0, GS_MIDI_PROGRAM, channel, (u8)instrument, 0, 0 };
        }
        const struct tk_list *notes = (const struct tk_list *)part->fields[P_NOTES];
        for (i64 i = 0; i < notes->len; i++) {
            const struct tk_record *note = (const struct tk_record *)notes->items[i];
            double at = decimal(note->fields[N_AT]), length = decimal(note->fields[N_LENGTH]);
            double loud = decimal(note->fields[N_LOUDNESS]);
            i64 pitch = note->fields[N_PITCH];
            if (pitch < 0 || pitch > 127 || !(loud > 0 && loud <= 1) || !(length > 0) || !(at + length <= beats)) {
                free(events);
                tk_rt_stop_here(TK_STOP_NOT_A_SONG);
            }
            u32 on = ticks(at), off = ticks(at + length);
            if (off <= on || off > end) {
                free(events);
                tk_rt_stop_here(TK_STOP_NOT_A_SONG);
            }
            u8 velocity = (u8)(loud * 127 < 1 ? 1 : nearest(loud * 127));
            events[n++] = (struct gs_midi_event){ on, GS_MIDI_NOTE_ON, channel, (u8)pitch, velocity, 0 };
            events[n++] = (struct gs_midi_event){ off, GS_MIDI_NOTE_OFF, channel, (u8)pitch, 0, 0 };
        }
    }
    qsort(events, n, sizeof(*events), earlier);

    struct gs_midi m = { .ticks_per_quarter = TICKS, .end = end, .loop_start = loop_start,
                         .loop_end = end, .count = n, .events = events, .room = n };
    int err = gs_midi_write(&m, NULL, 0, size);
    if (!err) {
        *file = malloc(*size);
        if (!*file) {
            free(events);
            tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
        }
        err = gs_midi_write(&m, *file, *size, size);
        if (err)
            free(*file);
    }
    free(events);
    return err;
}

/* A Voice record as Music Shop's; one out of range stops. */
static struct gs_voice voice_of(const struct tk_record *v)
{
    struct gs_voice out = { (float)decimal(v->fields[V_VOICE]), (float)decimal(v->fields[V_ROBOT]),
                            (float)decimal(v->fields[V_SPEED]), (float)decimal(v->fields[V_PITCH]),
                            (float)decimal(v->fields[V_LIVELY]) };
    if (!(out.voice >= 0 && out.voice <= 1) || !(out.robot >= 0 && out.robot <= 1) ||
        !(out.speed >= 0.25f && out.speed <= 4) || !(out.pitch >= 0 && out.pitch <= 127) ||
        !(out.lively >= 0 && out.lively <= 3))
        tk_rt_stop_here(TK_STOP_NOT_A_VOICE);
    return out;
}

/* The words said by VoxBox: how long they'll take, in ms, and an error. */
struct tk_two tinker_say(struct tk_string *words, struct tk_record *voice)
{
    struct gs_voice v = voice_of(voice);
    u64 ms = 0;
    int err = gs_say(words->bytes, &v, &ms);
    double took = (double)ms;
    struct tk_two r;
    memcpy(&r.a, &took, sizeof(r.a));
    r.b = (i64)about_server(err);
    return r;
}

static const struct tk_shape ints = { TK_SHAPE_LIST, 1, { NULL } };   /* ints have no shape */

/* How many syllables VoxBox sings in each word: each takes a note. */
struct tk_list *tinker_syllables(struct tk_string *words)
{
    static int counts[256];
    int n = gs_syllables(words->bytes, counts, 256);
    struct tk_list *l = tk_rt_list_new(&ints, n);
    for (int i = 0; i < n; i++)
        l->items[i] = counts[i];
    return l;
}

struct tk_string *tinker_stopSaying(void)
{
    return about_server(gs_say_stop());
}

/* A song written in Tinker, played as a MIDI file is, its lines sung
 * in time by VoxBox. */
struct tk_string *tinker_playMusic(struct tk_record *song, i64 loop)
{
    u8 *file;
    u64 size;
    struct gs_voice v = voice_of((const struct tk_record *)song->fields[S_VOICE]);
    const struct tk_list *lines = (const struct tk_list *)song->fields[S_LINES];
    double beats = decimal(song->fields[S_BEATS]);
    /* The lines, as libgs takes them: checked before anything is made. */
    i64 total = 0;
    for (i64 k = 0; k < lines->len; k++) {
        const struct tk_record *line = (const struct tk_record *)lines->items[k];
        const struct tk_list *notes = (const struct tk_list *)line->fields[L_NOTES];
        if (!notes->len)
            tk_rt_stop_here(TK_STOP_NOT_A_SONG);
        for (i64 i = 0; i < notes->len; i++) {
            const struct tk_record *note = (const struct tk_record *)notes->items[i];
            double at = decimal(note->fields[N_AT]), length = decimal(note->fields[N_LENGTH]);
            i64 pitch = note->fields[N_PITCH];
            if (pitch < 1 || pitch > 127 || !(at >= 0) || !(length > 0) || !(at + length <= beats))
                tk_rt_stop_here(TK_STOP_NOT_A_SONG);
        }
        total += notes->len;
    }
    int err = song_file(song, &file, &size);
    if (err)
        return about_server(err);
    if (!lines->len) {
        err = gs_play_song_data(file, size, loop != 0);
        free(file);
        return about_server(err);
    }
    struct gs_sung_line *sung = malloc((usize)lines->len * sizeof(*sung));
    struct gs_sung_note *sung_notes = malloc((usize)(total ? total : 1) * sizeof(*sung_notes));
    if (!sung || !sung_notes)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    i64 at_note = 0;
    for (i64 k = 0; k < lines->len; k++) {
        const struct tk_record *line = (const struct tk_record *)lines->items[k];
        const struct tk_list *notes = (const struct tk_list *)line->fields[L_NOTES];
        sung[k] = (struct gs_sung_line){ ((const struct tk_string *)line->fields[L_WORDS])->bytes,
                                         &sung_notes[at_note], (int)notes->len };
        for (i64 i = 0; i < notes->len; i++) {
            const struct tk_record *note = (const struct tk_record *)notes->items[i];
            sung_notes[at_note++] = (struct gs_sung_note){ (float)decimal(note->fields[N_AT]),
                                                           (float)decimal(note->fields[N_LENGTH]),
                                                           (float)note->fields[N_PITCH] };
        }
    }
    err = gs_play_song_sung(file, size, loop != 0, decimal(song->fields[S_TEMPO]), sung, (int)lines->len, &v);
    free(sung_notes);
    free(sung);
    free(file);
    return about_server(err);
}

/* Saved as a MIDI file, type MIDI. */
struct tk_string *tinker_saveSong(struct tk_record *song, struct tk_string *name)
{
    u8 *file;
    u64 size;
    int err = song_file(song, &file, &size);
    if (err)
        return about_server(err);
    int fd = gs_open(name->bytes, GS_OPEN_WRITE, "MIDI");
    if (fd < 0) {
        free(file);
        return about_file(name, fd);
    }
    i64 put = gs_write(fd, file, size);
    int closed = gs_close(fd);
    free(file);
    return about_file(name, put < 0 ? (int)put : closed < 0 ? closed : GS_OK);
}
