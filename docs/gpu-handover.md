# The GPU: handover

7 Dec 2026, brought up to date 8 Dec 2026. For the next session, to make GS/OS 64 draw with the GPU.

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

## Where it stands (8 Dec 2026)

- **Steps 1 to 4 are done and tested** (`docs/gpu-spec.md`, "The order to build it"): the kernel's `GS_CALL_GPU` and the QEMU hardware layer, Foundry, the window server stacking windows with the GPU, and games drawing with it.
- **The window server** draws with the GPU by default ("Draw with the GPU" in System Settings, Graphics). With it off, or with no GPU, everything is drawn by the CPU as before.
- **Games:** Oceanus and Rex Rocket draw through the Toolbox's GPU framework (a GPU painter, layers, kept pictures, frames as fast as the screen takes them). Their own drawing went from 5 to 19 ms a frame to under 1 ms most frames (2 to 3 ms when Oceanus scrolls). Each window is lent to the window server, so nothing is copied. **How to write a new game this way: `docs/gpu-spec.md`, "Games on the GPU".**
- **On the 3D QEMU** the frame rate (about 40 a second) is set by the window server's own 12 ms "show", not the games.
- **The temporary timing code is gone** (8 Dec 2026): a normal build has no `OCEANUS_TIMES`, `REX_TIMES`, `times.h`, "OCT" prints or kernel counter access. To time a game again, measure with Frame Times, or bring `times.h` back from git history (before 8 Dec 2026) in a build of its own.
- **Known, not fixed:** switching the window server to the CPU while a GPU game is open ends the game (Bit 4, "Found, not ours"). GS Edit sometimes shows its last key only when the next comes (Frame pacing, "Found, not ours").
- **Step 7, Ink's GPU engine, built overnight 8 Dec 2026** (beside step 6, by another session): Foundry's 2D batched, any `ink_` call drawn by the GPU through the frame's canvas (`f->ink`), Rex Rocket and Oceanus' panels moved over. Tested; not yet seen by Paul or committed. See "Step 7", below.
- **Next (decided, Paul, 8 Dec 2026): step 6, 3D,** for Oceanus phase 4 (the fly-through, the Doom test bed), on the 3D QEMU. The Pi (step 5) after. Later, games' own shaders through Foundry (Paul, 7 Dec 2026).
- **Pi 400:** not started. Its GPU is the VideoCore VI: a 3D engine (V3D 4.2) and a display pipeline (the HVS) that can stack layers ("planes") itself.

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

Decided (Paul, 7 Dec 2026): **A, GPU by default, with a switch.** "Draw with the GPU" in the badge menu (item 4, shown only with a GPU), next to Frame Times. Later the same day (Paul): both moved to System Settings, Graphics: "Draw with the GPU" (`draw with gpu`, on by default; greyed with no GPU; turning it off asks first) and "Show Frame Times" (`frame times`). Task Manager's Activity tab always has its GPU row: the busy bar, or "None found". **`make run` on the Mac is now 3D by default** (Paul, 7 Dec 2026) whenever `~/opt/qemu-3d` is built; `make run GPU=2d` gives the Cocoa window back. Test scripts that use VNC (`-display none -vnc ...`) must pass `GPU=2d`: the GL device needs the SDL window.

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
3. **Then move the next biggest cost** to the GPU: the lamp glows and moving parts. Done and tested (below).
4. **Rex Rocket's sprites,** the same way. Done and tested (below), and its title made cheaper (8 Dec 2026).
5. **Docs,** and the timing code taken out. Done (8 Dec 2026, below).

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

### Bit 2: Oceanus in layers, done and tested (7 Dec 2026)

Decided (Paul, 7 Dec 2026): every window is drawn through the Toolbox, and GPU drawing is a **Toolbox framework every game uses**, made for the fastest frame. The Toolbox runs each frame (A); games get layers sent to the GPU only where they changed; frames are drawn as soon as a picture is free, with the game's clock kept apart (A, not done yet: Oceanus still asks for a frame on its 33 ms timer). Claude makes the smaller technical choices from here, and writes them down here.

