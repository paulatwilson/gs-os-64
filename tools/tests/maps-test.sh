#!/bin/sh
# Tinker's maps: Map<K, V>, keys strings or ints, in the order added.
#   tools/tests/maps-test.sh        the normal test
#   tools/tests/maps-test.sh leak   with a leak put in on purpose (a map that's freed doesn't
#                                   give up its values): the leak loop must stop with
#                                   "out of memory"
# Builds, puts two projects in Documents/Tinker/Projects ("maps" and
# "wrong maps") and starts GS/OS. Then in GS/Term:
#   tinker Documents/Tinker/Projects/maps
#   tinker deploy Documents/Tinker/Projects/maps
#   Maps            prints exactly tinker/tests/run/maps.expected
#   tinker "Documents/Tinker/Projects/wrong maps"
#                   the 24 messages in tinker/tests/check/maps.out (named
#                   main, not maps)
SRC=tinker/runtime/maps.c
OLD='        tk_rt_release_as(m->entries[e].value, value_shape(m));
    }
    free(m->entries);'
NEW='    }
    free(m->entries); /* LEAK ON PURPOSE */'
PROJECTS='tinker/tests/run/maps.tnkr|maps|Maps
tinker/tests/check/maps.tnkr|wrong maps|Wrong Maps'
. "$(dirname "$0")/tinker-test.sh"
