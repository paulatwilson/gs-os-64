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
 * 3D (GPU step 6): meshes, a camera, the sun and haze, a depth picture.
 * See "3D" at the end. */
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
 * foundry_drop_kept lets one go: once every picture on its sheet has
 * gone, the sheet's room is used again (room isn't reused piece by
 * piece, so a sheet holding one long-kept picture stays as full as it
 * got). foundry_forget_kept lets them all go at once (at a new zoom,
 * say); after it, drop none of the old ones.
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
void foundry_drop_kept(const foundry_kept *k);
void foundry_forget_kept(void);

/* ---- Ink on the GPU (GPU step 7, docs/gpu-spec.md) ----
 * An Ink canvas that draws into the frame's target with the GPU: every
 * ink_ call (rectangles, rounded ones, circles, paths, lines, text,
 * SVG pictures, gradients) is drawn in the order it's called, in among
 * Foundry's own drawing and 3D. Ink still works out each shape's edges
 * as in memory, so the picture is the same; shapes drawn again the same
 * way (a panel, words that didn't change) are kept on the GPU and cost
 * only a draw. In a game's GPU painter, use the frame's canvas
 * (tb_gpu_frame's `ink`) rather than making one.
 *
 * Make it after foundry_frame (it takes the target's size); false if
 * there's no frame. `scale` is dots per point, as ink_canvas_init. The
 * canvas has no dots: ink_dim does nothing on it. */
struct ink_canvas;
bool foundry_ink_canvas(struct ink_canvas *c, u32 scale);
/* Let go of every shape kept for Ink (at a new zoom, say). They are
 * let go anyway when there's no more room, and kept again as drawn. */
void foundry_forget_ink(void);

/* ---- 3D (GPU step 6, docs/gpu-spec.md) ----
 * The world is in metres: x east, y up, z south (so -z is north).
 * Inside a frame:
 *
 *     foundry_fill(&area, sky);                       the sky, in 2D
 *     foundry_3d(depth, &area);                       3D from here on, in this area
 *     foundry_camera(x, y, z, yaw, pitch, fov, 0.5f, 2000, w / (float)h);
 *     foundry_light(towards_sun, sun, everywhere, haze, 300);
 *     foundry_place_at(&p, x, y, z, turn, 0, 1);
 *     foundry_draw_mesh(&rock, &p, NULL);             as often as you like
 *     foundry_2d();                                   back to 2D: panels on top
 *
 * Meshes are sent to the GPU once (foundry_mesh) and kept, as kept
 * pictures are. A depth picture (foundry_new_depth, the size of the
 * target) keeps near things in front of far ones; it is cleared by
 * each foundry_3d. Faces are drawn only from their front: corners going
 * round anticlockwise as you look at it.
 *
 * Light: each corner is lit by the sun (by how much it faces it) and by
 * a dim light from everywhere, times its colour, then fades into the
 * haze with distance. With a texture, the texture's dots times that;
 * dots of it less than half solid aren't drawn (cut-outs). */

/* A corner of a triangle: 36 bytes. */
typedef struct {
    float x, y, z;                       /* where (metres, the mesh's own axes) */
    float nx, ny, nz;                    /* which way its face looks (length 1) */
    float u, v;                          /* its spot on the texture, 0 to 1 */
    u32 colour;                          /* 0xAARRGGBB (white with a texture, for its own colours); AA below ff: glows */
} foundry_corner;

typedef struct {
    int pool;                            /* the GPU data picture it's in (0: none) */
    u32 corners_at, triangles_at;        /* bytes in (0: no triangle list) */
    u32 count;                           /* corners drawn */
} foundry_mesh;

/* A mesh's place in the world: a turn, a size and a move, as three rows
 * (x, y, z) of four. foundry_place_at fills one in. */
typedef struct { float m[12]; } foundry_place;

/* Send a mesh: `count` corners and `triangle_count` triangles (three
 * corner numbers each). triangles NULL: every three corners are a
 * triangle. GS_OK, or GS_ERR_NO_MEMORY when there's no room (32 MB of
 * meshes, in eight 4 MB pools; one mesh must fit in one pool).
 * foundry_drop_mesh lets one go: a pool's room is used again once every
 * mesh in it has gone. foundry_forget_meshes lets them all go. */
int  foundry_new_mesh(const foundry_corner *corners, u32 count, const u32 *triangles,
                      u32 triangle_count, foundry_mesh *m);
void foundry_forget_meshes(void);
void foundry_drop_mesh(const foundry_mesh *m);

/* A depth picture, width by height dots (the target's size): > 0, or an
 * error. At most 8 a program. */
int  foundry_new_depth(u32 width, u32 height);
void foundry_drop_depth(int depth);

/* In a frame: draw 3D into `area` of the target from here on, with this
 * depth picture (cleared). foundry_2d goes back to 2D in the same frame
 * (clipping as it was). */
void foundry_3d(int depth, const struct gs_rect *area);
void foundry_2d(void);

/* The camera, at (x, y, z), turned `yaw` right of north and `pitch` up
 * (radians), seeing `fov` from top to bottom (radians). Nothing nearer
 * than `near` or further than `far` is drawn. aspect: the area's width
 * over its height. Set it any time before drawing. */
void foundry_camera(float x, float y, float z, float yaw, float pitch, float fov,
                    float near, float far, float aspect);
/* The light: which way the sun is (any length), its colour, the light
 * from everywhere, the haze's colour, and the distance at which the haze
 * hides half of what's behind it (0: no haze). Colours 0xRRGGBB. */
void foundry_light(const float towards_sun[3], u32 sun, u32 everywhere, u32 haze,
                   float haze_half);
/* Lamps: up to FOUNDRY_LAMPS points of light for the draws after this
 * (count 0: none). Each lights what's within `reach` metres, most near
 * it and on faces turned to it. Colour 0xRRGGBB.
 * Glow: a corner whose colour's alpha is below ff lights itself (at 00
 * it shows its own colour whatever the light): lamps, windows. */
#define FOUNDRY_LAMPS 16
typedef struct { float x, y, z, reach; u32 colour; } foundry_lamp;
void foundry_lamps(const foundry_lamp *lamps, int count);
/* A place: turned `pitch` up (round x), then `yaw` right (round y, seen
 * from above), made `scale` times as big, and moved to (x, y, z). */
void foundry_place_at(foundry_place *p, float x, float y, float z, float yaw, float pitch,
                      float scale);
/* Draw a mesh at a place. texture: a kept picture (or any picture, as
 * { picture, { 0, 0, width, height } }) or NULL for colours only. */
void foundry_draw_mesh(const foundry_mesh *m, const foundry_place *at, const foundry_kept *texture);
/* Textures: sharp (false, the start) or smooth (true). */
void foundry_smooth_3d(bool on);

#endif
