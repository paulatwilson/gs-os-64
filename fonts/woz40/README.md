# Woz.40: the source

The Apple IIe's text screen font, dot for dot, after Steve Wozniak, who designed the Apple II. Two faces:

- **Woz.40**: light dots on the background
- **Woz.40 Inverse**: each character a solid cell with its dots cut out, like the Apple II's inverse text

## Build

`make fonts` writes `build/fonts/Woz.40.ttf` and `build/fonts/Woz.40 Inverse.ttf`, alongside Ada.64.

To see it: `build/fontenv/bin/python tools/font-preview.py --woz out.png "]PRINT \"HELLO\""`

## How it's made

- `dots.py` has every character as a picture of 7 by 8 dots (`#` a dot). Row 8 is below the baseline.
- Each dot is a square, 128 font units. The em is one cell (8 dots), with no line gap, so lines of inverse text join up.
- Sharp at 8, 16, 24 pixels and so on (1, 2, 3 pixels a dot). At other sizes the dots are smoothed.

## What's in it (130 characters)

- Printable ASCII, and the IIe's delete character, a small checkerboard: GS/OS 64's terminal cursor (U+F814, also in Ada.64)
- MouseText, at the same code points as Ada.64: the IIe set with the running man, plus the IIgs's $46 and $47, and the apples (U+F8FF and U+F813 solid, U+F812 open)

## Where the dots come from

The character set picture in Michael Pohoreski's Apple II font tutorial (github.com/Michaelangel007/apple2_hgr_font_tutorial), checked against its font table. The shapes are Apple's, as are the apple logos: **to revisit if GS/OS goes public**, as with Ada.64's apples.
