#!/bin/sh
# tk-js.sh: tk (userland/commands/tk, Tinker's compiler written in Tinker)
# made ready to run on the Mac, for tk-reader.sh, tk-checker.sh and the
# tests after them (docs/tinker-spec.md, "Tinker in Tinker").
#
#   tools/tests/tk-js.sh FOLDER
#
# 1. Builds tk with tkbuild, as make does, so the C checker has passed it
#    (FOLDER/tk, for GS/OS).
# 2. tkjs -values -exact turns all its Tinker files into JavaScript
#    (FOLDER/tk.js), each int a BigInt, so its whole numbers are exact,
#    as Tinker's are. Then the Mac's own jsc runs it:
#
#      $JSC tools/tests/tk-reader.js tools/promo/tk.js FOLDER/tk.js FOLDER/start.js -- ARGS...
#
#    (tools/tests/tk-reader.js gives it files, exact numbers and exit.)
set -e
cd "$(dirname "$0")/../.."
OUT=$1
[ -n "$OUT" ] || { echo "usage: tools/tests/tk-js.sh FOLDER"; exit 2; }
mkdir -p "$OUT"
cc -O1 -Icommon/include -Itinker tools/promo/tkjs.c tinker/lex.c tinker/parse.c tinker/tree.c tinker/check.c \
    tinker/project.c -o "$OUT/tkjs"
make build/tools/tkbuild build/tinker-libs/libtinker >/dev/null

# 1. Built as make builds it.
build/tools/tkbuild -same -builtin "$PWD/tinker/lib/Tinker.tnkl" -lib "$PWD/tinker/lib" -libs build/tinker-libs \
    -o "$OUT/tk" -project "$PWD/userland/commands/tk"

# 2. As JavaScript.
SRC=userland/commands/tk/source
"$OUT/tkjs" -values -exact -builtin tinker/lib/Tinker.tnkl -libs "$SRC" -libs tinker/lib "$SRC/main.tnkr" \
    > "$OUT/tk.js"
echo 'tkReaderStart();' > "$OUT/start.js"
