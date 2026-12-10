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

Things a theme author would likely reach for. Each is refused with a reason. Updated 10 Dec 2026: `<use>`, `<symbol>`, `<style>` sheets, the CSS colours, dashed lines, text, even-odd fills and blur filters now work (below).

- **Masks, patterns and markers.**
- **Other filter steps** (feTurbulence, lighting, feMorphology and the like).
- **Images inside the SVG** (such as a PNG).
- **Style rules with `+`, `~`, `[attributes]` or `:first-child`,** and `@`-rules other than animation.
- **Text along a path** (`textPath`), and letters placed one by one (`x="1 2 3"`).
- **Bold and italic:** GS/OS has one weight of each font, so they draw as normal text.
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

**A live resize:** 100 frames took 1.09 to 1.2 seconds, every style, every way. That's about 11 ms a frame. It's QEMU's wait for the GPU to finish (`docs/gpu-spec.md`, "Build record", step 7), not the drawing. So on screen, no one would see a difference between the three ways.

**Once at start-up:**
- Reading all four styles (52 pieces): 675 µs, about 256 KB.
- Making the cached pieces for all four: about 3 ms per scale. They take 44 KB at 1x and 176 KB at 2x.

**Do they match?** Mostly. Retro at 640 wide differed from the code in 25 to 53 dots out of about 18,000 to 72,000. Most likely these are on the edges of the stripes, where the SVG ways round positions to whole dots. That's a guess: the GPU run saved no pictures to look at.

**Verdict:** dots once (Paul's choice) is also the cheapest on the GPU. The CPU's work almost vanishes. Live SVG costs up to four times the code for Retro, because of its many strips. Either way, the GPU wait sets the pace, not the theme.

## Paul's decisions (10 Dec 2026)

1. Themes are turned into dots once, then copied. Not drawn live.
2. Ink learns to stretch a picture. Corners keep their size; only the middle stretches. Done 10 Dec 2026: `ink_draw_picture_stretched` (below).
3. Ink's SVG reader learns `<text>`, using our own fonts. A font GS/OS doesn't have becomes Ada.64 (Paul, 10 Dec 2026).
4. For `<style>`, `<use>`, `rgba()` and the like: grow our own reader, and use resvg's test files to check what still breaks. (PlutoSVG was chosen first, then dropped once its code was read: it has no `<style>` sheets or `<text>` either, Ink would still need even-odd fills, and it would bring a big part of PlutoVG and need hardening to our standard. Paul, 10 Dec 2026.)
5. Themes can change the title, the glow and the shadow too. So Ink needs blur, for soft shadows and glows. Done 10 Dec 2026 (below).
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

## The reader grown (10 Dec 2026)

Added to `userland/ink/svg.c`:

- **Colours:** `rgba()`, `hsl()`, `hsla()`, `#rgba`, `#rrggbbaa`, `currentColor` with `color`, and all 148 CSS colour names, in any case.
- **`<use>` and `<symbol>`:** anything defined earlier in the file, moved by `x` and `y`. A symbol is fitted into the use's width and height. Up to 8 uses inside uses. A use inside itself is refused. So is a file that would grow too big.
- **`<style>` sheets:** tag, `.class` and `#id` selectors, "inside" (`a b`) and "directly inside" (`a > b`), several apart by commas. Read before the picture, wherever they are in the file.
- **CSS's order:** plain attributes, then the sheet (by how specific each rule is, then by order), then `style=""`. Before this, `style=""` could lose to an attribute written after it.
- **Skipped, as a still picture never shows them:** `@keyframes`, `@media` for reduced motion, and rules for `:hover` and the like.

Tested:
- 54 new tests in `tools/svgtest/run.py`: 17 colour, 13 use and symbol, 24 style sheet. All 81 tests pass under the address and undefined-behaviour checkers.
- All 430 pictures that drew before still draw exactly the same, dot for dot.
- 7 more of the project's pictures now draw (badges, episode artwork). Checked against cairosvg, a reference drawer: the average difference is under 0.4 levels out of 255.
- Builds for GS/OS with no warnings.

PlutoSVG was dropped: see decision 4.

## Dashed lines (10 Dec 2026)

`stroke-dasharray` and `stroke-dashoffset`, in attributes, `style=""` or a sheet.

- Lengths apart by commas or spaces, up to 16. An odd list is said twice, as SVG says. `none`, or all zeros, is a solid line.
- Each outline starts the pattern again. Curves are cut into pieces about a dot long, so the dashes follow them.
- Dashes are cut as the picture is drawn, so a stretched picture keeps its dash lengths, as it keeps its line widths.
- A line with more than 20,000 dashes is drawn solid, so a file can't keep Ink busy.
- Refused: percentages, and negative lengths.

Tested: 16 new tests (97 in all, every one passing). All 430 old pictures still draw exactly the same. Two more episode pictures now draw. They, and the Instrument dial from the designs, match cairosvg to within 0.2 levels out of 255 on average.

## Text (10 Dec 2026)

`<text>` and `<tspan>` become outlines as the picture is read. So text is moved, clipped, stretched, dashed and filled like any other shape, gradients included.

- **Fonts:** GS/OS's own, from `System/Fonts`: Ada.64, Ada.64 Mono and Woz.40, by name, in any case. Any other font becomes Ada.64 (Paul's choice). GS/OS has one weight of each, so bold draws as normal.
- **Read:** `x`, `y`, `dx` and `dy` (one number each), `font-family`, `font-size` (px, pt, em, %), the CSS `font` shorthand, `text-anchor`, `letter-spacing`, the middle, hanging and bottom baselines, and `&`-codes.
- **Spaces** are as a browser shows them: runs of spaces, tabs and new lines become one space, none at the start or end.
- **A line** runs from one `x` or `y` to the next, tspans and all, and is anchored as a whole.
- **New in Ink:** `ink_text_outline` in `font.c` hands a caller the outlines of some words, as `ink_text` draws them.
- **Refused:** `textPath`, letters placed one by one, text inside text, and `&`-codes other than the XML ones and numbers.

