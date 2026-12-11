#!/bin/sh
# The promo film upright, for YouTube Shorts: tools/promo/shorts.sh
#
# Makes the preview page as preview.sh does, then a copy of it,
# build/promo/shorts.html, that starts set to Shorts: 1080 by 1920, the
# middle of the film, just cropped (the film drawn 1920 high and its
# sides cut off). Press Make video: Chrome asks where to save the MP4,
# with the song, 60 frames a second, about 2:39 long (Shorts can be up
# to 3 minutes).
set -e
cd "$(dirname "$0")/../.."
OPEN=no sh tools/promo/preview.sh
sed 's/"startSize": "1080p"/"startSize": "Shorts"/' build/promo/preview.html > build/promo/shorts.html
grep -q '"startSize": "Shorts"' build/promo/shorts.html
open build/promo/shorts.html 2>/dev/null || echo "Open build/promo/shorts.html in Chrome."
