#!/bin/sh
# Tinker Lamps test: lamps seen clearly, and 3D in two windows.
#   tools/tests/lamps-test.sh        the normal test
#   tools/tests/lamps-test.sh leak   with a leak put in on purpose (it must stop: out of memory)
# Builds, puts Lamps in Users/paul, and starts GS/OS. Then in GS/Term:
#   tinker Lamps
#   open Lamps
# Two windows: red, green and blue lamps going round, lighting the ground
# and a wall. Window 2 counts the meshes made, up to 300000. GPU on.
NAME=Lamps
PROGRAM=tinker/tests/run/lamps.tnkr
SRC=tinker/runtime/foundry.c
OLD='        foundry_drop_mesh(&m->m);'
NEW='        (void)0; /* LEAK ON PURPOSE */'
. "$(dirname "$0")/tinker-test.sh"
