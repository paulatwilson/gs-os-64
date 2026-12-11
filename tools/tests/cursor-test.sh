#!/bin/sh
# The text cursor: one for all of GS/OS (toolbox-spec, "The text cursor";
# tinker-spec, step 17).
#   tools/tests/cursor-test.sh        the normal test
#   tools/tests/cursor-test.sh leak   with a leak put in on purpose (the leak loop must stop: out of memory)
# Builds, puts Cursors in Users/paul, and starts GS/OS. Then in GS/Term:
#   tinker Cursors
#   open Cursors     two windows; drag "Cursors: controls" beside "Cursors"
#     Cursors           five lines of words, each ending in a checkerboard
#                       cursor, in its own font, size and colour
#     Cursors: controls a field and a text area: click in either, and its
#                       cursor blinks too
#     All six cursors blink together, on and off about twice a second.
#     Click in Cursors and type: the words grow, and the five cursors
#     stay lit while you type, then blink again.
#     Leak loop button: counts to "300000 of 300000"
#   With leak: the leak loop stops Cursors with "no memory".
# Then the programs that moved over (11 Dec 2026), each beside Cursors:
#   GS/Term          its cursor blinks with the others, and stays lit
#                    while a command prints
#   Beagle           click the address twice, press End: the checkerboard
#                    after the address, blinking with the others
#   Little Foxcroft  start a game, type: the gold cursor stays lit while
#                    you type, then blinks with the others
#   Oceanus          the title's log: a checkerboard after the last line,
#                    blinking with the others
#   System Settings  Appearance, Cursor: pick Fast, Save: every cursor
#                    blinks faster at once; Steady: none blink; Normal back
#   The login screen (log out): the password cursor blinks the same way
#   The lock screen (leave it 5 minutes for the saver, then press a key):
#                    the checkerboard in the password box, not a thin line
# Close the windows before quitting QEMU.
NAME=Cursors
PROGRAM=tinker/tests/run/cursors.tnkr
SRC=tinker/runtime/toolbox.c
OLD='    return tb_cursor_width(tk_font_named(font), (float)size);'
NEW='    char big[4096]; memset(big, 1, sizeof(big)); (void)tk_rt_text(big, sizeof(big)); /* LEAK ON PURPOSE */
    return tb_cursor_width(tk_font_named(font), (float)size);'
. "$(dirname "$0")/tinker-test.sh"
