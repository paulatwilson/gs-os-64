# Keys title bar and pointers: ready to build

Paused by Paul, 10 Dec 2026, to get on with other things. Soft is built, tested and the default (desktop-spec.md, "Title bars from a theme", "Pointers from a theme", "The wait pointer"). Keys is Paul's other favourite title bar (designs board G and H, `appearance-designs.html`), to sit beside Soft in Appearance.

## What's drawn

- `disk/themes/keys-title-bar.svg`: the bar in the window's own grey with a fine line under it; close, full and tuck as 20 by 14 keys with a 2-point hard edge underneath, the symbol in colour (red, blue, green; grey at the back); hover lighter, pressed sinks onto its edge; tuck with the new symbol (a box with a filled bar along its bottom); the person's colour glowing under the window, as Soft.
- `disk/themes/keys-pointers.svg`: pale grey with a darker grey edge underneath, no black; the wait watch is a key for a face on a grey strap, with no ring: its hands carry `--wait`, stepping through the rainbow.
- Pictures, drawn by Ink: `themes/keys-window.png`, `themes/keys-pointers.png` (Soft's for comparison: `themes/soft-window.png`, `themes/soft-pointers.png`).
- Paul has seen these pictures; he hasn't yet said yes to them.

## Still to do

1. **Box sizes from the theme.** The window server puts the boxes in fixed 14 by 14 slots (`BOX`, `BOX_IN`, `BOX_GAP`, `BOX_TOP` in `windowserver.c`). Keys's keys are 20 by 16. Take the size from the theme's `close` piece (scaled by the text size), centre the boxes down the bar, and use the same sizes in `draw_frame`, `themed_title`'s room and `window_at` (clicks, the slid-down full-screen bar too). Without a theme, keep the built-in sizes.
2. **Add to the disk:** two lines in the Makefile, as Soft's: `System/Themes/Title Bars/Keys` and `System/Themes/Pointers/Keys`. Appearance lists them on its own; choosing Keys in Title Bars moves the pointers to Keys.
3. **Test in QEMU:** both themes, keys pressed and hovered, a back window, the wait watch (Controls Lab's "Busy 5 s"), switching back to Soft.

## Other open items from the same work

- The title's glow or shadow: Ink doesn't hand over a text sample's filters yet (`ink_find_text_sample`). Soft and Keys don't need it.
- Retro and Bare as theme files (None draws today's built-in Retro look).
- The other five controls themes (Phosphor, Pinstripe, Needle, Console, Instrument) redrawn at the Toolbox's sizes, with Keycap's 20-point buttons in mind.
- `--accent-light` shades not picked yet.
- `svgpng` crashes (segfault) on a picture with text when run from outside the source folder: it can't find `build/fonts`. It should say so and stop.
- When the wait watch shows (2 seconds unanswered) was Claude's choice; Paul to confirm.
