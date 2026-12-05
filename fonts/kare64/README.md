# Kare.64: the source

Our own smooth, modern take on the classic Mac's bold system font, the one in its menus and window titles. The smooth sibling of Kare.12. Named after Susan Kare, who drew the first Mac's fonts and icons.

Drawn by us, with smooth outlines on Ada.64's dot grid. Kare.12 and the old Mac fonts were only a reference for the style.

## Build

`make fonts` writes `build/fonts/Kare.64.ttf`. To see it: `tools/font-preview.py --kare64 out.png "text"`.

## How it's drawn

- Ada.64's grid (Paul's choice): 13 dots to the em, so a dot is one screen dot at 13 points and two at 26, the desktop's own sizes. A line is 16 dots: 12 above the baseline and 4 below.
- The look (Paul's choice): upright strokes are 2 dots thick and level ones 1, round corners, and feet on i, l and 1.
- Capitals, figures and tall small letters are 10 dots. Small letters are 7, and tails are 3.
- Proportional: each character has its own width, and the build adds one clear column after it. Figures are all 6 wide, so columns of numbers line up.
- `glyphs.py` draws each character with the shapes in `fonts/ada64/shapes.py`; `build_cells` in `tools/build-fonts.py` builds it. Upright and level edges sit on whole dots so they stay sharp.

## What's in it (108 characters)

The same as Kare.12 (Paul's choice: for menus and window titles):

- Printable ASCII.
- é · … • ✓ ← → ↑ ↓ ↵ ▸ ⌘
- The terminal cursor, U+F814, the same as in our other fonts: a 5 by 5 checker of 1.5-dot squares, centred on ].

It isn't on the disk yet; it goes there when the desktop's menus need it.

## Licence

PolyForm Noncommercial 1.0.0. © Paul A.T. Wilson.
