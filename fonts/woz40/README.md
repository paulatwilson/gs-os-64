# Woz.40: the source

Our own font in the style of the Apple II's text screen, after Steve Wozniak, who designed the Apple II. Two faces:

- **Woz.40**: light dots on the background
- **Woz.40 Inverse**: each character a solid cell with its dots cut out, like the Apple II's inverse text

Drawn by us, dot by dot. The Apple II's own font was only a reference for the style.

## Build

`make fonts` writes `build/fonts/Woz.40.ttf` and `build/fonts/Woz.40 Inverse.ttf`.

To see it: `build/fontenv/bin/python tools/font-preview.py --woz out.png "]PRINT \"HELLO\""`

## How it's drawn

- A cell is 7 dots across and 8 down. Letters are 5 dots wide with a clear column each side; capitals are 7 dots tall, small letters 5, with one row below the baseline for tails.
- Strokes are 1 dot thick; round corners are cut by one dot.
- `dots.py` has every character as rows of dots (`#` a dot). Each dot is a square, 128 font units. The em is one cell, with no line gap, so lines of inverse text join up.
- Sharp at 8, 16, 24 pixels and so on (1, 2, 3 pixels a dot).

## What's in it (130 characters)

- Printable ASCII
- The terminal cursor, U+F814: a small checkerboard (also in Ada.64 and Estridge.86)
- MouseText, at the same code points as Ada.64: the running man, the IIgs's $46 and $47, and the apples (U+F8FF and U+F813 solid, U+F812 open). The apple logo is Apple's trademark: **to revisit if GS/OS goes public**, as with Ada.64's.
