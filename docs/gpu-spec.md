# The GPU: the plan

7 Dec 2026, brought up to date 8 Dec 2026. Started as the plan; steps 1 to 4 are now built. How each was built, and its numbers, is in `docs/gpu-handover.md`.

## Where it stands (8 Dec 2026)

- The 3D QEMU works on the Mac (`make run`; `make run GPU=2d` for the old window).
- Steps 1 to 4 are done: the kernel's `GS_CALL_GPU`, Foundry, the window server stacking windows with the GPU, and games drawing with it (Oceanus and Rex Rocket). How to write a game for the GPU is in "Games on the GPU", below.
- Step 7, Ink's GPU engine, built 8 Dec 2026 (overnight, waiting for Paul's test): any `ink_` call in a game's GPU painter is drawn by the GPU, through the frame's canvas (`f->ink`). Rex Rocket and Oceanus' panels use it; Rex and Ratbags have no layers left.
- Next: the Pi (step 5), then 3D (step 6).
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

## Games on the GPU (step 4)

How a game draws with the GPU. The calls are in `toolbox.h` ("Games: drawing with the GPU" and "Games: frames") and `foundry.h`. Games to read: Oceanus (`oceanus.c`, `paint_gpu`; a scrolling map), Rex Rocket (`rexrocket.c`, "Drawing with the GPU"; sprites and tiles) and Ratbags (`ratbags.c`, `paint_gpu`; the smallest: one `draw` for both painters, no layers).

### The pieces

- **Two painters.** The Toolbox calls the game's GPU painter (`tb_set_gpu_painter`) when the GPU can draw the window, and its Ink painter (`tb_set_painter`) when it can't: no GPU, or the window server drawing with the CPU ("Draw with the GPU" off in System Settings). Both must draw the same picture.
- **Foundry** draws into the window's picture in the GPU painter: fills (`foundry_fill`), pictures, kept pictures, all clipped by `foundry_clip`. The window's picture is lent to the window server, so nothing is copied on the way to the screen.
- **Kept pictures** (`foundry_keep`): sprites, tiles and buildings drawn once by Ink, at the window's scale, then drawn by the GPU as often as you like: moved, stretched, faded (`opacity`) and turned (`foundry_draw_kept_turned`).
- **Ink on the GPU** (step 7, `f->ink`): the frame's Ink canvas. Any `ink_` call on it (text, rounded boxes, circles, lines, SVG pictures, gradients) is drawn by the GPU in the order it's called, in among Foundry's drawing, and comes out as Ink draws it in memory. Shapes and words drawn the same way as before are kept on the GPU, so they cost only a draw. See "Ink on the GPU", below.
- **Layers** (`tb_new_layer`): window-sized pictures Ink draws into in memory, which the GPU stacks in the order the game calls `tb_draw_layer`. Now for what's cheaper drawn once and kept (a big scrolling ground), or for dots Ink must work on (`ink_dim`).
- **Frames** (`tb_want_frames`): a `TB_EVENT_FRAME` whenever the window can take its next frame, so the game draws as fast as the screen shows them.

### A game's shape

```c
/* Setting up */
tb_set_painter(window, paint);                 /* Ink: always needed */
tb_set_gpu_painter(window, paint_gpu);         /* false: no GPU, Ink only */
tb_want_frames(window, true);                  /* false: no desktop, use a timer */

/* Each frame, on the GPU */
static void paint_gpu(const struct tb_gpu_frame *f)
{
    if (the scale changed) foundry_forget_kept(), foundry_forget_ink(), and keep the pictures again;
    foundry_fill(the room round the game, black);
    foundry_premultiplied(true);               /* kept pictures */
    foundry_clip(the game's area);
    foundry_draw_kept(&tile, &where, 1.0f);    /* sprites, tiles: no Ink at all */
    ink_round_rect(f->ink, ...);               /* panels, words: Ink, drawn by the GPU */
    ink_text(f->ink, font, 14, x, y, "SCORE 002200", colour);
}
```

### What goes where

