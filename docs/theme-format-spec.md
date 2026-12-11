# Theme file format

10 Dec 2026 · Paul Wilson. Paul's choices. Not built yet.

This covers title bars, the window frame, pointers and controls.

## Files

- **One SVG file per part:** a title bar theme, a controls theme or a pointer theme. People mix them in System Settings > Appearance.
- **Where they live:** built-in themes in `System/Themes`, and each person's own in a `Themes` folder in their home. Both show in Appearance. In the source, built-in themes are in `disk/themes/` (Paul, 10 Dec 2026), as keyboards and icons are. The Makefile doesn't copy them to the disk yet.
- **A folder for each kind** (Paul, 10 Dec 2026): `Themes/Controls`, `Themes/Title Bars` and `Themes/Pointers`, in `System` and in a person's home. A file's name is what Appearance shows: `disk/themes/keycap-controls.svg` goes on the disk as `System/Themes/Controls/Keycap`.
- **Version:** the `<svg>` element carries `data-theme-version="1"`. Readers ignore any `data-` setting they don't know, so the format can grow and old themes still work.

## Pieces

A piece is a nested `<svg>` with `data-piece` (Paul, 10 Dec 2026). Its `x`, `y`, `width` and `height` are its box: its size, where `data-edges` counts from, and where its `data-hot` and `data-pivot` circles are measured. It carries `overflow="visible"`, so a glow or shadow may spill past the box without making the piece bigger. Plain SVG, so a theme opens and looks right in an editor or a browser. A theme maker's own `id`s are left alone, for their gradients, clips and the like.

Inside a piece, places count from its box's top left, so a piece can be moved about the file without changing what's in it.

A sample `<text>` piece (`title`, `label`, `field-text` and the like) needs no box: only its style is copied.

| Piece | Needed? | What it is |
|---|---|---|
| `bar` | yes | The title bar. Stretches. |
| `close`, `full`, `tuck` | yes | The three boxes. Never stretch. Tuck (the old zoom box) tucks the window into the switcher. |
| `restore` | no | The full-screen box on a full-screen window's slid-down bar, which takes the window back (desktop-spec, question 112). Same states and size as `full`. Without it, `full` is drawn. |
| `title` | yes | A sample `<text>`. Its style is copied. |
| `title-back` | no | Drawn behind the title, over the bar. Stretches to fit the title. |
| `frame` | yes | The window's border and shadow. Stretches. The middle is left clear. |

## Settings beside `data-piece`

- **`data-edges="L T R B"`:** how far in the edges are, in points. They keep their size; only the middle stretches. A piece without it never stretches.
- **`data-repeat`** (Paul, 10 Dec 2026): the middle (inside `data-edges`) repeats like tiles instead of stretching, for segments, stripes and dotted lines. `across`, `down` or `both`. The last tile is cut off where the piece ends. Without it, the middle stretches. *Claude's, for Paul to check: the three values.*
- **`data-state`:** `back` (window not in front), `pressed`, `hover`, `disabled` (greyed out), `focus` (has the keys) or `on` (the chosen tab). A piece without it is the normal one.
- **`data-scale="1"`:** an optional hand-tuned piece for 1x screens. Without it, the normal piece is scaled.

## Who draws what

- **The window server places the pieces.** Close on the left, full screen and tuck on the right, the title in the middle. The theme sets only the pieces' sizes and looks.
- **The title:** the window server takes the font, size, colour and filters (such as glow or shadow) of the `title` piece, and draws the real window name with them.
- **States:** if a box has no `hover` or `pressed` piece, it's drawn as normal. If a piece has no `back` version, the normal one is drawn, faded.
- **Sizes:** drawn in points. Ink scales them for 1x, 2x and the text sizes, and keeps the dots for each (dots once).
- **Drawn at the Toolbox's sizes** (Paul, 10 Dec 2026): controls pieces are drawn the size the Toolbox shows them, not bigger. Buttons and drop-downs 14 points tall, fields, tabs, list rows and the highlight 16, the tick box 18 by 12, the progress bar 8, words 12. The first drafts were two to three times taller and lost their look when squeezed into a Toolbox row. Keycap is redrawn; the other five are still at the old size.
- **The shadow:** blurred once at a small size and kept. The straight edges are the same all along, so the kept dots stretch. A big blur is too slow to redo on every frame of a resize.

