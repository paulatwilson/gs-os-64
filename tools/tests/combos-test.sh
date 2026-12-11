#!/bin/sh
# Tinker combo box and search box test.
#   tools/tests/combos-test.sh        the normal test
#   tools/tests/combos-test.sh leak   with a leak put in on purpose (it must stop: out of memory)
# Builds, puts Combos in Users/paul, and starts GS/OS. Then in GS/Term:
#   tinker Combos
#   open Combos         (and Combos alone, for text)
# It takes a few seconds before the window shows (the leak check). Then:
# pick a look from the combo box (by its mark, Down, or typing "ke"): the
# label shows its place, 0 to 3, and "Pin¦stripe" shows with ¦. Typing
# shows "Look typed". More looks gives six. Type "ryde" in Find: only Sam
# and Ann show; click Ann: "Row 3 picked", not 1. Esc brings every row back.
NAME=Combos
PROGRAM=tinker/tests/run/combos.tnkr
SRC=tinker/runtime/toolbox.c
OLD='    tb_combo_names(combo_h->c, j);
    free(j);'
NEW='    tb_combo_names(combo_h->c, j);
    (void)0; /* LEAK ON PURPOSE */'
. "$(dirname "$0")/tinker-test.sh"
