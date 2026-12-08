# My Life in 8-Bits & Pieces: channel kit

First pass, 8 Dec 2026. Everything uses the GS/OS 64 palette and the OS's own fonts (Kare.64, Ada.64, Ada.64 Mono). Text in the SVGs is outlined, so they open anywhere.

## Logo
- `logo.png` / `.svg`: the square logo, 2000 by 2000, with the rainbow frame
- `logo-transparent`: no frame, no background
- `icon`: the chip on its own, for small places

The chip has the GS/OS badge's round bite, and the bitten-off **pieces** tumble out of it. The MOS mark from the rough is gone, as it's MOS Technology's trademark.

## Banners
| File | Size | Notes |
| --- | --- | --- |
| `banner-youtube` | 2560 by 1440 | Logo and tagline inside the 1546 by 423 safe area |
| `banner-bluesky` | 3000 by 1000 | Kept right of centre, clear of the avatar |
| `instagram-post` | 1080 by 1080 | Instagram has no banner: pin this as the first post |
| `profile-youtube` / `-bluesky` / `-instagram` | 800 / 1000 / 320 | The chip, safe in a circle |

## Music
D major, 124 BPM. Theme and stingers at -16 LUFS, beds at -18 LUFS (drop them further under speech). Every piece has a MIDI file to open in a DAW.

- **01 Theme (full)**: about 75 s, for end credits
- **02 Theme (intro edit)**: 16.7 s, the intro animation's music
- **Beds** (each as a seamless WAV loop, plus a 3-minute MP3 in `MP3`): Workbench (slides), Demo Mode (screen demos), Fireside Chat (interviews, no drums), Insert Coin (retro gaming, chip sounds)
- **Stingers**: Boot (new section), Next Up (between topics), Nibble (quick fact), Oops (when it crashes), See You Next Time (end of episode)

## Video
`My Life in 8-Bits and Pieces - Intro.mp4`: 1920 by 1080, 30 fps, 16.7 s. Bar by bar: the GS/OS 64 prompt types the run command; four cards slam in on the beat (the OS, the people, the games, Nibble "as himself"), coloured like the Finder's folders; rainbow wipes on the fill; the logo lands with the crumbs popping on the bells.

## Source
Python and HTML that make all of the above. Copy the TTFs from `build/fonts` next to the scripts first.

- `python3 logo.py && python3 banners.py && python3 layers.py`
- `python3 music.py` (or one piece: `python3 music.py intro`)
- `python3 film.py 16.7 out/intro-video.mp4`, then add `02 Theme (intro edit).wav`
