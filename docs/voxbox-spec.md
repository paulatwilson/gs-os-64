# VoxBox: Music Shop's voice

A small speech synthesiser in the spirit of S.A.M. (1982), written afresh. Named by Paul, 10 Dec 2026. Part of Music Shop. Every choice marked *Claude's* is for Paul to check.

## Paul's choices (10 Dec 2026)

- Part of Music Shop, called VoxBox.
- A British accent: rounded vowels, soft Rs, no R unless a vowel follows.
- It understands phonemes as well as words, and pitch (MIDI notes), so it can sing.
- Voices from more male to more female, and between.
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
- **Clarity, round 3:** small words ("the", "is", "a") unstressed; 10% slower; the top lifted a little (five formants leave little above 4 kHz); singing an octave lower (at 330 to 520 Hz no voice's words are clear).
- **The recogniser has stopped being a guide.** Whisper's small model gets 17 to 26 words of 99 wrong with VoxBox, and 21 with eSpeak NG's British voice (a grown-up formant synthesiser, measured the same way, for comparison only). The next model up: 10 to 16. So from here Paul's ear decides.

## Still to do

0. The word list onto the disk and into the Makefile, when VoxBox goes into Music Shop.

1. Paul's notes on the sound.
2. Into Music Shop: a `say` call, and lyrics in songs (MIDI's lyric events) sung on a voice part.
3. Tinker: `say(words, voice)`, and words in a song.
4. Him singing in the title theme.

## Not known

- How it sounds to Paul's ear. A recogniser can't judge "British" or "nice".
- Its cost inside Music Shop: it works out every sample, not measured yet.