| What | How | In Oceanus and Rex Rocket |
|---|---|---|
| Pictures drawn often: sprites, tiles, buildings | Kept pictures, drawn by Ink once at the window's scale | Rex's tiles, robots and Rex himself; Oceanus' buildings |
| Many copies of a picture, flipped, white, stretched | A kept picture for each look Ink must draw differently (flipped, white); the GPU stretches, fades and turns | Rex's flipped and flashing sprites; Oceanus' turning blades and glows |
| Very big pictures | A GPU picture of its own (`foundry_new_picture` on a share), dropped when not needed | Rex's sky and city layers, the logo |
| Plain boxes and shading | `foundry_fill` (see-through colours too) | the night, the haze, Rex's boxes |
| A big map that scrolls | A scrolling layer, `TB_LAYER_SCROLL` (with `TB_LAYER_SOLID` when it has no see-through dots) | Oceanus' ground |
| Text, panels and shapes | Ink on the frame's canvas (`f->ink`); kept by the engine while they're drawn the same | Rex's bar, title words, speech bubble and sparks; Oceanus' panels |
| Things Ink must draw in memory (`ink_dim`, a game's own dot drawing) | A layer: kept (`TB_LAYER_KEPT`) if it rarely changes, redrawn (the usual kind) if it moves | Oceanus' frost and overlays |

### Rules learned

1. **One drawing code where you can.** Rex Rocket runs the same drawing functions in both painters: in a GPU frame `draw_at` draws a kept picture and `box` is a GPU fill; otherwise both are Ink. So the two pictures can't drift apart.
2. **Order.** Everything is drawn in the order it's called: Foundry's calls, Ink on `f->ink`, and a layer when `tb_draw_layer` is called. With layers, if Ink drew into a layer and the GPU is about to draw over it, stack that layer first and carry on in the next one. Each layer is a window-sized share, so keep to a few (Oceanus uses 4).
3. **See-through.** Ink drawing onto clear dots gives premultiplied dots, so kept pictures and layers need `foundry_premultiplied(true)`. Fill colours stay straight (0xAARRGGBB, as in Ink) either way: Foundry fixes them up itself.
4. **Clip.** Each frame starts unclipped. Clip to the game's area with `foundry_clip`, as Ink's painter is cut by its edges.
5. **Scale.** Keep pictures at the window's scale (dots, not points). At a new scale, `foundry_forget_kept` and keep them again. `f->fresh` means the layers are new (first frame, a new size): draw all of them.
6. **Room.** Kept pictures live in at most 16 sheets of 1024 by 1024 dots (4 MB each) a program. Sheets are never given back, only reused after `foundry_forget_kept`. If `foundry_keep` gives NULL, there's no room: draw that picture with Ink into a layer. A picture that would take most of a sheet is better as a GPU picture of its own.
7. **Ink on the GPU costs what's new.** A shape on `f->ink` drawn the same as before (the same outline at the same place within a dot; words: the same font, size and words) is a single draw. A new or changed one is worked out by Ink on the CPU as in memory and sent, its own size only. So a score that changes costs its few letters; a shape that moves by fractions of a dot every frame is worked out every frame. Pixel-art letters made of many boxes (Oceanus' `words`) join into one Ink shape each.
8. **Layers cost what's sent.** Layers are sent to the GPU in 64-dot tiles. A redrawn layer sends only tiles that came out different; a kept layer sends every tile marked with `tb_layer_changed`, so mark only what changed. Most of a GPU frame's cost is Ink drawing into layers and sending tiles, so keep that small: Rex's title went from 5 to 8 ms to under 0.1 ms by moving its words from redrawn layers to a kept one.
9. **Time.** Move the game on by real time (`gs_uptime`), not by frames, capped so a pause doesn't make it rush. After a paint, `tb_next_event` with no wait gives `TB_EVENT_NONE`: spare time before the next frame (Oceanus draws ground tiles ahead in it, 2 ms at most).

### Ink on the GPU (step 7)

How it works (`userland/foundry/inkgpu.c`, `ink.h` "Engines"):

