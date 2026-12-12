#!/bin/sh
# Tinker handing state over: v = f(v) hands v's value to f instead of
# sharing it, and p.items = [...p.items, x] grows the list where it is.
#   tools/tests/handing-test.sh        the normal test
#   tools/tests/handing-test.sh leak   with a leak put in on purpose (each value handed
#                                      over keeps one reference too many, so it's never
#                                      freed: the leak loop must stop, out of memory)
# Builds, puts the "handing" project in Documents/Tinker/Projects and
# starts GS/OS. Then in GS/Term:
#   tinker Documents/Tinker/Projects/handing
#   tinker deploy Documents/Tinker/Projects/handing
#   Handing         prints exactly tinker/tests/run/handing.expected: a
#                   million items added through a function in about a
#                   second, then 3,000,000 strings made and given up
SRC=tinker/gen.c
OLD='            a64_str(a, A64_XZR, A64_X17, 0);'
NEW='            retain(g, A64_X0);      /* LEAK ON PURPOSE */
            a64_str(a, A64_XZR, A64_X17, 0);'
PROJECTS='tinker/tests/run/handing.tnkr|handing|Handing'
. "$(dirname "$0")/tinker-test.sh"
