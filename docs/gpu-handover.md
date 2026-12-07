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
- The library knows which card it is (gpu-spec, question 1A).
- The library is called Foundry.
- Apps (games) get the GPU from the start, not only system programs.

## First 3D test: passed (7 Dec 2026)

`kernel/hal/qemu-virt/screen.c` now takes the virgl feature when the card offers it (`has_3d`); otherwise nothing changes. Behind `GPU_TEST` it makes a 3D context and a 3D picture, submits one command list (make a surface, set the framebuffer, clear to orange, fenced), copies a dot back (`ffff8000`, orange) and shows the picture. Screenshot: `build/gpu-test-orange.png`. Command numbers checked against virglrenderer 1.3.0's `virgl_protocol.h` and `virgl_hw.h`.

To run it: `make BUILD=build/gputest EXTRA_CFLAGS=-DGPU_TEST DISK=<throwaway>.img <throwaway>.img build/gputest/loader.bin`, then boot that loader and disk on the 3D QEMU. Use its own `BUILD`, or the test kernel ends up in `build/`.

Tips: delete the old PNG before `sips` converts a screendump, or a stale picture can look like a failure. Unix socket paths must be under 104 bytes (the scratchpad's are too long).

## The plan

`docs/gpu-spec.md` (7 Dec 2026): the kernel call, `hal_gpu_*`, the library, the window server, the order to build, and open questions.

## Step 1: done and tested (7 Dec 2026)

Step 1 of `docs/gpu-spec.md`: the kernel call and the QEMU hardware layer. The boot shows `ok  GPU: virtio-gpu in 3D (virgl)`.

Files:
- `common/include/gs_api.h`: `GS_CALL_GPU = 51`, `GS_GPU_*`, `struct gs_gpu_info` (with `busy_us`), `struct gs_gpu_picture`. DOWNLOAD was added to the plan's list (copy what the GPU drew back into memory; the Pi will barely need it).
- `kernel/core/gpu.c`, `kernel/include/gpu.h`: contexts (one per task), pictures (from a share the task holds open, pinned), limits, release on exit (called before `share_release_for` in `process.c`), `gpu_start` in `main.c`, dispatch in `syscall.c`. `busy_us` adds up the time spent in the card's calls (each waits for the card's answer); `timer_us` was added to `timer.c` for it.
- `kernel/core/share.c`: `share_pin` / `share_unpin` (a `pins` count; `nobody_holds` is false while pinned).
- `kernel/include/hal.h`: `hal_gpu_*`. The kernel lends the driver working memory (`work`, `HAL_GPU_WORK`), because the boot loader links the whole hardware layer and has no page allocator.
- `kernel/hal/qemu-virt/gpu.c`, `virtio_gpu.h`: virgl contexts and resources, backing from page lists, transfers, submit. `screen.c` exports `virtio_gpu_send` and `virtio_gpu_has_3d`.
- `userland/include/gs.h`, `userland/lib/gs.c`: `gs_gpu_*`.
- `userland/commands/gputest.c`: draws four rectangles with virgl BLIT, downloads, checks dots, then tries bad calls.
- `userland/system/taskmenu.c`: a GPU busy bar under CPU on the Activity tab (hidden with no GPU).

To test: `make DISK=<dir>/g1.img <dir>/g1.img build/loader.bin`, then `python3 build/gpu-tests/gpurun.py <dir>/g1.img gputest gputest`. The runner sets up a fresh disk (CLI mode), and screenshots before and after each command, counting pure red dots in the screen's top-left (where the bad blit aims).

Results (7 Dec 2026): all dots right, twice. Free memory the same before and after (pictures are let go). A blit onto the screen's picture is refused by virgl ("Illegal resource 1"), and the screen doesn't change. The kernel doesn't read lists, so it passes the list on; the card's context separation is the guard. After a refused list, virgl stops that program's context and its later drawing does nothing: Paul decided that's the program's own fault (it hurts no one else). Other bad calls: dropping picture 1, a share we don't hold → Not found; a picture bigger than its share → Too big.

## Step 2: Foundry, done and tested (7 Dec 2026)

Foundry is the GPU drawing library, in userland next to Ink: `userland/include/foundry.h`, `userland/foundry/foundry.c`, `$(LIBFOUNDRY)` in the Makefile (linked into every program, like Ink).