- An Ink canvas can have an engine instead of dots. Ink still works out how much of each dot a shape covers, exactly as in memory, and hands the cover to the engine. So the GPU's picture is Ink's picture: `inktest` draws one scene both ways and finds no dot more than 2 levels apart, at scale 1 and 2.
- Foundry's engine keeps covers in sheets on the GPU (1024 by 1024, four covers a dot, one a byte) and draws them tinted with the shape's colour. Rectangles need no cover: a shader works out their edges. Gradients are kept as coloured dots.
- Each shape has a key: a hash of its outline as the CPU would fill it. Words have a key from the font, size, words and place within a dot, asked for before a letter is read. Drawn the same way again, a shape is only a draw.
- New covers are written into the sheets' memory and sent just before the command list that draws them. When the sheets (6 at most, 24 MB) are full, everything is let go once the GPU has finished with it, and kept again as it's drawn.
- `foundry_ink_canvas` makes such a canvas for any Foundry frame; the Toolbox makes one for each game frame (`f->ink`). `foundry_forget_ink` lets the kept shapes go (at a new zoom).
- Foundry batches its 2D: rectangles one after another with the same shader, picture and blending go in one draw, up to 48 (`foundry.c`, the top). QEMU on the Mac can't do instancing (its OpenGL refuses virgl's `GL_ARB_draw_instanced`), so a batch is a list of triangles, 6 corners a rectangle.

What it can't do: read dots (`ink_dim` does nothing on it). Words cut by the window's edge are worked out again each frame.

### Testing a game

- Compare the GPU picture with Ink's: the same moment (paused) with "Draw with the GPU" on and off, or with the game's own switch. Differences of 1 or 2 levels are the GPU's blending rounding.
- Open, resize, zoom both ways and quit with Task Manager or `tasks` open: free memory must be the same afterwards, on the GPU and the CPU.
- Measure with Frame Times (System Settings, Graphics): the window server's frames a second and slowest frame. On the 3D QEMU the window server's own "show" is about 12 ms, so about 40 frames a second is the most a game sees there.

### Numbers (3D QEMU on the Mac, hvf, 2560 by 1440)

| | Ink | GPU |
|---|---|---|
| Oceanus, still, a frame | 5.5 to 6.5 ms | 0.6 to 0.9 ms |
| Oceanus, scrolling, a frame with new ground | 11 to 15 ms | 1.6 to 2.8 ms |
| Rex Rocket, playing | 8 to 11 ms | 0.015 to 1.8 ms |
| Rex Rocket, title | 17 to 19 ms | 0.04 to 0.1 ms |
| Window server drawing a GPU game | 2 to 3 ms | 0 (lent, no copy) |

### Known

- Switching the window server to the CPU while a GPU game is open ends the game (gpu-handover, Bit 4, "Found, not ours"). A game opened with the window server already on the CPU is fine.

## 5. The order to build it

1. **Kernel and hardware layer:** `GS_CALL_GPU` and `hal_gpu_*` for QEMU. A small test program draws a few coloured rectangles. Screenshot. Done.
2. **Foundry:** pictures, rectangles, opacity. The test program draws a picture made with Ink, stretched and see-through. Done.
3. **The window server:** windows stacked by the GPU. Frame Times numbers for Paul. Done.
4. **Ink's kept pictures:** Oceanus' buildings and Rex Rocket's sprites drawn by the GPU. A program's GPU-drawn window is lent to the window server, no copies (`gs_api.h`, "Lending"). Done 8 Dec 2026: "Games on the GPU", above.
5. **The Pi:** V3D and HVS behind the same `hal_gpu_*`.
6. **3D:** triangles and depth, for Oceanus phase 4. Started 8 Dec 2026: the kernel's depth and data pictures and Foundry's 3D (`foundry.h`, "3D"; `foundry3d.c`) are done and tested. Oceanus' fly-through flies over the ground, past the colony's buildings with baked shadows; lamps light it at night (`foundry_lamps`: 16 point lights a draw; corners with alpha below ff glow); the drone flies down mine shafts into tunnels of rough ice (walls made from a field by surface nets, faces looking in). gpu-handover, "Step 6".
7. **Ink's GPU engine:** the same `ink_` calls, drawn by the GPU, in order with kept pictures and 3D. No layers needed. Built 8 Dec 2026, alongside step 6: Foundry's 2D batched, Ink's engine, `f->ink`, Rex Rocket and Oceanus' panels moved over ("Ink on the GPU", above; `gpu-handover.md`, "Step 7").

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
