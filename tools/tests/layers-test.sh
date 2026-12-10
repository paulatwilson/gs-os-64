#!/bin/sh
# Tinker layers test (docs/tinker-spec.md, step 12).
#   tools/tests/layers-test.sh        the normal test
#   tools/tests/layers-test.sh leak   with a leak put in on purpose (it must stop: out of memory)
# Builds, puts Layers.tnkr in Users/paul, and starts GS/OS. Then in GS/Term:
#   tinker Layers.tnkr
#   open Layers.tnkr
set -e
cd "$(dirname "$0")/../.."
SRC=tinker/runtime/toolbox.c
if [ "$1" = "leak" ]; then
    cp "$SRC" build/toolbox.c.kept
    trap 'cp build/toolbox.c.kept "$SRC"; make all >/dev/null' EXIT
    sed -i '' -e 's|^    tb_dispose_layer(y->l);$|    /* LEAK ON PURPOSE */|' -e '/LEAK ON PURPOSE/{n;s|^    free(y);$|    (void)y;|;}' "$SRC"
    grep -q "LEAK ON PURPOSE" "$SRC" || { echo "couldn't put the leak in"; exit 1; }
fi
make all
make all
build/tools/mkvol add hard-disk.img tinker/tests/run/layers.tnkr Users/paul/Layers.tnkr TNKR
make run
