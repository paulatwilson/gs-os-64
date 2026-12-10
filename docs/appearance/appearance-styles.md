# Appearance styles

9 Dec 2026 · Paul Wilson

Paul's choices. The pictures are in `appearance-designs.html` in this folder. The live canvas: https://claude.ai/artifact/EcLP5oKK2oXNLmtMPYf8EU (boards A to H). Each person picks their style in System Settings > Appearance. Not built yet.


## Title bars

Four styles, picked apart from the controls.

- **Retro:** the window as it is now: rainbow pinstripes, the title in a gap, and the red, blue and green boxes
- **Soft:** a plain bar with no stripes; the same three boxes with rounder corners, a coloured ring and a pale tint inside
- **Keys:** little grey keycaps with a hard edge underneath; the symbol carries the colour
- **Bare:** no box round them; the symbol is the button
- Every style keeps the same symbols: close is an empty box (never an X), full screen a filled box, and **tuck** a box with a filled bar along its bottom. Retro draws tuck as zoom used to be drawn, an outlined flat strip sharing the bottom edge, to keep the classic box-in-box look. Close on the left, full screen and tuck on the right
- **Tuck** (Paul, 10 Dec 2026) is the old zoom box: it tucks the window away into the switcher at the bottom of the screen. Window menu: Tuck Away. Never called minimise

## Controls

Six styles, for buttons, tick boxes, radio buttons, fields, sliders, bars and switches.

- **Phosphor:** hairlines, mono type, one glowing accent; a block cursor in fields, segmented bars
- **Keycap:** controls as low keys with a hard bottom edge; inset wells for fields and bars; a lamp on the chosen option
- **Pinstripe:** the retro set, shown with the Retro title bar: cream outlines, an offset edge on buttons, a ringed default button, pinstriped bars. Ticks are filled squares, not X's
- **Needle** (analogue): ring and tint like the title boxes; a needle meter, a knob, switches as stretched boxes
- **Console** (analogue): from Keycap; a fader, a balance knob, flip switches with lamps, an LED level ladder
- **Instrument** (analogue): an arc dial, a turn selector, rocker switches, a tape gauge with a pointer
- Each style uses one accent: the rainbow colour the person picks in Appearance (`var(--accent)`). Phosphor in blue glows blue (Paul, 10 Dec 2026)
- The pairings in the pictures (Phosphor with Bare, Keycap and Console with Keys, Needle and Instrument with Soft, Pinstripe with Retro) are only examples
- Suggestion, not decided: the Toolbox draws every control through one theme table; build two styles first and add the rest once the table has proved itself
- The analogue parts are looks for today's controls (a meter is a progress bar, a switch a tick box, a turn selector a radio); knobs, faders and dials wait for the slider. Format in `docs/theme-format-spec.md`

## The default controls

Being picked control by control from the six styles (Paul, 10 Dec 2026). The six are drawn as theme files in `disk/themes/`, side by side in `themes/all-controls.png`.

- **Buttons:** Keycap
- **Tick boxes:** Keycap (the sideways switch)
- **Radios:** Keycap (one strip of keys), its lamp a small embedded LED: a dark bezel and a lit lens, no shine. The chosen tab uses the same LED
- **Fields:** Keycap (a sunken well)
- **Drop-downs:** Keycap (a raised key), with a solid triangle in the accent (the classic GS/OS drop-down mark) instead of the chevron
- **Combo box:** Keycap's sunken well with the accent triangle (Paul, 10 Dec 2026: wanted soon; the Toolbox has to build it first)
- **Tabs:** Keycap (a raised key in a well, with the LED)
- **Progress bar:** Keycap (a rounded bar in a sunken well)
- **List:** Keycap (a sunken well; the chosen row a raised key colour)
- **Search box:** Keycap's sunken well with a magnifying glass in its left edge, on top of a list that filters as you type (Paul, 10 Dec 2026; the Toolbox has to build it first)
- **Scroll pill:** Keycap's quiet grey (it still glows in the person's colour while the system key is held, as now)
- **Words:** Keycap's: Ada.64, normal capitals, everywhere (no spaced capitals on buttons)

- **Buttons and drop-downs are flat** (Paul, 10 Dec 2026): no edge or shadow under the key, and a pressed key brightens, as modern macOS does. The first small draft had a dark edge under each key, which looked like a stray shadow and pushed the words low.

- **No lamps at the Toolbox's size** (Paul, 10 Dec 2026): the chosen radio and the chosen tab are just the brighter key. A lamp and a word don't fit one slot at this size.

- **The rest of macOS's controls** (Paul said yes to all of it, 10 Dec 2026): a slider (the progress well with a pale key for a thumb), a stepper (one key split in two), a date with a calendar, open-and-shut triangles, a colour well, a round help key, a busy ring of dots with an accent tail, and list headings (a key strip, the accent triangle on the sorted column). The combo box and search list light the matching letters in the accent. Pieces in `keycap-controls.svg`; format in `theme-format-spec.md`, "Controls for later"

So the default controls are Keycap, with the LED lamps, the solid accent triangle, and the combo and search boxes added: `disk/themes/keycap-controls.svg`.

## Pointers

A set for each title bar style: arrow, I-beam, hand and wait.

- **Retro:** black with a white edge, sharp corners, as now
- **Soft:** pale and rounded, with a blue edge
- **Keys:** pale grey with a darker grey edge underneath; no black
- **Bare:** slim and light: a small arrow, a thin I-beam
- **Wait, our own stopwatch:** a square wristwatch whose face is one of the title bar boxes, with a strap above and below and two hands. While waiting the hands turn and the ring steps through the six rainbow colours. Bare's has no strap
- **The full set** (Paul said yes, 10 Dec 2026): 17 more, to match macOS's list: copy, alias, not here, vanish, open and closed hand, crosshair, two for screenshots, six resize arrows against a bar, two corner arrows. Badges are little title bar boxes (Keys: a key with a green, blue or red symbol). Drawn in Soft and Keys; Retro and Bare still to draw. The window server uses copy, not here and the corner arrow (on the grip); the rest wait for something to ask for them
- Picked on its own; changing title bar style moves to the matching set. Format in `docs/theme-format-spec.md`
