# The GPU: the plan

7 Dec 2026. A plan for Paul to check before any of it is built. Background is in `docs/gpu-handover.md`.

## What we know so far

- The 3D QEMU works on the Mac (`make run GPU=3d`).
- The first test passed: the kernel cleared the screen to orange with one GPU command list, and read the orange back.
- Paul's choices: virgl in QEMU, the window server first, QEMU before the Pi.

## The idea in one picture

```
 program (window server)
   |  Foundry: builds GPU command lists (rectangles, pictures, blending)
   v
 kernel: GS_CALL_GPU  (checks who owns what, passes the list on)
   |
   v
 hardware layer: hal_gpu_*  (virtio-gpu now, V3D on the Pi later)
   |
   v
 GPU
```

The kernel never reads the command lists. It only looks after memory, pictures and "done" signals.

## Words used here

- **Picture:** a block of dots the GPU can use: to draw from (a texture), to draw into, or to put on the screen. Its memory is ours, so programs can still draw into it with Ink.
- **Command list:** a list of jobs for the GPU, such as "draw this picture into that rectangle".
- **Context:** each program's own private set of GPU state. One program can't touch another's.
- **Fence:** a number for "tell me when this list is finished".

## 1. The kernel: one new call, GS_CALL_GPU

Like `GS_CALL_SCREEN`, one call with a few operations:

| Operation | What it does |
|---|---|
| `GS_GPU_INFO` | Is there a GPU, and which kind (virgl, V3D)? Anyone may ask. |
| `GS_GPU_OPEN` | Make this program's context. |
| `GS_GPU_PICTURE` | Make a picture from memory the program already holds (a share or its own block): size, colour format, what it's for. Returns a picture number. |
| `GS_GPU_DROP` | Let go of a picture. |
| `GS_GPU_UPLOAD` | "I drew into this area with the CPU; let the GPU see it." Does nothing on the Pi, where the GPU reads memory directly. |
| `GS_GPU_SUBMIT` | Hand over a command list. Returns a fence number. |
| `GS_GPU_BELL` | Ring a bell when a fence is done, so the program sleeps with `gs_bell_wait` as it does today. |
| `GS_GPU_SHOW` | Put a picture on the screen. Only the screen's owner may do this. |

What the kernel checks:

- A program can only use its own pictures, made from memory it holds.
- Picture numbers belong to one program. Another program's numbers mean nothing to it.
- Everything is let go when the program ends or crashes.
- With no GPU, every operation says `GS_ERR_NOT_FOUND`, and programs carry on drawing with the CPU as today.

Who may use it: every program, apps included, from the start (Paul, 7 Dec 2026: "the whole point of this is so we can speed up games"). So from day one:

- Each program gets its own context, and can only use pictures made from its own memory.
- GPU memory counts against the program that made it, with a limit on how many pictures one program may hold, as shares have.
- Only the screen's owner (the window server) may put a picture on the screen. A game draws into its window's picture with the GPU, and the window server stacks that picture like any other window.
- A game's window picture is a share, given to the window server as today, so both sides can use the same GPU picture.

## 2. The hardware layer: hal_gpu_* in hal.h

```c
bool hal_gpu_find(struct hal_gpu_info *info);       /* which kind, what it can do */
int  hal_gpu_context(u32 ctx, bool make);           /* make or drop a context */
int  hal_gpu_picture(u32 ctx, u32 id, const struct hal_gpu_picture *p);  /* size, format, use, pages */
int  hal_gpu_picture_drop(u32 id);
int  hal_gpu_upload(u32 id, u32 x, u32 y, u32 w, u32 h);
int  hal_gpu_submit(u32 ctx, const void *list, u32 bytes, u64 fence);
bool hal_gpu_done(u64 fence);
int  hal_gpu_show(u32 id, u32 x, u32 y, u32 w, u32 h);
```

