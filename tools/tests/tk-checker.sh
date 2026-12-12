#!/bin/sh
# tk-checker.sh: checks tk's checker (userland/commands/tk, Tinker's
# compiler written in Tinker) against the C checker, on the Mac.
#
#   tools/tests/tk-checker.sh            the checker's tests, then every
#                                        Tinker file in the repo
#   tools/tests/tk-checker.sh mixup [N]  also N mixed-up copies (3000 if
#                                        N is left out): files changed a
#                                        little, so most still read but
#                                        slip on types (tk-mixup.py)
#
# 1. Builds tk with tkbuild, as make does, to show it builds.
# 2. Runs tk's checker on the Mac: tkjs -values turns its Tinker files into
#    JavaScript, which the Mac's own jsc runs (tools/tests/tk-reader.js).
# 3. For every file, tk -builtin ... and tkcheck must print the same, byte
#    for byte: the same mistakes in the same words, and for the checker's
#    tests the same types (tinker/tests/check/*.types).
#
# JavaScript's numbers are exact only up to 2^53, so a file holding a
# bigger whole number may differ there: those are counted, not failed.
# Exits 1 if any other file differs.
set -e
cd "$(dirname "$0")/../.."
OUT=build/tk-checker
JSC=/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers/jsc
rm -rf "$OUT"
mkdir -p "$OUT/runs"

cc -O1 -Icommon/include -Itinker tinker/tests/tkcheck.c tinker/lex.c tinker/parse.c tinker/tree.c \
    tinker/check.c tinker/project.c tinker/gen.c tinker/a64.c tinker/link.c tinker/elf.c -o "$OUT/tkcheck"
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

# 3. Each run is a line: a number, the file, then its -lib folders.
BUILTIN="$PWD/tinker/lib/Tinker.tnkl"
LIBS="-lib $PWD/tinker/tests/check/libs -lib $PWD/tinker/lib"
libs_for() {    # FILE: the folders its imports may be in
    case "$1" in
        */source/*) echo "-lib ${1%%/source/*}/source $LIBS";;
        *) echo "$LIBS";;
    esac
}
n=0
{
    for f in tinker/tests/check/*.tnkr; do
        n=$((n + 1))
        echo "$n|$PWD/$f|$LIBS|types"
    done
    find "$PWD/tinker" "$PWD/userland" "$PWD/tools" -name '*.tnkr' -o -name '*.tnkl' | sort | while read -r f; do
        n=$((n + 1000))
        echo "$n|$f|$(libs_for "$f")|"
    done
} > "$OUT/runs.txt"
if [ "$1" = "mixup" ]; then
    find "$PWD/tinker" "$PWD/userland" -name '*.tnkr' -o -name '*.tnkl' | sort > "$OUT/sources.txt"
    xargs python3 tools/tests/tk-mixup.py "$(date +%s)" "$PWD/$OUT/mixed" "${2:-3000}" < "$OUT/sources.txt"
    # Each copy looks for its imports where its file came from too.
    python3 - "$OUT" "$LIBS" <<'EOF' >> "$OUT/runs.txt"
import os, sys
out, libs = sys.argv[1], sys.argv[2]
for i, line in enumerate(open(os.path.join(out, "mixed", "names.txt")).read().split()):
    path, found = line.split("|")
    extra = "-lib " + os.path.dirname(found)
    if "/source/" in found:
        extra += " -lib " + found.split("/source/")[0] + "/source"
    print(f"{100000 + i}|{path}|{extra} {libs}|")
EOF
elif [ -n "$1" ]; then
    echo "say nothing for every file in the repo, or mixup [N]"; exit 1
fi
echo "$(wc -l < "$OUT/runs.txt" | tr -d ' ') files"

cat > "$OUT/one.sh" <<EOF
#!/bin/sh
# One run: tkcheck and tk on the same file, and whether they agree.
IFS='|' read -r n file libs types <<LINE
\$1
LINE
t=
[ -n "\$types" ] && t=-types
"$OUT/tkcheck" -builtin "$BUILTIN" \$libs \$t "\$file" > "$OUT/runs/\$n.c" 2>&1 || true
"$JSC" tools/tests/tk-reader.js tools/promo/tk.js "$OUT/tk.js" "$OUT/start.js" -- \\
    -builtin "$BUILTIN" \$libs \$t "\$file" > "$OUT/runs/\$n.tk" 2>"$OUT/runs/\$n.err" || true
grep -v '^Could not open file' "$OUT/runs/\$n.err" >> "$OUT/runs/\$n.tk" || true
if cmp -s "$OUT/runs/\$n.c" "$OUT/runs/\$n.tk"; then
    echo "ok \$n"
elif grep -qE '[0-9]{16,}|0x[0-9A-Fa-f]{14,}' "\$file" 2>/dev/null; then
    echo "rough \$n \$file"
else
    echo "FAIL \$n \$file"
fi
EOF
chmod +x "$OUT/one.sh"
tr '\n' '\0' < "$OUT/runs.txt" | xargs -0 -n 1 -P 8 "$OUT/one.sh" > "$OUT/answer.txt"
grep '^FAIL' "$OUT/answer.txt" | sort -n -k2 | head -20 | while read -r _ n file; do
    echo "FAIL: $file"
    diff "$OUT/runs/$n.c" "$OUT/runs/$n.tk" | head -6
done
ok=$(grep -c '^ok' "$OUT/answer.txt" || true)
rough=$(grep -c '^rough' "$OUT/answer.txt" || true)
wrong=$(grep -c '^FAIL' "$OUT/answer.txt" || true)
echo "$ok files matched; $rough differ, holding a whole number past 2^53 (JavaScript's); $wrong differ"
[ "$wrong" -eq 0 ]
