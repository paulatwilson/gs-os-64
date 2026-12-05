# Estridge.64: the source

Our own modern take on the IBM PC's VGA text font, with all of code page 437. The smooth sibling of Estridge.86. Named after Don Estridge, who led the team that made the IBM PC.

Drawn by us, with smooth outlines on Ada.64's dot grid. The PC's own fonts were only a reference for the style.

## Build

`make fonts` writes `build/fonts/Estridge.64.ttf`. To see it: `tools/font-preview.py --estridge out.png "text"`.

## How it's drawn

- One fixed cell, the same as Ada.64 Mono's: 8 dots across and 16 down (12 above the baseline, 4 below), 13 dots to the em, so a dot is one screen dot at 13 points and two at 26.
- The PC look: upright strokes are 2 dots thick and level ones 1. Letters are 7 dots wide with a clear column on the right. Capitals and figures are 10 dots tall, small letters 7, tails 3.
- The modern part (Paul's choice): smooth round corners and no slab feet.
- `glyphs.py` draws each character with the shapes in `fonts/ada64/shapes.py`. Upright and level edges sit on whole dots so they stay sharp.
- Box lines sit in the same places as Estridge.86's. Where lines of one kind meet in a corner (┌ ╔ and the inner corners of ╦ ╠ ╬) the corner is round; the rest are square. Shades are round dots.
- Capitals with a mark (Ä Å É Ñ Ö Ü) are 8 dots tall to make room, as on the PC.

## What's in it (256 characters)

All of code page 437 at its Unicode code points ($00 is left out; $FF is a no-break space), plus the terminal cursor, U+F814 (as in our other fonts): a 5 by 5 checker of 1.5-dot squares, centred on ].

## Licence

PolyForm Noncommercial 1.0.0. © Paul A.T. Wilson.
