# My Life in 8-Bits & Pieces: channel kit

First pass, 8 Dec 2026. Everything uses the GS/OS 64 palette and the OS's own fonts (Kare.64, Ada.64, Ada.64 Mono). Text in the SVGs is outlined, so they open anywhere.

## Logo
- `logo.png` / `.svg`: the square logo, 2000 by 2000, with the rainbow frame
- `logo-transparent`: no frame, no background
- `icon`: the chip on its own, for small places
- `logo-round`: the whole logo in a disc with a rainbow ring, 2000 by 2000 on a see-through background (`logo-round-800.png` is a smaller copy). Made by `round_logo.py`

The chip has the GS/OS badge's round bite, and the bitten-off **pieces** tumble out of it. The MOS mark from the rough is gone, as it's MOS Technology's trademark.

## Episode 01 artwork

[Episode 01 Artwork](<Episode 01 Artwork/>) contains standalone SVGs from the recording deck, including Scout’s shrug and wave, Nibble’s animated thinking pose, the four history illustrations, the system diagrams, the desktop pointer and the deck icons. The channel wordmark is in [Logo](Logo/).

## Banners
| File | Size | Notes |
| --- | --- | --- |
| `banner-youtube` | 2560 by 1440 | Logo and tagline inside the 1546 by 423 safe area |
| `banner-bluesky` | 3000 by 1000 | Kept right of centre, clear of the avatar |
| `instagram-post` | 1080 by 1080 | Instagram has no banner: pin this as the first post |
| `profile-youtube` / `-bluesky` / `-instagram` | 800 / 1000 / 320 | The round logo, sized for each site (the old chip versions are in `Source/backup/profile-chip`) |

## Music
D major, 124 BPM, with chiptune layers throughout: C64-style racing arpeggio chords, a pulse-width lead, stepped-noise drums, and coin, power-up and laser effects. The full theme starts 8-bit for two bars before the 80s synths come in. Theme and stingers at -16 LUFS, beds at -18 LUFS (drop them further under speech). Every piece has a MIDI file to open in a DAW.

- **01 Theme (full)**: about 75 s, for end credits
- **02 Theme (intro edit)**: 16.7 s, the intro animation's music
- **03 Theme (outro)**: 28 s, the outro's music. A chip breakdown under the teaser, a button with a coin when the logo lands, then a soft end-card section that fades out
- **Beds** (each as a seamless WAV loop, plus a 3-minute MP3 in `MP3`): Workbench (slides), Demo Mode (screen demos), Fireside Chat (interviews, no drums), Insert Coin (retro gaming, chip sounds)
- **Stingers**: Boot (new section), Next Up (between topics), Nibble (quick fact), Oops (when it crashes), See You Next Time (end of episode)

## Video
`My Life in 8-Bits and Pieces - Intro.mp4`: 1920 by 1080, 30 fps, 16.7 s. `Intro (4K).mp4` is the same at 3840 by 2160 (`film4k.py`). Bar by bar: the GS/OS 64 prompt types the run command; four cards slam in on the beat (the OS, the people, the games, and Nibble "as himself", in Paul's own drawing, with Scout jumping in beside him), coloured like the Finder's folders; rainbow wipes on the fill; the logo lands with the crumbs popping on the bells, and Scout pops up to wave.

`My Life in 8-Bits and Pieces - Outro.mp4`: 1920 by 1080, 30 fps, 28 s, with `Outro (4K).mp4` beside it. Bar by bar: a "Next time…" slam; a teaser for Episode 2, *A toolbox in the terminal*, showing `tbdemo` as it really is (menus on Ctrl-Space, the ticking clock, the floating window, typing in notes.txt); then at 15.5 s the logo lands and the end card holds for over 12 s with "Thanks for watching!" and Scout waving on the left. The right-hand side is left clear for YouTube's end-screen elements (videos and Subscribe), which you add in YouTube Studio.

To make an outro for a later episode, change the teaser in `outro.html` (the `teaser()` function and the `#side` text), then `python3 film_outro.py 28 out/outro-video.mp4` (or `film4k_outro.py`) and add `03 Theme (outro).wav`.

## Source
Python and HTML that make all of the above. Copy the TTFs from `build/fonts` next to the scripts first.

- `python3 logo.py && python3 banners.py && python3 layers.py`
- `python3 music.py` (or one piece: `python3 music.py intro`)
- `python3 film.py 16.7 out/intro-video.mp4`, then add `02 Theme (intro edit).wav`

## Scout
`characters.py` draws Scout, the system badge with a face, now with arms, white gloves, legs and red trainers. `python3 patch_slides.py <slides.html>` puts him into an episode's slides in place of the old `sprite-disk` buddy. Episode 1's slides were patched on 8 Dec 2026; the copy from before is in `Source/backup`.

## Desktop pictures
**Flying Disk**: the system badge flying up on a rainbow trail, the pieces of its bite spraying ahead. It's GS/OS 64's eleventh desktop picture: `flying_disk()` in `tools/backgrounds.py`, written to `disk/backgrounds/11-flying-disk.svg`, so the next `make` puts it in `System/Pictures/Desktop`. Only what Ink draws. 4K and 5K PNGs here for the Mac.

**8-Bits and Pieces**: the banner's chip and words between two sets of pinstripes, on a dark gradient, with Scout waving from the lower stripes. `disk/backgrounds/12-eight-bits-and-pieces.svg`, made by `Source/wallpaper.py` (it needs the channel's fonts, so it isn't in `tools/backgrounds.py`). The chip's bite and notch are cut into its outline with arcs, as the badge's are, since Ink has no masks. Drawn with Ink's own reader (`tools/svgpng`) and accepted, as are all twelve. 4K and 5K PNGs here too.
