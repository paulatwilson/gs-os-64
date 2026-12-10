# Theme speed test

9 Dec 2026. A measure only: no code that ships was changed.

## The question

Could window frames be drawn from SVG theme files, so people can make their own looks? How much slower would that be than today's hand-written Ink code?

## What was tested

One Retro title bar, 640 points wide, titled "Untitled Document". Drawn three ways:

- **Code:** a copy of what `draw_frame` does today.
- **SVG:** 13 SVG pieces (bar ends, a plain strip, a striped strip, and the three boxes in normal, pressed and back states). Drawn from their shapes every frame. The strips are laid end to end.
- **Cached SVG:** the same 13 pieces, turned into dots once per scale, then copied each frame. This is how Rex Rocket keeps its art.

The title text is drawn by code in all three. Ink's SVG reader can't do text.

All three were checked by eye and dot by dot. They look the same.

## Results

Times are the middle of many tries. µs is a millionth of a second. A frame at 60 a second has 16,700 µs.

| | Code | SVG | Cached SVG |
|---|---|---|---|
| **1x: one frame** | 42 µs | 105 µs | 25 µs |
| 1x: one frame, back window | 29 µs | 58 µs | 21 µs |
| 1x: 100-frame resize | 4.9 ms | 13.0 ms | 3.0 ms |
| **2x: one frame** | 78 µs | 248 µs | 66 µs |
| 2x: one frame, back window | 69 µs | 142 µs | 50 µs |
| 2x: 100-frame resize | 9.2 ms | 31.1 ms | 8.6 ms |
| Parse the SVG files (once) | none | 17 µs | 17 µs |
| Make the cache (once per scale) | none | none | 57 µs (1x), 88 µs (2x) |
| Memory | none | 54 KB | 54 KB, plus 18 KB (1x) or 71 KB (2x) |

A pressed box costs the same as a normal one. The 13 files are 3.2 KB on disk.

## Verdict

**SVG drawn live is about 2.5 to 3 times slower than code.** But that's still only a quarter of a millisecond at 2x. That's about 1.5% of a frame.

**Cached SVG is as quick as code, or quicker.** It costs a little memory.

So speed isn't a reason to say no. Either way works.

## Things to know

- **Strips must sit on whole dots.** Laid at a part-dot position, the joins showed as faint lines. The test rounds them.
- **Ink couldn't stretch a picture out of shape** when this was measured, so the test built the bar from strips. It can now (below). `preserveAspectRatio="none"` in a file is still ignored.
- **Text size multiplies the cache.** The cache is per scale. The 1.25 and 1.5 text sizes would each need their own set too.
- **Not the real setting.** This ran in the Linux VM on the Mac, drawing into memory. Inside GS/OS, frames go through the GPU (`wsgpu_chrome`). The gap between the three should hold, but the real numbers will differ.
- **Only Retro was tried.** Soft, Keys and Bare use the same kinds of shapes, so they should cost about the same.

## What Ink's SVG reader can't draw

Things a theme author would likely reach for. Each is refused with a reason, unless noted.

- **Text.** Titles would stay in code.
- **Blurred shadows and glows** (filters). The window shadow in the designs is one.
- **Dashed lines** (`stroke-dasharray`). The Instrument dial uses these.
- **Masks, patterns and markers.**
- **`<use>` and `<symbol>`**, for reusing a shape. Common in exported files.
- **`<style>` sheets and CSS classes.** Figma and Illustrator often export these.
- **`rgba()`, `hsl()` and `currentColor`.** Only `#rgb`, `#rrggbb`, `rgb()` and a few colour names work.
- **Images inside the SVG** (such as a PNG).
- **The even-odd fill rule.**
- **See-through groups** are close but not exact: where shapes overlap, it shows a little darker.

It can do gradients, see-through colours, strokes with caps and joins, clips and transforms.

## How to run it

From the top of the source tree, after `make`:

```
tools/themespeed/run.sh
```

Pictures of all three go in `build/themespeed/shots`. The harness is in `tools/themespeed/`.

