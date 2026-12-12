#!/bin/sh
# For the watcher (jobs/watch.sh): check Little Foxcroft's new art with Ink
# on the Mac, then build GS/OS. Doesn't start QEMU. Safe to delete after.
cd "$(dirname "$0")/../.." || exit 1
echo "=== try-art ==="
sh tools/foxcroft/try-art.sh || echo "try-art failed: $?"
echo
echo "=== make ==="
make 2>&1 | tail -40
echo "make: exit $?"
