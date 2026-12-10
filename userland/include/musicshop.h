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

/* ---- The letters (only libgs and the server use these) ---- */

#define MUSICSHOP_BOX "musicshop"

#define SOUND_CHIP          1    /* arg: 1 set only. data: `count` (register, value) pairs */
#define SOUND_CHIP_MEMORY   2    /* arg: the address. data: `count` bytes */
#define SOUND_CHIP_VOLUME   3    /* arg: 0 to 15 */
#define SOUND_CLICKS        4    /* arg: 1 more to come. data: `count` runs, two u32 each: gap, count */
#define SOUND_WAV           5    /* arg: a share holding the WAV file, given read-only */
#define SOUND_QUIET         6
#define SOUND_SONG          7    /* arg: a share holding the MIDI file, given read-only;
                                    count: its length; data[0]: 1 to loop */
#define SOUND_SONG_PAUSE    8    /* arg: 1 held, 0 on again */
#define SOUND_SONG_STOP     9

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
