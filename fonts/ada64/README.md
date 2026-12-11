# Ada.64: the source

GS/OS 64's own font, one family with two faces:

- **Ada.64**: proportional, for the desktop
- **Ada.64 Mono**: fixed width (8 by 16 dot cells at 13 points), for the CLI on screen and text Toolbox programs

Design decisions are in `docs/desktop-spec.md` ("Our font: Ada.64").

## Build

```
make fonts
```

This writes `build/fonts/Ada.64.ttf` and `build/fonts/Ada.64 Mono.ttf`. On the disk they become `System/Fonts/Ada.64` and `System/Fonts/Ada.64 Mono`, type TTF.

The first run makes a Python environment in `build/fontenv` with the libraries in `tools/font-requirements.txt`.

To see the letters:

```
build/fontenv/bin/python tools/font-preview.py out.png "GS/OS 64" "more text"
```

This draws each line in both faces at 13 and 26 points on the desktop grey, unhinted (as GS/OS draws them), at real size and enlarged.

## How the letters are drawn

- `shapes.py`: the drawing words. Rectangles, rounded rectangles (`rrect`), outlines of them (`ring`), straight and curved strokes (`line`, `curve`, `polyline`), and ways to join, cut and keep parts of shapes.
- `glyphs.py`: every character, as a short function built from those words.

**The dot grid.** Everything is measured in dots. One dot is one screen dot at 13 points and two at 26 points (80 font units; 1,040 to the em). Upright strokes, and the tops and bottoms of letters, sit on whole dots, so they come out sharp without hinting. The build stops with an error if a letter's spacing is off the grid.

**Heights at 13 points:** capitals and figures 9 dots, small letters 7, tall small letters 10, descenders 3. A line is 16 dots: 12 above the baseline and 4 below.

**Strokes are 1 dot thick.** Exceptions are the running man (2 dots) and the shapes that fill a whole cell.

**Cell shapes** (box lines, blocks, MouseText) fill the whole 8 by 16 cell, so they join their neighbours. Lines through a cell run on dots 3 to 4 across and 4 to 5 up, half a dot off centre, so they stay sharp.

**Mono** uses the same drawings at a fixed width in an 8-dot cell. Letters with an odd width sit half a dot left of centre. A few have their own mono drawing (i, j, l, r get feet; zero gets a slash).

## Adding a character

1. Add a function to `glyphs.py` with `@glyph(name, code, prop=width)`. Give `mono=` if its fixed-width version needs a different width, or `@mono(name, width)` for a different drawing.
2. `make fonts`, then look at it with `font-preview.py`.

## What's in it (203 characters)

- Printable ASCII
- é · ¦ … • ✓ ✗ ▶ ■ › ▪ ▸ ▾ ▴ ← → ↑ ↓ ↵ ☑ ☐ ◉ ○ ◆ ⌛
- Curly quotes ‘ ’ “ ” and the pound and euro signs £ €
- Box lines ─ │ ┌ ┐ └ ┘ ├ ┤ ┬ ┴ ┼ and blocks █ ▀ ▄ ░ ▉ ▏ ▕
- Pictures of hidden characters, U+2400 to U+2421 (␍ and the rest), in tiny capitals
- MouseText: the IIgs set plus the IIe's running man (U+1FBB2, U+1FBB3), mostly in Unicode's "Symbols for Legacy Computing"
- Our drawing of the Apple logos, in the private use area: solid apple U+F8FF and U+F813, open apple U+F812 (MouseText $40 and $41; see the spec)
- The terminal cursor, U+F814: the Apple IIe's delete character, a small checkerboard (the same as in Woz.40)
