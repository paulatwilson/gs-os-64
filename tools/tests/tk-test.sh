#!/bin/sh
# tk, Tinker's compiler written in Tinker, built for GS/OS (docs/tinker-spec.md,
# "Tinker in Tinker"): its reader must read every Tinker file in the repo
# exactly as the C reader does, its checker check the checker's and
# the run tests exactly as the C checker does, and its code maker make
# what gen.c and a64.c make.
#   tools/tests/tk-test.sh
# Runs tools/tests/tk-reader.sh, tk-checker.sh and tk-maker.sh first (the
# same files, on the Mac), then puts every file and what tkparse, tkcheck
# and tkbuild -made said about it in tk-check, with the list, and starts
# GS/OS. Then in GS/Term:
#   tk check tk-check/list     an "ok" line for each file, and at the end
#                              "0 of N files didn't match"
#   tk a64 tk-check/a64_list   "ok: a64: 3099 instructions match a64_list's"
#                              and "ok: a64: 13 of 13 mistakes caught"
#   tk check tk-check/self     tk makes its own code (tk-check/tk), and it
#                              matches tkbuild's: "0 of 1 files didn't match"
#   tk -deep 63                "63 levels: 0 errors" (the deepest allowed
#                              fits the stack)
#   tk -deep 100000            "100000 levels: 2 errors" and "this is nested
#                              too deeply: Tinker allows 64 levels"
#   tk -tree tk-check/1/...    any one file's tree, to look at
# There's no leak option: tk reads and ends.
set -e
cd "$(dirname "$0")/../.."
tools/tests/tk-reader.sh
tools/tests/tk-checker.sh
tools/tests/tk-maker.sh
OUT=build/tk-reader
# Each file as GS/OS keeps it, without its ending; what's expected beside it.
ALSO=$(grep "^$OUT/files/" "$OUT/list.txt" | while IFS='|' read -r source expected kind; do
    n=$(basename "$(dirname "$source")")
    base=$(basename "$source"); base=${base%.*}
    type=TNKR; [ "$kind" = library ] && type=TNKL
    echo "$source|tk-check/$n/$base|$type"
    echo "$expected|tk-check/$n/$base expected|TXT"
done)
grep "^$OUT/files/" "$OUT/list.txt" | while IFS='|' read -r source expected kind; do
    n=$(basename "$(dirname "$source")")
    base=$(basename "$source"); base=${base%.*}
    echo "tk-check/$n/$base|tk-check/$n/$base expected|$kind"
