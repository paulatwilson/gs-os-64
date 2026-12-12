# VoxBox: Music Shop's voice

A small speech synthesiser in the spirit of S.A.M. (1982), written afresh. Named by Paul, 10 Dec 2026. Part of Music Shop. Every choice marked *Claude's* is for Paul to check.

## Paul's choices (10 Dec 2026)

- Part of Music Shop, called VoxBox.
- A British accent: rounded vowels, soft Rs, no R unless a vowel follows.
- It understands phonemes as well as words, and pitch (MIDI notes), so it can sing.
- Voices from more male to more female, and between.
- No voice banks and no voice models: nothing big and heavy in the OS. The voice is made by rules, and stays VoxBox (11 Dec 2026, after round 7: "pretty good").
- A little more than S.A.M., not overboard. Built now, so the title song can have him singing.

## How it works (*Claude's*)

- **Words to phonemes** (`voxtext.h`): a short list of odd words (the, one, people), then spelling rules after the US Naval Research Laboratory's (1976, a US government report), written again for British English. `[HH AX L OW1]` in the words is taken as written, for anything the rules get wrong.
- **Phonemes to sound** (`voxbox.h`): a formant synthesiser after Klatt (1980). A buzz at the pitch, and noise for breath and hiss, through resonators that stand for the mouth. Vowels from Deterding's measures of Southern British English (1997). One sound glides into the next.
- **Dials:** voice (0 deep, 1 high: pitch and mouth size), robot (0 pitch moves as in speech, 1 one pitch and a harder buzz), speed.
- **Singing:** each vowel takes the next note and holds it; consonants come just before the note, as a singer's do.
- Everything is in two headers, as `gmsynth.h` is, so Music Shop and the Linux test tool (`tools/voxbox/say.c`) share it.

## Tested so far

On Linux, `tools/voxbox/say.c` into WAV files. Paul listens; a speech recogniser (Whisper) counts wrong words in ten test lines.

- **Round 1:** Paul: hissing, but awesome for a first pass.
- **Round 2:** Paul: still hissing; the British line and the singing hard to follow.
- **Round 3 (10 Dec 2026), the hiss's causes found by measuring:**
  - Round 2 had added breath to every voiced sound, far too loud: in a held vowel, noise was only 11 dB below the voice from 3 to 6 kHz. Taken out: now 39 dB below.
  - Hiss and voice were glided together with the mouth's shape, so an S faded slowly into the vowels either side, its pitch sliding as it went. Now what sounds switches in a few milliseconds while the shape glides, as in a real mouth.
  - Z and V hiss in puffs with the voice. D, B and G are short taps. A stop before a pause or another stop is hardly let go ("code person").
  - Hissing sounds now sit 15 dB or so below the vowels.
- **Round 4 (10 Dec 2026), the "shh" under every S:** Paul: nearly gone. Measured: an S's noise was almost flat from 0 to 4 kHz (only 8 to 10 dB under its peak), where a real S has next to nothing. The cause: hiss went through a resonator, which lets everything below it through. Now a band-pass, twice over for the sharp hisses (S, Z, SH, ZH, CH, J, T, D), so an S has 40 to 50 dB less from 1 to 4 kHz than at its peak. The soft ones (F, TH, P's and K's bursts) keep one stage and stay wide: with two, "far away" was heard as "all the way". Each sound's loudness is made up for its band's width.
- **Round 5 (10 Dec 2026), saying the right sounds, and clearer ones.** Paul: the hiss much better (a little sibilance left); now the pronunciation.
  - **A word list** *(Claude's, for Paul to check)*: English spelling can't be read by rules alone ("window", "read", "kernel"). VoxBox now looks words up first: 15,147 British pronunciations with their stress, made from Britfone (MIT licence, in `userland/third_party/britfone`) by `tools/voxbox/words.py`, 345 KB. Then endings (-s, -ed, -ing, -ly, said as they should be: "keys" with Z, "stopped" with T), then the rules. Initials are spelt out ("GPU", "MB", with "zed").
  - Measured on the 2,500 commonest words in this project's own docs, against another British dictionary (eSpeak NG's, to measure only): the rules alone differed on 38% of words; now 13%, and most of those are the other dictionary's choices ("after" with a short A) or computer names (QEMU).
  - "Far away" keeps its R from the spelling; "far" alone has none.
  - Clearer sounds: a vowel is long before a voiced sound and clipped before a voiceless one ("code" and "coat"); B, D and G hum low while shut; K and G's bursts are one tight band (P's is spread wide: how the ear tells them apart); the breath after K and T is longer than after P; H is louder; S a little quieter.
  - The recogniser's wrong words in ten lines, three voices: 44 before, 30 after (it wobbles by a few each run).
  - *Not right yet:* a word said two ways by its job ("use", "read", "live") gets one way. Names the list doesn't have are read by the rules ("Oceanus").
