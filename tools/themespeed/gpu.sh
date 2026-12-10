#!/bin/sh
# The theme speed test inside GS/OS, on the GPU. On the Mac, from the top
# of the source tree, with the 3D QEMU built (tools/qemu-3d/build.sh):
#     tools/themespeed/gpu.sh
# It builds as make does (into build/), makes a throwaway disk in
# build/themespeed (hard-disk.img isn't touched), adds themetest to it,
# boots it in a QEMU window, sets it up on the serial line, runs the test
# and closes QEMU. Results: build/themespeed/gpu-results.txt (and .log).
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
LLVM=$(brew --prefix llvm)/bin
LD=$(command -v ld.lld || echo "$(brew --prefix lld)/bin/ld.lld")
# As the Makefile's USER_CFLAGS and USER_LDFLAGS.
"$LLVM/clang" --target=aarch64-none-elf -mcpu=cortex-a72 -ffreestanding -fno-builtin -nostdlib \
    -fno-stack-protector -fno-pic -fno-math-errno -ffunction-sections -fdata-sections -O2 -g \
    -Wall -Wextra -std=gnu11 -Iuserland/include -Icommon/include -Iuserland/toolbox -I"$O/gen" \
    -c "$T/themetest.c" -o "$O/themetest.o"
"$LD" -T userland/user.ld -nostdlib -S -z max-page-size=4096 --gc-sections -o "$O/themetest" \
    "$O/themetest.o" build/user/userland/lib/crt0.S.o build/libtb.a build/libink.a build/libfoundry.a build/libgs.a
build/tools/mkvol app "$DISK" System/Commands/themetest "$O/themetest" themetest "" "Test: theme speed"
python3 "$T/gpurun.py" "$QEMU" build/loader.bin "$DISK" "$O/gpu-results.txt"
