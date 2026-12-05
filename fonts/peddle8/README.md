# Peddle.8: the source

Our own font in the style of the Commodore PET's text screen, after Chuck Peddle, who designed the PET. Two faces:

- **Peddle.8**: light dots on the background
- **Peddle.8 Inverse**: each character a solid cell with its dots cut out, like the PET's reverse text

Drawn by us, dot by dot. The PET's own font was only a reference for the style. Its smooth sibling is Peddle.64, in `fonts/peddle64/`.

## Build

`make fonts` writes `build/fonts/Peddle.8.ttf` and `build/fonts/Peddle.8 Inverse.ttf`.

To see it: `build/fontenv/bin/python tools/font-preview.py --peddle out.png "READY."`

## How it's drawn

- A cell is 8 dots across and 8 down, like the PET's. The em is one cell, with no line gap, so lines touch and block graphics join up.
- Capitals and figures are 7 dots tall and mostly 6 wide. Letters with a middle stroke (T, Y, V, W, X, M) are 7 wide. Small letters are 5 tall, with one row below the baseline for tails.
- Strokes are 1 dot thick.
- `dots.py` has every character as rows of dots (`#` a dot), and the graphics as a test on each dot (`fill`). Each dot is a square, 128 font units.
- Box lines run along row 4 and column 4. With Unicode's eighth-block lines, that gives a line at every row and column, as on the PET.
- Sharp at 8, 16, 24 and 32 pixels (1 to 4 pixels a dot).

## What's in it (190 characters, at 194 code points)

- Printable ASCII, and the no-break space.
- The PET's £ ↑ ← and π.
- The terminal cursor, U+F814, the same as in our other fonts: a 5 by 5 checker of 1.5-dot squares, top left filled, centred on ] to the nearest half dot. It sits a quarter dot low so it stays inside the cell. It's sharp at 16 and 32 pixels.
- The PETSCII graphics at their Unicode code points, mostly in Symbols for Legacy Computing: lines at each row and column, box lines and round corners, diagonals, the suits and balls, triangles, quadrants, checkers, half checkers, and the lower case set's ✓ and diagonal stripes.
- Blocks by eighths from all four sides, and all the quadrants and triangles, so the reverse of each graphic can also be drawn without the Inverse face.

## Licence

PolyForm Noncommercial 1.0.0. © Paul A.T. Wilson.
