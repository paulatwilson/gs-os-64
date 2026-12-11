/* Music Shop, the sound server: how every program plays sound (Paul's choice, 6 Dec
 * 2026). System/musicshop is the only program that calls the kernel's
 * sound call (GS_CALL_SOUND); everything else, the startup chime, GS/BASIC
 * and apps alike, asks it, through its letterbox, with the calls below.
 *
 * What it plays, for each program on its own, all mixed together and
 * heard whether or not the program is in front (Paul's choice):
 *   - an Ensoniq 5503 chip of its own (ensoniq.h): registers, memory and
 *     a volume, as a IIgs program writes them through the Sound GLU;
 *   - Apple II speaker clicks;
 *   - WAV files (16-bit PCM, mono or stereo, any rate);
 *   - a song: a MIDI file, played with General MIDI's instruments on a
 *     chip of the song's own (gmsynth.h; Paul's choice, 8 Dec 2026).
 * A program's chip and sounds go when it ends. The server mixes in 20 ms
 * pieces, keeping about 120 ms ready, at 48,000 samples a second, stereo.
 *
 * Small things go as letters; a WAV goes in a share given to the server
 * read-only. libgs (userland/lib/sound.c) builds them, so programs never
 * see these: */
#ifndef MUSICSHOP_H
#define MUSICSHOP_H

#include "gs.h"

/* ---- For programs (libgs) ----
 * Each returns GS_OK, or an error: GS_ERR_NOT_FOUND if there's no sound
 * server (the system isn't up yet, or has no sound). Nothing waits for the
 * sound to play. */

/* Registers written: `count` pairs of register and value. With set_only
 * the registers are only set and nothing starts, to bring the chip up to
 * date. Up to SOUND_CHIP_PAIRS pairs a call; more are sent in several. */
int gs_sound_chip(const u8 (*pairs)[2], int count, bool set_only);
/* `n` bytes of the chip's memory, from `at`. */
int gs_sound_chip_memory(u32 at, const u8 *bytes, int n);
/* The chip's volume, 0 to 15 (the Sound GLU's). */
int gs_sound_chip_volume(int volume);
/* Speaker clicks: `n` runs of runs[i][1] clicks, each runs[i][0] µs
 * after the one before. `more`: the burst goes on in the next call. */
int gs_sound_clicks(const u32 (*runs)[2], int n, bool more);
/* Everything of this program's stops: its clicks, its WAVs, its chip. */
int gs_sound_quiet(void);
/* gs_play_sound(path, &ms) in gs.h plays a WAV file through the server
 * too, and says how long it lasts. */
/* A song: a MIDI file (midi.h), checked here, so a bad one is this
 * program's error. One a program at a time: a new one takes over. With
 * `loop` it goes round for ever (between its loopStart and loopEnd
 * markers, if it has them); otherwise it plays once. Its own chip, so the
 * program's chip sounds play alongside it. */
int gs_play_song(const char *path, bool loop);
/* The same, from a MIDI file held in memory: made with gs_midi_write
 * (midi.h), say, so a program can write its own music. Copied, so the
 * memory is the program's again at once. */
int gs_play_song_data(const u8 *file, u64 size, bool loop);
int gs_song_pause(bool paused);         /* held where it is, or on again */
int gs_song_stop(void);
/* Where this program's song is now, as it's heard: in beats from its
 * start (going back to where it loops from as it loops round), so
 * pictures can keep time with it. GS_ERR_NOT_FOUND if it has no song
 * playing, or there's no sound. The first call asks the server to keep
 * this program's clock (SOUND_SONG_CLOCK), so it says not found until
 * the server's next 20 ms piece. */
int gs_song_beat(double *beat);

/* ---- VoxBox, Music Shop's voice (docs/voxbox-spec.md) ----
 *
 * Words spoken, or sung with a song, in a voice made by rules: no
 * recordings. Words are read as British English says them (a word list
 * in System/VoxBox/Words, then spelling rules). Phonemes in square
 * brackets are said as written: "Hello [K OW1 D] person". */

