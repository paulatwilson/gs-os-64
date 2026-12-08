/* Foundry: GS/OS 64's GPU drawing library (docs/gpu-spec.md, part 3).
 *
 * Foundry draws with the GPU, where Ink draws with the CPU. It runs
 * inside the program that uses it, like Ink and the Toolbox, and is the
 * only part of the system that speaks the card's own language (virgl in
 * QEMU; the Pi's later). Programs never see that language.
 *
 * Pictures. A picture is a block of dots in memory the program holds (a
 * share), 0xAARRGGBB like Ink's. Draw into it with Ink as usual, then
 * foundry_upload the area you changed, so the GPU sees it. After the GPU
 * draws into a picture, foundry_download copies it back into memory.
 *
 * A frame:
 *
 *     foundry_frame(target);                          start drawing into a picture
 *     foundry_fill(&area, 0xff202028);                a colour
 *     foundry_picture(sprite, NULL, &where, 1.0f);    a picture, stretched to fit
 *     foundry_picture(glow, NULL, &where, 0.5f);      half see-through
 *     foundry_frame_done();                           send it, wait until drawn
 *
 * See-through. Colours and dots are 0xAARRGGBB as in Ink: AA is how solid
 * (not premultiplied). A BGRX picture is always solid. `opacity` (0 to 1)
 * makes the whole picture more see-through still. A picture Ink drew onto
 * clear dots (0x00000000) comes out premultiplied: draw it with
 * foundry_premultiplied(true). Fill colours stay straight either way.
 *
 * With no GPU, foundry_start says GS_ERR_NOT_FOUND: draw with Ink instead.
 *
 * Games use Foundry inside the Toolbox's GPU painter (toolbox.h, "Games:
 * drawing with the GPU"), which starts and sends the frame itself: no
 * foundry_frame or foundry_frame_done there. How to write one:
 * docs/gpu-spec.md, "Games on the GPU".
 *
 * Later: triangles and depth, for 3D. */
#ifndef FOUNDRY_H
#define FOUNDRY_H

#include "gs.h"

/* Start: opens this program's GPU context and makes Foundry's fixed
 * shaders. GS_OK, or GS_ERR_NOT_FOUND with no GPU. Again is fine. */
int  foundry_start(void);

/* A picture from a share you hold: `offset` bytes in, `row_bytes` from
 * one row to the next. format: GS_GPU_BGRX (solid) or GS_GPU_BGRA.
 * use: GS_GPU_DRAW_FROM and/or GS_GPU_DRAW_INTO. Returns its number (> 0)
 * or an error. */
int  foundry_new_picture(int share, u32 offset, u32 width, u32 height, u32 row_bytes,
                         u32 format, u32 use);
void foundry_drop(int picture);

/* Copy an area (NULL: all of it) to the GPU after drawing with the CPU,
 * or back into memory after drawing with the GPU (waits until it's in). */
int  foundry_upload(int picture, const struct gs_rect *area);
int  foundry_download(int picture, const struct gs_rect *area);

/* ---- A frame ----
 * A rectangle on the target may hang off any side; off the left or top,
 * its x or y is negative (an i32 in the u32). */
void foundry_frame(int target);                 /* target needs GS_GPU_DRAW_INTO */
void foundry_fill(const struct gs_rect *to, u32 colour);
/* Draw `from` (NULL: all) of a picture into `to`, stretched to fit. */
void foundry_picture(int picture, const struct gs_rect *from, const struct gs_rect *to,
                     float opacity);
/* The same with rounded corners: the top two and the bottom two each
 * have their own radius, in dots on the target (0: square). The edges
 * are smooth. */
void foundry_picture_rounded(int picture, const struct gs_rect *from, const struct gs_rect *to,
                             float opacity, u32 top_radius, u32 bottom_radius);
/* The same turned by `turn` (radians, clockwise on screen) round the
 * middle of `to`, as a sprite spins. 0 is foundry_picture. Draw it
 * foundry_smooth(true), with a clear dot round the picture (kept
 * pictures have one), and its edges come out smooth. */
void foundry_picture_turned(int picture, const struct gs_rect *from, const struct gs_rect *to,
                            float opacity, float turn);
/* Pictures and colours from here on are premultiplied (true), or
 * straight, as Ink mixes (false, the start). */
void foundry_premultiplied(bool on);
/* Draw only inside `area` on the target from here on (NULL: everywhere,
 * as at the start of each frame). */
void foundry_clip(const struct gs_rect *area);
/* Stretched pictures: false (the start) keeps dots square and sharp, for
 * pixel art; true blends neighbouring dots, for smooth scaling. */
void foundry_smooth(bool on);
/* Send the frame and wait until the GPU has drawn it. GS_OK or an error. */
int  foundry_frame_done(void);

/* ---- Kept pictures ----
 * Many small pictures drawn once with Ink and drawn often by the GPU
 * (sprites, tiles, buildings). Foundry packs them into a few big sheets,
 * so hundreds of them use only a few shares and GPU pictures.
 *
 *     foundry_kept k;
 *     u32 row, *dots = foundry_keep(32, 32, &k, &row);    clear dots to draw on
 *     ink_canvas_init(&c, dots, 32, 32, row, scale);      draw it with Ink
 *     foundry_kept_done(&k);                              send it to the GPU
 *     ...
 *     foundry_premultiplied(true);                        Ink drew on clear dots
 *     foundry_draw_kept(&k, &where, 1.0f);                in a frame, as often as you like
 *
 * The dots start clear (0x00000000), so they come out premultiplied.
 * They can't be taken out one at a time: foundry_forget_kept lets them
 * all go (at a new zoom, say) and their room is used again.
 *
 * Room: at most 16 sheets of 1024 by 1024 dots (4 MB each) a program,
 * never given back, only reused after foundry_forget_kept. NULL from
 * foundry_keep means no room: draw that picture with Ink instead. A
 * picture that would fill most of a sheet is better as a picture of its
 * own (foundry_new_picture on a share of its own). */
typedef struct {
    int sheet;                         /* the sheet's GPU picture */
    struct gs_rect at;                 /* where in it */
} foundry_kept;
/* Room for a picture: its top left dot (`row` dots from one row to the
 * next), or NULL if there's no memory or no room. */
u32 *foundry_keep(u32 width, u32 height, foundry_kept *k, u32 *row);
int  foundry_kept_done(const foundry_kept *k);
void foundry_draw_kept(const foundry_kept *k, const struct gs_rect *to, float opacity);
void foundry_draw_kept_turned(const foundry_kept *k, const struct gs_rect *to, float opacity,
                             float turn);
void foundry_forget_kept(void);

#endif
