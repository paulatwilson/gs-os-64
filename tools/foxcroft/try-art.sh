#!/bin/sh
# try-art.sh: check Little Foxcroft's pictures with GS/OS's own Ink, on the Mac.
#
#     tools/foxcroft/try-art.sh          from the top of the source tree
#
# 1. Times Ink reading and drawing every picture in disk/foxcroft/pictures
#    (a room at 1536 by 768 dots; a figure at 192 by 288). Any picture Ink
#    refuses is named, with the reason.
# 2. Draws the six rooms, the door, a fish and a few of Evelyn's frames as
#    PNGs into /tmp/foxcroft-try, and opens that folder to look at.
# To put the art in again after changing a drawing script:
#     python3 tools/foxcroft/install.py
set -e
cd "$(dirname "$0")/../.."
OUT=/tmp/foxcroft-try
P=disk/foxcroft/pictures
# GS/OS's own headers throughout (its gs.h declares strlcpy and the like its
# own way, so the Mac's string.h can't be mixed in); the Mac's library links.
I="-Iuserland/include -Icommon/include -Wno-incompatible-library-redeclaration"
INK="userland/ink/ink.c userland/ink/svg.c userland/ink/font.c userland/ink/fontcheck.c userland/ink/look.c"
mkdir -p $OUT
cc -O2 $I tools/foxcroft/inktime.c $INK -lz -lm -o $OUT/inktime
cc -O2 $I tools/svgpng.c $INK -lz -lm -o $OUT/svgpng

echo "== Rooms and pieces (4 dots a unit) =="
$OUT/inktime 4 $P/room*.svg $P/fish-*.svg | grep -v 'fish-\|door-[1-3]' || true
echo
echo "== Figures (1.5 dots a unit): slowest five, and the total =="
$OUT/inktime 1.5 $P/evelyn-*-[0-9].svg $P/hound-*.svg > $OUT/figures.txt || true
grep -v ' all ' $OUT/figures.txt | sort -k3 -n -r | head -5
tail -1 $OUT/figures.txt
grep -v '^ *[0-9]' $OUT/figures.txt | grep -v 'read ms' || true

for n in 1 2 3 4 5 6; do
    $OUT/svgpng -w 1536 -h 768 $P/room$n.svg $OUT/room$n.png
done
for f in room1-door-0 room1-door-3 room6-door-0 room6-door-3 fish-3 fish-8 hound-right-3 \
         evelyn-front-0 evelyn-front-right-3 evelyn-right-3 evelyn-back-right-3 evelyn-back-3 evelyn-left-3; do
    $OUT/svgpng -w 384 -h 384 -b 808890 $P/$f.svg $OUT/$f.png
done
echo
echo "Pictures are in $OUT"
[ "$(uname)" = Darwin ] && open $OUT || true
