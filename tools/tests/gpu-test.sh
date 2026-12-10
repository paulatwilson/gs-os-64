#!/bin/sh
# Tinker Gpu test.
#   tools/tests/gpu-test.sh        the normal test
#   tools/tests/gpu-test.sh leak   with a leak put in on purpose (it must stop: out of memory)
# Builds, puts Gpu in Users/paul, and starts GS/OS. Then in GS/Term:
#   tinker Gpu
#   open Gpu
# The bottom line counts the painters made, up to 300000. Turn on Draw with the GPU first.
NAME=Gpu
PROGRAM=tinker/tests/run/gpu.tnkr
SRC=tinker/runtime/toolbox.c
OLD='    if (h->f)
        tk_rt_release(h->f);
    h->f = f;'
NEW='    h->f = f; /* LEAK ON PURPOSE */'
. "$(dirname "$0")/tinker-test.sh"