## Colours

Theme colours can use `var(--accent)` and `var(--accent-light)`, filled in from the accent the person picks in Appearance. This matters most for controls.

**Light and dark** (Paul, 10 Dec 2026): a theme names its colours once, as CSS variables in a `<style>` at the top, and its pieces use the names (`fill="var(--key)"`), never the colours. So one file covers both modes:

```
<style>
  :root { --window: #1C1E25; --key: #2B2F39; --text: #E6E8EC; }
  @media (prefers-color-scheme: light) {
    :root { --window: #F2F2F5; --key: #FFFFFF; --text: #1C1E25; }
  }
</style>
```

- **Changing at once** (Paul, 10 Dec 2026): when Appearance's theme, colour or Light/Dark is saved, the window server tells every app, and each app's Toolbox reads its controls theme again and redraws. Each app's Toolbox reads the controls theme itself, from `System/Themes`, when it starts (Paul, 10 Dec 2026).
- Appearance gets a Light/Dark setting now (Paul, 10 Dec 2026), even before any theme has a light set; until one does, Light shows the dark colours.
- The first set is the dark one. The light set is optional: without it, the dark colours are used in light mode too.
- Names are the theme maker's own. `--accent`, `--accent-light` and `--wait` are the system's, filled in by the window server, and a theme can't set them.
- `--accent` is the person's rainbow colour, the `colour` setting already used by the prompt, login and the window server's glow (Paul, 10 Dec 2026: for now; it may become a setting of its own later). Appearance's "CLI Colour" is to be called "Colour".
- `--accent-light` is a softer partner for each rainbow accent, hand-picked, one for dark mode and one for light (Paul, 10 Dec 2026). It's the highlight behind a chosen row, with `field-text` on top, so it has to stay readable. Mixing the accent with white was turned down: in dark mode the row goes too pale for light text. The shades are still to be picked.
- A browser shows the set that matches the computer it runs on. Not every editor understands CSS variables (Inkscape, as far as I know, doesn't), so there a theme may show its colours wrongly. *Claude's, not checked.*
- *Claude's, for Paul to check: the light set is chosen with `@media (prefers-color-scheme: light)`, CSS's own way, so a theme previews correctly in a browser.*

## A broken theme

If a needed piece is missing or can't be drawn, the whole theme is refused. The built-in style is used instead and the System Log says why. A missing optional piece (`title-back`, `hover`, `pressed`, `back`, `disabled`, `focus`, `data-scale="1"`) isn't a fault.

## A small example

```
<svg xmlns="http://www.w3.org/2000/svg" data-theme-version="1">
  <svg data-piece="bar" x="0" y="0" width="240" height="28" overflow="visible" data-edges="2 0 2 0">...stripes...</svg>
  <svg data-piece="bar" x="0" y="40" width="240" height="28" overflow="visible" data-state="back">...plain bar...</svg>
  <svg data-piece="title-back" x="0" y="80" width="60" height="28" overflow="visible" data-edges="6 0 6 0">...the gap...</svg>
  <text data-piece="title" font-family="Ada.64" font-size="12" fill="#000">Title</text>
  <svg data-piece="close" x="0" y="120" width="14" height="14" overflow="visible">...red box...</svg>
  <svg data-piece="close" x="20" y="120" width="14" height="14" overflow="visible" data-state="pressed">...</svg>
  <svg data-piece="full" x="40" y="120" width="14" height="14" overflow="visible">...</svg>
  <svg data-piece="tuck" x="60" y="120" width="14" height="14" overflow="visible">...</svg>
  <svg data-piece="frame" x="0" y="150" width="240" height="160" overflow="visible" data-edges="8 8 8 8" filter="url(#shadow)">...</svg>
</svg>
```

### Title bars: built (10 Dec 2026)

The window server draws title bars and the frame from the person's title bar theme (Soft first; see desktop-spec.md, "Title bars from a theme"). For now the boxes go in the built-in 14-point slots, and `hover` isn't used yet. A frame's glow or shadow may spill at most 6 points round the window (8 below): the window server redraws no further.

## Pointers

A pointer theme is its own SVG file, like a title bar theme.

- **Picked on its own** in Appearance. Changing the title bar style moves the pointers to the matching set (Retro, Soft, Keys or Bare), but the person can change them back.
- **Pieces, named by job:** `arrow`, `text`, `hand` and `wait`. All four are needed. Pointers added later (resize, say) fall back to `arrow` if a theme hasn't got them, and that isn't a fault.
- **The rest of the set, optional** (Paul, 10 Dec 2026; drawn in Soft and Keys. The window server uses `copy` and `no` for a drag's answer, in place of the badge on the arrow, and `resize-nwse` over a window's grip and while it's dragged, 10 Dec 2026, not yet tried in QEMU; the rest wait for something to ask for them): `copy`, `alias`, `no` and `poof` (dragging: a copy, an alias, can't drop here, let go and it's gone); `grab` and `grabbing` (the open and closed hand); `cross` (picking an area); `shot` and `shot-window` (screenshots: an area, a whole window); `resize-left`, `resize-right`, `resize-left-right`, `resize-up`, `resize-down`, `resize-up-down` (an arrow each way it can go, against a bar it can't pass); `resize-nwse` and `resize-nesw` (a window's corners). Each holds a hot spot. Pictures: `docs/appearance/themes/soft-pointers-all.png`, `keys-pointers-all.png`. Both files' new pieces are written by `tools/pointer-set.py` from one set of shapes.
- **Hot spot:** each pointer piece holds a `<circle data-hot="">` (written with `=""`: SVG is XML, and a bare `data-hot` isn't proper XML, so the file is refused). Its centre is where the click lands. It is never drawn, so it can be any colour. A pointer without one refuses the theme.
- **Sizes:** drawn in points, like the other pieces, and `data-scale="1"` works the same way. The format sets no size limit.

### Built (10 Dec 2026)

The window server draws the arrow, I-beam and hand from the person's pointer theme (Soft first; desktop-spec.md, "Pointers from a theme"). The wait watch shows over a window whose program hasn't answered for 2 seconds (desktop-spec.md, "The wait pointer"). Title bar boxes use `hover` on the front window.

### The wait pointer

The window server animates it from parts:

- `wait`: the watch and strap (Bare's has no strap). Its ring uses `var(--wait)`, which the window server steps through the six rainbow colours.
- `wait-hand-long` and `wait-hand-short`: the two hands, needed. Each holds a `<circle data-pivot>`, never drawn, that it turns about. The window server turns them.

### Who draws the pointer

The screen hardware draws it when it fits (64 by 64 dots on QEMU's screen), so it stays smooth when the system is busy. If it doesn't fit, the window server draws the pointer itself. That also covers a bigger-pointer setting later.

### Example

```
<svg xmlns="http://www.w3.org/2000/svg" data-theme-version="1">
  <svg data-piece="arrow" x="0" y="0" width="16" height="24" overflow="visible">...<circle data-hot="" cx="1" cy="1" r="1"/></svg>
  <svg data-piece="text" x="20" y="0" width="10" height="18" overflow="visible">...<circle data-hot="" cx="4" cy="8" r="1"/></svg>
  <svg data-piece="hand" x="40" y="0" width="18" height="22" overflow="visible">...<circle data-hot="" cx="6" cy="1" r="1"/></svg>
  <svg data-piece="wait" x="60" y="0" width="16" height="24" overflow="visible">...<rect stroke="var(--wait)" .../>...<circle data-hot="" cx="8" cy="12" r="1"/></svg>
  <svg data-piece="wait-hand-long" x="80" y="0" width="16" height="24" overflow="visible">...<circle data-pivot="" cx="8" cy="12" r="1"/></svg>
  <svg data-piece="wait-hand-short" x="100" y="0" width="16" height="24" overflow="visible">...<circle data-pivot="" cx="8" cy="12" r="1"/></svg>
</svg>
```

## Controls

A controls theme is its own SVG file, like the others.

| Control | Pieces (all needed) |
|---|---|
| Button | `button`, `default-button` |
| Tick box | `tick`, `tick-mark` |
| Radio | `radio`, `radio-mark` |
| Field | `field` |
| Drop-down | `dropdown` |
| Combo box | `combo` (optional until the Toolbox has the control; without it, `field` is used) |
| Search box | `search` (optional until the Toolbox has the control; without it, `field` is used) |
| Tabs | `tab` (the chosen one: `data-state="on"`) |
| Progress | `progress`, `progress-fill` |
| List | `list` (its frame) |
| Scroll | `scroll-pill` |
| Text | `label`, `field-text` |

A theme missing any of these is refused, as with title bars. The optional ones are `radio-set`, `radio-selector`, `progress-marker`, `progress-meter`, `progress-needle`, `button-label`, `default-label`, `highlight`, `highlight-text` and the states.

- **Only the controls the Toolbox has today:** button, default button, tick box, radio, field, drop-down, tabs, progress bar, list.
- **Scroll bars are in the controls theme**, for lists, text areas and windows alike, so they match the other controls. One `scroll-pill` piece that stretches along its length. The Toolbox still decides where it sits and when it fades. No track or arrows; those would change how scrolling works, so they'd be a Toolbox change first.
- **Controls added later** join the format when the Toolbox gets them. A theme without them isn't refused: they fall back to a built-in look, as pointers do.
- **Tick boxes and radios are two pieces:** the empty box (`tick`, `radio`), and its mark (`tick-mark`, `radio-mark`) drawn on top when it's ticked or chosen. The box has the states; the mark just sits on it.
- **Drop-downs** (Paul, 10 Dec 2026): what classic Mac OS called a pop-up menu is called a drop-down, as a pop-up now suggests a window. The theme piece is `dropdown`. It's renamed everywhere: the Toolbox's calls (`tb_new_dropdown`, `TBC_DROPDOWN`), Tinker's (`newDropdown`, the `Dropdown` type) and the docs. Only real pop-up windows keep the word: `tb_start_popup`, the task menu and the shell's history list, and the games' own pop-up words.
- **Radios, as built** (Paul, 10 Dec 2026; this replaces the piece names in the next two notes): a set laid out **across** is a strip: `radio-set` behind it, and `radio-slot-mark` (a key filling the chosen slot; `radio-slot` for an empty one is optional). A set laid out **down** is round marks beside the names: `radio` and `radio-mark`, at their own size. A theme without `radio-set` uses the marks for both. Keycap is drawn this way; the other five still use the old names.
- **Tabs, as built** (Paul, 10 Dec 2026): Keycap's are plain names over a hairline, with a bar in the accent under the chosen one. The Toolbox draws each `tab` piece a cell wider each side, so neighbours join and the line runs unbroken, and the names not chosen are drawn dimmer.
- **Lists:** the `list` piece is drawn as a frame round every plain list (not icon grids), 4 points out at the sides and 3 above and below. Not yet checked in apps whose lists fill the window (Scout, Task Manager).
- **Wells are soft, not black** (Paul, 10 Dec 2026): Keycap's wells are a dark grey a little darker than the window, with a faint pale edge. Black wells looked harsh.
- **Buttons may be taller than their row too** (Paul, 10 Dec 2026: chunkier buttons): a `button` or `default-button` piece taller than the box the Toolbox gives it (14 points in a 16-point row) is drawn at its own height, spilling evenly above and below, its words still centred. Keycap's are 20 points, 2 above and 2 below. A button needs nothing touching it in the rows above and below.
- **A strip may be taller than its row** (Paul, 10 Dec 2026): Keycap's `radio-set` well is 22 points, spilling 3 above and below its 16-point row, so the words have room; the chosen key fills the row. An app needs a clear row above and below an across radio set. To fix when the Toolbox draws radios from the theme: System Settings' Display panel has Text Size (row 11) and Pointer Size (row 15) with words on the rows right above and below. GSEdit's Find is fine. Sets laid out down (Appearance's colours, Screen Size, Start Mode, file colours) haven't been drawn as a strip yet.
- **A radio set as one strip** (Paul, 10 Dec 2026; Keycap's segmented look): an optional `radio-set` piece, a frame drawn behind all of a set's choices, which stretches. When a theme has one, each choice is a slot inside it: `radio` and `radio-mark` stretch to fill the slot (so they need `data-edges`), and the choice's name sits inside the slot, centred, not beside it. Slots share the set's width evenly, across or down as the set is laid out. Without `radio-set`, radios are small marks beside their names, as before. *Claude's, for Paul to check: slots share the width evenly.*
- **More states for controls:** `disabled` (greyed out) and `focus` (has the keys), both optional, and `on` for the chosen tab. With no `disabled` piece, the normal one is drawn faded. With no `focus` piece, the window server draws a ring round the control in the accent colour.
- **Controls in a window at the back:** an optional `back` state, so a theme can, say, take the colour off the default button. Without it, controls are drawn as normal, not faded (faded means greyed out).
- **The text cursor is never themed** (Paul, 10 Dec 2026): it's always GS/OS's own, in every field and text area. Phosphor's block cursor on design board A is not part of the theme.
- **Sizes:** the Toolbox sets every control's size, as now (its cells, or the box a program gives). Pieces stretch to fill it. `tick`, `radio` and their marks keep their own size and sit centred on their line. One taller than its line is shrunk to fit (Paul, 10 Dec 2026).
- **Also settled** (Paul, 10 Dec 2026):
  - The drop-down's arrow sits in the `dropdown` piece's right edge, so `data-edges` keeps it from stretching.
  - Text areas use the `field` frame and `field-text`, as fields do.
  - The icon grid uses `highlight` for its chosen items, and `label` for their names.
  - A label control uses the `label` style, unless the program gives it a font of its own.
- **The combo box** (Paul, 10 Dec 2026, wanted soon): a field you can type into with a list that drops open and narrows to what matches. One piece, `combo`: drawn like a field, with the drop-down mark in its right edge (`data-edges` keeps it). Typed words use `field-text`; the list drops open as the drop-down's does. Built in the Toolbox, 10 Dec 2026, not yet tried in QEMU (`toolbox-spec.md`, "To do later").
- **The search box** (Paul, 10 Dec 2026): a field on top of a list that filters its rows as you type; one look wherever GS/OS searches (Scout, the Log Viewer, Find). One piece, `search`: drawn like a field, with a magnifying glass in its left edge (`data-edges` keeps it). Typed words use `field-text`. Built in the Toolbox, 10 Dec 2026, with `search-clear`; not yet tried in QEMU (`toolbox-spec.md`, "To do later").
- **Text in controls:** two sample `<text>` pieces, copied like `title`. `label` styles the words on every control (buttons, tick box and radio names, tabs, drop-downs). `field-text` styles what's typed in fields and shown in lists. An optional `button-label` styles the words on buttons (Paul, 10 Dec 2026: Phosphor's spaced capitals); without it, `label` is used. An optional `default-label` styles the default button's words (often on the accent colour); without it, `button-label`, then `label`, is used. A sample may carry `text-transform="uppercase"` to show the words in capitals, and `letter-spacing`. A text sample can carry `data-state` too, like a piece (Paul, 10 Dec 2026): `label` with `data-state="on"` styles the words on a chosen tab, `button-label` with `data-state="pressed"` a pressed button's, so words can turn dark on a control filled in their colour. Without one, the normal sample is used.
- **The highlight** (a chosen list row, selected text): an optional `highlight` piece that stretches, and an optional `highlight-text` sample. Without them, the window server fills with `var(--accent-light)` and uses `field-text`. The grey highlight shown when the list or field hasn't got the keys is `highlight` with `data-state="back"`; without it, the normal one is drawn faded (Paul, 10 Dec 2026).
- **The progress bar** is the `progress` control (`bar` is the title bar): `progress` (the empty track) and `progress-fill`. Both stretch. The fill stretches to the amount done, keeping its edges, so a round end stays round. A fill with `data-repeat` lays its tiles from the left and shows whole tiles only, so segments and LEDs light one at a time and stay still as it grows (Paul, 10 Dec 2026) (Paul, 10 Dec 2026; this replaced cutting off a full-length fill).
- **A pointer that slides along the bar** (Instrument's tape gauge; Paul, 10 Dec 2026): an optional `progress-marker` piece holding a hidden `<circle data-pivot>`. The window server slides it along the bar so its pivot sits at the amount done. The fill is still drawn under it. The slider's thumb will work the same way.
- **A progress bar as a needle meter** (Needle's meter): two optional pieces, `progress-meter` (the face) and `progress-needle` (the needle, holding a hidden `<circle data-pivot>`, as the wait hands do). The needle carries `data-turn="FROM TO"`: the angles in degrees for 0% and 100% (0 is straight up, turning clockwise). The window server turns the needle between them (Paul, 10 Dec 2026). The meter is drawn only when the program gives the bar a box at least as big as the meter; otherwise the plain `progress` and `progress-fill` bar is drawn, so a theme with a meter still has both (Paul, 10 Dec 2026). The meter keeps its own size and is centred in the box. *Claude's, for Paul to check: the face's name, `progress-meter`.*
- **A radio set as a turn selector** (Instrument's Quality knob): an optional `radio-selector` piece holding a hidden `<circle data-pivot>`, with `data-turn="FROM TO"`. The choices are spread evenly between those angles; the knob turns to point at the chosen one, and the window server writes each choice's name round it in the `label` style. Without it, radios are drawn as normal.

### The analogue styles

Needle, Console and Instrument are looks for the same controls, not new controls (Paul, 10 Dec 2026). Every design board shows the same Sound panel, so each part stands in for a normal control:

| Analogue part | Is really a |
|---|---|
| Needle meter, LED level ladder, tape gauge | progress bar (shows an amount) |
| Switches: rocker, stretched box | tick box |
| Flip switch with a lamp (Console) | switch (not in the Toolbox yet) |
| Turn selector | radio |
| Knob, fader, dial, balance knob | slider (not in the Toolbox yet) |

They are made now, for today's controls. The needle meter is a `progress-meter` and `progress-needle` and the turn selector a `radio-selector` (above).

### Controls for later (not in the Toolbox yet)

So they aren't forgotten. Each gets its pieces when it's built.

- **Slider**: drawn flat (Phosphor, Keycap, Pinstripe), or as a knob, fader, dial or balance knob (the analogue styles)
- **Switch**, a control of its own (Paul, 10 Dec 2026): Console's tall flip switches, with a lamp above and the name below, wait for it. Until then Console's tick boxes are sideways switches, as Keycap's
- Their moving parts (thumb, knob turn) will likely reuse `data-pivot`

**Drawn in Keycap** (Paul said yes, 10 Dec 2026; mock `docs/appearance/themes/new-controls-mock.png`, pieces `keycap-controls-all.png`). All optional, so the other five themes aren't refused; each falls back to a built-in look until it's drawn. The Toolbox has none of these yet.

| Control | Pieces |
|---|---|
| Slider | `slider` (the well), `slider-fill`, `slider-thumb` (holds a `data-pivot`: the window server slides it so the pivot sits at the value; `pressed` state), `slider-stop` (a dot under the well for each stop) |
| Stepper | `stepper` (one key, both halves; states `pressed-up`, `pressed-down`) |
| Date | the `field` frame and a `stepper`; `date-part` behind the day, month or year being changed |
| Calendar (drops open from a date) | `calendar` (the key), `calendar-back` and `calendar-next` (month arrows), `calendar-day` with `data-state="on"` behind today (other days draw nothing) |
| Open and shut | `disclosure`, `disclosure-open` |
| Colour well | `colour-well` (`hover` state); the window server fills inside its edges with the colour |
| Help | `help` (`pressed` state) |
| Busy | `busy` (holds a `data-pivot`; the window server turns it an eighth at a time) |
| List headings | `header` (the strip, stretches), `header-divider` (between columns), `header-sort` (up; `data-state="down"` for down) |
| Dropped-open list | `menu`, behind a drop-down's or combo box's list |
| Search box | `search-clear`, in the right edge once something's typed |
| Text | `match-text` (letters that match what's typed, in a combo box's or search list's rows), `dim-text` (column headings not sorted by, weekdays, the search list's count) |

## What Ink needs to learn

- **Done (10 Dec 2026):** find pieces by `data-piece`, `data-state` and `data-scale` (`ink_find_piece`), and draw one on its own (`ink_draw_piece`), its edges kept and its middle stretched. A piece without `data-edges` is fitted into the box, keeping its shape. A piece must not be turned or slanted.
- **Done (10 Dec 2026):** CSS colour names in `var(--name)`, with an optional otherwise (`var(--name, #fff)`). The caller gives the system's names and picks light or dark with `ink_open_picture_with` (`ink.h`). The theme's own come from `:root` in its `<style>`, and the light set from `@media (prefers-color-scheme: light)`. A theme that uses `--accent` when none is given is refused. Tested in `tools/svgtest/run.py`; `tools/svgpng` takes `-v --accent=RRGGBB` and `-l`.
- **Done (10 Dec 2026):** keep a piece as dots, blur and all, and stretch those (`ink_keep_piece`, `ink_draw_kept_piece`). The dots are cut into nine: the corners keep their size, the edges stretch one way and the middle both. A frame with a shadow takes about 4 ms a frame of a resize, against 180 ms drawn from its shapes. A piece that doesn't stretch and isn't at its own size, a box smaller than the edges, a tiled piece, and a canvas of another scale or text size are drawn from the shapes instead, to stay sharp. The window server keeps one for each scale and text size, and makes them again when the theme, accent or light mode changes.
- **Done (10 Dec 2026):** find the centre of a `data-hot` or `data-pivot` circle after moves and scaling (`ink_piece_point`, in points from the piece's top left), and leave those circles undrawn; and a piece's `data-turn` (`ink_piece_turn`). Refused: one on something other than a circle, outside a piece, or two of a kind in one piece.
- **Done (10 Dec 2026):** read a nested `<svg>`: its box, places counted from its top left, and `overflow="visible"`. One without `overflow="visible"` is refused, as cutting off at the box isn't done yet.
- **Done (10 Dec 2026):** draw a piece at its own size with its pivot on a point, turned about it (`ink_draw_piece_turned`): the wait hands, the progress needle, the turn selector. Turned 0, it's just moved: the sliding `progress-marker`. Without a pivot, it turns about its middle. A turned piece is drawn into dots and turned smoothly, so it's a touch softer than drawn straight.
- **Done (10 Dec 2026):** repeat a piece's middle like tiles (`data-repeat`: `across`, `down` or `both`; it needs `data-edges`). The last tile is cut off where the box ends. `ink_piece_whole_tiles` gives the width that shows whole tiles only, for `progress-fill`. A filtered group inside a tile isn't cut off at the tile.
- **Done (10 Dec 2026):** `text-transform="uppercase"` on text, set anywhere CSS allows and passed down (`none` turns it off). Accented Latin, Greek and Cyrillic letters too; ß becomes SS. Other values are refused. `ink_text_upper` does the same to real words, for the window server to use on labels when a sample asks for capitals.
- **Done (10 Dec 2026):** hand over a text sample's style (`ink_find_text_sample`, by name and `data-state`): the GS/OS font its `font-family` picks, size and letter-spacing in points, colour with its opacity, and capitals. Found while planning the Toolbox step: it needs these to put real words on controls.
- **Not done yet:** a text sample's filters (the `title` piece's glow or shadow, which the window server is meant to copy). `ink_find_text_sample` doesn't give them.

## The Toolbox draws controls from a theme: the plan

Paul's choices, 10 Dec 2026. Not built yet.

1. **The button first, the whole way through**, then the other controls one at a time. The settings (`controls theme`, Light/Dark), the Makefile copying `disk/themes/` to `System/Themes/Controls`, the Toolbox reading the chosen theme with the person's colour, a "theme changed" message from the window server to every app on Save, and Appearance's drop-downs.
   **Built and tested in QEMU (10 Dec 2026):** buttons from Keycap with the person's colour, Appearance's Colour, Controls and Mode drop-downs, and redrawing at once on Save (`WS_LOOK_CHANGED`). A button lightens under the pointer (`hover`) and more when held (`pressed`); the window server now tells a window where the pointer is (`WS_POINTER`). Keycap's keys were made lighter than the Toolbox's window grey (`#2C2C38`), which they had matched.
2. Then tick boxes, radios, drop-downs, fields, tabs, lists and the progress bar, each checked in QEMU.
3. The combo and search boxes once the Toolbox has those controls (`toolbox-spec.md`, "To do later").

Today's hand-drawn controls stay as the built-in style, used when a theme is missing a needed piece or can't be read (see "A broken theme").

## Still to decide

- The slider, when the Toolbox gets one (see "Controls for later").
- Pointers: how fast the wait hands turn and the ring steps (left to the window server for now).
