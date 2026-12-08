/* The window server on the GPU (docs/gpu-spec.md, step 3).
 *
 * windowserver.c decides what goes where; this part keeps the GPU's
 * pictures and draws a frame with Foundry:
 *
 *   - the screen: a picture the screen's size the GPU draws into, then
 *     shown with gs_gpu_show (no copy through memory);
 *   - the desktop picture, uploaded once;
 *   - each window's two pictures (its shares), uploaded where they
 *     changed, drawn with rounded corners;
 *   - each window's frame and glow, drawn with Ink once into a kept
 *     picture (its "chrome"), and again only when it looks different;
 *   - the bar and open menus, drawn with Ink into a see-through picture
 *     the screen's size (the "overlay"), only where they changed;
 *   - a drag's picture.
 *
 * Pictures Ink draws onto clear dots are premultiplied, so the chrome,
 * the overlay, the drag and the desktop layer are drawn that way.
 *
 * If anything fails (no GPU, too many pictures), wsgpu_start or
 * wsgpu_end says so, and the window server draws with the CPU. */
#ifndef WINDOWSERVER_GPU_H
#define WINDOWSERVER_GPU_H

#include "gs.h"
#include "ink.h"

/* Make the screen's pictures. False: no GPU, or no room. Again is fine. */
bool wsgpu_start(const struct gs_screen_info *screen);
/* Let every picture go (the GPU is switched off). */
void wsgpu_stop(void);
bool wsgpu_failed(void);                 /* something went wrong since the start */

/* A window's SHOW: this area of its pictures changed (dots from the
 * inside's top left). */
void wsgpu_changed(int window, i32 x, i32 y, i32 w, i32 h);
/* A window, or its pair of pictures, is going: drop its GPU pictures. */
void wsgpu_forget(int window);
/* Forgets one of a window's pictures (Spare pictures: let go by its program). */
void wsgpu_forget_picture(int window, int which);

/* ---- A frame, back to front ---- */
/* The desktop: the picture (screen-sized, `version` changes when it's
 * drawn again), or a colour if dots is NULL. */
void wsgpu_begin(const u32 *dots, u32 version, u32 colour);
/* The GPU has picture `version` of the desktop: dots may be NULL for it,
 * so the window server needn't keep its own copy. */
bool wsgpu_backdrop_kept(u32 version);
/* A window's inside: picture `which` (share, pw x ph dots) into `to`,
 * with rounded corners. Where the picture doesn't reach, `panel`. */
void wsgpu_inside(int window, int which, int share, u32 pw, u32 ph, const struct gs_rect *to,
                  u32 top_radius, u32 bottom_radius, bool premultiplied, u32 panel);
/* A window's frame and glow, `area` in dots. Returns a canvas to draw
 * them into (clear, its top left at area's) if they must be drawn again
 * (key changed), else NULL; then wsgpu_chrome_drawn. */
bool wsgpu_chrome(int window, u32 key, const struct gs_rect *area, u32 top, u32 bottom, u32 side);
/* Then each piece (0 to 3): a canvas, and its top left in the area, in
 * dots; NULL if it has none. Top and bottom `top` and `bottom` dots,
 * whole; the sides `side` dots wide, one row, stretched between them.
 * A window too small to cut is one piece. */
ink_canvas *wsgpu_chrome_piece(int window, int piece, u32 *x, u32 *y);
void wsgpu_chrome_drawn(int window);
void wsgpu_chrome_draw(int window, const struct gs_rect *area);   /* put it on the frame */
/* The overlay: this area is cleared, and a canvas for it returned (its
 * top left at the area's). Then wsgpu_overlay_drawn. */
ink_canvas *wsgpu_overlay(const struct gs_rect *area);
void wsgpu_overlay_drawn(void);
void wsgpu_overlay_draw(void);           /* put it on the frame */
/* The overlay is only as tall as it needs to be: full screen while menus
 * or the peek use it, then, OVERLAY_REST_MS after, back to `rows` (the
 * bar's). `rows` 0: in use now. Returns how long until it shrinks, or
 * GS_FOREVER. */
u64  wsgpu_overlay_rest(u32 rows, u64 now);
/* A kept title strip, drawn once and moved by the GPU while it slides. */
ink_canvas *wsgpu_peek(u32 width, u32 height, u32 key);
void wsgpu_peek_drawn(void);
void wsgpu_peek_draw(u32 offset);
/* A drag's picture (premultiplied), `offset` bytes into a share, at x, y.
 * Each drag has its own number. share 0: no drag. */
void wsgpu_drag(u32 number, int share, u32 offset, u32 w, u32 h, i32 x, i32 y);
/* Send the frame and show this area. False if it failed. */
bool wsgpu_end(const struct gs_rect *show);

#endif