Tested:
- 21 new tests (118 in all, every one passing), under the address and undefined-behaviour checkers.
- All 430 old pictures still draw exactly the same. 23 more now draw (32 since the reader began to grow): all 12 design boards, the Jetmobile sprite sheets, and episode artwork. Of the project's 483 SVGs, 21 are still refused, all for masks, filters or patterns.
- Checked against cairosvg with Ada.64 installed: plain, outlined, mono and Woz.40 lines match. It differs where cairosvg makes up a bold Ada.64, and where it places a `<tspan>` in centred text wrongly.
- Builds for GS/OS with no warnings. Not yet run inside GS/OS.

## Even-odd fills (10 Dec 2026, overnight)

- **In Ink:** `ink_path_even_odd(p, on)` fills a path by the even-odd rule: an outline inside another is a hole, whichever way round it goes. It also works for a path used as a cut or a clip, and on the GPU (the GPU's cache key includes the rule). `ink_clear_path` goes back to non-zero. Edges stay smooth.
- **In SVG:** `fill-rule` and `clip-rule` (`nonzero` or `evenodd`), in attributes, `style=""` or a sheet, passed down from groups.
- **One rule per clipPath:** its shapes are kept as one outline, so they share one rule. A clipPath mixing rules is refused.
- **Tested:** 14 new tests. A star and a ring match resvg, a reference drawer, to 0.02 levels out of 255 on average.

## Blur: shadows and glows (10 Dec 2026, overnight)

**In Ink** (`ink.h`, "Blur, and dots of your own"):
- `ink_blur(dots, w, h, row, sx, sy)` blurs a block of dots as a Gaussian blur would: three box blurs, done in whole numbers.
- `ink_draw_dots(c, x, y, dots, w, h, row)` lays a block of premultiplied dots on a canvas. On a GPU canvas it goes through Ink's engine, as gradients do.

**In SVG:** `<filter>`, used as `filter="url(#id)"` on a shape or a group.
- Steps: `feGaussianBlur`, `feDropShadow`, `feOffset`, `feFlood`, `feComposite` (over, in, out, atop, xor, arithmetic), `feMerge`, `feColorMatrix` (matrix, saturate, hueRotate, luminanceToAlpha) and `feBlend` (normal, multiply, screen, darken, lighten). Inputs: `SourceGraphic`, `SourceAlpha` and earlier results.
- A filtered group is drawn onto a clear block the size of the filter's region, filtered once as a whole, then laid on the canvas. Its lengths follow the picture, so a stretched picture keeps its blur size, as it keeps its line widths.
- The region: `x`, `y`, `width` and `height`, as a part of the box round what's filtered (SVG's default: 10% more each way), or in the shape's units.
- Limits: 32 filters, 16 steps each. A filter whose blocks would need more than 64 MB is drawn without its filter.
- Refused: other steps, `BackgroundImage` and the like, `primitiveUnits="objectBoundingBox"`, and CSS's own filter functions such as `blur(2px)`.

