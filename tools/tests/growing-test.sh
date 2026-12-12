#!/bin/sh
# Tinker's fast list growth: names = [...names, x] without copying.
#   tools/tests/growing-test.sh        the normal test
#   tools/tests/growing-test.sh leak   with a leak put in on purpose (the variable lets go of its list
#                                      but the list keeps its count: the leak loop must stop, out of memory)
# Builds, puts the "growing" project in Documents/Tinker/Projects and
# starts GS/OS. Then in GS/Term:
#   tinker Documents/Tinker/Projects/growing
#   tinker deploy Documents/Tinker/Projects/growing
#   Growing         prints exactly tinker/tests/run/growing.expected: a
#                   million items added one at a time in about a second,
#                   then 3,000,000 strings made and given up
SRC=tinker/runtime/lists.c
OLD='        l->count = 1;
        *place = NULL;'
NEW='        *place = NULL; /* LEAK ON PURPOSE */'
PROJECTS='tinker/tests/run/growing.tnkr|growing|Growing'
. "$(dirname "$0")/tinker-test.sh"
