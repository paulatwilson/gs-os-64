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

**Temporary, take out at the end of step 4:** `-DOCEANUS_TIMES` only (its own `BUILD=build/octimes`): `userland/apps/oceanus/times.h` and the `OT_` marks in `oceanus.c`; the kernel lets programs read the counter (`timer.c`) and prints log lines starting "OCT", and program crashes, on the serial line (`log.c`). A normal build has none of it.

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

**Temporary, take out at the end of step 4** (as well as bit 2's list): `OT_SCROLLED`, `OT_AHEAD` and the "max" and "scrolled" figures in `times.h`; `OT_NO_AHEAD` in `ground_ring()` (`oceanus.c`). Test helpers (not in the source): `build/gpu-tests/oc/mkdisk0.sh` (the "before" build, `build/octimes0`) and `steps-z3.py` (`steps-z.py` with scrolling at 3x).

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