**Foundry** (add-only):
- `foundry_clip(rect)`: the scissor. A second rasteriser with the scissor bit (bit 14), and `SET_SCISSOR_STATE` (15): start slot, then `minx | miny << 16`, `maxx | maxy << 16`, in dots, top down (checked: buildings clip at the view's edges). Each frame starts unclipped.
- Kept pictures (`userland/foundry/kept.c`): `foundry_keep(w, h, &k, &row)` gives clear dots to draw on with Ink, `foundry_kept_done`, `foundry_draw_kept(&k, &to, opacity)`, `foundry_forget_kept()`. Packed by shelves into 1024 x 1024 sheets (one share and one GPU picture each, at most 16), a dot of room round each. Why: a share each would hit the 64-shares limit.

**Toolbox** (`userland/toolbox/gpu.c`, new; `toolbox.h` "Games: drawing with the GPU"):
- `tb_set_gpu_painter(w, paint)` (call before the window is first shown; false with no GPU), `tb_window_on_gpu`, `tb_new_layer(w, TB_LAYER_KEPT | TB_LAYER_SOLID)`, `tb_layer_canvas`, `tb_layer_changed(l, x, y, w, h)` (dots), `tb_draw_layer(l, opacity)`, `tb_dispose_layer`. The game keeps its Ink painter: it's used whenever the GPU isn't.
- Layers are window-sized shares, split into 64-dot tiles. Kept layers keep their dots: only marked tiles are sent. Redrawn layers are cleared at the frame's start wherever they were drawn last frame, and a tile is sent only if its hash differs from what the GPU has. Tiles to send are joined into runs along each row, and equal runs down the rows into one rectangle.
- Hooks in `graphics.c` (small, add-only): `gpu_pic[2]` and `ws_cpu` in `struct tbg_window`; pictures made in `open_window` (before the first show) and again after `gs_window_resize`; dropped in `close_window`; `paint()` takes the GPU path when the window server draws with the GPU; `take_news` reads `WS_FREE_GPU`. `tb_window` gained `gpu_paint` and `layers` (`tb_private.h`); `tbg_forget` frees the layers.

**Window server** (one line, add-only): `WS_FREE`'s `y` is `WS_FREE_GPU` when it draws with the GPU (`windowserver.h`). Why: when it draws with the CPU it reads the window's memory, so the Toolbox must draw with Ink then. Without this, a GPU game's window would be black with "Draw with the GPU" off.

**Oceanus** (`paint_gpu` and `paint_map_gpu` in `oceanus.c`; `paint` unchanged): four layers. Ground (kept, solid; drawn again only when the view moves, zooms, or a pad changes: `ground_pads()` split out of `ground_draw`). Lake ripples as GPU fills. Buildings as kept pictures (`sm_on_gpu`, `sm_draw_gpu` in `smooth.h`; forgotten and kept again at a new zoom). Live (redrawn: moving parts, markers, lamps). The night as one GPU fill. Lights (redrawn: glows, overlay, blasts, the ghost). The haze as GPU fills. UI (redrawn: zoom buttons, legend, bars, panel, whole map, title). `mix` and `sm_blit` now keep a dot's see-through-ness (no change on solid dots). One known difference: every building's moving parts go over every building (paint does one building at a time).

**Tested** (3D QEMU, hvf, 2560 x 1440, Oceanus full screen, the night colony from `build/oceanus-tests/t-night.img`; runner and steps in `build/gpu-tests/oc/`):
- GPU frame and CPU frame (window server set to the CPU) match: 0.1% of dots differ, all haze, moving parts and numbers that changed. Close-ups identical.
- With the window server on the CPU, Oceanus draws with Ink by itself (the WS_FREE flag).
- Resizing (zoom box both ways) and quitting 3 times: right pictures, free memory 378 MB each time, no crash, no "Unknown opcode" or "Illegal".

**Frame Times** (night, normal speed; Oceanus' own times from a temporary build, see below):

| | Before (Ink) | After (layers) |
|---|---|---|
| Oceanus paint, still | 5.5 to 6.5 ms | 4.9 to 5.5 ms |
| ground | 0.7 to 1.1 | 0.01 |
| buildings | 0.5 to 0.6 | 0.005 |
| moving parts (live layer) | 0.6 to 0.7 | 1.9 to 2.6 |
| night and glows (lights layer) | 3.0 to 3.8 | 2.1 to 2.4 |
| panels (ui layer) | 0.3 to 0.4 | 0.7 to 0.8 |
| Oceanus paint, scrolling | 4.4 to 7.5 | 2.8 to 5.8 (ground 1.1 to 2.7) |
| Window server | 30 a second, draw 3, show 13, slowest 20 to 27 | 30 a second, draw 0, show 13, slowest 17 |
| With the window server on the CPU | | 12 to 14 a second (Oceanus on Ink) |

"Show 13 ms" is the window server's own cost of putting the screen up on the 3D QEMU (step 3 measured the same with no game), not Oceanus. The window server's "draw 3 ms" was it sending Oceanus' whole window to the GPU each frame; lending removed it. The frame rate is still 30: Oceanus' timer.

What the numbers say for bit 3: the ground is no longer the biggest cost when still (it's only drawn when the view moves). The biggest are the live and lights layers: drawing moving parts and glows with Ink every frame, then clearing, hashing and sending their tiles.

**Temporary, taken out 8 Dec 2026 (Bit 5):** `-DOCEANUS_TIMES` only (its own `BUILD=build/octimes`): `userland/apps/oceanus/times.h` and the `OT_` marks in `oceanus.c`; the kernel lets programs read the counter (`timer.c`) and prints log lines starting "OCT", and program crashes, on the serial line (`log.c`). A normal build has none of it.

**Testing tips:** Frame Times and "Draw with the GPU" are now in the person's `Settings/System Settings.ini` (`frame times = on`, `draw with gpu = off`). The window server reads it again when the front window changes, so copy it in from the serial line before opening the program (`build/gpu-tests/oc/steps-f.py`). `LOADER=<path>` makes `desk3d.py` boot another loader.

**Decided, Paul, 7 Dec 2026): bit 3 is A, glows and moving parts on the GPU** (not the ground: it only costs while scrolling). Lamp glows become kept pictures the GPU fades (opacity for the night's darkness); then the moving parts. Measure before and after with the timing build, as for bit 2.

### Bit 3: glows and moving parts on the GPU, done and tested (7 Dec 2026)

Decided (Paul, 7 Dec 2026): **A, Foundry turns pictures**, so blades turn smoothly as on Ink and every game gets turning sprites (not animation frames drawn ahead, not Ink).

**Foundry** (add-only):
- `foundry_picture_turned(pic, from, to, opacity, turn)` and `foundry_draw_kept_turned(&k, &to, opacity, turn)`: turned by `turn` radians, clockwise on screen, round the middle of `to`. A second vertex shader (`vs_turned_text`): CONST[0] the middle and the turned x axis, CONST[2] the turned y axis, in clip space (worked out on the CPU, so the axes allow for the target not being square); a corner is middle + (2fx - 1) x axis + (2fy - 1) y axis. Foundry binds whichever vertex shader the next shape needs (`bound_vs`). Turn 0 is the plain rectangle path.
- Fix: `foundry_kept_done` now sends the picture's ring of clear room too. After `foundry_forget_kept` the GPU still held the old pictures' dots in the gaps, and smooth stretching or turning picked them up: a dotted line round each turned blade after a zoom.

**Oceanus** (`smooth.h`, "Moving parts and glows on the GPU"; `paint_map_gpu`):
- Sprites: `struct sm_sprite`, `sm_sprite_keep` (drawn once with Ink into a kept picture at the current size, centred in a box of whole points; kept again when `sm_gen` goes up), `sm_sprite_draw` (moved, stretched, turned, faded; smooth sampling only when stretched or turned).
- Kept: 5 glows (the lamps' and blasts' colours, radius 20 points, stretched to each lamp; the GPU fades them by the darkness), the flame (stretched by `sm_flicker`), pyro and reactor cores (faded by their pulse), the turbine's blades and their shadow (turned), its hub, a dust puff and a gas puff (stretched and faded), the tunnel lamp (night and day), and the trouble lights (one per colour).
- `sm_sprites_ready` keeps them all each frame (nothing to do unless the size changed); if one has no room on the GPU, Oceanus draws them with Ink as in bit 2.
- Each building's moving parts are now drawn straight after it, as `paint` does (bit 2's known difference is gone). The chosen building's outline is 4 GPU fills.
- Frost stays on Ink in the live layer (each building's is different, and it doesn't move). `sm_frost` split out of `sm_live`; `lamp_glow` split out of the lamps loop.
- One small difference from `paint`: an overlay goes over the blasts (they're drawn by the GPU before the lights layer).

**Tested** (same setup as bit 2; `build/gpu-tests/oc/mkdisk.sh <img>` now makes the timing build and a fresh disk with the colony and settings files in Common; runs `run-p.py` before, `run-q.py` after, `steps-z.py` for zoom and quit):
- GPU against CPU frame: 0.25% of dots differ, the same as before bit 3 (the moving parts at different moments). Night glows and blades look the same side by side.
- At the map's 3x zoom: sprites kept again at the new size, blades turned and sharp, no edge lines (after the fix).
- Opened, zoomed, resized and quit twice: free memory 378 MB each time, no crash, no "Unknown opcode" or "Illegal".

**Times** (night, normal speed, 2560 x 1440 full screen):

| | Before bit 3 | After bit 3 |
|---|---|---|
| Oceanus paint, still | 4.8 to 5.2 ms | 0.5 to 0.8 ms |
| moving parts (live) | 1.9 to 2.0 | 0.02 |
| night and glows (lights) | 2.1 to 2.3 | 0.002 |
| panels (ui layer) | 0.7 to 0.8 | 0.45 to 0.7 |
| Oceanus paint, scrolling | 3.0 to 7.5 (ground 1.4 to 2.6) | 1.8 to 2.8 (ground 1.1 to 1.7) |
| Window server | 29 to 31 a second, draw 0, show 12 to 15, slowest 18 to 27 | the same |

The window server's numbers don't move: the frame rate is Oceanus' 33 ms timer, and "show" is the 3D QEMU putting the screen up. The biggest costs left are the ground while scrolling and the ui layer.

### Bit 3, part 2: the ground scrolls on the GPU (7 Dec 2026)

Decided (Paul, 7 Dec 2026): **C, the ground while scrolling next**, and **A, as a scrolling layer in the Toolbox** every scrolling game can use (not ground tiles on the GPU in Oceanus only).

**Toolbox** (`gpu.c`, add-only; `toolbox.h`): `TB_LAYER_SCROLL`, `tb_scroll_layer(l, &view, x, y)`, `struct tb_layer_part`, `tb_layer_part(l, &part)`. The layer is a picture the size of the view that wraps round, in the game's "world" dots: world dot (x, y) is at (x mod width, y mod height). When the view moves, the Toolbox lists the strips that came into view (and whatever `tb_layer_changed` marked, in window dots as usual) as world rectangles, cut where the picture wraps; the game draws each part into the canvas it's handed; each part is sent as the next is asked for. `tb_draw_layer` draws the view in up to four pieces. Choices: the ring is the view's size, not twice it (enough: the strips that come in use the room the ones that left freed); at most 16 parts waiting, more is all of it; a jump of a whole view or more, a new size or a new scale is all of it. Scrolling layers are sized in `tb_scroll_layer`, not with the window (`tbgpu_paint` skips them); `tb_layer_canvas` gives NULL for one. `painting_scale` keeps the frame's dots per point. No change to the window server or the rest of the Toolbox.

**Oceanus:** the ground layer is `TB_LAYER_SCROLL | TB_LAYER_SOLID`, world dots = map points times D, so the view's top left is `(cam_x * D, cam_y * D)`. `ground_part` points `dots`, `ox`, `oy` and the clip at each part and calls `ground_draw` for its tiles. All of it is drawn again at a new zoom or map, a pad change or a fresh window (`ground_gen`). The room round the game is now one GPU fill under everything (it was in the ground layer).

**Tested:** GPU against CPU after scrolling right and left: 0.24% of dots differ (the same as before). No seams mid-scroll. Zoom (3x), resize, quit and open again twice: right pictures, 378 MB free each time, no crash.

**Times:** scrolling, ground 1.0 to 1.8 ms (averaged over 10 frames, so 1 or 2 scrolled frames of about 10 ms each); before, 1.1 to 2.6. Copying and sending the whole view was the smaller part. The bigger part is drawing the ground tiles that come into view: `gd_colour` for every dot of each new tile (an arrow press moves 3 tiles: about 100 new tiles at 1x).

**Next (decided, Paul, 7 Dec 2026): A, draw ground tiles ahead.** In spare time each frame, Oceanus draws a few ground tiles in a ring round the view into its tile cache (`gd_tile`, `ground.h`), so scrolling only copies tiles already drawn. It looks the same. Measure scrolled frames on their own, not only the 10-frame averages. Not now: the ground recipe as a GPU shader. **Later, Paul wants a shader framework** (games' own shaders through Foundry, for dynamic things); the ground could move to it then. After A: frame pacing (draw as soon as a picture is free, the game's clock kept apart), then Rex Rocket's sprites (bit 4), then docs (bit 5); take the timing code out at the end of step 4.

### Bit 3, part 3: ground tiles drawn ahead, done and tested (7 Dec 2026)

Decided (Paul, 7 Dec 2026): **A, a fixed 2 ms each frame** until the ring is full (not all the spare time, not only while still).

**Oceanus only** (`ground.h`, `oceanus.c`; no change to the Toolbox, window server or kernel):
- `ground_view(cam_x, cam_y, vw, vh, ring)`, called by both paints (`draw_map_view` and `paint_map_gpu`) before the ground is drawn: notes the tiles in view and keeps `ring` tiles round them. The ring is `ground_ring()`: an arrow press moves `T * 3 / mz` points, so 3 tiles at 1x, 2 at 2x, 1 at 3x.
- Room is sized for the biggest the view and ring can be wherever the view is (`(vw / T + 2 + 2 ring)` by `(vh / T + 2 + 2 ring)`, a quarter more for slack), so moving never makes room again. That would forget every tile. About 14 MB at 1x, 2560 x 1440 (it was about 12). With no room for the ring, it's off and the cache works as before.
- `gd_pick`: a new tile takes a slot that is free or far from the view first. Tiles in the ring are never pushed out by the ones coming into view. Otherwise it falls back to the old rule (any slot not drawn this frame).
- `ground_ahead(ms)`: draws the ring's tiles that aren't kept, nearest the view first (ring 1, then 2, then 3), checking `gs_uptime` before each tile and stopping once `ms` have gone. Tiles look the same whenever they're drawn: only the time changes. Off until `ground_pads` has set a new map up.
- When: straight after each paint. After asking for a frame, the main loop asks `tb_next_event` with no wait; the Toolbox paints first, then gives `TB_EVENT_NONE`, and Oceanus draws ahead for 2 ms. Only while playing and not showing the whole map. `gs_uptime` counts real milliseconds (no kernel change needed).

**Tested** (3D QEMU, hvf, 2560 x 1440, full screen, night colony):
- GPU against CPU (`run-r.py`, after scrolling, paused): 0.27% of dots differ, the same as before. Before against after: the same view; 99% of the dots that differ are 1 level apart (the night's shade at a slightly different moment), the rest moving parts and numbers.
- 3x zoom, scrolled right and left: right picture, no seams. Opened, zoomed, scrolled, resized and quit twice: 378 MB free each time, no crash, no "Unknown opcode" or "Illegal".

**Times** (Oceanus' own; "scrolled" are frames in which the ground layer drew new parts, on their own; "before" is the timing build with drawing ahead turned off, `mkdisk0.sh`, `-DOT_NO_AHEAD`):

| | Before | After |
|---|---|---|
| 1x scrolled frame, paint | 11 to 15 ms | 2.1 to 2.8 ms |
| 1x scrolled frame, ground | 10 to 14 | 1.2 to 1.7 |
| 1x slowest scrolled frame | 17 to 94 | 3.2 to 4.1 |
| 3x scrolled frame, paint, into new ground | 10.3 | 1.7 to 4.0 |
| 3x scrolled frame, paint, back over kept ground | 3.0 to 3.3 | 2.2 to 3.1 |
| drawing ahead, average a frame | 0 | 1.1 to 2.2 while scrolling, 0 when the ring is full |
| still frame, paint | 0.6 to 0.9 | 0.6 to 1.0 |
| Window server | 30 a second, show 13 to 17 | the same |

What's left in a scrolled frame (about 1 to 2 ms of ground) is copying kept tiles into the strip and sending it to the GPU. The slowest times are wall clock on a QEMU with one CPU: they include the window server running in between (its 13 ms "show") and QEMU pausing for screenshots, so a single "ahead" can read 13 ms though its own work is 2 ms.

**Temporary, taken out 8 Dec 2026 (Bit 5)** (as well as bit 2's list): `OT_SCROLLED`, `OT_AHEAD` and the "max" and "scrolled" figures in `times.h`; `OT_NO_AHEAD` in `ground_ring()` (`oceanus.c`). Test helpers (not in the source): `build/gpu-tests/oc/mkdisk0.sh` (the "before" build, `build/octimes0`) and `steps-z3.py` (`steps-z.py` with scrolling at 3x).

**Next:** frame pacing (draw as soon as a picture is free, the game's clock kept apart), then Rex Rocket's sprites (bit 4), then docs (bit 5).

### Frame pacing, done and tested (7 Dec 2026)

Decided (Paul, 7 Dec 2026): **A, a frame event**. A game calls `tb_want_frames(window, true)` and gets `TB_EVENT_FRAME` whenever the window can take its next frame (not the painter called again, not a faster timer).

**Window server** (small, add-only, `windowserver.c`): a picture shown over is handed back (WS_FREE) **after the screen has been drawn** with the new one, not when the SHOW letter comes. Before, a program drawing as soon as a picture was free would have run flat out, with most frames never reaching the screen. Now "free" means the screen is ready for more, so drawing as soon as one is free is paced by the screen. `struct window` gained `free_due` and `free_pair` (the pair it belongs to, so a note about an old pair is still ignored); `send_frees()` runs after `paint()` at the end of each turn of the main loop, whether or not anything was drawn; a resize's first SHOW forgets it (the old pair's). Every program gets its picture back a little later (one screen drawing); nothing else changes. `windowserver.h` says so (step 3 of "how a window works").

**Toolbox** (add-only):
- `toolbox.h`: `TB_EVENT_FRAME` (last in the list), `tb_want_frames(w, on)` (false with no desktop), and "Games: frames" (how to use it, and to keep the game's clock apart: move it on by real time).
- `gpu.c`: `tb_want_frames`, `tbgpu_frame`: for a window that wants frames, is shown, and has a picture free, a FRAME if a picture came back since its last one; if a frame isn't answered (paused, in the background), one every 100 ms (`FRAME_IDLE_MS`) until one is, so frames never stop.
- `event.c`: `next_event` asks `tbgpu_frame` after painting (so the picture just asked for is on its way first), and sleeps no longer than its wait.
- `graphics.c`: `tbg_frame_free`; in `take_news`, a picture coming back for a window that wants frames sets `frame_due` and wakes `tb_next_event` (`TBX_NOTHING`). Without that, `tbg_wait` painted and went back to sleep, and frames stopped until the next key.
- `tb_private.h`: `want_frames`, `frame_due`, `frame_at` in `tb_window`.

**Oceanus**: `tb_want_frames(window, true)`; a FRAME for its window does what its 33 ms timer did (the colony's clock was already real time, capped at 250 ms a step). The timer stays only when there's no desktop. The reports window is redrawn every 500 ms by time (it was every 15 frames).

**Tested** (3D QEMU, as before):
- Oceanus: GPU against CPU 0.26% of dots differ (the same). Zoom, 3x scroll, resize and quit twice: right pictures, 378 MB free each time, no crash. With the window server on the CPU it's paced too (37 to 38 a second).
- GS Edit types and Rex Rocket (still on its timer) animates as before.

**Times** (night, 2560 x 1440):

| | 33 ms timer | Paced |
|---|---|---|
| Frame Times, still | 30 a second, show 12 to 15, slowest 18 to 27 | 37 a second, show 12, slowest 17 |
| Frame Times, scrolling | 30 a second | 30 a second, slowest 34 |
| Oceanus, frames a second (its own count) | 30 to 33 | 34 to 39 |
| Oceanus paint, still | 0.6 to 1.0 ms | 0.75 to 0.9 ms |
| Scrolled frame, paint | 2.1 to 2.8 ms | 1.6 to 2.8 ms (one window of 100 frames: 7) |

Why 37, not 60: the window server's "show" is 12 ms of its own on the 3D QEMU, and the QEMU has one CPU, so the game's frame, the drawing ahead and the window server's drawing take turns. The QEMU's own display may also wait for the Mac's screen. Times while scrolling vary more than before: the Mac was busy (load average 22 to 27) during some runs, and on one CPU the window server's 12 ms can land in the middle of Oceanus' work, which wall-clock times count.

**Found, not ours:** GS Edit sometimes shows the last two keys typed only when the next key comes (typed "hello pacing", saw "hello paci" 2 seconds later). It happens the same with the window server handing pictures back at once (checked with a build that does), so it was there before frame pacing.

**Next:** Rex Rocket's sprites (bit 4), using frames too; then docs (bit 5); take the timing code out at the end of step 4.

### Bit 4: Rex Rocket on the GPU, done and tested (7 Dec 2026)

Decided (Paul, 7 Dec 2026): **A, each tile is a GPU sprite every frame** (not a scrolling layer: Rex's camera moves almost every frame, and acid, belts, doors and the exit animate). It looks the same.

**Rex Rocket only** (`rexrocket.c`, "Drawing with the GPU" and `paint_gpu`; no change to the Toolbox, window server, Foundry or kernel). Choices (Claude's):
- **One drawing code for both painters.** `paint_gpu` runs the same `draw_play`, `draw_title` and so on as `paint`. In a GPU frame, `draw_at` draws a kept picture with the GPU and `shade`/`box` become GPU fills; what only Ink draws (text, rounded boxes, sparks, the Boombox's ring, the Arc Glove's spark) goes into a redrawn see-through layer. Before the GPU draws over something Ink drew, that layer is stacked (`tb_draw_layer`, marked only where Ink drew, from the canvas's changed box) and Ink moves on to the next of 3. So the order, and the picture, are the same as Ink's. With the 3 used up, Ink draws the rest into the last; a picture with no room on the GPU is drawn by Ink into the layer.
- **Kept pictures** (`keep_look`): each look, at each size (1x, 2x) and each way it's drawn (flipped, upside down, white), is drawn by Ink once at the window's scale, exactly as `draw_at`'s cache is, then kept with `foundry_keep`, only when first drawn. One bigger than 1000 dots (the sky and the two city layers at most sizes, the logo) gets a GPU picture and share of its own instead of a sheet, dropped at a new scale or theme (sheets are never freed, so big ones would use up the 16 at each resize). All forgotten and kept again at a new scale.
- **The bar** is a kept layer (`TB_LAYER_KEPT`), drawn by Ink again only when what it shows changes (health, score, cards, weapon, charge, batteries, level, a blink, the size), and stacked last: at sizes where the scale rounds, the play area reaches a dot into the bar, and Ink's bar covers it.
- **The room round the game** is one black fill; everything else is clipped to the game's area (`foundry_clip`), as `paint`'s black edges cut it. The belt's arrows clip to their tile the same way.
- `over` and `mix_in` keep a dot's see-through-ness (no change on solid dots, so `paint`'s picture is byte for byte the same: checked with the harness at 3 sizes).
- **Frames:** `tb_want_frames`; a FRAME for its window does what the 16 ms timer did. The steps are still 1/60 s by real time (capped at 100 ms behind). The timer stays only with no desktop.
- The harness (`tools/rexrocket/game.h`) has stand-ins for the new Toolbox and Foundry calls; it only ever draws with `paint`.

**Tested** (3D QEMU, hvf, 2560 x 1440; Rex's window 1920 by 1200 dots, scale 6; full screen 2560 by 1376, scale 6.4):
- GPU against Ink at the same moment (paused, Boombox ring, speech bubble and overlay showing; the timing build's stage 0 draws everything with Rex's own Ink code into a layer): 11 to 15% of dots differ, none by more than 2 levels (the GPU's blending rounds differently), at both sizes.
- Opened, played, zoomed to full screen and back, quit: 378 MB free before and after. Started with the window server on the CPU: Ink draws it, 448 MB free after, as before. No crash.
- The harness's 4 scripts pass under the address and undefined-behaviour checkers (built on the Mac with `-D_POSIX_C_SOURCE=200809L`, which hides the Mac's own `strlcpy`).

**Times** (Rex's own, normal size; "before" is Ink with the window server on the GPU):

| | Before (Ink, 16 ms timer) | After (GPU, paced) |
|---|---|---|
| Rex paint, playing, still | 8.2 to 8.8 ms | 0.015 to 0.02 ms (0.5 with a speech bubble) |
| backdrop | 6.6 to 7.0 | 0.004 |
| tiles | 0.85 to 0.88 | 0.005 |
| robots, Rex, shots | 0.15 to 0.25 | 0.002 to 0.12 |
| bar and text | 0.55 to 0.95 | 0 (0.3 to 0.9 in a frame where it changes) |
| Rex paint, running | 8.0 to 11.4 | 0.03 to 1.8 (the most with a bubble and the Boombox) |
| Rex paint, full screen, running | | 0.015 to 1.5 |
| Title | 17 to 19 | 4.0 to 5.2 (lots of text, through layers) |
| Rex frames a second | 39 to 40 | 39 to 43 |
| Window server | 38 a second, draw 2, show 12, slowest 21 to 25 | 41 to 43 a second, draw 0, show 11 to 12, slowest 18 to 25 |
| Window server on the CPU (Rex on Ink) | 18 a second, draw 39 | 19 a second, draw 37 (the same) |

Each piece, moved one at a time (timing build stages, playing): everything Ink into a layer 3 to 24 ms (sending most of the window each frame); backdrop on the GPU 3.7 to 4.5; tiles too 0.7 to 0.9; robots, Rex, shots and boxes too, with the bar kept, 0.02 to 0.3. The window server's "draw 2 ms" was it sending Rex's whole window to the GPU each frame; lending removed it. As for Oceanus, the frame rate is the window server's 12 ms "show" on the 3D QEMU, not the game.

**Found, not ours:** switching the window server from the GPU to the CPU **while a GPU game is open** ends the game, with no crash report (Rex Rocket and Oceanus both; free memory goes back to the CPU level at once). Seen when the front window changes after `draw with gpu = off` is copied in. A game opened with the window server already on the CPU is fine. For whoever works on the Toolbox or window server.

**Temporary, taken out 8 Dec 2026 (Bit 5)** (as well as bit 2's and 3's lists): `-DREX_TIMES` only: `userland/apps/rexrocket/times.h`, the `RT_` marks in `rexrocket.c`, the `part` and `stage` fields of `g` and the '9' key in `input` (the next set of parts on the GPU). Built with `-DOCEANUS_TIMES` too (its own `BUILD=build/rrtimes`), for the kernel's temporary bits; its lines start "OCT rr", and it's quiet while paused.

**Testing tips:** helpers in `build/gpu-tests/rr/` (not in the source): `mkdisk.sh` (the timing build and a fresh disk), `run.sh <name> <steps> "<modes>"`, `desk3d-rr.py` (`desk3d.py` with its own monitor socket, so it can't clash with another session's run), `cmp.py` (dots that differ in a box), `steps-p.py` (title, still, running; GPU then CPU), `steps-q.py` (each stage), `steps-v.py` (GPU against Ink paused, zoom both ways, quit, then a CPU run). Rex Rocket takes about 20 s to open the first time (135 pictures). A key sent last can reach the game only with the next event (the GS Edit delay, above): send P, then a click. The window server reads `System Settings.ini` again only if its time changed, so the GPU and CPU copies are added to the disk 2 s apart; and only when the front window changes. Typing on the serial line while "OCT" lines print can break the command.

**Decided (Paul, 7 Dec 2026), done 8 Dec 2026 (below):** first make Rex Rocket's title screen cheaper (B): its text, which only changes with the blinking "PRESS SPACE TO ROCK", into a kept layer drawn again only when it changes, so the title costs near 0 instead of 4 to 5 ms; measured before and after, checked against Ink. Then docs (bit 5); then take out the timing code (end of step 4).

### Rex Rocket's title, cheaper: done and tested (8 Dec 2026)

**Rex Rocket only** (`rexrocket.c`; no change to the Toolbox, window server, Foundry or kernel). Choices (Claude's):
- The title's words go into the bar's kept layer (the bar isn't on the title, and the layer is window-sized, so no new memory). Everything else on the title was already the GPU's: the scrolling backdrop, the shading, the logo, Rex and the walker, the boxes.
- The words are drawn last (`draw_title_words`, after the bottom box). None of them is over anything drawn after it before, so Ink's picture is byte for byte the same (checked with the harness at 5 sizes, both blink states), and on the GPU the kept layer can go on top.
- The kept layer has two parts (`keep_part`), each with its own key and the box it drew last: Ink draws a part again only when its key changes, after clearing that box. While playing: the bar, and nothing. On the title: the still words (key: the size), and the blinking line (key: the size, or empty when it's off). So a blink redraws and sends only "PRESS SPACE TO ROCK". Why: a kept layer sends every marked tile (only redrawn layers compare them), and with all the words in one part a blink cost 7 to 12 ms.
- `draw_bar_gpu` now uses the same parts; `g.bar` became `g.top` (the kept layer's painter to go on last).
- Not done: the end screen ("NEON CITY IS SAVED") is built the same way and still draws its words through redrawn layers. It's seen once per game, so it was left; the same change would do it.

**Tested** (3D QEMU, hvf, 2560 x 1440, Rex's window 1920 by 1200):
- The title on the GPU against Ink (the timing build's stage 0, with all the words in one part) at the same size: the bottom strip (words over the box) identical; the rest the same by eye (the backdrop scrolls, so it can't be compared dot for dot).
- With two parts (the normal build, `build/gpu-tests/final`): both blink states right, the line cleared when off; full screen (system key and M) and back on the title; into play, the words gone and the bar right; quit. 378 MB free before and after; on the CPU, 448. No crash.
- The harness's 4 scripts pass under the address and undefined-behaviour checkers.

**Times** (Rex's own, the title, GPU):

| | Before | All the words kept | Two parts (now) |
|---|---|---|---|
| Rex paint, a frame | 5.0 to 8.2 ms | 0.29 to 0.46 ms | 0.04 to 0.1 ms |
| Slowest frame (a blink) | 22 to 32 ms | 7 to 12 ms | 1.2 to 2.6 ms |
| Rex frames a second | 28 to 32 | 38 to 41 | 38 to 43 |

("Before" was 4.0 to 5.2 ms in bit 4; the Mac was busier on 8 Dec.)

### Bit 5: docs, and the timing code taken out (8 Dec 2026)

**Taken out** (all of Bit 2's, Bit 3 part 3's and Bit 4's lists): `userland/apps/oceanus/times.h` and `userland/apps/rexrocket/times.h` deleted; every `OT_` and `RT_` mark; `OT_NO_AHEAD` in `ground_ring()`; `g.part`, `g.stage` and the '9' key in Rex Rocket; the kernel's counter access (`timer.c`) and its "OCT" prints (`log.c`). Searched afterwards for `OCEANUS_TIMES`, `REX_TIMES`, `OT_`, `RT_`, `times.h`, `OCT` and `cntkctl`: none left (GS BASIC's month names aside). The test helpers in `build/gpu-tests/` still pass the old flags; they now do nothing, and no "OCT" lines print.

**Docs:**
- `docs/gpu-spec.md`: "Where it stands", and **"Games on the GPU"**: the pieces, a game's shape, what goes where, rules learned, testing, numbers. Written so a new game can be made from it.
- `toolbox.h`: the "Games: drawing with the GPU" note on which tiles are sent was wrong for kept layers (they send every marked tile); fixed, and it points to the spec. Comment only.
- `foundry.h`: games use Foundry inside the Toolbox's painter (no `foundry_frame` there); kept pictures' room (16 sheets of 1024 by 1024, NULL when full); fill colours stay straight. Comments only.
- `docs/toolbox-spec.md` (the graphics back end), `docs/rexrocket-spec.md` (the title's words) and `docs/oceanus-handover.md` (Oceanus on the GPU): a line each.

**Last check** (a normal build in its own `BUILD=build/final`, a throwaway disk; `build/gpu-tests/final/run.sh`, steps in `steps-final.py`): Oceanus and Rex Rocket opened, played and quit on the GPU ("draw 0 ms") and then on the CPU; Rex's title zoomed both ways on the GPU. Rex's window opens smaller there than in the `rr` runs: click inside it (540, 400), and zoom with the system key and M. Free memory 378 MB on the GPU and 448 on the CPU before and after each, no crash. `hard-disk.img` wasn't rebuilt: it was in use.

Step 4 is finished.

## Step 7: Ink's GPU engine (planned and built 8 Dec 2026)

Built at the same time as step 6 (3D), by another session. The split and the rules between the two are Paul's (8 Dec 2026): this step owns Ink's GPU engine, its Toolbox side, Foundry's 2D (`foundry.c`, the 2D part of `foundry.h`, new 2D shaders), and moving Oceanus' 2D painter and Rex Rocket over, last. Step 6 owns the kernel's GPU code, `foundry3d.c`, `foundry_private.h`, the 3D part of `foundry.h` and the fly-through. Kernel needs go to Paul.

**The goal.** Today a game's GPU painter draws text, panels and shapes with Ink into window-sized layers, then sends the tiles that changed. That is most of a frame's cost, and the order rules (Rex's `gpu_op`) are easy to get wrong. With the engine, the same `ink_` calls in the GPU painter become GPU draws, one after another in the frame, mixed freely with kept pictures and 3D. No layers, nothing sent but what's new.

**How Ink reaches the GPU.** An `ink_canvas` gets a GPU mode. In the GPU painter the Toolbox hands the game one (see "The frame", below), and every `ink_` call on it goes to the engine instead of into dots. The game's code doesn't change between its two painters: the same calls, a different canvas.

**How each kind of drawing is done:**
- **Rectangles, rounded rectangles, circles** (`ink_rect`, `ink_round_rect`, `ink_circle`, `ink_fill`): a shader works out each dot's cover from the shape itself, so edges are smooth and nothing is sent but the numbers.
- **Text:** each letter is drawn by Ink once (as now) into a letter sheet, kept like kept pictures, and drawn by the GPU, tinted, as often as it's used. Kept per font, size and quarter-dot position, so letters land where Ink puts them.
- **Any other outline** (paths, lines, cut-outs, clips, SVG pictures): Ink works out the cover on the CPU as today, into a cover sheet, and the GPU tints it. A path drawn the same again (same shape, size and place in dots) uses its cover again.
- **Gradients:** a shader with the stops, over the cover.
- **Can't be done on the GPU:** reading dots back (`ink_dim`, `ink_take_changed`). In GPU mode these do nothing; the spec will say so.

Covers are one byte a dot (not four), so a sheet holds four times as much as a kept-picture sheet.

**Foundry's 2D, rebuilt.** One shader for "cover times colour" (with an optional gradient), one for the shapes, and the existing ones. Draws are batched: many rectangles or letters in one GPU call when they use the same sheet and shader. Object numbers stay below 200; surfaces and views stay at 1000 and up. Everything bound (shaders, blend, rasteriser, depth state, framebuffer) is cached, and the "forget what's bound" helper in `foundry_private.h` clears all of it, so 3D can bind its own between 2D draws. 2D's depth state has depth off, so 2D after 3D works with a depth picture attached. The helpers `foundry_private.h` names keep their meaning; if one must change, its uses in `foundry3d.c` change too, and Paul is told.

**The frame, and 3D.** `tb_set_gpu_painter` and `struct tb_gpu_frame` keep working as they are, so the fly-through draws 3D through them all along. The engine adds one field to `struct tb_gpu_frame`: the frame's Ink canvas (GPU mode). Added at the end, so nothing already built changes. Inside one painter call a game can then draw 3D, then Ink over it (a map, the score), then kept pictures, in any order: it is all one list of GPU commands, and Foundry forgets what's bound when it moves between 2D and 3D. That is how the engine hands a frame to 3D.

**Layers stay.** `tb_new_layer` and friends keep working, for what's still cheaper drawn once and kept (a big ground) and for games not moved yet.

**Bits, each tested before the next:**
1. Foundry's 2D rebuilt (batching, the bound-state cache and "forget what's bound", depth off), drawing exactly as today. Oceanus and Rex Rocket unchanged and still right.
2. Rectangles, rounded rectangles and circles on the GPU canvas. A test program draws the same picture with Ink and with the engine: the two compared dot by dot (1 or 2 levels apart at most).
3. Text, through letter sheets. Same test, with words in several sizes.
4. Paths, lines, cut-outs, clips, gradients and SVG pictures, through cover sheets. Same test.
5. The canvas in `struct tb_gpu_frame`, and the docs ("Games on the GPU").
6. Oceanus' 2D painter moved over, then Rex Rocket. Frame Times before and after.

### Built overnight, 8 Dec 2026 (Paul: "work on it during the night"). Not yet seen by Paul, not committed

**Bit 1: Foundry's 2D batched, done and tested.** `foundry.c` rebuilt. Every 2D draw is one rectangle; each rectangle's numbers go into the vertex shader's constants (5 sets of 4), and up to 48 rectangles that need the same shader, picture, sampler and blending go in one draw. Fragment shaders take everything from the vertex shader, none from constants. What's bound is remembered and bound again only when it changes. `fd_restore_2d` sends any batch waiting, then forgets all of it; the next 2D batch binds what it needs, framebuffer (no depth) and viewport included. `fd_words` sends any batch waiting first, so order is kept. `fd_view`, `fd_target` and `fd_flush` mean what they did. Told the 3D session; it re-ran `cubetest` on it: all dots right.
- **Found:** instancing fails on the Mac. virgl asks the Mac's OpenGL for `GL_ARB_draw_instanced`, the shader is refused, and every draw is dropped (a black screen: the window server uses Foundry too). So a batch is a plain list of triangles, 6 corners a rectangle, and the shader finds its rectangle from the corner's number.
- **Test:** the desktop, Oceanus (playing) and Rex Rocket (title, zoom both ways, playing) on the GPU, then the CPU (`build/ink-tests/run.sh steps-final.py`): all right; free memory the same as step 4's last check (378 MB on the GPU, 448 on the CPU); no virgl errors.

**Bits 2 to 4: Ink's engine, done and tested.** Different from the plan in three ways, all simpler and exact:
- Rounded rectangles and circles aren't shader shapes. Everything but `ink_rect` and `ink_fill` goes through one place in Ink, `fill()`, which works out each dot's cover as it always has and hands it to the engine as bytes. So the GPU's picture is Ink's picture to the level. `ink_rect` and `ink_fill` are a shader (`fd2_rect`) that works out each dot's share as `ink_rect` does.
- Text isn't letter sheets. `ink_text` makes a key from the font, size, words and place within a dot, and asks the engine before reading a letter. Kept words cost one draw.
- Gradients aren't a shader. Ink colours the dots on the CPU (premultiplied), and the engine keeps them as dots.
- Every shape has a key (a hash of its outline as the rasteriser will see it, from its corner; a gradient's also has its place and the gradient). The engine (`userland/foundry/inkgpu.c`) keeps covers in 1024-by-1024 sheets, four covers a dot (one a byte), and coloured dots in sheets of their own. At most 6 sheets (24 MB); when full, everything is let go after the GPU has finished with it. New covers are sent just before the command list that draws them (`fd2_on_submit`).
- `ink.h` gained engines (`struct ink_engine`, the canvas's `engine`); `ink_dim` does nothing on such a canvas. `foundry.h` gained `foundry_ink_canvas` and `foundry_forget_ink`. Foundry's own 2D insides for the engine are in `foundry_2d.h` (new, step 7's).
- **Test:** `inktest` (`userland/commands/inktest.c`, TEST ONLY, like foundrytest): one scene with rectangles at fractions of a dot, see-through ones, rounded rectangles, circles, lines, a cut-out, a fill within a track, two gradients, words at 14, 18 and 30 points, an SVG icon, a shape wider than a sheet, 60 small circles and a Foundry fill between Ink's calls. Drawn by Ink in memory and by the engine, then every dot compared: **no dot more than 2 levels apart, at scale 1 and 2, first frame and from kept shapes.** Building a frame takes the CPU about 0.1 ms; Ink drawing the same scene into memory, 1.1 ms.
- **Found, not ours:** every GPU call waits for QEMU's answer, and a frame that waits for the GPU to finish waits for QEMU's fence check, which on the Mac seems to come about every 10 ms (an empty frame: 0 ms; 100 fills: 11 ms; the scene: 11, 20 or 32 ms). Today's game frames wait the same way. The kernel's and QEMU's side: for Paul, if it matters.

**Bit 5: the frame's canvas, done.** `struct tb_gpu_frame` has a new last field, `ink`: an Ink canvas the GPU draws into this frame (`toolbox.h`, "Ink on the GPU"). Nothing else in it changed, so the fly-through's use of it is untouched. 3D and Ink can now be mixed in one painter call: 3D, `foundry_2d()`, then `ink_` calls on `f->ink`.

**Bit 6: the games, done and tested.**
- **Rex Rocket:** no layers left. Text, rounded boxes, sparks, the ring and the Arc Glove's spark go on `f->ink` in drawing order; boxes are GPU fills; pictures kept pictures. The bar and the title's words are drawn every frame, as in the Ink painter, and the engine keeps them, so `keep_part`, the kept bar layer, `gpu_op`'s layer switching and `stack_layer` are gone. A picture with no room on the GPU is drawn by Ink on the frame's canvas (not flipped or white). Shots: title, zoom both ways, playing; the screen's Frame Times line said "draw 0 ms" on the title and 0 to 1 ms playing, 35 to 40 frames a second.
- **Oceanus' panels:** the zoom buttons, legend, top bar, panel and status bar go straight onto the frame. With no dots, `fill` hands each box to `ui_fill`: boxes one after another in the same solid colour join into one Ink shape (each line of letters is one), kept by the engine; a box on its own, or a see-through one, is a GPU fill; the build panel's icon is its kept picture. The whole map (thousands of boxes) and the title stay in the `ui` layer; the ground, the moving parts and the lights stay as they were (they need dots: frost, overlays, the ghost). Compared with the layer-drawn shot from bit 1: the panel, top bar, status bar and zoom buttons are the same dots (at most 1 level apart).
- **Not moved:** Ratbags (`ratbags.c` has another session's changes in it, not committed), and the rest of Oceanus' layers.
- **Frame Times:** not measured properly; only the numbers on the screen's Frame Times line in the shots. Before (bit 1's shots): Oceanus 31 a second, draw 0 ms; Rex playing 37 a second, draw 0 ms. After: Oceanus 36 a second, draw 0 ms; Rex 35 to 40 a second, draw 0 to 1 ms. Worth a proper look by Paul.

**Testing helpers** (not in the build): `build/ink-tests/run.sh <steps.py>` (desktop: own build in `build/ink`, throwaway `t.img`, monitor `build/m-ink.sock`, shots in `build/ink-tests`), `build/ink-tests/cli.sh <commands>` (terminal: `inktest "/Main Drive/Common/test.svg"`).

**Files:** `userland/foundry/foundry.c` (rebuilt), `foundry_2d.h` and `inkgpu.c` (new), `userland/include/ink.h`, `userland/ink/ink.c`, `font.c`, `look.c`, `ink_font.h`, `userland/include/foundry.h` (the 2D part), `userland/include/toolbox.h` and `userland/toolbox/gpu.c` (the frame's canvas), `userland/apps/rexrocket.c`, `userland/apps/oceanus.c`, `oceanus/art.h`, `oceanus/smooth.h`, `userland/commands/inktest.c` (new, TEST ONLY), and the docs.

## Step 6: 3D (started 8 Dec 2026)

For Oceanus phase 4, the fly-through (the Doom test bed), on the 3D QEMU. Split into testable bits:

1. **Kernel: two new picture formats.** Done and tested (below).
2. **Foundry 3D and a test.** Done and tested (below).
3. **Oceanus: the ground in 3D,** from the map's heights and kinds, with keys to fly. Done and tested (below).
4. **Then, one at a time:** buildings as meshes, the mines and tunnels, lamps at night, panels on top.
5. **Docs** as it goes.

Decided (Paul, 8 Dec 2026):
- **Kernel: A, two formats** (depth, and data for meshes) on the existing `GS_GPU_PICTURE`, no new call. B (depth only, meshes sent in every list, about 1,000 triangles a draw) was turned down.
- **Split with the step 7 session** (Ink's GPU engine): 3D lives in `userland/foundry/foundry3d.c`; it reaches the command list only through `userland/foundry/foundry_private.h` (`fd_words`, `fd_flush`, `fd_target`, `fd_view`, `fd_restore_2d`), so foundry.c can be rebuilt freely. Object numbers: 2D below 200, 3D 200 to 299, surfaces and views 1000 and up. The kernel's GPU code is this session's.

### Bit 1: the kernel's new formats, done and tested (8 Dec 2026)

- `gs_api.h`: `GS_GPU_DEPTH` (3: 4 bytes a dot, `GS_GPU_DRAW_INTO` only, no upload or download, not lent or shown) and `GS_GPU_DATA` (4: one row of words, `width` in words up to `GS_GPU_DATA_MAX` (4M words, 16 MB), `height` 1, `row_bytes` width * 4, `GS_GPU_DRAW_FROM` only; uploads in words).
- `kernel/core/gpu.c`: the checks, `format` kept per picture; lending only for colour pictures of the same format.
- QEMU (`kernel/hal/qemu-virt/gpu.c`): depth is `VIRGL_FORMAT_Z32_FLOAT` with `VIRGL_BIND_DEPTH_STENCIL`; data is a `PIPE_BUFFER` (`R8_UNORM`, width in bytes) with `VIRGL_BIND_VERTEX_BUFFER` (GL lets the same buffer serve as the triangle list). Buffer transfers send x and w in bytes.
- **virgl lesson:** the Mac's virglrenderer has no `Z24_UNORM_S8_UINT` (19): "Unknown format is 19", then "Illegal resource". Its depth formats are Z16, S8_UINT_Z24, Z24X8, Z32_FLOAT and Z32F_S8X24. Z32_FLOAT chosen: precise far away, still 4 bytes.
- A depth picture's room is a share Foundry makes and drops at once (the kernel keeps the memory while the picture lasts).

### Bit 2: Foundry 3D, done and tested (8 Dec 2026)

- Calls (`foundry.h`, "3D"): `foundry_new_mesh` / `foundry_forget_meshes`, `foundry_new_depth` / `foundry_drop_depth`, and in a frame `foundry_3d(depth, area)`, `foundry_camera`, `foundry_light`, `foundry_place_at`, `foundry_draw_mesh(mesh, place, texture)`, `foundry_smooth_3d`, `foundry_2d()`.
- World: metres, x east, y up, z south. Camera by place, yaw (right of north) and pitch, OpenGL-style perspective (depth 0 to 1 through the viewport). The 3D viewport turns y over, so up is up; front faces go anticlockwise; back faces are dropped.
- Corners are 36 bytes (place, normal, texture spot, 0xAARRGGBB colour). Meshes are packed into up to 8 pools (4 MB data pictures, shares kept mapped); triangle lists are u32. Like kept pictures, they are only let go all at once.
- Shaders (TGSI): one vertex shader (lights each corner: sun plus light from everywhere; haze as 2 to the -(distance / half)); two fragment shaders (colour; texture times colour, dots under half solid cut out with `KILL_IF`). One 48-float constant block a draw (176 since the lamps, part 3). Textures are kept pictures or any picture (clamped, no mipmaps yet: far textures may shimmer).
- Test: `userland/commands/cubetest.c` (TEST ONLY, like foundrytest): a red-fronted cube, a yellow cube up right, a checkerboard cube bottom left, a blue wall behind drawn last (depth test), a 2D mark after 3D. **All dots right, twice.** 200 spinning cubes: 11 to 17 ms a frame (one draw each, each waited for). Free memory 378 MB before and after; no "Unknown opcode", "Illegal" or context errors.
- Re-tested on step 7's batched foundry.c (8 Dec 2026): all dots right, memory the same.
- **virgl lesson (from step 7):** instancing (GL_ARB_draw_instanced, INSTANCEID) fails on the Mac's GL and drops everything. Don't use it in 3D either: one draw per mesh.
- Testing: `build/gpu3d/run.sh <steps.py>` (own build in `build/gpu3d/b`, throwaway `build/gpu3d/t.img`, monitor `build/m-3d.sock`); `steps-cube.py` runs cubetest twice from the serial line.

### Bit 3: Oceanus' ground in 3D, done and tested (8 Dec 2026)

Decided (Paul, 8 Dec 2026): **no GPU: A, not offered** (the menu item is greyed and F says "THE FLY-THROUGH NEEDS THE GPU"); **the ground's look: A, plain colours** per kind, lit, with haze (textures may come later).

- Code: `userland/apps/oceanus/fly.h` (new), and small hooks in `oceanus.c`, each marked "fly-through": the include after title.h, `paint_gpu` (draws `fly_paint` instead of `paint_map_gpu`, and redraws the ground layer after), `key` (`fly_key` first), `tick` (`fly_tick`), no building or removing from the air (`mouse_down`, `right_click`), and View > "Fly Through (F)", greyed unless `tb_window_on_gpu`.
- The ground: one mesh, two corners a tile (257 by 257 corners, 131,072 triangles, about 4 MB: one pool), built once per map (`map_made`). A tile is 10 m. Heights from ground.h (`gd_height`, the kind fields): mountains up to about 50 m, dunes +1.5, shores -1.2, craters -2.5, channels -3.5, lakes flat at -3. Colours per kind, blended by the fields (cubed, so edges stay fairly sharp), with a touch of noise. Normals from neighbouring heights.
- Light: an orange sky (12 bands, darker overhead), haze the sky's colour (half hidden at 220 m), a weak warm sun from the north-west, light from everywhere; all about half as bright at night.
- Keys (for now, to ask Paul): W or Up ahead, S or Down back, A or Left and D or Right turn, E up, Q down, Shift three times faster; F or Esc back. Held keys through `tb_key_held`. The drone stays over the map, 3 m above the ground at least, 400 m at most. 30 m/s, 15 m/s climbing.
- Tested on the 3D QEMU with the test colony (`build/gpu3d/run-oc.sh`, `steps-fly.py`, `steps-fly2.py`): the view shows (shots `build/gpu3d/k1b.png`, `k3.png`), F and Esc go back to the map and F again into 3D, flying moves the view. **Flying: 33 frames a second, show 13 ms** (the window server's limit here is about 40). Building the mesh takes one slow frame. Free memory 377 MB before and after (at the start of this session it was 378: other sessions' changes, the same with and without the fly-through). On the CPU, F does nothing and the map stays. No "Unknown opcode", "Illegal" or context errors.
- **Controls decided (Paul, 8 Dec 2026): B, keys plus the mouse to look:** the keys as now, and dragging with the mouse turns (yaw) and tilts (pitch) the view. The Toolbox sends `TB_EVENT_MOUSE` moves only while a button is held, so it's a drag; clicks in the view build nothing (`mouse_down`, `right_click`).
- **Mouse look, done and tested (8 Dec 2026):** `fly_mouse_down` / `fly_mouse_moved` / `fly_mouse_up` in fly.h, three one-line hooks in oceanus.c's `mouse_down`, `mouse_moved` and `mouse_up` (marked "fly-through"). As in first-person games (my choice): drag right looks right, drag up looks up. 0.005 radians a game dot (the view's width is about half a turn); pitch held within 1.3 radians of level. Tested with `steps-look.py` (shots `l0b` to `l4b`): turns, tilts both ways, a click builds nothing, Esc back to the map. 33 to 41 frames a second. Free memory 377 MB before and after; no "Unknown opcode", "Illegal" or context errors.
- Seen: mountains rose as steep-sided mesas (ground.h's mountain field has a sharp part at its edge).
- **Mountains softened (Paul, 8 Dec 2026: A), done and tested:** in 3D only (`fly_height_at`; the 2D map is unchanged). They now rise from ground.h's wide blur of mountain tiles (`gd_mtn`, 5 by 5), eased (smoothstep), up to about 34 m plus ridges (14 m) and gullies; the plains keep `gd_height`'s small bumps. Shots `build/gpu3d/m0b`, `m1b`, `m2b` (`steps-mtn.py`): sloping sides, no cliffs. 40 frames a second; 377 MB before and after; no errors.

### Bit 4, part 1: buildings, done and tested (8 Dec 2026)

Decided (Paul, 8 Dec 2026): **buildings next; the look: A, simple shapes** (each kind from plain shapes, in the 2D art's colours, lit and hazed like the ground). Turned down: the 2D art on the roofs as textures, and plain boxes.

- Code: `userland/apps/oceanus/fly_shapes.h` (new): a small shape builder (boxes, round tubes and cones, balls and half balls, pitched roofs, beams; each triangle turned to face the way its normals point, so order doesn't matter), and one function a kind. Shapes are made in smooth.h's points (16 a tile, 0.625 m), so the plan matches the 2D drawings. Most go 3 points below their pad so they never float.
- `fly.h`: one mesh a kind (21), plus a tunnel's arm and a turbine's blades, sent after the ground (meshes are only let go all at once). Plain corner lists, no triangle lists. Each building is one draw at its place; the far ones (over 1200 m) and the ones behind are skipped. Tunnels: the hub, and an arm to each neighbour (the same mask as the 2D map), turned and tilted by `foundry_place_at` to meet halfway between pads. Turbine blades turn once every 6 s (pitch round x).
- **Pads** (my choice, like the 2D map's): each building's pad is level at the mean ground height over its footprint and a tile round it (so neighbours' pads are close and tunnels meet). Ground corners on a building's tiles take the pad's height and ground.h's pad colours. The ground and buildings are made again when the colony changes (a key over every building's kind and place): one slow frame.
- **Not through walls** (my choice): the drone stops at a building (sliding along it) unless it's 1.5 m above its top, and can't sink below its roof. Footprints are whole tiles.
- Tested with `steps-bld.py` and `steps-bld2.py` (shots `build/gpu3d/b0b` to `b4b`, `c0b`, `c1b`): the hull on its legs, domes, the landing pad, plastics, workshop, turbines turning, tunnels joined. **40 frames a second, show 12 ms.** Free memory 377 MB before and after; no "Unknown opcode", "Illegal" or context errors.
- Not yet: lamps and lit windows at night, the mines underground, textures.

### Bit 4, part 2: buildings seated on the ground, done and tested (8 Dec 2026)

Paul saw the ground looking soft and low in resolution, and the buildings looking pasted on. Decided (Paul, 8 Dec 2026): **A, shadows and a finer ground** (no textures yet; the 2D ground art as a texture was the other choice).

- **A fine patch** (`fly_grid` in fly.h): the colony and 3 tiles round it get their own ground mesh, 8 corners a tile (1.25 m) if it fits in one 4 MB pool, else 4, else 2. The coarse mesh (2 a tile, the whole map) leaves those tiles out. The patch's edge takes the coarse mesh's heights, so there are no cracks. Pads are crisp: their slope is one fine step. A finer grain in the patch's colour.
- **Shadows**, baked into the patch's colours (my choices for the details): each kind's footprint above its pad comes from its mesh (`fs.x0`..`fs.z1`); each building darkens the ground round its foot (30%, over 2.5 m) and casts a soft shadow away from the sun (42%, to the south-east, 0.7 of its height along the sun's slope, softer the taller it is). Tunnels cast one for the hub and each arm. The sun doesn't move, so baking is right; shadows stay at night (everything is dimmer then).
- The meshes are made again when the colony changes, as before (the buildings first: the shadows need their sizes).
- Tested (`steps-bld.py`, `steps-bld2.py`; shots `build/gpu3d/b0b`, `b3b`, `c1b`): shadows under the hull, tunnels and dome, crisp pad edges. **37 to 39 frames a second.** 377 MB before and after; no errors.
- Still soft: the haze (half hidden at 220 m) and the plain colours. Next could be the 2D ground art as a texture on the patch.

### Bit 4, part 3: lamps at night, done and tested (8 Dec 2026)

Decided (Paul, 8 Dec 2026): **glow and light pools** (glow only, and glow with darker nights, were turned down).

- **Foundry 3D** (foundry3d.c, ours; foundry.h's 3D part, add-only): `foundry_lamps(list, count)`, up to `FOUNDRY_LAMPS` (16) point lights for the draws after it (`foundry_lamp`: x, y, z, reach, colour). In the vertex shader each lamp adds its colour times (1 - d^2 / reach^2)^2 times how much the corner faces it (0.25 to 1, so pools look soft). **Glow:** a corner whose colour's alpha is below ff lights itself (LRP towards white light by 1 - alpha); every mesh before used ff, so nothing else changed.
- The vertex shader's text is now built at start (`vs3_make`): the 16 lamps are written out one by one, no TGSI loops (kept to what virgl surely takes). About 240 lines, 13 KB; `make_shader`'s room for the translated shader is now the text's length (it was 2048, too small). Each draw sends 176 floats of constants (was 48); unused lamps have colour 0.
- **cubetest re-run:** all dots right, twice; 377 MB before and after.
- **Oceanus** (fly_shapes.h): `fs_glow` before glowing parts: the hull's windows, the dome's lamp, the mine's head-frame lamp, pad lights, the burner's fire and the pyrolyser's retort fully; the greenhouse glass, melter heater, workshop skylights and harvester cab partly. A new lamp on each tunnel hub. `fs_lamps` lists each kind's lights (place, reach, colour).
- **fly.h** (`fly_set_lamps`, my choices): every frame, the 16 lamps nearest the drone (within 400 m), the furthest fading to nothing so none pops in; 30% by day, full at night (`darkness`). Tunnel lamps reach 15 m, the hull's windows 18, the dome's 22.
- Tested (`steps-bld.py`, `steps-bld2.py`, at night in the test colony): lamps and windows glow, warm light along the tunnels and under the hull. **38 to 39 frames a second.** 377 MB before and after; no "Unknown opcode", "Illegal" or context errors.
- Seen: nights are only about half as dark as day, so the pools are gentle. Darker nights would make them stand out (Paul's to decide).

### Bit 4, part 4: the mines underground, done and tested (8 Dec 2026)

Decided (Paul, 8 Dec 2026): **in by flying down a mine's shaft** (no key); **one joined network** under every mine; **rough ice with steel ribs** and lamps; tunnels **wind gently** from mine to mine with a chamber at each shaft's foot; **rails and moving ice carts**.

- Code: `userland/apps/oceanus/fly_mines.h` (new); `fly_shapes.h` (`fs_mine` now has an open shaft, `fs_cart`, a lamp halfway down the shaft in `fs_lamps`); `fly.h` (the hooks below). No change to oceanus.c, foundry.c or the kernel.
- **The plan** (`fm_plan`, my choices): each mine's chamber floor is 24 m below its pad (`FS_MINE_DEPTH`), so every shaft is the same and is part of the mine's own mesh. Mines are joined by the shortest tree linking them all (Prim's), plus a mine's nearest other mine when it's under 250 m and under 1.6 times its shortest link (so there are loops). Shortest links first, the tree before the extras, 2,500 m of tunnel at most (`FM_MAX_LEN`). A link is a line of points 4 m apart, bending sideways (up to 14% of its length, 18 m) and dipping up to 1.5 m, steady for a colony (seeded from the mines and the map's seed). A mine with no link gets a 30 m gallery to a working face.
- **The walls** (`fm_walls`): tunnels (radius 3 m, a flat floor 2 m below the middle), chambers (7 m across, 5 m high, flat floor) and each shaft's foot are one field, below 0 air, with two bumps of noise for rough ice (up to 0.6 m). **Surface nets** turns it into triangles in chunks of 24 cells of 0.8 m; chunks share their edge cells, worked out the same way, so no cracks, and tunnels join chambers with no holes to cut. Faces look inward (back faces are dropped, so walls are seen only from inside). The top of each shaft's foot is dropped where the mine's shaft mesh takes over. Ice colour with noise; floors darker.
- **The rest** (`fm_details`): an arch of 8 steel beams every 4 m, a lamp on every third (reach 11 m); rails 1 m apart on sleepers every 1.5 m; two ice heaps and two wall lamps (reach 14 m) in each chamber, placed away from its tunnels; a heap and a lamp at a working face.
- **Meshes:** the walls with triangle lists, the rest as plain corner lists, each mesh under 3.5 MB (one pool) with its box kept for skipping far ones (over 250 m). Built in the one slow frame when the colony changes (not timed on its own yet). Made after the ground (which takes the biggest pools); if there's no room, there are simply no mines.
- **The ground:** squares of the fine patch touching a shaft are left out (`fly_shaft_hole`); the mine's deck (a square with a round hole) covers the ragged edge. With a huge colony the patch can be 4 or 2 corners a tile, and the deck may not cover all the edge.
- **Flying** (`fm_room`, `fly_mines_slide`): the drone may be inside a shaft, chamber or tunnel, 0.5 m from the walls (their bumps aside), at least 1.2 m above the floor. Over a mine's middle (1.9 m round) the head frame doesn't stop it, so Q takes it down; E brings it back out. On walls it slides: it moves, then is pushed back in along the way the room grows (up to 4 steps), so it glides along curved walls and stops only when flown square into one. Camera near plane 0.2 m in the mines (1 m outside).
- **Light underground:** blended over a shaft's first 8 m down (`fly_under`): no sun, a dim light from everywhere (0c0e12), a near-black haze half hidden at 35 m. Lamps are full strength underground, day or night. Lamps are picked by 3D distance now (the mines' with the buildings'). Deep in the tunnels (more than 14 m from a shaft) the surface isn't drawn; the sky fill still shows up a shaft.
- **Carts:** one a tunnel, 3 m/s, resting 4 s at each end, drawn within 150 m. They don't stop the drone.
- **Testing:** `build/gpu3d/run-mines.sh <steps.py>` builds with `-DFLY_TEST_MINE` (TEST ONLY: the drone starts over the first mine looking down, facing its nearest mine; carts at 12 m/s) and uses `build/gpu3d/oc/mines.colony` (the test colony plus four mines). Steps: `steps-mine.py`, `steps-mine2.py`, `steps-mine3.py`. Shots: `n0b` (looking down the shaft), `n1b` (in the shaft: ribs, lamp, rails below), `n3b` and `p1b` (the chamber, a tunnel mouth), `p0b` (back out at the top), `r0b` (down a tunnel), `r2` (a cart). **39 to 41 frames a second underground**, the same on the surface (`steps-bld.py` with the normal build). Free memory 377 MB before and after every run; no "Unknown opcode", "Illegal" or context errors.
- Not yet: the drone can't fly through the surface tunnels (they're still solid tubes above ground). Walls still read fairly smooth from a distance; the bumps could be stronger (Paul's call).
