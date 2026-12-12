#!/bin/sh
# tk's code maker, on the Mac (docs/tinker-spec.md, "Tinker in Tinker"):
# what it makes must match what gen.c and a64.c make, byte for byte.
#   tools/tests/tk-maker.sh
# 1. Builds tk with tkbuild, and as JavaScript (tools/tests/tk-js.sh).
# 2. The instruction writer: a64_list (tinker/tests/a64_list.c) writes every
#    kind of instruction with a64.c, and `tk a64` writes the same with
#    maker/a64 and compares them; each mistake must be caught too.
# 3. The code maker: for every program in the repo (the checker's and the
#    run tests, and every .tnkr), tkbuild -made prints the code gen.c
#    makes, and `tk check` compares what tk -made prints with it: ok, or
#    FAIL and the first line that differs. Each is made twice: as it is,
#    and with -debug, for Tinker Workshop's Debug.
# Prints what tk check says, and exits 1 if anything failed.
set -e
cd "$(dirname "$0")/../.."
OUT=build/tk-maker
JSC=/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers/jsc
rm -rf "$OUT/made"
mkdir -p "$OUT/made"
tools/tests/tk-js.sh "$OUT"

# 2.
cc -O1 -Icommon/include -Itinker tinker/tests/a64_list.c tinker/a64.c -o "$OUT/a64_list"
(cd "$OUT" && ./a64_list >/dev/null)
# jsc says "Could not open file" for the arguments after --: not a mistake.
"$JSC" tools/tests/tk-reader.js tools/promo/tk.js "$OUT/tk.js" "$OUT/start.js" -- a64 "$OUT/a64_list.bin" \
    2>&1 | grep -v "Could not open file" > "$OUT/a64.txt" || true
cat "$OUT/a64.txt"
status=0
if grep -q "^FAIL" "$OUT/a64.txt" || ! grep -q "^ok" "$OUT/a64.txt"; then
    status=1
fi

# 3. Each program, what tkbuild -made says about it, and the folders its
# imports may be in.
BUILTIN="$PWD/tinker/lib/Tinker.tnkl"
LIBS="$PWD/tinker/tests/check/libs|$PWD/tinker/lib"
n=0
find "$PWD/tinker" "$PWD/userland" "$PWD/tools" -name '*.tnkr' | sort | while read -r f; do
    n=$((n + 1))
    libs="$LIBS"
    case "$f" in (*/source/*) libs="${f%%/source/*}/source|$LIBS";; esac
    flags=$(echo "|$libs" | sed 's/|/ -lib /g')
    build/tools/tkbuild -made -builtin "$BUILTIN" $flags "$f" > "$OUT/made/$n" || true
    build/tools/tkbuild -debug -made -builtin "$BUILTIN" $flags "$f" > "$OUT/made/$n-debug" || true
    echo "$f|$PWD/$OUT/made/$n|made|$BUILTIN|$libs"
    echo "$f|$PWD/$OUT/made/$n-debug|debug|$BUILTIN|$libs"
done > "$OUT/list.txt"
echo "$(wc -l < "$OUT/list.txt" | tr -d ' ') programs made, with and without -debug"
"$JSC" tools/tests/tk-reader.js tools/promo/tk.js "$OUT/tk.js" "$OUT/start.js" -- check "$OUT/list.txt" \
    2>&1 | grep -v "Could not open file" > "$OUT/check.txt" || true
grep -v "^ok" "$OUT/check.txt" || true
grep -q "^FAIL\|Exception" "$OUT/check.txt" && status=1
tail -1 "$OUT/check.txt" | grep -q "^0 of" || status=1
exit $status
