#!/bin/sh
# Milestone 3's checks not done yet (docs/tinker-spec.md): Text Size and
# the stops' messages on screen.
#   tools/tests/checks-test.sh SIZE GPU
#     SIZE: normal, large (1.25) or larger (1.5)
#     GPU:  on or off ("Draw with the GPU")
# Builds, sets both for paul, puts Looks and Stops in Users/paul, and
# starts GS/OS. Then in GS/Term:
#   tinker Looks   then  open Looks    the layer scrolls, ships turn, a glow,
#                                      3D (GPU only), and a ring to click: it
#                                      says where you clicked (200, 220 is its middle)
#   tinker Stops   then  open Stops    click a button: it should stop with a
#                                      message; open Stops again for the next
set -e
cd "$(dirname "$0")/../.."
case "$1" in normal|large|larger) ;; *) echo "SIZE: normal, large or larger"; exit 1;; esac
case "$2" in on|off) ;; *) echo "GPU: on or off"; exit 1;; esac
make all
make all
INI="Users/paul/Settings/System Settings.ini"
build/tools/mkvol get hard-disk.img "$INI" build/settings.ini
{ grep -v -e '^text size' -e '^draw with gpu' build/settings.ini || true
  echo "text size = $1"
  echo "draw with gpu = $2"; } > build/settings2.ini
build/tools/mkvol add hard-disk.img build/settings2.ini "$INI" auto
build/tools/mkvol add hard-disk.img tinker/tests/run/looks.tnkr Users/paul/Looks TNKR
build/tools/mkvol add hard-disk.img tinker/tests/run/stops.tnkr Users/paul/Stops TNKR
make -o hard-disk.img run
