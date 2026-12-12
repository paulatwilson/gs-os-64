#!/bin/sh
# tk's code maker, on the Mac (docs/tinker-spec.md, "Tinker in Tinker"):
# what it makes must match what gen.c and a64.c make, byte for byte.
#   tools/tests/tk-maker.sh
# 1. Builds tk with tkbuild, and as JavaScript (tools/tests/tk-js.sh).
# 2. The instruction writer: a64_list (tinker/tests/a64_list.c) writes every
#    kind of instruction with a64.c, and `tk a64` writes the same with
#    maker/a64 and compares them; each mistake must be caught too.
# Prints ok or FAIL lines, and exits 1 if any failed.
set -e
cd "$(dirname "$0")/../.."
OUT=build/tk-maker
JSC=/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers/jsc
tools/tests/tk-js.sh "$OUT"

cc -O1 -Icommon/include -Itinker tinker/tests/a64_list.c tinker/a64.c -o "$OUT/a64_list"
(cd "$OUT" && ./a64_list >/dev/null)

# jsc says "Could not open file" for the arguments after --: not a mistake.
"$JSC" tools/tests/tk-reader.js tools/promo/tk.js "$OUT/tk.js" "$OUT/start.js" -- a64 "$OUT/a64_list.bin" \
    2>&1 | grep -v "Could not open file" > "$OUT/a64.txt" || true
cat "$OUT/a64.txt"
if grep -q "^FAIL" "$OUT/a64.txt" || ! grep -q "^ok" "$OUT/a64.txt"; then
    exit 1
fi
