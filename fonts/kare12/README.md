# Kare.12: the source

Our own font in the style of the classic Mac's bold system font, the one in its menus and window titles. Named after Susan Kare, who drew the first Mac's fonts and icons.

Drawn by us, dot by dot. The old Mac fonts were only a reference for the style.

## Build

`make fonts` writes `build/fonts/Kare.12.ttf`. To see it: `tools/font-preview.py --kare out.png "text"`.

## How it's drawn

- A line is 16 dots: 12 above the baseline and 4 below. An em is 12 dots, so at 12 points one dot is one screen dot, and two at 24 points.
- The heavy look: upright strokes are 2 dots thick and level ones 1.
- Capitals, figures and tall small letters are 9 dots. Small letters are 7, and tails are 3.
- Proportional: each letter has its own width, and the build adds one clear column after it. Figures are all 6 wide, so columns of numbers line up.
- `dots.py` holds every character as rows of dots. `tools/build-fonts.py` turns each run of dots into a square-edged outline (`build_dots`, which now takes proportional fonts and its own em).

## What's in it (108 characters)

- Printable ASCII.
- é · … • ✓ ← → ↑ ↓ ↵ ▸ ⌘
- The terminal cursor, U+F814, the same as in our other fonts: a 5 by 5 checker of 1.5-dot squares, centred on ].

It has no Apple logos and no box lines. Kare.12 isn't on the disk yet; it goes there when the desktop's menus need it.

## Licence

PolyForm Noncommercial 1.0.0. © Paul A.T. Wilson.
