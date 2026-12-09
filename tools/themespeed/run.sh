#!/bin/sh
# Theme speed test: the title bar drawn by code, from SVG, and from SVG
# turned into dots once. From the top of the source tree, after make (it
# draws the title with build/fonts/Ada.64.ttf):
#     tools/themespeed/run.sh
# Pictures of each go in build/themespeed/shots. Nothing here ships.
set -e
S=$(pwd)
T=$S/tools/themespeed
O=${OUT:-$S/build/themespeed}
mkdir -p "$O/svg" "$O/shots"
python3 "$T/make_svgs.py" "$O/svg" >/dev/null
I="-I$S/userland/include -I$S/common/include"
INK="$S/userland/ink/ink.c $S/userland/ink/svg.c $S/userland/ink/font.c $S/userland/ink/fontcheck.c $S/userland/ink/look.c"
cc -O2 -g -w -c "$T/timer.c" -o "$O/timer.o"
cc -O2 -g -w $I "$T/harness.c" $INK "$O/timer.o" -lz -lm -o "$O/harness"
"$O/harness" "$O/svg" "$S/build/fonts/Ada.64.ttf" "$O/shots"
