# Theme file format

10 Dec 2026 · Paul Wilson. Paul's choices. Not built yet.

This covers title bars, the window frame and pointers. Controls come next.

## Files

- **One SVG file per part:** a title bar theme, a controls theme or a pointer theme. People mix them in System Settings > Appearance.
- **Where they live:** built-in themes in `System/Themes`, and each person's own in a `Themes` folder in their home. Both show in Appearance.
- **Version:** the `<svg>` element carries `data-theme-version="1"`. Readers ignore any `data-` setting they don't know, so the format can grow and old themes still work.

## Pieces

A piece is any element (usually a `<g>`) with `data-piece`. A theme maker's own `id`s are left alone, for their gradients, clips and the like.

| Piece | Needed? | What it is |
|---|---|---|
| `bar` | yes | The title bar. Stretches. |
| `close`, `full`, `zoom` | yes | The three boxes. Never stretch. |
| `title` | yes | A sample `<text>`. Its style is copied. |
| `title-back` | no | Drawn behind the title, over the bar. Stretches to fit the title. |
| `frame` | yes | The window's border and shadow. Stretches. The middle is left clear. |

## Settings beside `data-piece`

- **`data-edges="L T R B"`:** how far in the edges are, in points. They keep their size; only the middle stretches. A piece without it never stretches.
- **`data-state`:** `back` (window not in front), `pressed` or `hover`. A piece without it is the normal one.
- **`data-scale="1"`:** an optional hand-tuned piece for 1x screens. Without it, the normal piece is scaled.

## Who draws what

- **The window server places the pieces.** Close on the left, full screen and zoom on the right, the title in the middle. The theme sets only the pieces' sizes and looks.
- **The title:** the window server takes the font, size, colour and filters (such as glow or shadow) of the `title` piece, and draws the real window name with them.
- **States:** if a box has no `hover` or `pressed` piece, it's drawn as normal. If a piece has no `back` version, the normal one is drawn, faded.
- **Sizes:** drawn in points. Ink scales them for 1x, 2x and the text sizes, and keeps the dots for each (dots once).
- **The shadow:** blurred once at a small size and kept. The straight edges are the same all along, so the kept dots stretch. A big blur is too slow to redo on every frame of a resize.

## Colours

Theme colours can use `var(--accent)` and `var(--accent-light)`, filled in from the accent the person picks in Appearance. This matters most for controls.

## A broken theme

If a needed piece is missing or can't be drawn, the whole theme is refused. The built-in style is used instead and the System Log says why. A missing optional piece (`title-back`, `hover`, `pressed`, `back`, `data-scale="1"`) isn't a fault.

## A small example

```
<svg xmlns="http://www.w3.org/2000/svg" data-theme-version="1">
  <g data-piece="bar" data-edges="2 0 2 0">...stripes...</g>
  <g data-piece="bar" data-state="back">...plain bar...</g>
  <g data-piece="title-back" data-edges="6 0 6 0">...the gap...</g>
  <text data-piece="title" font-family="Ada.64" font-size="12" fill="#000">Title</text>
  <g data-piece="close">...red box...</g>
  <g data-piece="close" data-state="pressed">...</g>
  <g data-piece="full">...</g>
  <g data-piece="zoom">...</g>
  <g data-piece="frame" data-edges="8 8 8 8" filter="url(#shadow)">...</g>
</svg>
```

## Pointers

A pointer theme is its own SVG file, like a title bar theme.

- **Picked on its own** in Appearance. Changing the title bar style moves the pointers to the matching set (Retro, Soft, Keys or Bare), but the person can change them back.
- **Pieces, named by job:** `arrow`, `text`, `hand` and `wait`. All four are needed. Pointers added later (resize, say) fall back to `arrow` if a theme hasn't got them, and that isn't a fault.
- **Hot spot:** each pointer piece holds a `<circle data-hot>`. Its centre is where the click lands. It is never drawn, so it can be any colour. A pointer without one refuses the theme.
- **Sizes:** drawn in points, like the other pieces, and `data-scale="1"` works the same way. The format sets no size limit.

### The wait pointer

The window server animates it from parts:

- `wait`: the watch and strap (Bare's has no strap). Its ring uses `var(--wait)`, which the window server steps through the six rainbow colours.
- `wait-hand-long` and `wait-hand-short`: the two hands, needed. Each holds a `<circle data-pivot>`, never drawn, that it turns about. The window server turns them.

### Who draws the pointer

The screen hardware draws it when it fits (64 by 64 dots on QEMU's screen), so it stays smooth when the system is busy. If it doesn't fit, the window server draws the pointer itself. That also covers a bigger-pointer setting later.

### Example

```
<svg xmlns="http://www.w3.org/2000/svg" data-theme-version="1">
  <g data-piece="arrow">...<circle data-hot cx="1" cy="1" r="1"/></g>
  <g data-piece="text">...<circle data-hot cx="4" cy="8" r="1"/></g>
  <g data-piece="hand">...<circle data-hot cx="6" cy="1" r="1"/></g>
  <g data-piece="wait">...<rect stroke="var(--wait)" .../>...<circle data-hot cx="8" cy="12" r="1"/></g>
  <g data-piece="wait-hand-long">...<circle data-pivot cx="8" cy="12" r="1"/></g>
  <g data-piece="wait-hand-short">...<circle data-pivot cx="8" cy="12" r="1"/></g>
</svg>
```

## What Ink needs to learn

- Find pieces by `data-piece` and the other settings, and draw one piece on its own.
- CSS colour names in `var(--name)`, filled in by the caller.
- Keep a blurred frame as dots and stretch those (it can already stretch pictures).
- Find the centre of a `data-hot` or `data-pivot` circle after moves and scaling, and leave those circles undrawn.
- Draw a piece turned about a point (for the wait hands).

## Still to decide

- Controls themes: which pieces, and how each control stretches.
- Pointers: how fast the wait hands turn and the ring steps (left to the window server for now).
