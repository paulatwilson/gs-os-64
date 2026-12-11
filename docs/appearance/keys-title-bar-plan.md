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

## Tested by Paul, 11 Dec 2026

Combo and search boxes, the pointers and the full-screen box's `restore` piece all built, run and passed. Fixed on the way: the I-beam over the combo's mark, the clear button and an open list (text areas now leave those out); a narrowed list picking the wrong rows (the Toolbox's own clicks, keys and drawing now count shown rows: `tbc_row_picked`, `tbc_row_pick`, `tbc_rows_picked`, `tbc_row_choose`); Controls Lab's Find list now picks several. Paul: the default theme is done.

## Done since (10 Dec 2026, evening, while Paul slept): to test first

Not built or run: there's no clang here, so each file was only checked with a host `gcc -fsyntax-only`. Build and run, then:

1. **Controls Lab** (now 80 wide). Right-hand side: the **Theme** combo box and the **Find** search list.
   - Combo: type "p": its list opens with Phosphor and Pinstripe, the "P" lit. Down, Return: the field says Phosphor, the bottom line says "Combo box: picked Phosphor (name 2)". Click the ▾ mark: every name. Esc shuts it. Type something not in the list: no list, and it stays typed.
   - Search: type "ke": Keycap, Keys, Hockey Sticks, Keyboard, Monkey, Turnkey, with "ke" lit. Down and Return from the box work the list; the bottom line names the right theme (row numbers count every row). Click the clear button or press Esc: all 14 back, the chosen row kept.
   - Both in text (Ctrl-T): ▾ at the combo's end, / at the search box's start, x to clear.
2. **Pointers:** over a window's bottom-right grip, Soft's corner arrow; dragging it keeps it. Drag a file in Scout over somewhere that copies, and somewhere that says no: Soft's copy and not-here pointers, not the badge.

Where it is: `userland/toolbox/controls.c` ("Combo boxes and search boxes"), `window.c` (keys, clicks), `event.c` (row numbers), `graphics_draw.c` and `text_draw.c` (looks), `toolbox.h` (the calls), `windowserver.c` (`SHAPE_RESIZE`, the signs). The patches are kept in `build/cs-work/combo-search.patch` and `build/ptr-work/pointers.patch`.

Not done yet: the combo box's dropped list still uses the built-in menu look, not Keycap's `menu` piece; Tinker hasn't got `newCombo` or `newSearch`; drag and drop and free places on a narrowed list; the Keys pointers on the disk (step 2 above).