Inside GS/OS, on the Mac with the 3D QEMU: `tools/themespeed/gpu.sh`. It uses a throwaway disk and doesn't touch `hard-disk.img`. Results go in `build/themespeed/gpu-results.txt`.

## Inside GS/OS, on the GPU (10 Dec 2026)

Run on Paul's Mac, in the 3D QEMU, with `tools/themespeed/gpu.sh`. All four title bars this time. Code exists for Retro only.

GS/OS's clock counts whole milliseconds. So each time is for 100 title bars in one frame, shown here per bar. Each could be out by about 10 µs.

The CPU's time to list one title bar for the GPU:

| | 1x, new width | 1x, kept | 2x, new width | 2x, kept |
|---|---|---|---|---|
| Retro, code | 40 µs | 20 µs | 40 µs | 20 µs |
| Retro, SVG | 170 µs | 50 µs | 180 µs | 50 µs |
| Retro, cached | under 10 µs | under 10 µs | under 10 µs | under 10 µs |
| Soft, SVG | 40 µs | 20 µs | 60 µs | 20 µs |
| Keys, SVG | 40 µs | 20 µs | 50 µs | 20 µs |
| Bare, SVG | 30 µs | 30 µs | 30 µs | 10 µs |
| Soft, Keys, Bare, cached | under 10 µs | under 10 µs | under 10 µs | under 10 µs |

"Kept" means the GPU still has the shapes from last time, so Ink skips them.

**A live resize:** 100 frames took 1.09 to 1.2 seconds, every style, every way. That's about 11 ms a frame. It's QEMU's wait for the GPU to finish (`docs/gpu-handover.md`, step 7), not the drawing. So on screen, no one would see a difference between the three ways.

**Once at start-up:**
- Reading all four styles (52 pieces): 675 µs, about 256 KB.
- Making the cached pieces for all four: about 3 ms per scale. They take 44 KB at 1x and 176 KB at 2x.

**Do they match?** Mostly. Retro at 640 wide differed from the code in 25 to 53 dots out of about 18,000 to 72,000. Most likely these are on the edges of the stripes, where the SVG ways round positions to whole dots. That's a guess: the GPU run saved no pictures to look at.

**Verdict:** dots once (Paul's choice) is also the cheapest on the GPU. The CPU's work almost vanishes. Live SVG costs up to four times the code for Retro, because of its many strips. Either way, the GPU wait sets the pace, not the theme.

## Paul's decisions (10 Dec 2026)

1. Themes are turned into dots once, then copied. Not drawn live.
2. Ink learns to stretch a picture. Corners keep their size; only the middle stretches. Done 10 Dec 2026: `ink_draw_picture_stretched` (below).
3. Ink's SVG reader learns `<text>`, using our own fonts.
4. For `<style>`, `<use>`, `rgba()` and the like: take PlutoSVG's file reader (C, MIT licence) and hand its shapes to Ink. Use resvg's test files to check what still breaks.
5. Themes can change the title, the glow and the shadow too. So Ink needs blur, for soft shadows and glows.
6. Run this speed test again inside GS/OS, on the GPU, before building. Done: see above.

## Stretching, built (10 Dec 2026)

`ink_draw_picture_stretched(c, pic, x, y, w, h, left, top, right, bottom, opacity)` in `userland/ink/svg.c`.

- It fills the box exactly. One unit of the picture is one point.
- The edges (`left`, `top`, `right`, `bottom` units in) keep their size. Only the middle stretches.
- So round corners stay round, and lines keep their width everywhere.
- If the box is too small for the edges, they shrink until they fit.
- A gradient stretches as the part of the picture its shape's middle is in.

Tested:
- 4 new tests in `tools/svgtest/run.py` (`svgpng -e L,T,R,B`): a bar's round corners, lines keeping their width, a box too small, a gradient in the middle. All pass, as do the 23 gradient tests, under the address and undefined-behaviour checkers.
- All 430 SVGs in the source tree that GS/OS can draw (game art, icons, desktop pictures, designs) come out exactly the same as before, dot for dot. `ink_draw_picture` itself didn't change how it draws.
- It builds for GS/OS with no warnings. Not yet run inside GS/OS: nothing calls it yet.
