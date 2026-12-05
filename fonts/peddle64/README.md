# Peddle.64: the source

Our own smooth font in the style of the Commodore PET's text screen, after Chuck Peddle, who designed the PET. The smooth sibling of Peddle.8 (`fonts/peddle8/`).

Drawn by us, with smooth outlines on Ada.64's dot grid. The PET's own font was only a reference for the style.

## Build

`make fonts` writes `build/fonts/Peddle.64.ttf`. To see it: `build/fontenv/bin/python tools/font-preview.py --peddle64 out.png "READY."`

## How it's drawn

- One fixed cell, the same as Estridge.64's: 8 dots across and 16 down (12 above the baseline, 4 below), 13 dots to the em, so a dot is one screen dot at 13 points and two at 26.
- Capitals and figures are 10 dots tall, small letters 7, tall small letters 10, tails 3.
- The "pill" look (Paul's choice):
  - Strokes 1 dot thick, with round ends.
  - Curves fully round: each bend is as round as its two sides allow (up to half of each side), and oval where the sides differ.
  - Corners where strokes meet inside a letter stay sharp (E, P, R, N).
  - Round full stops and dots.
- Letters sit in columns 1 to 6. Letters with a middle stroke (T, Y, M, W and others) are one dot wider on the left, as in Peddle.8.
- `glyphs.py` draws each letter along its centre lines with `pen`, which rounds the bends and strokes the line. Centre lines sit on half dots, so upright and level edges land on whole dots and stay sharp.

## The graphics

- They fill the cell, so they join the next one.
- Lines are 1 dot. Level lines are on rows 0, 2, 4, 6, 8, 10, 12 and 15 from the top; upright ones on columns 0 to 7. The box lines are on row 8 and column 4, so ─ shares its drawing with U+1FB79 and │ with U+1FB73, as in Peddle.8.
- Box corners ╭ ╮ ╰ ╯ are round, and flat where they meet the cell's edge.
- Blocks, quadrants and triangles are square and tile with no gaps.
- Shades are a checker of small round dots.
- Diagonals run corner to corner of the tall cell.
- Suits and balls are smooth and round.

## What's in it (190 characters, at 194 code points)

The same as Peddle.8, at the same code points:

- Printable ASCII, and the no-break space.
- The PET's £ ↑ ← and π.
- The terminal cursor, U+F814, the same as in Estridge.64: a 5 by 5 checker of 1.5-dot squares, top left filled, centred on ].
- The PETSCII graphics at their Unicode code points, mostly in Symbols for Legacy Computing.

The build checks every glyph stays inside its box and stops if one doesn't.

## Licence

PolyForm Noncommercial 1.0.0. © Paul A.T. Wilson.
