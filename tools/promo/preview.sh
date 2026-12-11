#!/bin/sh
# The promo film in a web browser on the Mac, to watch and record for
# YouTube without GS/OS: tools/promo/preview.sh
#
# It translates Little Code Person's Tinker files into JavaScript with
# Tinker's own parser (tkjs), plays his song on the Mac as Music Shop
# does (song), and makes build/promo/preview.html, which it opens. The
# page plays the film with the song; drag the bar to move through it,
# Space plays and pauses; pick the full promo or the game's intro, and
# 1080p or 4K; Make video draws it a frame at a time (none dropped, so
# 4K is whole) and saves an MP4 with the song, ready for YouTube: Chrome
# asks where, other browsers put it in Downloads. 60 frames a second.
# mp4-muxer (tools/promo/vendor, MIT) puts the pictures and sound in one
# file.
#
# The film is the same code GS/OS runs (source/film/film and the rest):
# change it there, run this again, and the page shows the change.
set -e
cd "$(dirname "$0")/../.."
PROJECT=tinker/games/code-person
OUT=build/promo
mkdir -p "$OUT"

# What it needs from make: GS/OS's fonts, and VoxBox's word list.
make fonts build/voxbox/Words >/dev/null

# The translator and the song player, built for this computer.
cc -O1 -Icommon/include -Itinker tools/promo/tkjs.c tinker/lex.c tinker/parse.c tinker/tree.c -o "$OUT/tkjs"
cc -O2 -iquote userland/include -iquote common/include -include stdio.h -include stdlib.h -include string.h \
   -include math.h -DVOX_WORDS -Wno-incompatible-library-redeclaration tools/promo/song.c -lm -o "$OUT/song"

# Every Tinkle file of the project, as JavaScript.
: > "$OUT/lcp.js"
for f in $(cd "$PROJECT/source" && find . -name '*.tnkl' | sed 's#^\./##; s#\.tnkl$##' | sort); do
    "$OUT/tkjs" -lib "$f" "$PROJECT/source/$f.tnkl" >> "$OUT/lcp.js"
done

# His song, full and short, played here as GS/OS plays it.
song_text() {
    if command -v node >/dev/null 2>&1; then
        node tools/promo/song.js tools/promo/tk.js "$OUT/lcp.js" "$1"
    else
        # macOS's own JavaScript, when there's no node.
        { sed 's/^const tk = /globalThis.tk = /' tools/promo/tk.js; cat "$OUT/lcp.js"; cat <<EOF
function run() {
    const theme = tk.use("music/theme");
    const song = "$1" === "short" ? theme.shortTheme() : theme.fullTheme();
    const out = [\`tempo \${song.tempo}\`, \`beats \${song.beats}\`];
    const v = song.voice;
    out.push(\`voice \${v.voice} \${v.robot} \${v.speed} \${v.pitch} \${v.lively}\`);
    for (const p of song.parts) {
        out.push(\`part \${p.instrument}\`);
        for (const n of p.notes) out.push(\`note \${n.at} \${n.pitch} \${n.length} \${n.loudness}\`);
    }
    for (const l of song.lines) {
        out.push(\`line \${l.words}\`);
        for (const n of l.notes) out.push(\`sung \${n.at} \${n.length} \${n.pitch}\`);
    }
    return out.join("\\n");
}
EOF
        } > "$OUT/song-$1.js"
        osascript -l JavaScript "$OUT/song-$1.js"
    fi
}
for which in full short; do
    song_text $which > "$OUT/$which.song"
    "$OUT/song" "$OUT/$which.wav" build/voxbox/Words "$OUT/$which.song" "$OUT/$which.syllables"
    # The video's sound, made once here as AAC (the Mac's own encoder),
    # for Make video to put in the MP4 as it is: browsers' own AAC
    # encoders can't be counted on.
    if command -v afconvert >/dev/null 2>&1; then
        afconvert -f adts -d aac -b 256000 "$OUT/$which.wav" "$OUT/$which.aac"
    elif command -v ffmpeg >/dev/null 2>&1; then
        ffmpeg -v error -y -i "$OUT/$which.wav" -c:a aac -b:a 256k -f adts "$OUT/$which.aac"
    else
        echo "Making the video's sound needs afconvert (every Mac has it) or ffmpeg." >&2
        exit 1
    fi
done

# The page: everything in one file, so it opens straight from the disk.
python3 - "$PROJECT" "$OUT" <<'EOF'
import base64, json, os, sys
project, out = sys.argv[1], sys.argv[2]
b64 = lambda p: base64.b64encode(open(p, "rb").read()).decode()
fonts = {n: b64(f"build/fonts/{n}.ttf") for n in ["Ada.64", "Ada.64 Mono", "Woz.40"]}
files = {}
for root, dirs, names in os.walk(f"{project}/source"):
    for n in names:
        path = os.path.join(root, n)
        name = "source/" + os.path.relpath(path, f"{project}/source").rsplit(".", 1)[0]
        files[name] = open(path, encoding="utf-8").read()
syllables = {}
for which in ["full", "short"]:
    for line in open(f"{out}/{which}.syllables", encoding="utf-8"):
        words, counts = line.rstrip("\n").split("\t")
        syllables[words] = [int(c) for c in counts.split()]
page = {"startSize": "1080p", "fonts": fonts, "files": files, "syllables": syllables, "fullSong": b64(f"{out}/full.wav"), "shortSong": b64(f"{out}/short.wav"),
        "fullAac": b64(f"{out}/full.aac"), "shortAac": b64(f"{out}/short.aac")}
html = open("tools/promo/preview.html", encoding="utf-8").read()
script = lambda p: open(p, encoding="utf-8").read().replace("</script", "<\\/script")
html = (html.replace("/*TK*/", script("tools/promo/tk.js"))
            .replace("/*FILM*/", script(f"{out}/lcp.js"))
            .replace("/*PAGE*/", "window.promoPage = " + json.dumps(page).replace("</", "<\\/") + ";")
            .replace("/*MUXER*/", script("tools/promo/vendor/mp4-muxer.js"))
            .replace("/*PLAYER*/", script("tools/promo/player.js")))
open(f"{out}/preview.html", "w", encoding="utf-8").write(html)
print(f"{out}/preview.html: {len(html) // 1024 // 1024} MB")
EOF
# OPEN=no: made, not opened (tools/promo/shorts.sh opens it its own way).
if [ "${OPEN:-yes}" != no ]; then
    open "$OUT/preview.html" 2>/dev/null || echo "Open $OUT/preview.html in Safari or Chrome."
fi