- **QEMU (`kernel/hal/qemu-virt/gpu.c`):** virtio-gpu's 3D commands, as in the orange test. The screen driver and the GPU share one card, so they share its command queue.
- **Pi (`kernel/hal/pi400/gpu.c`, later):** V3D for drawing, and the HVS for showing.
- The `hal_screen_*` functions stay as they are, for the boot screen, login, GS/Term and computers with no GPU.

## 3. Foundry, the library

Foundry (Paul's name, 7 Dec 2026) is a userland library next to Ink. The window server uses it like this:

```c
foundry_frame(screen_picture);                       /* start a frame */
foundry_fill(rect, colour);                       /* the desktop */
foundry_picture(window_picture, from, to, opacity);  /* each window, back to front */
foundry_picture(glow_picture, from, to, opacity);
foundry_frame_done();                      /* submit, show, wait */
```

- It builds the command list itself, and a few fixed shaders: copy a picture, fill a colour, blend.
- The orange test is its first job, moved from the kernel into userland.
- Later: triangles and depth, for 3D (Oceanus phase 4, then Doom).

## 4. The window server on the GPU

- Each window's share becomes a picture. The program still draws into it with Ink, as today.
- When a program says what it changed, the window server uploads just that area.
- A frame becomes: fill the desktop, then one rectangle per window (frame, glow, inside), back to front. The pointer stays the display's own.
- Frames, glows and the bar are still drawn with Ink into their own pictures, once, and kept.
- With no GPU, the window server draws as it does today. Nothing else changes.
- Measure with Frame Times before and after, under hvf and emulated.

Changes in `windowserver.c` stay small and add-only (other sessions edit it). Most of the new code goes in a new file beside it.

## 5. The order to build it

1. **Kernel and hardware layer:** `GS_CALL_GPU` and `hal_gpu_*` for QEMU. A small test program draws a few coloured rectangles. Screenshot.
2. **Foundry:** pictures, rectangles, opacity. The test program draws a picture made with Ink, stretched and see-through.
3. **The window server:** windows stacked by the GPU. Frame Times numbers for Paul.
4. **Ink's kept pictures:** Oceanus' buildings and Rex Rocket's sprites drawn by the GPU. A program's GPU-drawn window is lent to the window server, no copies (`gs_api.h`, "Lending"; bit 1 done 7 Dec 2026, see gpu-handover).
5. **The Pi:** V3D and HVS behind the same `hal_gpu_*`.
6. **3D:** triangles and depth, for Oceanus phase 4.

## Open questions for Paul

1. **Who knows which card it is?** Decided (Paul, 7 Dec 2026): **A, the library knows.** virgl's command lists and the Pi's are different languages. The choices were:
   - **A. The library knows (recommended).** It has a QEMU part and a Pi part, like a printer driver. The kernel stays small and never reads the lists. But the "nothing above the hardware layer knows the card" rule is bent: the library knows, while the kernel and programs still don't.
   - **B. The kernel knows.** Programs hand over our own simple list ("rectangle here, picture there"), and the hardware layer translates it. The rule is kept, but the kernel grows: it would hold the shaders and the translating code.
2. **The library's name.** Decided (Paul, 7 Dec 2026): **Foundry.**
3. **Apps and the GPU:** Decided (Paul, 7 Dec 2026): **apps too, from the start.** Speeding up games is the point.

## Risks

- **One program hogging the GPU:** a game sending huge lists could slow the desktop. To watch for, and limit if it happens.
- **Pi safety:** V3D's command lists hold memory addresses. The kernel must make sure a list can only reach its own program's memory (V3D has its own memory map for this). This is the hardest part of the Pi work.
- **Pi shaders:** virgl takes shaders as text; V3D needs them compiled for its own processor. For a few fixed shaders we can write them by hand. Real 3D on the Pi will need a small shader compiler of our own.
- **Interrupts:** today the screen driver waits in a loop for each answer. GPU work can take longer, so fences should ring a bell from the card's interrupt instead.
- **Big uploads on QEMU:** each upload copies dots into the Mac's GPU. Uploading only the changed area keeps this small.
