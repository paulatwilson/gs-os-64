/* Foundry's 2D insides for Ink's GPU engine (GPU step 7). Not for
 * programs: they use foundry.h. The 3D part's helpers are in
 * foundry_private.h. */
#ifndef FOUNDRY_2D_H
#define FOUNDRY_2D_H

#include "foundry.h"

/* Draw a cover: `from` (dots) of picture `sheet`, whose dots each hold
 * four covers, one a byte (`channel` 0 to 3: byte 0 is the lowest of
 * the u32), dot for dot at (x, y) on the target, tinted `colour`
 * (0xAARRGGBB, straight). Mixed as Ink mixes. */
void fd2_cover(int sheet, u32 channel, const struct gs_rect *from, i32 x, i32 y, u32 colour);

/* A rectangle with smooth edges, as ink_rect: x0 to x1, y0 to y1, in
 * dots on the target (fractions allowed). */
void fd2_rect(float x0, float y0, float x1, float y1, u32 colour);

/* Draw `from` (dots) of a picture of premultiplied dots, dot for dot,
 * at (x, y) on the target. */
void fd2_dots(int picture, const struct gs_rect *from, i32 x, i32 y);

/* Called before each list is sent, so pictures the list draws from can
 * be sent to the GPU first. */
void fd2_on_submit(void (*fn)(void));

/* The frame's target picture and its size in dots; 0 if no frame. */
u32 fd2_target(u32 *width, u32 *height);

#endif
