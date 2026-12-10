#!/bin/sh
# Builds a QEMU for the Mac that can do 3D (virtio-gpu-gl with virgl),
# into ~/opt/qemu-3d. Used by make run GPU=3d. See docs/gpu-spec.md, "Build record".
#
# Needs from Homebrew: virglrenderer libepoxy sdl2-compat pkgconf ninja
# meson python. The Mac's own Python is too old for QEMU.
#
# The patches:
#   libepoxy: Homebrew's has no EGL, which QEMU insists on. We build our
#     own with EGL turned on, pointed at Mesa's libEGL (only loaded, never
#     really used: the drawing goes through the Mac's own OpenGL).
#   QEMU: the SDL window asks for OpenGL 4.1 core (the Mac gives older
#     OpenGL otherwise); QEMU's display shaders are changed from GLSL ES
#     to desktop GLSL; screendump reads the GPU picture back, which
#     upstream QEMU can't do; on a Retina screen the window is the
#     guest's size in points (one guest dot per screen dot, sharp, as
#     the Cocoa window was), not twice as big. A second patch,
#     qemu-11.1.4-retina.patch, keeps the rest in dots to match: it
#     shrinks the guest's pointer picture by the screen's scale (the Mac
#     shows a cursor one dot per point, so it came out twice its size),
#     and tells the guest the window's size in dots, not points (in
#     points, a restart came back at half the size). A third,
#     qemu-11.1.4-scanout.patch, resizes the window for the guest's GPU
#     picture too (upstream only does for 2D, so after a restart the
#     window stuck at QEMU's 640 by 480 "not active" size).
set -e

PREFIX="$HOME/opt/qemu-3d"
SRC="$HOME/opt/src"
HERE="$(cd "$(dirname "$0")" && pwd)"
MESA="$(brew --prefix mesa)"

mkdir -p "$SRC"
cd "$SRC"

# libepoxy with EGL
[ -f libepoxy-1.5.10.tar.gz ] || curl -sSfL -o libepoxy-1.5.10.tar.gz \
  https://github.com/anholt/libepoxy/archive/refs/tags/1.5.10.tar.gz
rm -rf libepoxy-1.5.10
tar xf libepoxy-1.5.10.tar.gz
(cd libepoxy-1.5.10 &&
 patch -p1 < "$HERE/libepoxy-1.5.10.patch" &&
 meson setup build --prefix="$PREFIX" -Degl=yes -Dglx=no -Dx11=false \
   -Dtests=false -Dc_args="-I$MESA/include" &&
 ninja -C build install)

# QEMU
[ -f qemu-11.1.4.tar.xz ] || curl -sSfLO https://download.qemu.org/qemu-11.1.4.tar.xz
rm -rf qemu-11.1.4
tar xf qemu-11.1.4.tar.xz
cd qemu-11.1.4
patch -p1 < "$HERE/qemu-11.1.4.patch"
patch -p1 < "$HERE/qemu-11.1.4-retina.patch"
patch -p1 < "$HERE/qemu-11.1.4-scanout.patch"
# --disable-pvg: Apple's own virtual GPU device doesn't build on macOS 27.
# -Wno-error=int-conversion: QEMU's EGL helpers, never used on the Mac.
PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig" ./configure \
  --python=/opt/homebrew/bin/python3 --prefix="$PREFIX" \
  --target-list=aarch64-softmmu --enable-hvf --enable-sdl --enable-opengl \
  --enable-virglrenderer --enable-cocoa --enable-coreaudio --disable-pvg \
  --extra-cflags="-I$MESA/include -Wno-error=int-conversion"
cd build
ninja install
"$PREFIX/bin/qemu-system-aarch64" -device help | grep virtio-gpu-gl
