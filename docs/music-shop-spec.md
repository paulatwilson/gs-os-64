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
| What programs can send | Ensoniq chip writes, Apple II speaker clicks, and WAV files |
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
| `gs_sound_quiet()` | Stops everything of this program's: chip, clicks and WAVs |
| `gs_play_sound(path, &ms)` | Plays a WAV file, and says how long it lasts |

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

## Files

| File | What's in it |
|---|---|
| `userland/system/musicshop.c` | Music Shop itself |
| `userland/include/musicshop.h` | The calls and the letters |
| `userland/lib/sound.c` | libgs: the calls, and the WAV reader `gs_wav_parse` |
| `userland/include/ensoniq.h` | The Ensoniq chip, shared by Music Shop and GS/BASIC |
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
