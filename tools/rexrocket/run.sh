#!/bin/sh
# Build the Rex Rocket harness and level checker, run the tests, then check
# the game's own levels. From the top of the source tree, after make (the
# harness draws with build/fonts/Ada.64.ttf):
#     tools/rexrocket/run.sh            the tests, then the reworked levels
#     tools/rexrocket/run.sh 1 2        the tests, then levels 1 and 2
# Levels 2 to 4 are still draft 1's: they join the list at build step 7.
set -e
S=$(pwd)
T=$S/tools/rexrocket
O=${OUT:-$S/build/rexrocket-tools}
mkdir -p "$O"
I="-I$S/userland/include -I$S/userland/apps -I$S/common/include"
INK="$S/userland/ink/ink.c $S/userland/ink/svg.c $S/userland/ink/files.c $S/userland/ink/font.c $S/userland/ink/fontcheck.c $S/userland/lib/midi.c"
cc -g -O1 -fsanitize=address,undefined -fno-sanitize=shift -fno-sanitize-recover=all -w $I "$T/harness.c" $INK -lm -o "$O/harness"
cc -O2 -g -w $I "$T/levelcheck.c" $INK -lm -o "$O/levelcheck"
fail=0
for t in "$T"/tests/*.txt; do
    "$O/harness" "$T/tests/levels" "$t" "$O" || fail=1
done
# The test levels: 2 has a dead end on purpose and must fail.
"$O/levelcheck" "$T/tests/levels" 1 3 >/dev/null || { echo "test levels 1 and 3 should pass"; fail=1; }
if "$O/levelcheck" "$T/tests/levels" 2 >/dev/null; then echo "test level 2 should fail"; fail=1; fi
[ $fail = 0 ] && echo "tests: ok" || echo "tests: FAILED"
"$O/levelcheck" "$S/disk/rexrocket" ${*:-1} || fail=1
exit $fail
