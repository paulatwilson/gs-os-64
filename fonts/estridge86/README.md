# Estridge.86: the source

Our own font in the style of the IBM PC's VGA text screen, with all of code page 437. Named after Don Estridge, who led the team that made the IBM PC.

Drawn by us, dot by dot. The PC's own fonts were only a reference for the style.

## Build

`make fonts` writes `build/fonts/Estridge.86.ttf`.

## How it's drawn

- A cell is 8 dots across and 16 down. Letters are 7 dots wide with a clear column on the right. Capitals and figures are 10 dots tall, small letters 7, tails 3.
- Upright strokes are 2 dots thick, level ones 1 dot: the sturdy PC look. B, D, E, F, P, R and some small letters have little slab feet.
- Box lines are made by a rule in `dots.py`, so they always join: single lines run down the middle of double ones. Shades and accented letters are built the same way.
- Each dot is a square, 64 font units. The em is one cell (16 dots), with no line gap, so box lines and blocks join from line to line.
- Sharp at 16, 32, 48 pixels and so on (1, 2, 3 pixels a dot).

## What's in it (256 characters)

All of code page 437 at its Unicode code points ($00 is left out; $FF is a no-break space), plus the terminal cursor, U+F814 (as in Ada.64 and Woz.40).
