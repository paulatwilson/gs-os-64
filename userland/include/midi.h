/* MIDI files (Standard MIDI Files, the MIDI Manufacturers Association's
 * standard, 1988), read into a list of events in time order, for Music
 * Shop to play (Paul's choice, 8 Dec 2026: songs are standard MIDI, so
 * any music program can write them).
 *
 * Read: format 0 (one track) and 1 (tracks played together), timed in
 * ticks a quarter note. Kept: notes, controllers, programs, pitch bend
 * and tempo. A loop is marked by a marker or text event "loopStart" and
 * "loopEnd" (any case), as many editors and game engines write them, or
 * controller 111 for its start. With no "loopEnd" the song loops at its
 * end; with no "loopStart", from the top.
 *
 * Nothing in the file is trusted: every length is checked against what's
 * left of its track before it's used, as for WAV files and fonts. */
#ifndef MIDI_H
#define MIDI_H

#include "gs.h"

#define GS_MIDI_MAX_TRACKS  64
#define GS_MIDI_MAX_EVENTS  65536
#define GS_MIDI_MAX_FILE    (1024 * 1024)

enum { GS_MIDI_NOTE_OFF = 1, GS_MIDI_NOTE_ON, GS_MIDI_CONTROL, GS_MIDI_PROGRAM,
       GS_MIDI_BEND, GS_MIDI_TEMPO };

struct gs_midi_event {
    u32 tick;                       /* from the start, in the file's ticks */
    u8  kind;                       /* GS_MIDI_ */
    u8  channel;                    /* 0 to 15 (channel 10 of the standard is 9) */
    u8  a, b;                       /* note and velocity; controller and value;
                                       the program; the bend, low and high 7 bits */
    u32 tempo;                      /* GS_MIDI_TEMPO: µs a quarter note */
};

struct gs_midi {
    u32 ticks_per_quarter;
    u32 end;                        /* the last tick of the longest track */
    u32 loop_start, loop_end;       /* in ticks; loop_end is `end` when none is marked */
    u32 count;                      /* events, in time order */
    struct gs_midi_event *events;   /* `room` of them, or NULL just to check and count */
    u32 room;
};

/* GS_OK and `m` filled in, or GS_ERR_BAD_FILE (not MIDI, or damaged),
 * GS_ERR_BAD_FORMAT (timed in SMPTE frames, or format 2), or
 * GS_ERR_TOO_BIG (more than `room`, or GS_MIDI_MAX_EVENTS, events). */
int gs_midi_parse(const u8 *file, u64 size, struct gs_midi *m);

/* A MIDI file made from `m`, the other way round: format 0 (one track),
 * timed in m->ticks_per_quarter (1 to 32,767), so a program can make a
 * song in memory to play (gs_play_song_data) or save. Its events, in
 * time order, are the ones gs_midi_parse gives back; the track ends at
 * m->end. A loop is marked "loopStart" at m->loop_start (when it isn't
 * 0) and "loopEnd" at m->loop_end (when it isn't m->end). With `out`
 * NULL, only *size is worked out, to know how much room to give.
 * GS_OK; GS_ERR_BAD_CALL for anything gs_midi_parse wouldn't give back
 * (out of order, past m->end, a loop not 0 <= start < end <= m->end);
 * GS_ERR_TOO_BIG past `room`, GS_MIDI_MAX_EVENTS or GS_MIDI_MAX_FILE, or
 * m->end past 0x0FFFFFFF ticks. */
int gs_midi_write(const struct gs_midi *m, u8 *out, u64 room, u64 *size);

#endif