- **Round 6 (10 Dec 2026), more natural.** Paul: much better; now a little more natural, Stephen Hawking's quality or better. His voice was DECtalk's family (Klatt's rules); what it had that VoxBox lacked was the tune and rhythm of speech. Added, after Klatt's published rules (1979, 1987):
  - Each phrase starts high and drifts down. Stressed vowels rise above the line, louder and longer; unstressed ones sit under it. A sentence's last stress falls to the bottom of the voice; before a comma the pitch lifts; a question rises.
  - Real pauses: 200 ms at a comma, 400 at a full stop (they were 66 and 130).
  - The last syllable before a pause is drawn out; consonants side by side are shorter.
  - Pitch moves smoothly (eased over 20 ms). Speech's even vibrato is gone (it made speech sound sung): now Klatt's flutter, three slow waves that never line up. Singing keeps a vibrato.
  - A trace of breath in the voice, measured this time: 27 dB under the voice from 3 to 6 kHz (round 2's mistake was 11).
  - The robot dial flattens all of this: at 1 it is one pitch.
  - Checked: the pitch measured from the sound falls through "Hello" (157 to 121 Hz) and rises on a question (131 to 178). The recogniser now hears where sentences end and puts the question marks in.
- **Round 7 (11 Dec 2026), less of a buzz.** Paul asked if it could sound less like a computer at all. Told plainly: a voice made by rules always will, a little; a recorded or neural voice is how to sound human, and a far bigger job. Paul chose one more round here first.
  - The voice box no longer snaps shut: its buzz is softened above about 1.9 kHz (1.4 for a high voice), and it stays open longer each time. The robot dial brings the hard snap back.
  - While the voice box is open, F1 rings less (wider by 300 Hz), as the windpipe soaks it up: each buzz dies away quicker, less like a bell.
  - Sibilance: 65% of the sound from 5 to 7 kHz was S and T. Both turned down again.
  - Tried and mostly taken out: smoothing the mouth's movement for weight. At 8 ms the recogniser's wrong words went from 35 to 44; with almost none, 24, the best yet. Kept at 2 ms.
- **Round 8 (12 Dec 2026), Klatt's missing pieces.** Paul brought a list of ways to make a Klatt voice more natural; most were in already (a shaped pulse, breath, jitter and shimmer, glides, the tune). Added the four that weren't, each measured to be as loud as before (by sound, not yet by Paul's ear):
  - **The buzz is a Liljencrants-Fant pulse** (1985), worked out once a line: the folds part, snap shut, then leak a little as they settle. Its timing is a real man's: CMU ARCTIC's bdl (free for any use, CMU's notice kept), recorded with an electroglottograph on his throat. The sensor marked each closure; 390 periods of steady vowels were inverse-filtered and averaged, and an LF pulse fitted (0.974 alike): the flow peaks a third of the way in, the folds shut at 60%. The leak is 3% (the fit said about 5, but 3 sits nearer a real voice's spectrum). Robot 1 keeps the old hard buzz. Each pulse is made as strong whatever its shape, and the whole as loud through a sentence as before (the high voice about 30% louder).
  - *Found, not yet fixed:* against a real British man (VCTK's p254, CC BY 4.0) at a like pitch, VoxBox's human end is about 7 dB short from 400 to 1,200 Hz. Not the pulse (every shape tried leaves it), nor breath or F1's damping. Next suspect: F1's width and level.
  - **The nose has a pair:** a resonance and an anti-resonance at 270 Hz, cancelling, until M, N and NG pull the anti-resonance up to 450 Hz (Klatt's way). It replaces mixing a nose resonance in beside the mouth. Nasals are a little quieter than before (about 10%).
  - **P, T and K's bursts go through formants of their own** (Klatt's parallel branch): the lips' flat and soft, mostly straight through; the tip's high (F4 to F6); the back's in a lump at F2 and F3, which follow the next vowel. Each place matched in loudness to before. F, S and the rest keep their bands.
  - **F4 and F5 follow F2:** higher with the tongue forward (EE), lower for back and rounded vowels and for R and W (3,200 to 3,700 Hz; F5 800 above). They were fixed at 3,400 and 4,200.
- **Clarity, round 3:** small words ("the", "is", "a") unstressed; 10% slower; the top lifted a little (five formants leave little above 4 kHz); singing an octave lower (at 330 to 520 Hz no voice's words are clear).
- **The recogniser has stopped being a guide.** Whisper's small model gets 17 to 26 words of 99 wrong with VoxBox, and 21 with eSpeak NG's British voice (a grown-up formant synthesiser, measured the same way, for comparison only). The next model up: 10 to 16. So from here Paul's ear decides.

## In GS/OS (11 Dec 2026)

*Claude's, for Paul to check*, but for Paul's own choices above.

- **Who does what.** The program that speaks does the reading (libgs, `userland/lib/speech.c`: the word list, the rules, each sound's length and pitch). Music Shop makes the sound (`voxbox.h`), from sounds handed over in a share, every number checked first. So Music Shop never reads a file, and a program knows at once how long its line will take.
- **The word list** is on the disk as `System/VoxBox/Words` (the Makefile makes it with `tools/voxbox/words.py`). A program reads it the first time it speaks. Without it, the rules read everything.
- **For C:** `gs_say(words, &voice, &ms)`, `gs_say_stop()`, and `gs_play_song_sung(...)` (`musicshop.h`). `gs_voice_plain` is the usual voice.
- **For Tinker** (`/Libraries/MusicShop`): `say(words, voice)` gives back the milliseconds it takes and an error; `stopSaying()`; `plainVoice()`; a `Song` has a `voice` and `lines`, each line its words and a note for each vowel sound.
- **A voice's dials:** `voice` (0 deep to 1 high), `robot`, `speed`, `pitch` (a MIDI note to speak round), and `lively` (how far the pitch swings: 0 flat, 1 as people speak, 2 excited). A voice out of range stops a Tinker program.
- **One line a program at a time:** a new one takes over. About 40 words (512 sounds) at most: more is an error, `Too big`.
- **Singing keeps time with the song:** each line starts at its place in the song's ticks, checked every 20 ms piece and placed to the sample, and again each time the song loops. Two lines at once at most. It keeps time only with a song of one tempo (Tinker's songs are).
- **Loudness evened out:** a high voice was five times louder than a deep one (a buzz's size grows with its pitch); fixed in the source.
- **Louder (Paul, 11 Dec 2026):** a voice is spiky, so turned straight up its peaks clipped against the theme (44 samples at the limit) before the rest was loud enough. Now it's pressed gently (`vox_level`): quiet parts about three times louder, peaks leaning over, never cut. In the theme, its lead and pad are a little quieter under him. Measured in QEMU: the theme's peak 27,410 of 32,767, nothing at the limit.
- **The pitch is worked out each millisecond,** not each sample (a power function 48,000 times a second was the dearest thing in it).
- Tested in QEMU (the cloud), sound recorded through QEMU's WAV output: `Speech` in text, built inside GS/OS. A speech recogniser, given the recording, wrote down the three spoken lines right but for "GPU" as "GP" and "sprites" as "stripes"; the phonemes as "hello world"; and the sung line each time round the song ("I live inside the cone"). 300 words gave `Music Shop: Too big`. On the desktop, `Title` played its theme with him singing for three times round, nothing clipped.
- *Not tested:* the leak loop to its end, and with `leak`; on Paul's Mac (`tools/tests/speech-test.sh`); Music Shop's cost with several voices at once.

## Singing in time (11 Dec 2026)

Paul heard "person", at the end of "I am a little code person" and "Little code person", come in a smidge late.

- **Measured, not guessed.** Lines start on time: a click track recorded from GS/OS put every line's first vowel within 3 ms of its note. Inside a line they didn't: rendered alone, "Little code person" had "tle" 38 ms late, "code" 88, "per" 111 and "son" 111.
- **The root cause.** After P, T or K before a vowel, `vox_start` adds a breath (25 ms after P, 38 after T, 50 after K) as time of its own. `vox_sing` planned every vowel to start on its note without knowing of it, so each breath pushed the rest of the line later, and it added up to the line's end.
- **The fix** (*Claude's, for Paul to check*). One function for the breath's length, `vox_breath_ms` (`voxbox.h`), used by both. Spoken, the breath is still time of its own, so speech is unchanged. Sung, it comes out of the vowel after it (`owed` in `vox_start`), so every sound keeps its planned place; and `vox_sing` starts each syllable early by its breath (`syl[k].breath`, the sound before the vowel, the last syllable's end too, as in "light, awake"), so the voice starts on the note. A gap before a vowel with no consonants of its own has no breath, as the stop before it isn't let go into it.
- **Tested.** Rendered with `tools/voxbox/say.c`: every syllable after P, T or K voiced within 3 ms of its note. In GS/OS (QEMU, the cloud, recorded): "per" 4 ms after its note, its P's burst just before it. The full theme recorded again (draft 3): Paul, 11 Dec 2026: "Sounds great!!".
- *Not tested:* on the Mac.

- A saved song (`saveSong`) has no singing: a MIDI file has no voice.
- A word said two ways by its job ("use", "read", "live").
- The high voice is the least clear.
- A tube model of the mouth (Pink Trombone's way, Neil Thapen, MIT licence) behind the same calls, to try: Paul's find, 11 Dec 2026. eSpeak NG is GPL 3: to learn from and measure against, not to copy.

## Not known

- How it sounds to Paul's ear. A recogniser can't judge "British" or "nice".
- Its cost inside Music Shop: it works out every sample, not measured yet.

## The tube mouth: a try-out (11 Dec 2026)

Paul's find: Pink Trombone (Neil Thapen, MIT licence). `userland/include/voxtube.h`, written afresh from the method; `tools/voxbox/tube.c` to hear it; `tools/voxbox/fit.py` fits its vowels. Not in GS/OS. The reading, word list, tune and rhythm are VoxBox's, unchanged.

- **The mouth is a tube** of 41 to 48 pieces (a high voice has a shorter throat), with a nose joined on, and a rounder buzz (the Liljencrants-Fant pulse).
- **Vowels work, and fit themselves.** For each vowel, every tongue and lip shape on a grid was tried, and the one whose tube rings nearest VoxBox's formants kept: F1 and F2 land within a few Hz for all 20 (IY wanted 295 and 2371, got 292 and 2390).
- **Consonants are behind.** With the hiss made by the tube's own rush of air (Pink Trombone's way), the recogniser got 45 to 60 words of 99 wrong (VoxBox: 4), hearing P for T and K. With VoxBox's own hisses and bursts put beside the tube: 32 (deep voice) and 53 (middle).
- *Not known:* whether more work closes the gap. L, W, R and the stops' places are the weak part. Fitted for one voice size only.
- **Paul heard both (11 Dec 2026): VoxBox "sounds way better".** The tube is shelved. VoxBox, by formants, is the voice.
