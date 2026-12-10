# Theme file format

10 Dec 2026 · Paul Wilson. Paul's choices. Not built yet.

This covers title bars, the window frame, pointers and controls (controls still being decided).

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
- **`data-state`:** `back` (window not in front), `pressed`, `hover`, `disabled` (greyed out) or `focus` (has the keys). A piece without it is the normal one.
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

If a needed piece is missing or can't be drawn, the whole theme is refused. The built-in style is used instead and the System Log says why. A missing optional piece (`title-back`, `hover`, `pressed`, `back`, `disabled`, `focus`, `data-scale="1"`) isn't a fault.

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

## Controls

A controls theme is its own SVG file, like the others. Being decided with Paul, one question at a time.

- **Only the controls the Toolbox has today:** button, default button, tick box, radio, field, pop-up, tabs, bar, list.
- **Scroll bars are in the controls theme**, for lists, text areas and windows alike, so they match the other controls. One `scroll-pill` piece that stretches along its length. The Toolbox still decides where it sits and when it fades. No track or arrows; those would change how scrolling works, so they'd be a Toolbox change first.
- **Controls added later** join the format when the Toolbox gets them. A theme without them isn't refused: they fall back to a built-in look, as pointers do.
- **Tick boxes and radios are two pieces:** the empty box, and a `mark` drawn on top when it's ticked or chosen. The box has the states; the mark just sits on it.
- **Two more states for controls:** `disabled` (greyed out) and `focus` (has the keys). Both optional. With no `disabled` piece, the normal one is drawn faded. With no `focus` piece, the window server draws a ring round the control in the accent colour.
- **Text in controls:** two sample `<text>` pieces, copied like `title`. `label` styles the words on every control (buttons, tick box and radio names, tabs, pop-ups). `field-text` styles what's typed in fields and shown in lists. An optional `default-label` styles the default button's words (often on the accent colour); without it, `label` is used.
- **The highlight** (a chosen list row, selected text): an optional `highlight` piece that stretches, and an optional `highlight-text` sample. Without them, the window server fills with `var(--accent-light)` and uses `field-text`. *Claude's, for Paul to check: the grey highlight shown when the list or field hasn't got the keys is `highlight` with `data-state="back"`; without it, the normal one is drawn faded.*
- **The progress bar** is the `progress` control (`bar` is the title bar): two pieces, `progress` (the empty track) and `progress-fill`. Both stretch. The fill is drawn full length, then cut off at the amount done, so stripes and segments stay still as it grows.

### Controls for later (not in the Toolbox yet)

So they aren't forgotten. Each gets its pieces when it's built.

- Slider and switch (the flat styles: Phosphor, Keycap, Pinstripe)
- The analogue ones: knob, meter, fader, dial (Needle, Console, Instrument)
- From those styles too: the balance knob, flip switches with lamps, the LED level ladder, the turn selector, rocker switches and the tape gauge
- Their moving parts (thumb, knob turn, needle) will likely reuse `data-pivot`

## What Ink needs to learn

- Find pieces by `data-piece` and the other settings, and draw one piece on its own.
- CSS colour names in `var(--name)`, filled in by the caller.
- Keep a blurred frame as dots and stretch those (it can already stretch pictures).
- Find the centre of a `data-hot` or `data-pivot` circle after moves and scaling, and leave those circles undrawn.
- Draw a piece turned about a point (for the wait hands).

## Still to decide

- Controls themes: the pieces for each control, how they stretch, their states, and text in buttons and fields.
- Pointers: how fast the wait hands turn and the ring steps (left to the window server for now).
