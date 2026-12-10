#!/bin/sh
# Tinker Sprites test.
#   tools/tests/sprites-test.sh        the normal test
#   tools/tests/sprites-test.sh leak   with a leak put in on purpose (it must stop: out of memory)
# Builds, puts Sprites in Users/paul, and starts GS/OS. Then in GS/Term:
#   tinker Sprites
#   open Sprites
# The small Churn window counts the sprites made, up to 300000.
NAME=Sprites
PROGRAM=tinker/tests/run/sprites.tnkr
SRC=tinker/runtime/foundry.c
OLD='    free(s->dots);
    free(s);'
NEW='    (void)s; /* LEAK ON PURPOSE */'
. "$(dirname "$0")/tinker-test.sh"
