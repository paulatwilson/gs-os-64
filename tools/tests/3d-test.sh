#!/bin/sh
# Tinker 3D test (docs/tinker-spec.md, step 13).
#   tools/tests/3d-test.sh        the normal test
#   tools/tests/3d-test.sh leak   with a leak put in on purpose (it must stop: out of memory)
# Builds, puts Scene3d in Users/paul (a Tinker program by its type, TNKR), and starts GS/OS. Then in GS/Term:
#   tinker Scene3d
#   open Scene3d
# The bar at the top counts the meshes made, up to 300000.
set -e
cd "$(dirname "$0")/../.."
SRC=tinker/runtime/foundry.c
if [ "$1" = "leak" ]; then
    cp "$SRC" build/foundry.c.kept
    trap 'cp build/foundry.c.kept "$SRC"; make all >/dev/null' EXIT
    sed -i '' -e 's|^        foundry_drop_mesh(&m->m);$|        (void)0; /* LEAK ON PURPOSE */|' "$SRC"
    grep -q "LEAK ON PURPOSE" "$SRC" || { echo "couldn't put the leak in"; exit 1; }
fi
make all
make all
# The leak is only in the build: the source is put back before GS/OS
# starts, so it can't be committed by mistake. QEMU runs the disk as
# built (-o: not rebuilt from the put-back source); on quitting, the
# build is made again from it.
if [ "$1" = "leak" ]; then
    cp build/foundry.c.kept "$SRC"
fi
build/tools/mkvol add hard-disk.img tinker/tests/run/scene3d.tnkr Users/paul/Scene3d TNKR
make -o hard-disk.img run