- Calls: `foundry_start`, `foundry_new_picture` / `foundry_drop`, `foundry_upload` / `foundry_download`, and a frame: `foundry_frame(target)`, `foundry_fill(rect, colour)`, `foundry_picture(pic, from, to, opacity)`, `foundry_smooth(on)`, `foundry_frame_done()`.
- Colours and dots are 0xAARRGGBB, straight alpha, as Ink mixes. Sharp stretching by default (pixel art); smooth on request.
- How it draws: every shape is one rectangle (a strip of two triangles). No vertex buffers: the vertex shader works out each corner from its number, and the rectangle travels in the list as constants. Three small TGSI shaders (one vertex, a colour, a picture). Each picture gets a surface and a sampler view the first time it's used.
- virgl lessons: TGSI's bitwise and is `AND` (not `UAND`); a bad shader puts the context in error ("Unknown opcode" in the serial log). The first frame takes about 300 ms while the Mac compiles the shaders.

Test: `userland/commands/foundrytest.c` (TEST ONLY): grey fill, a 16 x 16 Ink sprite stretched 8 times (solid red half, see-through blue half), solid green at half opacity, see-through white fill, a red mark top-left (it's the right way up), smooth stretching, and 200 sprites. Results: all dots right, twice; 200 sprites in about 16 ms; free memory the same before and after.

Next: step 3, the window server.

## Step 3: the window server (7 Dec 2026, tested in QEMU)

Decided (Paul, 7 Dec 2026): **A, GPU by default, with a switch.** "Draw with the GPU" in the badge menu (item 4, shown only with a GPU), next to Frame Times.

Done and tested:
- **Kernel:** `GS_GPU_SHOW = 8` (picture, rect) in `gs_api.h`, `gs_gpu_show` in `gs.h`/`gs.c`. `kernel/core/gpu.c` `show()`: only the screen's owner (`screen_owner()`, new in `kernel/core/screen.c`), only its own picture, only the screen's size. `hal_gpu_show` in `hal.h`; QEMU: `virtio_gpu_show` / `virtio_gpu_unshow` in `kernel/hal/qemu-virt/screen.c` (SET_SCANOUT if not already, then RESOURCE_FLUSH; `showing` tracks it). `hal_screen_show` points the scanout back at RESOURCE_ID (1) and sends the whole screen. `hal_gpu_picture_drop` calls `virtio_gpu_unshow`. Seen working: the window server uses it (below).
- **Foundry:** `foundry_picture_rounded(pic, from, to, opacity, top_radius, bottom_radius)` (fragment shader `fs_rounded_text`, rounded-rectangle distance with the min term; the vertex shader now also outputs GENERIC[1], the dot's place 0 to 1) and `foundry_premultiplied(bool)` (second blend state, ONE / INV_SRC_ALPHA; fills are premultiplied on the CPU; the picture shaders fade the colour too when CONST[0].y is 1). Rectangle x, y may be negative (i32 in the u32). Shader token room raised to 1024. foundrytest has new checks: **all dots right**, the corner edge exactly as predicted (29d629 at 73,73).

Written, builds, tested in QEMU (below):
- `userland/system/windowserver/gpu.h` and `gpu.c` (the engine, `wsgpu_*`): a screen-sized target (BGRX, drawn into, then `gs_gpu_show`), the backdrop (uploaded once per `backdrop_version`), each window's two insides (made from its shares; `wsgpu_changed` adds each SHOW's area to both pictures' dirty areas, uploaded when shown), each window's frame and glow ("chrome") drawn with Ink into an atlas share and redrawn only when `chrome_key` changes, a screen-sized overlay for the bar and menus (cleared and redrawn only where damaged; only on the bar while no menu is open), and the drag's picture. Any failure: the window server prints a note and goes back to the CPU.
- `windowserver.c` (add-only, small): `#include "windowserver/gpu.h"`; `gpu_on`, `gpu_available()`, `gpu_showing`, `backdrop_version`; badge item 4; `paint()` tries `paint_gpu` first, and after GPU frames a CPU paint redraws the whole screen; `wsgpu_forget` in `remove_window` and the resize swap in `show_window`; `wsgpu_changed` in `show_window`; `wsgpu_stop` in `end_desktop`. `paint_gpu`, `chrome_key`, `gpu_inside` sit just before `desktop_wheel`. Order per window: inside first, then chrome on top (glow and bars don't overlap the inside; grip and alert ring go over it).

Tested 7 Dec 2026 (evening), on the 3D QEMU under hvf, a throwaway disk. **No fixes were needed.**
- Runner: `build/gpu-tests/desk3d.py <disk> <steps.py>`. It now also has QMP pointer helpers: `ptr`, `move`, `click(x, y, n)`, `drag`. Close a window with `key('meta_l-w')` (new windows cascade, so close-box clicks miss).
- The desktop shows, the right way up. A temporary kernel print showed the window server calling `GS_GPU_SHOW` as the screen's owner.
- Windows, glows, two overlapping windows (back one greyed), the badge menu and the bar all look right. GPU and CPU frames match to within 7 (of 255) per colour, only in the glows. That is rounding.
- The switch: off and on works. Back on gives exactly the same picture as before.
- Frame Times while dragging a window (2560 x 1440): GPU draw 0 ms, show 12 ms, slowest 17 ms. CPU draw 31 ms, show 3 ms, slowest 42 ms. (GPU "draw" only builds the list; the GPU's work counts as "show".) About 13 frames a second, set by the test's pointer speed.
- Opening and closing a window 25 times: the window server's GPU pictures go back to the same count each time (no leak).
- No "Unknown opcode" in the log.
- Not tested: the drag picture (the script's icon drag didn't start, with the CPU too, so it's the script); emulated (no hvf); free memory in the Activity tab.
- Note: after login, the window server's `printf` doesn't reach the serial line, so its "drawing with the CPU" note can't be seen there. Use a kernel print to debug.
- Known limits: one target (drawing into the picture on screen may tear); 64 GPU pictures per program (3 per window plus 4), and 64 shares per program (the atlas, target, overlay and backdrop add 4).

Nothing is committed. `hard-disk.img` wasn't rebuilt (GS/OS was running on it): test on a throwaway disk.

## Still to decide

- How much of Ink moves to the GPU, and when.

## Step 4: Ink's kept pictures (started 7 Dec 2026)

Split into testable bits:

1. **A program's GPU drawing reaches the screen with no copy.** Done and tested (below).
2. **Oceanus:** measure its frame first (ground, buildings, moving parts, panels), then three layers: Ink draws the ground into one picture, the GPU stacks the buildings (kept pictures, `sm_blit` becomes one rectangle), Ink draws the moving parts and panels into a see-through picture on top. Frame Times before and after.
3. **Then move the next biggest cost** to the GPU (probably the ground, as kept tiles), only if the numbers say so.
4. **Rex Rocket's sprites,** the same way.
5. **Docs.**

Decided (Paul, 7 Dec 2026):
- **Lending (B over copying back):** the program lends its window's GPU picture to the window server: no copies. Copying back (DOWNLOAD, then the window server uploads) was turned down: two copies a frame, and reading back from the Mac's GPU is slow.
- **How: same share, same picture (A, an access rule, no new call).** Equally fast as an explicit GS_GPU_LEND call: lending happens once per window or resize, never per frame.
- **Oceanus: C.** Three layers now, then move pieces to the GPU one at a time, measured.

### Bit 1: lending, done and tested (7 Dec 2026)

- **Kernel** (`kernel/core/gpu.c`): `struct picture` keeps `offset`, `use` and `lent`. In `make_picture`, a picture asked for with `GS_GPU_DRAW_FROM` only, of the same share, offset and size as another program's picture made with `GS_GPU_DRAW_INTO | GS_GPU_DRAW_FROM`, is that picture (it must hold the share too; it's pinned for it). The borrower's UPLOAD and DOWNLOAD say `GS_ERR_DENIED` (so the window server's uploads of a lent inside do nothing), and SHOW says not found. `drop` only detaches while others still hold it (`holders_of`); the last one drops it.
- **Hardware layer:** `hal_gpu_picture_lend(ctx, id, attach)` in `hal.h`; QEMU: CTX_ATTACH_RESOURCE / CTX_DETACH_RESOURCE (`kernel/hal/qemu-virt/gpu.c`).
- **API:** "Lending" in the GPU notes of `common/include/gs_api.h`.
- **The window server and Toolbox: no changes.** A program makes GPU pictures of `w.shares[0]` and `[1]` (offset 0, `w.width` by `w.height`, row `w.width * 4`, both uses) **before the first `gs_window_show`**, and again after each resize before showing the new pair. Then it draws with `foundry_frame(pic[b])` ... `foundry_frame_done()` and calls `gs_window_show` as usual.
- **Test:** `userland/apps/lendtest.c` (TEST ONLY, not in the Makefile's disk list: add it to a throwaway disk with `build/tools/mkvol app <disk> "Apps/Lend Test" build/programs/lendtest lendtest lendtest "..."`). It draws 200 bouncing balls, a red square top left, a green one bottom right. Its memory stays black, so a black window would mean no lending.
- **Results:** the window shows the GPU drawing, the right way up, animating. Opened and closed 8 times: free memory back to 378 MB each time. No "Unknown opcode" or "Illegal" in the serial log.
- **Testing tips:** `desk3d.py` needs a fresh disk each run (it expects first-time setup). After it, log in on screen with `type_('pass1')`; the serial line is already logged in, so `send('open "/Main Drive/Apps/..."')` works. New windows cascade 48 dots each time: click the close box at `(117 + 48n, 117 + 48n)`; `meta_l-w` didn't close it (the window opened from the serial line isn't at the front).
