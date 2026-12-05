/* Ink: GS/OS 64's drawing library.
 *
 * Ink draws smooth shapes into a picture in memory: rectangles, rounded
 * rectangles, circles, and any outline made of straight lines, curves and
 * arcs, with cut-outs. It runs inside the program that uses it (like the
 * Toolbox), never in the kernel. Our own name, nodding to QuickDraw's pen.
 *
 * Points, not dots. Everything is measured in points. At 720p and 1080p a
 * point is one dot; at 4K it's 2 by 2 dots. A canvas knows its scale, so
 * the same drawing comes out the same size on every screen, just sharper.
 * Points can have fractions: 10.5 is half way across a dot.
 *
 * Smooth edges (anti-aliasing). A curve drawn in square dots looks like
 * steps. Ink works out how much of each dot along an edge the shape
 * covers (a quarter, say) and mixes that much of the shape's colour into
 * the dot, so the eye sees a smooth line.
 *
 * Colours are 32-bit: 0xAARRGGBB. AA is how solid the colour is (FF is
 * solid, 80 about half see-through). INK_RGB makes a solid colour.
 *
 * Every drawing call adds the area it touched to the canvas's "changed
 * area", so a program can send just that area to the screen
 * (ink_take_changed, then gs_screen_show). */
#ifndef INK_H
#define INK_H

#include "types.h"

typedef u32 ink_colour;
#define INK_RGB(r, g, b)  ((ink_colour)(0xff000000u | ((u32)(r) << 16) | ((u32)(g) << 8) | (u32)(b)))
#define INK_HEX(hex)      ((ink_colour)(0xff000000u | (u32)(hex)))

/* A picture to draw into: the screen, or later a window. */
typedef struct {
    u32  *pixels;            /* the top-left dot */
    int   width, height;     /* in dots */
    int   stride;            /* dots from the start of one row to the next */
    int   scale;             /* dots per point: 1, or 2 at 4K */
    int   changed_x0, changed_y0, changed_x1, changed_y1;   /* in dots; x1 <= x0 means nothing */
} ink_canvas;

void ink_canvas_init(ink_canvas *c, u32 *pixels, int width, int height, int stride, int scale);
/* The canvas's size in points. */
float ink_width(const ink_canvas *c);
float ink_height(const ink_canvas *c);
/* The area changed since the last call, in dots, ready for gs_screen_show.
 * Returns false if nothing changed. Clears it. */
bool ink_take_changed(ink_canvas *c, int *x, int *y, int *width, int *height);

/* ---- Simple shapes (positions and sizes in points) ---- */
void ink_fill(ink_canvas *c, ink_colour colour);                     /* the whole canvas */
void ink_rect(ink_canvas *c, float x, float y, float w, float h, ink_colour colour);
void ink_round_rect(ink_canvas *c, float x, float y, float w, float h, float radius, ink_colour colour);
void ink_circle(ink_canvas *c, float cx, float cy, float radius, ink_colour colour);

/* ---- Paths: any outline ----
 * A path is one or more closed outlines. Where outlines overlap, the
 * usual "non-zero" rule decides what's inside (as TrueType letters use):
 * an outline drawn the other way round inside another makes a hole.
 * For a cut-out that may stick out beyond the shape, use ink_fill_cut. */
typedef struct ink_path ink_path;

ink_path *ink_new_path(void);                     /* NULL if out of memory */
void ink_dispose_path(ink_path *p);
void ink_clear_path(ink_path *p);                 /* empty it, to reuse it */
void ink_move_to(ink_path *p, float x, float y);  /* starts a new outline */
void ink_line_to(ink_path *p, float x, float y);
void ink_quad_to(ink_path *p, float cx, float cy, float x, float y);   /* curve bent towards (cx, cy) */
/* An arc of the circle centred (cx, cy), from angle `from` to `to`, in
 * degrees: 0 points right, 90 down, 180 left, 270 up. `to` less than
 * `from` goes anticlockwise. A line joins it to the outline so far. */
void ink_arc(ink_path *p, float cx, float cy, float radius, float from, float to);
void ink_close(ink_path *p);                      /* back to the outline's start */
/* Whole outlines, added to a path. */
void ink_add_rect(ink_path *p, float x, float y, float w, float h);
void ink_add_round_rect(ink_path *p, float x, float y, float w, float h, float radius);
void ink_add_circle(ink_path *p, float cx, float cy, float radius);

void ink_fill_path(ink_canvas *c, const ink_path *p, ink_colour colour);
/* Fill `shape` with `cut` taken out of it (cut may be NULL). */
void ink_fill_cut(ink_canvas *c, const ink_path *shape, const ink_path *cut, ink_colour colour);

#endif
