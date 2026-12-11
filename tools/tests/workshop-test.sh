#!/bin/sh
# Tinker Workshop, step 1 (Code and Run): builds, puts a small project in
# Users/paul (Counter, a TNKR, and Counting, a TNKL), and starts GS/OS.
# Then in GS/Term:
#   open "Tinker Workshop" Counter
# Two tabs, coloured code with line numbers. Run: the console says it's
# building, then "Running Counter"; clicking + More prints "count = 5".
# Stop ends it. Put a mistake in Counting, Run: the problem shows; click
# it and the Counting tab opens at its line.
# Step 2: once running, Counter shows inside the Workshop's Live pane.
# Click + More: the count goes up, the Inspector says "more · Button",
# and the code jumps to its line.
set -e
cd "$(dirname "$0")/../.."
make all
make all
build/tools/mkvol add hard-disk.img tools/tests/workshop/Counter.tnkr Users/paul/Counter TNKR
build/tools/mkvol add hard-disk.img tools/tests/workshop/Counting.tnkl Users/paul/Counting TNKL
make -o hard-disk.img run
