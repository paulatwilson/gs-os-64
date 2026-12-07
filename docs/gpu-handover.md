# The GPU: handover

7 Dec 2026. For the next session, to make GS/OS 64 draw with the GPU.

## The goal

Paul's original design: the GPU makes graphics and games snappy. Today the GPU only shows the finished picture. Every dot is drawn by the CPU. The Pi 400 has a real GPU, and QEMU can give us one too. Now is the time to use them.

What should use the GPU, in order:

1. **The window server putting windows together** (each window a texture, stacked by the GPU).
2. **Programs' own drawing:** Ink shapes, and pictures kept and copied many times (Oceanus' buildings, Rex Rocket's sprites).
3. **3D:** Oceanus phase 4, the fly-through over Titan, which is also the test bed for Doom.

## Read first

- `docs/desktop-spec.md`: "The screen: virtio-gpu, in 2D" (why 3D was parked on 5 Dec 2026) and "Speed" (how drawing time was measured: Frame Times in the badge menu).
- `docs/design-notes.md`: the hardware layer and the screen interface.
- `kernel/include/hal.h`: `hal_screen_*` and `hal_pointer_*`.
- `kernel/hal/qemu-virt/screen.c`: the virtio-gpu driver today (2D: one resource, transfer and flush, the pointer on queue 1). About 430 lines.
- `userland/include/ink.h` and `userland/ink/ink.c`: Ink, the drawing library every program uses.
- `userland/system/windowserver.c`: the window server, which puts windows together.

## Where it stands

- **QEMU:** virtio-gpu in 2D. GS/OS draws into memory, then asks the card to copy the changed area to the screen.
- **All drawing is on the CPU:** Ink in each program, the window server stacking windows. With `make run` on the Mac (hvf) a frame takes about 2 ms, so the desktop is smooth. Games and 3D will need more.
- **Pi 400:** not started. Its GPU is the VideoCore VI: a 3D engine (V3D 4.2) and a display pipeline (the HVS) that can stack layers ("planes") itself.
- **Oceanus** keeps each building as a picture drawn once by Ink, then copies it every frame (`userland/apps/oceanus/smooth.h`). That copy is exactly what a GPU texture would do, so it's a good first user.

## The first blocker: Paul's QEMU has no 3D

Checked on Paul's Mac (QEMU 11.1.4 from Homebrew):

- The devices are `virtio-gpu-device` and `virtio-gpu-pci` only. There is no `virtio-gpu-gl`.
- The displays are `none`, `curses`, `cocoa` and `dbus`. None has OpenGL turned on.
- virglrenderer isn't installed.

**Done, 7 Dec 2026:** `tools/qemu-3d/build.sh` builds QEMU 11.1.4 with virgl into `~/opt/qemu-3d`, and `make run GPU=3d` uses it. It draws with the Mac's real GPU (Apple's OpenGL 4.1, through SDL). GS/OS boots on it unchanged (its 2D driver works on `virtio-gpu-gl-device`). `screendump` works (a patch reads the picture back from the GPU). VNC doesn't: QEMU won't run it beside a GL display, so 3D tests send keys through the control socket. UTM was looked at: fast, but its QEMU only shows its picture inside UTM's own app. The notes below are kept for the record.

So step one is a QEMU on the Mac that has 3D: QEMU built with virglrenderer and a display that can use OpenGL (or ANGLE, OpenGL on top of Metal). UTM ships one, and Homebrew may have a tap. Find the simplest one that works with hvf, and check that `screendump` and VNC still work with it, because every test script depends on them.

## The rules (Paul's)

- **Keep the kernel small.** The kernel only shares memory with the GPU, hands it work and says when the work is done. Building commands, shaders and textures happens in userland, in a library like Ink.
- **The hardware layer hides the card.** QEMU (virtio-gpu) and the Pi (V3D) each get their own driver behind one interface in `hal.h`, as the screen does today. Nothing above the hardware layer should know which card it is.
- **Our own code.** No Mesa. The Mesa source is fine to read as a reference, like other fonts are for our fonts.
- Toolbox for windows, Ink for drawing, Music Shop for sound. British English, no em dashes.
- Other sessions edit the Toolbox and the window server. Keep changes there small and add-only, and tell Paul.
- Test in QEMU on a throwaway disk, never `hard-disk.img`. Take screenshots and put them in `build/`.
- Don't commit unless Paul asks.
- **Paul has dyslexia:** very short replies, one question at a time. Before each piece, give 2 or 3 options with a recommendation.

