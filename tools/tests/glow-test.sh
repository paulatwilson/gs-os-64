#!/bin/sh
# Tinker Glow test.
#   tools/tests/glow-test.sh        the normal test
#   tools/tests/glow-test.sh leak   with a leak put in on purpose (it must stop: out of memory)
# Builds, puts Glow in Users/paul, and starts GS/OS. Then in GS/Term:
#   tinker Glow
#   open Glow
# The small Blurs window counts the blurs, up to 300000.
NAME=Glow
PROGRAM=tinker/tests/run/glow.tnkr
SRC=tinker/runtime/ink.c
OLD='    free(block);
    drawn(canvas);'
NEW='    drawn(canvas); /* LEAK ON PURPOSE */'
. "$(dirname "$0")/tinker-test.sh"