**Speed** (Linux VM on the Mac): a blur the size of a title bar's shadow takes 2 to 10 ms. A whole 1300 by 900 window's shadow at 2x takes about 200 ms. That's fine for a theme piece made once and kept (decision 1), but too slow to redo every frame.

**Tested:**
- 15 new tests, 147 in all, every one passing under the address and undefined-behaviour checkers.
- A sample with a drop shadow, a glow, a coloured offset shadow on a group, blurred text and a greying matrix matches resvg to 0.25 levels out of 255 on average, when resvg mixes colours as Ink does (sRGB). With resvg's own default (linearRGB) the average is 1.38.
- All 430 old pictures still draw exactly the same. Of the project's 483 SVGs, 466 now draw; the 17 refused all need masks, patterns or markers (NetSurf's icons).
- Ink, the reader and the fonts build for GS/OS with no warnings, and a test program links against them.

## Calls made overnight, for Paul to check

Paul was asleep, so these were decided without him. Each is easy to change.

1. **Blur mixes colours as sRGB, not linearRGB.** SVG's default is linearRGB. Shadows (black or grey) come out the same either way. A blur between two strong colours is a little darker in the middle than in a browser. sRGB is simpler and quicker, and matches how Ink mixes everything else.
2. **A filter too big for memory is drawn without its filter,** rather than not drawn at all (SVG's rule). It seemed kinder for a theme.
3. **Animation elements and editors' own elements are now skipped,** not refused (`<animate>`, `<set>`, Inkscape's `sodipodi:namedview` and the like). They're never drawn, so the picture is right without them. Four of NetSurf's icons draw because of this.
4. **The GPU doesn't keep filtered blocks.** Each draw redoes the filter. That's fine while themes are made once and kept as dots.
5. **Every program that reads SVG now carries the font code** (about 55 KB more), for `<text>`. Each picture read also takes about 1.3 KB more memory, for the new settings each shape keeps.

## Still to do

- **A quicker blur for big shadows:** blur a smaller copy, then scale it up.
- **Masks, patterns and markers,** if themes need them.

## Inside GS/OS (10 Dec 2026)

`tools/themespeed/gpu.sh` now runs a second test, `svgcheck` (`tools/themespeed/svgcheck.c`, test only). It draws eight pictures at 2x, by the CPU and the GPU: text, blur, even-odd, dashes, a stretched bar (`tools/themespeed/checks/`), the window design board, `scout-shrug.svg` and `the-8-bit-guy.svg`. It saves the CPU's pictures to the disk, and the script copies them back to `build/themespeed/gsos/`.

- **GS/OS and the Mac:** every dot the same, all eight pictures (`svgpng -s 2`, new, draws at 2x as GS/OS does).
- **The GPU and the CPU, inside GS/OS:** at most 3 levels apart out of 255. Only 3 dots, all in the dashed dial, are more than 2 apart.
- **Times inside GS/OS (QEMU):**

| Picture | Read | CPU draw |
|---|---|---|
| Text sample | 250 µs | 0.8 ms |
| Blur sample (5 filters) | 100 µs | 12.4 ms |
| Window design board | 300 µs | 2.2 ms |
| Others | under 0.1 ms | 0.2 to 3.4 ms |

On the GPU, each took 12 to 28 ms a frame, most of it QEMU's wait for the GPU (as before).

**Found:** a stretched picture stretches everything between its edges: the close box and the title in the test bar came out wide. So a theme's bar, boxes and title should be separate pieces, as in the speed test, or the theme format needs a way to mark parts that don't stretch. That's for when the theme format is designed.