## Options for Paul (to ask first, one at a time)

**1. How to reach the GPU in QEMU**

- **A. virtio-gpu 3D with virgl (recommended).** The card takes a stream of commands like OpenGL's (draw these triangles with this texture), and shaders as text (TGSI). A small userland library can write these itself. It works today with QEMU built with virglrenderer.
- **B. virtio-gpu with Venus (Vulkan).** Closer to the Pi's newer drivers, but needs Vulkan on the Mac (MoltenVK). Newer, harder to get running, and the commands are much bigger.
- **C. Stay 2D in QEMU and do the GPU on the Pi only.** Simplest for now, but no way to test GPU work on the Mac.

**2. What to put on the GPU first**

- **A. The window server's stacking (recommended).** Every program feels it at once, and it's the simplest GPU job: textured rectangles.
- **B. Ink's kept pictures and copies.** Oceanus and Rex Rocket gain first.
- **C. 3D first, for Oceanus phase 4.**

**3. The Pi**

- **A. QEMU first, the Pi after (recommended).** Build the interface on virtio-gpu, then write a V3D driver behind the same interface.
- **B. Both at once.** Slower, but the interface is checked against both from the start.
- Note: the Pi's HVS can stack windows as planes with no 3D at all. That could be a quick win for the window server on the Pi, whatever is chosen above.

## A possible shape (to agree with Paul)

- **Kernel:** a GPU call for system programs and apps: make a GPU buffer (memory both sides can see), hand over a list of commands, wait for it to finish (a bell, as for the screen today). The kernel checks a program only uses its own buffers and contexts. Each program gets its own GPU context.
- **Hardware layer:** `hal_gpu_*` in `hal.h`. The QEMU version speaks virtio-gpu's 3D commands (create a context, create 3D resources, submit). The Pi version comes later.
- **Userland:** a GPU library next to Ink (Paul names it), with textures, rectangles, triangles, blending and a few fixed shaders. Ink can then pass shapes and copies to it when a GPU is there, and draw on the CPU when it isn't.
- **Window server:** each window's picture becomes a texture; a frame is a handful of textured rectangles plus the pointer.
- **Fallback:** everything must still work with no GPU (the CPU path stays), so `make run-text`, old QEMUs and the cloud workspace keep working.

## Testing

- Throwaway disk: `make DISK=<path>/t.img <path>/t.img`, then `build/oceanus-tests/setup.py` (on the serial line: alice, pass1, Desktop mode). If the disk was made before the Toolbox last changed, programs may not start: make a fresh one.
- `build/oceanus-tests/run.py` starts QEMU with a VNC socket (clicks), a monitor socket (`sendkey`, `screendump`) and the serial line. It will need the new QEMU and its 3D device options.
- Measure with Frame Times (the badge menu) before and after, under hvf and emulated, and give Paul the numbers.
- Errors from desktop programs don't reach the serial line (`console_note` has no console for them), so a crash looks like the program not opening. Check `tasks` on the serial line.

## Decided (Paul, 7 Dec 2026)

- The 3D QEMU: our own build (see above).
- 1A: virgl, the OpenGL-style commands.
- 2A: the window server's stacking goes on the GPU first.
- 3A: QEMU first, the Pi after, behind the same interface.

## First 3D test: passed (7 Dec 2026)

`kernel/hal/qemu-virt/screen.c` now takes the virgl feature when the card offers it (`has_3d`); otherwise nothing changes. Behind `GPU_TEST` it makes a 3D context and a 3D picture, submits one command list (make a surface, set the framebuffer, clear to orange, fenced), copies a dot back (`ffff8000`, orange) and shows the picture. Screenshot: `build/gpu-test-orange.png`. Command numbers checked against virglrenderer 1.3.0's `virgl_protocol.h` and `virgl_hw.h`.

To run it: `make BUILD=build/gputest EXTRA_CFLAGS=-DGPU_TEST DISK=<throwaway>.img <throwaway>.img build/gputest/loader.bin`, then boot that loader and disk on the 3D QEMU. Use its own `BUILD`, or the test kernel ends up in `build/`.

Tips: delete the old PNG before `sips` converts a screendump, or a stale picture can look like a failure. Unix socket paths must be under 104 bytes (the scratchpad's are too long).

## Still to decide

- The library's name.
- Whether games get the GPU directly or only through the library.
- How much of Ink moves to the GPU, and when.
