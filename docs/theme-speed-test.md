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
- **Ink can't stretch a picture out of shape.** It always keeps the picture's shape. So a bar has to be built from strips laid end to end. `preserveAspectRatio="none"` is quietly ignored.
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
- **Stretching out of shape** (see above; ignored, not refused).
- **See-through groups** are close but not exact: where shapes overlap, it shows a little darker.

It can do gradients, see-through colours, strokes with caps and joins, clips and transforms.

## How to run it

From the top of the source tree, after `make`:

```
tools/themespeed/run.sh
```

Pictures of all three go in `build/themespeed/shots`. The harness is in `tools/themespeed/`.

## Open questions for Paul

1. Draw themes live from SVG, or cache them as dots?
2. Should Ink learn to stretch a picture out of shape, so a bar can be one piece?
3. Should Ink's SVG reader grow to take any of the missing parts? `<style>`, `<use>` and `rgba()` would help files from drawing programs most.
4. Should titles, the window glow and shadows stay in code, outside the theme?
5. Worth running the same test inside GS/OS, on the GPU, before deciding?
