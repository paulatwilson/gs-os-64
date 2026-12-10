#!/bin/sh
# The theme tests inside GS/OS, on the GPU. On the Mac, from the top of
# the source tree, with the 3D QEMU built (tools/qemu-3d/build.sh):
#     tools/themespeed/gpu.sh
# It builds as make does (into build/), makes a throwaway disk in
# build/themespeed (hard-disk.img isn't touched), adds themetest (the
# speed test) and svgcheck (Ink's newer SVG parts) to it, boots it in a
# QEMU window, sets it up on the serial line, runs both and closes QEMU.
# Results: build/themespeed/gpu-results.txt (and .log); svgcheck's
# pictures, copied off the disk, in build/themespeed/gsos/.
# Takes a few minutes; leave the QEMU window alone while it runs.
set -e
S=$(pwd)
T=$S/tools/themespeed
O=$S/build/themespeed
QEMU=$HOME/opt/qemu-3d/bin/qemu-system-aarch64
[ -x "$QEMU" ] || { echo "No 3D QEMU: run tools/qemu-3d/build.sh first"; exit 1; }
mkdir -p "$O/gen"
DISK=$O/gpu-test.img
rm -f "$DISK"
make DISK="$DISK" "$DISK" build/loader.bin
python3 "$T/make_svgs.py" "$O/gen/svg" "$O/gen/themes.h" >/dev/null
python3 "$T/make_checks.py" "$O/gen/checks.h" >/dev/null
LLVM=$(brew --prefix llvm)/bin
LD=$(command -v ld.lld || echo "$(brew --prefix lld)/bin/ld.lld")
# As the Makefile's USER_CFLAGS and USER_LDFLAGS.
for p in themetest svgcheck; do
    "$LLVM/clang" --target=aarch64-none-elf -mcpu=cortex-a72 -ffreestanding -fno-builtin -nostdlib \
        -fno-stack-protector -fno-pic -fno-math-errno -ffunction-sections -fdata-sections -O2 -g \
        -Wall -Wextra -std=gnu11 -Iuserland/include -Icommon/include -Iuserland/toolbox -I"$O/gen" \
        -c "$T/$p.c" -o "$O/$p.o"
    "$LD" -T userland/user.ld -nostdlib -S -z max-page-size=4096 --gc-sections -o "$O/$p" \
        "$O/$p.o" build/user/userland/lib/crt0.S.o build/libtb.a build/libink.a build/libfoundry.a build/libgs.a
    build/tools/mkvol app "$DISK" "System/Commands/$p" "$O/$p" "$p" "" "Test: $p"
done
python3 "$T/gpurun.py" "$QEMU" build/loader.bin "$DISK" "$O/gpu-results.txt" themetest:TT svgcheck:SC
# svgcheck's pictures, off the disk ("SC name: saved /Drive/path").
mkdir -p "$O/gsos"
sed -n 's/^SC \([a-z]*\): saved \/[^/]*\/\(.*\)$/\1 \2/p' "$O/gpu-results.txt" | while read name path; do
    build/tools/mkvol get "$DISK" "$path" "$O/gsos/$name.ppm" || echo "couldn't copy $path off the disk"
done
ls "$O/gsos"