done > "$OUT/gsos-list.txt"
# The checker: its tests and the run tests, kept with their endings (as
# tk finds imports by them for now), and what tkcheck says about each.
CHECKED=build/tk-checker/expected
rm -rf "$CHECKED" && mkdir -p "$CHECKED"
CHECK_ALSO=$(
    echo "tinker/lib/Tinker.tnkl|tk-check/Tinker.tnkl|TNKL"
    for f in tinker/lib/*.tnkl; do echo "$f|tk-check/lib/$(basename "$f")|TNKL"; done
    for f in tinker/tests/check/libs/*.tnkl; do echo "$f|tk-check/c/libs/$(basename "$f")|TNKL"; done
    for f in tinker/tests/check/*.tnk? tinker/tests/run/*.tnk?; do
        d=c; case "$f" in (*/run/*) d=r;; esac
        type=TNKR; case "$f" in (*.tnkl) type=TNKL;; esac
        echo "$f|tk-check/$d/$(basename "$f")|$type"
    done
    for f in tinker/tests/check/*.tnkr tinker/tests/run/*.tnkr; do
        d=c; case "$f" in (*/run/*) d=r;; esac
        base=$(basename "$f" .tnkr)
        build/tk-checker/tkcheck -builtin "$PWD/tinker/lib/Tinker.tnkl" -lib "$PWD/tinker/tests/check/libs" \
            -lib "$PWD/tinker/lib" -types "$PWD/$f" > "$CHECKED/$d-$base" || true
        echo "$CHECKED/$d-$base|tk-check/$d/$base expected|TXT"
    done
)
# What gen.c makes of each, for tk's maker, beside what tkcheck said.
for f in tinker/tests/check/*.tnkr tinker/tests/run/*.tnkr; do
    d=c; case "$f" in (*/run/*) d=r;; esac
    base=$(basename "$f" .tnkr)
    for debug in "" -debug; do
        build/tools/tkbuild $debug -made -builtin "$PWD/tinker/lib/Tinker.tnkl" -lib "$PWD/tinker/tests/check/libs" \
            -lib "$PWD/tinker/lib" "$PWD/$f" > "$CHECKED/$d-$base made$debug" || true
        CHECK_ALSO="$CHECK_ALSO
$CHECKED/$d-$base made$debug|tk-check/$d/$base made$debug|TXT"
    done
done
# tk itself, with its endings, and the code gen.c makes of it.
SELF=userland/commands/tk/source
build/tools/tkbuild -made -builtin "$PWD/tinker/lib/Tinker.tnkl" -lib "$PWD/$SELF" -lib "$PWD/tinker/lib" \
    "$PWD/$SELF/main.tnkr" > "$CHECKED/tk made"
for f in $(cd "$SELF" && find . -name '*.tnk?' | sed 's|^\./||'); do
    type=TNKR; case "$f" in (*.tnkl) type=TNKL;; esac
    CHECK_ALSO="$CHECK_ALSO
$SELF/$f|tk-check/tk/$f|$type"
done
echo "tk-check/tk/main.tnkr|tk-check/tk made|made|tk-check/Tinker.tnkl|tk-check/tk|tk-check/lib" > "$CHECKED/self"
CHECK_ALSO="$CHECK_ALSO
$CHECKED/tk made|tk-check/tk made|TXT
$CHECKED/self|tk-check/self|TXT"
# The deepest program the reader takes, checked: it must fit GS/OS's stack.
python3 -c "
n = 63
print('function f(n: int): int { return n; }')
print('let x = ' + 'f(' * n + '1' + ')' * n + ';')
print('let z = ' + '(1 + ' * n + '1' + ')' * n + ';')
print('let w = ' + '[' * n + '1' + ']' * n + ';')
print('{' * n + 'let y = x + z;' + '}' * n)
" > "$CHECKED/deep.tnkr"
build/tk-checker/tkcheck -builtin "$PWD/tinker/lib/Tinker.tnkl" -types "$PWD/$CHECKED/deep.tnkr" > "$CHECKED/c-deep"
CHECK_ALSO="$CHECK_ALSO
$CHECKED/deep.tnkr|tk-check/c/deep.tnkr|TNKR
$CHECKED/c-deep|tk-check/c/deep expected|TXT"
echo "tk-check/c/deep.tnkr|tk-check/c/deep expected|types|tk-check/Tinker.tnkl|tk-check/c/libs|tk-check/lib" >> "$OUT/gsos-list.txt"
# Not the 9 run tests named like a library (maths.tnkr beside Maths.tnkl):
# on the Mac's disk, which ignores case, the C checker finds the wrong one.
for f in tinker/tests/check/*.tnkr tinker/tests/run/*.tnkr; do
    d=c; case "$f" in (*/run/*) d=r;; esac
    base=$(basename "$f" .tnkr)
    grep -qE ": (Maths|Clock) is a program \(TNKR\)" "$CHECKED/$d-$base" && continue
    echo "tk-check/$d/$base.tnkr|tk-check/$d/$base expected|types|tk-check/Tinker.tnkl|tk-check/c/libs|tk-check/lib"
    echo "tk-check/$d/$base.tnkr|tk-check/$d/$base made|made|tk-check/Tinker.tnkl|tk-check/c/libs|tk-check/lib"
    echo "tk-check/$d/$base.tnkr|tk-check/$d/$base made-debug|debug|tk-check/Tinker.tnkl|tk-check/c/libs|tk-check/lib"
done >> "$OUT/gsos-list.txt"
ALSO="$ALSO
$CHECK_ALSO
build/tk-maker/a64_list.bin|tk-check/a64_list|DAT
$OUT/gsos-list.txt|tk-check/list|TXT"
. "$(dirname "$0")/tinker-test.sh"
