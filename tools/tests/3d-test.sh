#!/bin/sh
# Tinker Scene3d test.
#   tools/tests/3d-test.sh        the normal test
#   tools/tests/3d-test.sh leak   with a leak put in on purpose (it must stop: out of memory)
# Builds, puts Scene3d in Users/paul, and starts GS/OS. Then in GS/Term:
#   tinker Scene3d
#   open Scene3d
# The bar at the top counts the meshes made, up to 300000.
NAME=Scene3d
PROGRAM=tinker/tests/run/scene3d.tnkr
SRC=tinker/runtime/foundry.c
OLD='        foundry_drop_mesh(&m->m);'
NEW='        (void)0; /* LEAK ON PURPOSE */'
. "$(dirname "$0")/tinker-test.sh"
