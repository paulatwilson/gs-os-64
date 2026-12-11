# Music Shop: the sound server

Music Shop plays every sound in GS/OS 64. It's a system program, `System/musicshop`, and the only program that may call the kernel's sound call. Everything else asks it: the startup chime, GS/BASIC, Solitaire, and every app to come.

Built 6 Dec 2026, and named by Paul.

## Why it exists

- **One way to make sound.** Before Music Shop, GS/BASIC's sound went to GS/Term as escape codes in its text output, and GS/Term played it. That broke our rules: a terminal shouldn't be a sound card, and a program's sound shouldn't depend on which shell is in front.
- **Reusable.** Any program, in text or on the desktop, plays sound the same way, with a few libgs calls.
- **Small kernel.** The kernel still plays one stream for one system program. Mixing lives in userland, in Music Shop.

## Paul's choices

| Question | Choice |
|---|---|
| How programs reach it | A letterbox, like the window server. Small things are letters; a WAV goes in a share |
| What programs can send | Ensoniq chip writes, Apple II speaker clicks, WAV files, and songs as MIDI files (8 Dec 2026) |
| Whose sound is heard | Everyone's, mixed, whether the program is in front or not |
| The name | Music Shop: `System/musicshop`, `musicshop.h`, letterbox `musicshop` |

## What it plays

Each program that asks gets its own "client" in Music Shop. A client has:

- **Its own Ensoniq 5503 chip** (`ensoniq.h`), the IIgs's sound chip, made the first time it's used. It has 64 KB of wave memory, 32 voices and a volume, written exactly as a IIgs program writes them through the Sound GLU.
- **Its own Apple II speaker.** Clicks come as runs ("400 clicks, 1,136 µs apart") and are turned into the speaker's movement, as a real one moves.
- **Up to 8 WAV files playing at once.** 16-bit PCM, mono or stereo, at any rate.

Up to 16 clients at a time. A client is dropped the moment its program ends: Music Shop asks the kernel to ring a bell when that program ends (`GS_BELL_ON_END`), so it never has to keep checking.

## How it mixes

- Everything is added together into pieces of **20 ms**, in **stereo, at 48,000 samples a second**.
- It keeps about **120 ms** waiting at the kernel (`GS_SOUND_MORE`), so pieces join with no gap.
- Loud moments are clipped, not wrapped.
- While nothing plays, it sleeps on its letterbox's bell and costs nothing.
- With no sound card, it stays quiet and drops what it's sent.

## For programs: the calls

Declared in `userland/include/musicshop.h`, built in libgs (`userland/lib/sound.c`). Programs never build letters themselves.

| Call | What it does |
|---|---|
| `gs_sound_chip(pairs, count, set_only)` | Writes chip registers: `count` pairs of register and value. With `set_only`, nothing starts |
| `gs_sound_chip_memory(at, bytes, n)` | Writes `n` bytes of the chip's wave memory, from `at` |
| `gs_sound_chip_volume(v)` | The chip's volume, 0 to 15 |
| `gs_sound_clicks(runs, n, more)` | Speaker clicks: `n` runs of gap (µs) and count. `more` if the burst goes on |
| `gs_sound_quiet()` | Stops everything of this program's: chip, clicks, WAVs and its song |
| `gs_play_sound(path, &ms)` | Plays a WAV file, and says how long it lasts |
| `gs_play_song(path, loop)` | Plays a MIDI file, once or round and round (see "Songs") |
| `gs_play_song_data(file, size, loop)` | The same, from a MIDI file in memory (10 Dec 2026) |
| `gs_song_pause(held)` | Holds the song where it is, or lets it go on |
| `gs_song_stop()` | Stops the song |

Each returns `GS_OK`, or an error. `GS_ERR_NOT_FOUND` means Music Shop isn't running. Nothing waits for a sound to finish.

Big writes are split across letters for you. If Music Shop's letterbox is full, libgs waits a moment and tries again.

### An example: one note on the chip

```c
#include "musicshop.h"

static const u8 square[256] = { ... };   /* a wave: never 0, which stops a voice */

gs_sound_chip_memory(0x1000, square, 256);
u8 note[][2] = {
    { 0x80, 0x10 },        /* voice 0's wave starts at $1000 */
    { 0xC0, 0x00 },        /* a 256-byte table */
    { 0x40, 0x80 },        /* volume */
    { 0x00, 0x2C },        /* frequency, low byte */
    { 0x20, 0x01 },        /* frequency, high byte */
    { 0xA0, 0x00 },        /* free-run: it starts */
};
gs_sound_chip(note, 6, false);
```

## The letters (Music Shop and libgs only)

Each letter is a `struct sound_letter`: a kind, an argument, a count and up to 244 bytes.

