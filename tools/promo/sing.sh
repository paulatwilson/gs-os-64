#!/bin/sh
# One of Little Code Person's songs, played on the Mac into a WAV file
# as Music Shop plays it in GS/OS, to listen to without GS/OS:
#
#     tools/promo/sing.sh music/offbyone offByOneSong
#
# LIBRARY is the song's Tinkle file in the project's source folder,
# without .tnkl; FUNCTION is the one in it that gives the Song. It makes
# build/songs/FUNCTION.wav, and plays it (afplay) unless PLAY=no.
set -e
cd "$(dirname "$0")/../.."
if [ $# -ne 2 ]; then
    echo "usage: tools/promo/sing.sh LIBRARY FUNCTION   (e.g. music/offbyone offByOneSong)" >&2
    exit 2
fi
LIB=$1
FN=$2
PROJECT=tinker/games/code-person
TOOLS=build/promo
OUT=build/songs
mkdir -p "$TOOLS" "$OUT"

# VoxBox's word list, the translator and the song player, as preview.sh makes them.
make build/voxbox/Words >/dev/null
cc -O1 -Icommon/include -Itinker tools/promo/tkjs.c tinker/lex.c tinker/parse.c tinker/tree.c tinker/check.c \
    tinker/project.c -o "$TOOLS/tkjs"
cc -O2 -iquote userland/include -iquote common/include -include stdio.h -include stdlib.h -include string.h \
   -include math.h -DVOX_WORDS -Wno-incompatible-library-redeclaration tools/promo/song.c -lm -o "$TOOLS/song"

# Every Tinkle file of the project, as JavaScript.
: > "$OUT/lcp.js"
for f in $(cd "$PROJECT/source" && find . -name '*.tnkl' | sed 's#^\./##; s#\.tnkl$##' | sort); do
    "$TOOLS/tkjs" -lib "$f" "$PROJECT/source/$f.tnkl" >> "$OUT/lcp.js"
done

# The song as song.c's text: with node, or macOS's own JavaScript.
if command -v node >/dev/null 2>&1; then
    node tools/promo/song.js tools/promo/tk.js "$OUT/lcp.js" "$LIB" "$FN" > "$OUT/$FN.song"
else
    { sed 's/^const tk = /globalThis.tk = /' tools/promo/tk.js; cat "$OUT/lcp.js"; cat <<JS
function run() {
    const lib = tk.use("$LIB");
    const song = lib["$FN"]();
    const who = typeof lib["$FN" + "Singers"] === "function" ? lib["$FN" + "Singers"]() : null;
    const out = [\`tempo \${song.tempo}\`, \`beats \${song.beats}\`];
    const v = song.voice;
    out.push(\`voice \${v.voice} \${v.robot} \${v.speed} \${v.pitch} \${v.lively}\`);
    for (const p of song.parts) {
        out.push(\`part \${p.instrument}\`);
        for (const n of p.notes) out.push(\`note \${n.at} \${n.pitch} \${n.length} \${n.loudness}\`);
    }
    song.lines.forEach((l, i) => {
        out.push(\`line \${l.words}\`);
        if (who && who[i]) out.push(\`who \${who[i]}\`);
        for (const n of l.notes) out.push(\`sung \${n.at} \${n.length} \${n.pitch}\`);
    });
    return out.join("\\n");
}
JS
    } > "$OUT/$FN-song.js"
    osascript -l JavaScript "$OUT/$FN-song.js" > "$OUT/$FN.song"
fi

"$TOOLS/song" "$OUT/$FN.wav" build/voxbox/Words "$OUT/$FN.song" "$OUT/$FN.syllables"
if [ "${PLAY:-yes}" != no ] && command -v afplay >/dev/null 2>&1; then
    afplay "$OUT/$FN.wav"
fi
