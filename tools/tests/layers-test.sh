#!/bin/sh
# Tinker Layers test.
#   tools/tests/layers-test.sh        the normal test
#   tools/tests/layers-test.sh leak   with a leak put in on purpose (it must stop: out of memory)
# Builds, puts Layers in Users/paul, and starts GS/OS. Then in GS/Term:
#   tinker Layers
#   open Layers
# The small Churn window counts the layers made, up to 300000.
NAME=Layers
PROGRAM=tinker/tests/run/layers.tnkr
SRC=tinker/runtime/toolbox.c
OLD='    tb_dispose_layer(y->l);
    free(y);'
NEW='    (void)y; /* LEAK ON PURPOSE */'
. "$(dirname "$0")/tinker-test.sh"