| Kind | Argument | Data |
|---|---|---|
| `SOUND_CHIP` | 1 if set only | (register, value) pairs |
| `SOUND_CHIP_MEMORY` | the address | bytes |
| `SOUND_CHIP_VOLUME` | 0 to 15 | none |
| `SOUND_CLICKS` | 1 if more to come | runs: two u32 each, gap and count |
| `SOUND_WAV` | a share number | none (count: the file's length) |
| `SOUND_QUIET` | none | none |
| `SOUND_SONG` | a share number | data[0] 1 to loop (count: the file's length) |
| `SOUND_SONG_PAUSE` | 1 held, 0 on again | none |
| `SOUND_SONG_STOP` | none | none |

A WAV is read by libgs into a share, checked there (so a bad file is reported to its own program), given to Music Shop read-only, and posted. Music Shop opens the share, plays it, and lets go of it when it ends.

The letterbox takes letters from anyone (`GS_POST_ANYONE`). Each letter is stamped by the kernel with the sender's task, which is how Music Shop knows whose chip it is.

## Start-up

- **init starts Music Shop first,** before the startup screen, and keeps it running like the other services.
- It isn't waited for. If a program posts before Music Shop has opened its letterbox, libgs tries again for up to a second (only in the first minute after start-up).
- The startup chime is a WAV played with `gs_play_sound`, so it goes through Music Shop too.

## Who uses it

- **The startup chime** (`bootscreen.c`), a WAV.
- **GS/BASIC** (`gsbasic.c`): `PLAY`, `NOTE`, `WAVE`, `VOLUME`, `POKE`s to the Sound GLU, and the Apple II speaker. It still keeps its own copy of the chip, so a program can read registers back and see a voice stop.
- **Solitaire** (`solitaire.c`): the feast's tune (lead, bass and hi-hat) and its crunches, on its own chip.
- **GS/Term** makes no sound any more.

## Songs: MIDI files (8 Dec 2026)

**Paul's choices:** music is made in Music Shop, not shipped as Python or as note tables in each program. Songs are standard MIDI files, so any music program (GarageBand, Logic, MuseScore) can write them. Their instruments are General MIDI's, built in.

- **For programs:** `gs_play_song(path, loop)`, `gs_song_pause(held)`, `gs_song_stop()`. One song a program at a time; a new one takes over. `gs_sound_quiet` stops it too. The file is checked in the program (a bad one is its error), then read again by Music Shop, which never trusts it.
- **Its own chip:** each song plays on an Ensoniq chip of its own, 16 voices, apart from the program's chip, so a game's sound effects never fight its music.
- **Timed to the millisecond:** each 20 ms piece moves the song on a millisecond at a time (events, envelopes, slides), so it can't drift.
- **Looping:** between markers (or text events) `loopStart` and `loopEnd`, any case, or controller 111 for the start; with none, the whole song.
- **The instruments** (`gmsynth.h`): six waves (pulse 25%, square, triangle, saw, sine, organ) and 4 KB of noise. Each of General MIDI's 16 families of eight is a wave with an envelope (attack, decay, the level held, release), with a few special ones (the synth leads and basses). Channel 10 is the drums by the standard's notes: kicks and toms drop in pitch, snares, hi-hats, crashes and shakers are noise of different brightness. The standard's sound effects are ours: Seashore is wind, Helicopter a rocket rising, Gunshot a laser zap, Bird Tweet an ice plink, Telephone a robot's bleep.
- **The reader** (`midi.h`, `lib/midi.c`): formats 0 and 1, tracks merged in time order as they're read (no sorting, no memory but the list given). Up to 64 tracks, 65,536 events, 1 MB. SMPTE timing and format 2 say `GS_ERR_BAD_FORMAT`.
- **Who uses it:** Rex Rocket, Oceanus and Ratbags (`Music/Theme.mid` in each package, from `disk/<game>/music/`), through `apps/common/theme.h` (play, hold, from the top; `theme_pick` for another song, as Ratbags' mood music per house). Rex's and Oceanus' jingles and effects stay on their own chips (`apps/common/chiptune.h`); Ratbags' are WAVs (ratbags-spec, "Music and sound").
- **Instruments added for Ratbags (8 Dec 2026):** music box (10), acoustic bass (32, plucked), pizzicato strings (45, a pluck) and clarinet (71, square). None of them is in the other themes, so those sound as before.

Tested on Linux, under the address and undefined-behaviour checkers:
- The three themes read and checked with an independent reader (Python's mido): format 1, exactly 16 bars (Rex and Ratbags 25.6 s, Oceanus 40.96 s).
- 200,000 damaged copies of them, each refused or read and played safely. This found one real bug, fixed: a track cut off just after a wait read a byte past its end.
- The real `musicshop.c`, its kernel calls stood in for: a song letter starts it, a hold lets Music Shop sleep, it goes on again, a stop frees everything (no leaks). Mixed peaks about 16,000 of 32,767, nothing clipped.

Not tested: in QEMU (none in this session), and on Paul's Mac.

## Songs made by programs (10 Dec 2026)

*Claude's, for Paul to check.* So a program (a Tinker one first) can write its own music:

- **`gs_midi_write`** (`midi.h`) writes a MIDI file from a list of events, the reader's other half: format 0, the loop as `loopStart` and `loopEnd` markers. With no room given it only says how big the file will be.
- **`gs_play_song_data`** plays a MIDI file held in memory. It goes through a share, as a file's does, so Music Shop reads and checks it the same way. Nothing new in Music Shop.
- Tested on Linux, under the address and undefined-behaviour checkers: 20,000 random event lists written and read back, every event, tick and loop the same; bad lists refused.
- Tested in QEMU: Tinker's theme played, recorded through QEMU's WAV output; saved as a MIDI file and checked with Python's mido.

## Syllables (11 Dec 2026)

- **`gs_syllables(words, counts, room)`**: how many syllables (vowel sounds) VoxBox sings in each word of the words, split at spaces (a `[phonemes]` spelling kept whole). Read as `vox_sing` reads them (`vox_syllables`, voxtext.h), with the system's word list. Sung, each takes the next note, so a picture can show words in time with the voice. Tinker's is `syllables()`. For Little Code Person's subtitles. *Claude's, for Paul to check.*
- Tested: every line of the theme, on Linux (tools/promo/song), each line's syllables matching its notes. *Not tested:* in GS/OS.

## The song's clock (11 Dec 2026)

For Little Code Person's promo film, which keeps time with the song (code-person-spec, "The promo film"). *Claude's, for Paul to check.*

- **`gs_song_beat(&beat)`**: where the program's song is now, as it's heard, in beats from its start (going back as it loops). `GS_ERR_NOT_FOUND` with no song, or no sound. Tinker's is `songBeat()`.
- **How:** the first call makes a small share and gives it to Music Shop (`SOUND_SONG_CLOCK`), which writes in it a `gs_song_clock`: the song's beat as each 20 ms piece is made, when that piece will be heard (`gs_uptime()` now, plus what's waiting at the kernel), and how fast it goes on (0 while held). The program works out the beat now from those, so it moves smoothly between pieces. `writes` goes up before and after each write, so a reader never sees half of one.
- Written as each piece is made, when the song starts, is held or goes on, and when it stops. The share goes when the program ends.
- Tested: SongClock (promo-test.sh), in QEMU. *Not tested:* on the Mac; two programs' clocks at once.

## VoxBox, the voice (11 Dec 2026)

Music Shop speaks and sings: `gs_say`, `gs_say_stop` and `gs_play_song_sung`, letters `SOUND_SAY` (10) and `SOUND_SAY_STOP` (11), and a song letter may carry lines to sing. All of it is in `docs/voxbox-spec.md`.

## Files

| File | What's in it |
|---|---|
| `userland/system/musicshop.c` | Music Shop itself |
| `userland/include/musicshop.h` | The calls and the letters |
| `userland/lib/sound.c` | libgs: the calls, and the WAV reader `gs_wav_parse` |
| `userland/include/ensoniq.h` | The Ensoniq chip, shared by Music Shop and GS/BASIC |
| `userland/include/midi.h`, `userland/lib/midi.c` | Reading MIDI files |
| `userland/include/gmsynth.h` | Playing a song with General MIDI's instruments |
| `userland/include/voxbox.h`, `voxtext.h`, `userland/lib/speech.c` | VoxBox: making the voice, reading words, and the calls |
| `kernel/core/sound.c` | The kernel's side: one stream, system programs only |

## Tested (6 Dec 2026, in QEMU, recorded with QEMU's WAV output)

- The startup chime plays through Music Shop, as loud as before.
- GS/BASIC's `PLAY 1,"T120 L4 O4 CDEFG"`: each note at its right pitch.
- Solitaire's feast: the tune's notes at their right pitches, after the chime.
- Its pitches were also checked on Linux, by running the same chip code and measuring each note.

## Not tested yet

- Several programs playing at once, through the mixer, in QEMU.
- A program ending mid-sound (its client should go at once).
- Music Shop together with the other session's user-id changes (built and tested on the last commit, 29fafda).
- Sound on Paul's Mac.

## Still to do

- **Quiet when behind:** a program may want to go quiet while it isn't in front (a game, say). A call for that.
- **A volume for each program,** and a master volume in System Settings.
- **The kernel comments** (`gs_api.h`, `kernel/core/sound.c`) still say "a sound server later", and `gs.h` still calls `gs_play_sound` system only. Those files belong to the user-id work in progress; update them once it's in.
- **Leftovers on the Mac:** `build/sound-bundle.tgz`, `build/sound-unpack`, `build/musicshop-bundle.tgz` and `build/msb`, from copying. Safe to delete.
