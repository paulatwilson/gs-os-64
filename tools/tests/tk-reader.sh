#!/bin/sh
# tk's reader against the C reader, on the Mac (docs/tinker-spec.md,
# "Tinker in Tinker"):
#   tools/tests/tk-reader.sh            every Tinker file in the repo
#   tools/tests/tk-reader.sh fuzz [N]   and N damaged copies of them (3000 if
#                                       not given), made anew each time, for
#                                       the messages and finding its feet
#
# 1. Builds tk with tkbuild, as make does, so the checker has passed it.
# 2. Runs tk's reader on the Mac: tkjs -values turns its Tinker files into
#    JavaScript, which the Mac's own jsc runs (tools/tests/tk-reader.js).
# 3. Reads every Tinker file in the repo with both, as a program (.tnkr) or
#    a library (.tnkl): tk check compares its messages and tree with
#    tkparse -tree's, byte for byte, and prints ok or FAIL for each.
#
# The files and what tkparse said are left in build/tk-reader, with the
# list tk check reads (list.txt), so tools/tests/tk-test.sh can put them
# on the disk to check tk built for GS/OS the same way.
#
# JavaScript's numbers aren't Tinker's: a whole number past 2^53 is kept
# only roughly there, so a file with one written out may FAIL here and
# not in GS/OS. Those are counted apart, and don't fail the test.
set -e
cd "$(dirname "$0")/../.."
OUT=build/tk-reader
JSC=/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers/jsc
rm -rf "$OUT"
mkdir -p "$OUT/files"

cc -O1 -Icommon/include -Itinker tinker/tests/tkparse.c tinker/lex.c tinker/parse.c tinker/tree.c -o "$OUT/tkparse"
cc -O1 -Icommon/include -Itinker tools/promo/tkjs.c tinker/lex.c tinker/parse.c tinker/tree.c -o "$OUT/tkjs"
make build/tools/tkbuild build/tinker-libs/libtinker >/dev/null

# 1. Built as make builds it.
build/tools/tkbuild -same -builtin "$PWD/tinker/lib/Tinker.tnkl" -lib "$PWD/tinker/lib" -libs build/tinker-libs \
    -o "$OUT/tk" -project "$PWD/userland/commands/tk"

# 2. As JavaScript.
SRC=userland/commands/tk/source
: > "$OUT/tk.js"
for f in $(cd "$SRC" && find . -name '*.tnkl' | sed 's#^\./##; s#\.tnkl$##' | sort); do
    "$OUT/tkjs" -lib -values "$f" "$SRC/$f.tnkl" >> "$OUT/tk.js"
done
"$OUT/tkjs" -values main "$SRC/main.tnkr" >> "$OUT/tk.js"
echo 'tkReaderStart();' > "$OUT/start.js"

# 3. Every Tinker file (or damaged copies), and what the C reader says about each.
expect() {      # FILE: its line for the list
    kind=program; lib=
    case "$1" in *.tnkl) kind=library; lib=-lib;; esac
    "$OUT/tkparse" $lib -tree "$1" > "$1.expected" || true
    echo "$1|$1.expected|$kind"
}
n=0
find tinker userland tools -name '*.tnkr' -o -name '*.tnkl' | sort | while read -r f; do
    n=$((n + 1))
    mkdir -p "$OUT/files/$n"
    cp "$f" "$OUT/files/$n/"
    expect "$OUT/files/$n/$(basename "$f")"
done > "$OUT/list.txt"
if [ "$1" = "fuzz" ]; then
    mkdir -p "$OUT/damaged"
    sed 's/|.*//' "$OUT/list.txt" | xargs python3 tools/tests/tk-damage.py "$(date +%s)" "$OUT/damaged" "${2:-3000}"
    while read -r f; do expect "$f"; done < "$OUT/damaged/names.txt" > "$OUT/damaged.txt"
    cat "$OUT/damaged.txt" >> "$OUT/list.txt"
elif [ -n "$1" ]; then
    echo "say nothing for every file in the repo, or fuzz [N]"; exit 1
fi
echo "$(wc -l < "$OUT/list.txt" | tr -d ' ') files"

"$JSC" tools/tests/tk-reader.js tools/promo/tk.js "$OUT/tk.js" "$OUT/start.js" -- check "$OUT/list.txt" \
    > "$OUT/answer.txt" || true
rough=0; wrong=0
grep '^FAIL: ' "$OUT/answer.txt" > "$OUT/fails.txt" || true
while read -r line; do
    f=$(echo "$line" | sed 's/^FAIL: \([^,]*\),.*/\1/')
    if grep -qE '[0-9]{16,}|0x[0-9A-Fa-f]{14,}' "$f" 2>/dev/null; then
        rough=$((rough + 1))
    else
        echo "$line"
        wrong=$((wrong + 1))
    fi
done < "$OUT/fails.txt"
echo "$(grep -c '^ok: ' "$OUT/answer.txt") files matched; $rough differ only in a whole number past 2^53 (JavaScript's); $wrong differ"
[ "$wrong" -eq 0 ]