/* A voice. gs_voice_plain is the usual one. */
struct gs_voice {
    float voice;                /* 0 deep (a man's) to 1 high (a woman's) */
    float robot;                /* 0 speech's tune to 1 one pitch and a hard buzz */
    float speed;                /* 1 unhurried; 2 twice as fast (0.25 to 4) */
    float pitch;                /* a MIDI note to speak round; 0 for the voice's own */
    float lively;               /* how far the pitch swings: 1 as people speak, 0 flat, 2 excited (0 to 3) */
};
extern const struct gs_voice gs_voice_plain;

/* Says the words, and says how long they'll take (ms may be NULL). One
 * line a program at a time: a new one takes over. At most about 40
 * words (GS_ERR_TOO_BIG); GS_ERR_BAD_CALL for a voice out of range. */
int gs_say(const char *words, const struct gs_voice *voice, u64 *ms);
int gs_say_stop(void);

/* How many syllables (vowel sounds) VoxBox sings in each word of the
 * text, words split at spaces: counts[0] the first's. Up to `room`;
 * returns how many words. Sung, each takes the next note, so a picture
 * can show the words in time. */
int gs_syllables(const char *words, int *counts, int room);

/* A line sung with a song: each vowel sound of the words takes the next
 * note (a note's start and length in beats from the song's start, its
 * pitch a MIDI note); notes left over hold the last vowel. */
struct gs_sung_note { float at, length, pitch; };
struct gs_sung_line {
    const char *words;
    const struct gs_sung_note *notes;
    int count;
};
/* gs_play_song_data, with lines sung in time with it (and again each
 * time it loops). `tempo` is the song's, in beats a minute: lines keep
 * time only with a song of one tempo. */
int gs_play_song_sung(const u8 *file, u64 size, bool loop, double tempo, const struct gs_sung_line *lines,
                      int count, const struct gs_voice *voice);

/* ---- The letters (only libgs and the server use these) ---- */

#define MUSICSHOP_BOX "musicshop"

#define SOUND_CHIP          1    /* arg: 1 set only. data: `count` (register, value) pairs */
#define SOUND_CHIP_MEMORY   2    /* arg: the address. data: `count` bytes */
#define SOUND_CHIP_VOLUME   3    /* arg: 0 to 15 */
#define SOUND_CLICKS        4    /* arg: 1 more to come. data: `count` runs, two u32 each: gap, count */
#define SOUND_WAV           5    /* arg: a share holding the WAV file, given read-only */
#define SOUND_QUIET         6
#define SOUND_SONG          7    /* arg: a share holding the MIDI file, given read-only;
                                    count: its length; data[0]: 1 to loop; data[1]: 1 if lines are
                                    sung with it, their share's number in data[4..7] and their
                                    length in data[8..11] (a vox_wire, as SOUND_SAY's) */
#define SOUND_SONG_PAUSE    8    /* arg: 1 held, 0 on again */
#define SOUND_SONG_STOP     9
#define SOUND_SAY          10    /* arg: a share holding lines to say (voxbox.h's vox_wire), given
                                    read-only; count: its length */
#define SOUND_SAY_STOP     11
#define SOUND_SONG_CLOCK   12    /* arg: a share holding a gs_song_clock, given for the server to write in */

/* A song's clock, as the server keeps it for a program (gs_song_beat).
 * Written for each 20 ms piece made, and when the song is held, goes on
 * or stops. `writes` goes up by one before and after (odd while it's
 * being written), so a reader reads again if it changed. */
struct gs_song_clock {
    volatile u32 writes;
    u32 playing;                 /* 1 while the program has a song, held or not */
    double beat;                 /* where the song was... */
    u64 heard_ms;                /* ...when gs_uptime() was this: when that beat is heard */
    double beats_a_ms;           /* how fast it goes on from there (0 while held) */
};

#define SOUND_LETTER_DATA  (GS_MESSAGE_MAX - 12)
#define SOUND_CHIP_PAIRS   (SOUND_LETTER_DATA / 2)
#define SOUND_CLICK_RUNS   (SOUND_LETTER_DATA / 8)

struct sound_letter {
    u32 kind;                    /* SOUND_... */
    u32 arg;
    u32 count;
    u8  data[SOUND_LETTER_DATA];
};

#endif
