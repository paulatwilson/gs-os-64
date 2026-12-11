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
typedef struct ink_engine ink_engine;
typedef struct ink_canvas {
    u32  *pixels;            /* the top-left dot (NULL on an engine's canvas) */
    int   width, height;     /* in dots */
    int   stride;            /* dots from the start of one row to the next */
    int   scale;             /* dots per point: 1, or 2 at 4K */
    float zoom;              /* points drawn this many times bigger (the Toolbox's
                                text size: 1, 1.25 or 1.5); ink_canvas_init sets 1 */
    int   changed_x0, changed_y0, changed_x1, changed_y1;   /* in dots; x1 <= x0 means nothing */
    const ink_engine *engine;   /* NULL: Ink draws the dots itself (ink_canvas_init) */
    bool  out_of_memory;     /* a drawing call couldn't finish (memory ran out), so
                                part of it is missing; ink_canvas_init clears it */
} ink_canvas;

void ink_canvas_init(ink_canvas *c, u32 *pixels, int width, int height, int stride, int scale);

/* Dots for one point on this canvas: its scale times its zoom. */
static inline float ink_dots(const ink_canvas *c)
{
    return (float)c->scale * (c->zoom > 0 ? c->zoom : 1.0f);
}

/* ---- Engines: Ink drawing somewhere other than dots in memory ----
 * A canvas with an engine has no dots. Ink still works out how much of
 * each dot a shape covers (so the result is the same as in memory), and
 * the engine mixes it in: Foundry's engine with the GPU (Ink's GPU
 * engine, docs/gpu-spec.md). Drawing goes to the engine in the order
 * it's called. On such a canvas ink_dim does nothing (it reads dots).
 * Programs don't make engines: they get a canvas from Foundry or the
 * Toolbox (tb_gpu_frame's `ink`). */
struct ink_engine {
    /* A rectangle with smooth edges, x0 to x1 and y0 to y1 in dots. */
    void (*rect)(ink_canvas *c, float x0, float y0, float x1, float y1, ink_colour colour);
    /* A shape Ink has drawn before, known by `key` (a hash of its outline
     * or its words, as seen from the dot (ax, ay)): true if the engine
     * still has it and drew it, at the same place from (ax, ay). Colour
     * 0: dots already coloured (below). */
    bool (*again)(ink_canvas *c, u64 key, int ax, int ay, ink_colour colour);
    /* A shape's cover: how much of each dot it covers (0 to 255), w by
     * h dots at (x, y), `row` bytes from one row to the next. The engine
     * may keep it as `key` (0: don't), seen from (ax, ay). */
    void (*cover)(ink_canvas *c, u64 key, int ax, int ay, int x, int y, int w, int h,
                  const u8 *cover, int row, ink_colour colour);
    /* Dots already mixed with their cover (a gradient), premultiplied
     * (as Ink draws onto clear dots), w by h at (x, y), `row` dots from
     * one row to the next. Kept as for cover. */
    void (*dots)(ink_canvas *c, u64 key, int ax, int ay, int x, int y, int w, int h,
                 const u32 *dots, int row);
};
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
/* Whether a point or outline couldn't be kept since it was made or
 * cleared (memory ran out): the path is missing part of its shape. */
bool ink_path_out_of_memory(const ink_path *p);
void ink_move_to(ink_path *p, float x, float y);  /* starts a new outline */
void ink_line_to(ink_path *p, float x, float y);
void ink_quad_to(ink_path *p, float cx, float cy, float x, float y);   /* curve bent towards (cx, cy) */
/* A curve with two control points, as PostScript, SVG and most drawing
 * programs use: it leaves towards (c1x, c1y) and arrives from (c2x, c2y). */
void ink_cubic_to(ink_path *p, float c1x, float c1y, float c2x, float c2y, float x, float y);
/* An arc of the circle centred (cx, cy), from angle `from` to `to`, in
 * degrees: 0 points right, 90 down, 180 left, 270 up. `to` less than
 * `from` goes anticlockwise. A line joins it to the outline so far. */
void ink_arc(ink_path *p, float cx, float cy, float radius, float from, float to);
void ink_close(ink_path *p);                      /* back to the outline's start */
/* Fill it by the even-odd rule (on) or the non-zero rule (off, the start;
 * ink_clear_path goes back to it): with even-odd, a dot is inside where a
 * line out from it crosses the outlines an odd number of times, so an
 * outline inside another is a hole whichever way round it goes. Used
 * when the path is filled, and when it's a `within` or a cut. */
void ink_path_even_odd(ink_path *p, bool on);
/* Whole outlines, added to a path. */
void ink_add_rect(ink_path *p, float x, float y, float w, float h);
void ink_add_round_rect(ink_path *p, float x, float y, float w, float h, float radius);
void ink_add_circle(ink_path *p, float cx, float cy, float radius);
/* rx across, ry up and down, as SVG's <ellipse>. */
void ink_add_ellipse(ink_path *p, float cx, float cy, float rx, float ry);

void ink_fill_path(ink_canvas *c, const ink_path *p, ink_colour colour);

/* Lines: the outlines of `line` drawn with a pen `width` points wide,
 * added to `out` as a shape to fill (so it can be clipped like any
 * other). An outline is open unless ink_close was called on it; open
 * ones get `cap` at both ends. Where lines meet: `join`; a mitred corner
 * longer than `miter_limit` times the width becomes bevelled (SVG's
 * default is 4). */
#define INK_CAP_BUTT    0                    /* stops square at the end point */
#define INK_CAP_ROUND   1
#define INK_CAP_SQUARE  2                    /* goes on half the width past it */
#define INK_JOIN_MITER  0                    /* a sharp corner */
#define INK_JOIN_ROUND  1
#define INK_JOIN_BEVEL  2                    /* the corner cut off */
void ink_stroke(ink_path *out, const ink_path *line, float width, int cap, int join, float miter_limit);
/* (out and line must be different paths: out grows as line is read.) */
/* Fill `shape` with `cut` taken out of it (cut may be NULL). */
void ink_fill_cut(ink_canvas *c, const ink_path *shape, const ink_path *cut, ink_colour colour);
/* Fill only the part of `shape` that's inside `within`. */
void ink_fill_within(ink_canvas *c, const ink_path *shape, const ink_path *within, ink_colour colour);
/* The same, inside every one of `within` (n of them, up to 4): clips
 * inside clips. */
void ink_fill_within_all(ink_canvas *c, const ink_path *shape, const ink_path *const *within, int n,
                         ink_colour colour);

/* Gradients: colours that change across a shape. A linear one runs from
 * (0,0) to (1,0) of its own space, the same along every line across it;
 * a radial one from its focal point (fx, fy) out to the circle of radius
 * 1 round (0,0). a to f place that space on the canvas, in points:
 * x' = a x + c y + e, y' = b x + d y + f. Stops are offsets from 0 to 1,
 * each no less than the one before, with their colours (and how solid
 * each is). Past the ends, `spread` says what happens. */
#define INK_MAX_STOPS     16
#define INK_SPREAD_PAD     0                 /* the end colours go on */
#define INK_SPREAD_REFLECT 1                 /* back and forth */
#define INK_SPREAD_REPEAT  2                 /* over and over */
typedef struct ink_gradient {
    bool  radial;
    int   spread;
    float a, b, c, d, e, f;
    float fx, fy;                            /* radial: inside the circle */
    int   stops;                             /* 1 to INK_MAX_STOPS */
    float offset[INK_MAX_STOPS];
    ink_colour colour[INK_MAX_STOPS];
} ink_gradient;
/* Fill like ink_fill_within_all (n may be 0), with a gradient, all of it
 * made `opacity` see-through (1: as the stops say). */
void ink_fill_gradient(ink_canvas *c, const ink_path *shape, const ink_path *const *within, int n,
                       const ink_gradient *g, float opacity);

/* ---- Blur, and dots of your own ----
 * For soft shadows and glows. Dots here are premultiplied, as Ink draws
 * them onto clear dots (0x00000000): draw a shape onto a clear block,
 * blur it, then lay it on the canvas. */

/* Blur a block of dots (width by height, `row` dots from one row to the
 * next) as a Gaussian blur would, `sx` dots across and `sy` down (each
 * the blur's standard deviation; 0 for none). Off the block's edges
 * counts as clear, so leave room round what's blurred. False if there's
 * no memory (nothing changed). */
bool ink_blur(u32 *dots, int width, int height, int row, float sx, float sy);

/* Lay a block of premultiplied dots on the canvas, its top left at dot
 * (x, y) (in dots, not points), over what's there. Works on a GPU canvas
 * too (Ink's engine). */
void ink_draw_dots(ink_canvas *c, int x, int y, const u32 *dots, int width, int height, int row);
/* The same block stretched to fill the box at (x, y), w by h (points,
 * as other shapes), turned `turn` radians clockwise round the box's
 * middle (as foundry_picture_turned turns), `opacity` (0 to 1) more
 * see-through still. smooth: neighbouring dots blended, for smooth
 * stretching and smooth turned edges; false: each dot kept square and
 * sharp, for pixel art. So a picture drawn once (a sprite) can be drawn
 * again anywhere, as Foundry draws kept pictures, without the GPU.
 * Works on a GPU canvas too. Marks the canvas out of memory if it
 * couldn't. */
void ink_draw_dots_turned(ink_canvas *c, const u32 *dots, int width, int height, int row, float x, float y,
                          float w, float h, float opacity, float turn, bool smooth);

/* ---- Text ----
 * Fonts are standard TrueType files (our own is Ada.64, in System/Fonts).
 * Each font is checked before it's used (see userland/ink/fontcheck.c);
 * one that fails is refused with a reason, and the program carries on
 * with another. Letters are read by stb_truetype and filled by Ink, so
 * they're as smooth as Ink's shapes. Sizes are in points: the font's em
 * (its letter height scale) is `size` points. No kerning yet. */
typedef struct ink_font ink_font;

/* The reason Ink gives, for a font or a picture, when there's no memory
 * left: always this one, so a caller can tell running out of memory from
 * a fault in the file (comparing with it). */
extern const char ink_out_of_memory[];

/* Read and check a font file. NULL if it can't be used, with the reason
 * in why (a short phrase, such as "isn't a TrueType font"). */
ink_font *ink_open_font(const char *path, char *why, int why_size);
/* The same for a font already in memory (copied, so the caller keeps its own). */
ink_font *ink_font_from_memory(const void *data, u64 length, const char **why);
void ink_dispose_font(ink_font *f);

/* Height above and below the baseline, and the gap between lines, in points. */
void  ink_font_metrics(ink_font *f, float size, float *ascent, float *descent, float *line_gap);
/* Whether the font has a letter for character c (Unicode). */
bool  ink_font_has(ink_font *f, u32 c);
/* How wide `text` (UTF-8) is, in points. */
float ink_text_width(ink_font *f, float size, const char *text);
/* `text` (UTF-8) in capitals, as CSS's text-transform: uppercase makes
 * it (a theme's button-label can ask for it), into out (size bytes, the
 * ending 0 included; cut short at a whole letter if it doesn't fit). ß
 * becomes SS. Latin, Greek and Cyrillic; other letters stay as they are.
 * Returns the bytes written. */
int ink_text_upper(const char *text, char *out, int size);
/* Draw `text` with its baseline at y, starting at x. Returns its width. */
float ink_text(ink_canvas *c, ink_font *f, float size, float x, float y, const char *text, ink_colour colour);
/* The outlines of `text`, as ink_text would draw it, handed one step at a
 * time to `step` (for SVG's <text>, which becomes shapes): MOVE starts an
 * outline at p[0], p[1]; LINE goes to p[0], p[1]; QUAD curves towards
 * p[0], p[1] and ends at p[2], p[3]. `spacing` points go after each
 * letter. Returns how far the text went (its width, with the spacing),
 * or -1 if `step` said false or a letter couldn't be read. */
#define INK_OUTLINE_MOVE 0
#define INK_OUTLINE_LINE 1
#define INK_OUTLINE_QUAD 2
typedef bool (*ink_outline_step)(void *ctx, int kind, const float *p);
float ink_text_outline(ink_font *f, float size, float x, float y, float spacing, const char *text,
                       ink_outline_step step, void *ctx);

/* ---- Pictures (userland/ink/svg.c) ----
 * SVG files: the part of SVG that flat pictures use (shapes, paths,
 * fills, lines, transforms, clips, gradients, <use>, style sheets, dashes,
 * text in GS/OS's own fonts; the full list is at the top of svg.c). Each
 * file is checked as it's read; one using anything else (filters, masks)
 * is refused with a
 * reason, rather than drawn wrong. Pictures are drawn from their shapes
 * each time, so they're sharp at any size. */
typedef struct ink_picture ink_picture;

/* Read a picture. NULL if it can't be used, with the reason in why ("uses
 * a gradient or pattern, which GS/OS can't draw yet"). */
ink_picture *ink_open_picture(const char *path, char *why, int why_size);
ink_picture *ink_picture_from_memory(const void *data, u64 length, const char **why);
/* The same, with settings: colours the picture names but leaves to the
 * program (var(--accent), var(--accent-light), var(--wait), given with
 * their dashes), and whether to use its light set (the colour names in
 * its @media (prefers-color-scheme: light), where it has them). A
 * picture using the system's colours without them given is refused. */
typedef struct {
    const char *name;                          /* "--accent" */
    ink_colour  colour;
} ink_named_colour;
typedef struct {
    const ink_named_colour *colours;
    int  ncolours;
    bool light;
} ink_picture_settings;
ink_picture *ink_open_picture_with(const char *path, const ink_picture_settings *settings, char *why,
                                   int why_size);
ink_picture *ink_picture_from_memory_with(const void *data, u64 length, const ink_picture_settings *settings,
                                          const char **why);
void ink_dispose_picture(ink_picture *pic);
/* Its own size, in its own units (the SVG's viewBox). */
void ink_picture_size(const ink_picture *pic, float *width, float *height);
/* Draw it fitted into the box (x, y, width, height), in points, centred,
 * keeping its shape; opacity 1 is solid. */
void ink_draw_picture(ink_canvas *c, const ink_picture *pic, float x, float y, float width, float height,
                      float opacity);
/* Draw it stretched to fill the box exactly, as a title bar or a frame is
 * drawn at any size. One unit of the picture is one point. Its edges,
 * `left`, `top`, `right` and `bottom` units in from each side, keep their
 * size; only the part between them stretches, across and down. So round
 * corners stay round, and lines keep their width everywhere. If the box
 * is too small for the edges, they shrink (lines too) until they fit.
 * All four 0: the whole picture stretches, lines one point a unit. A
 * gradient is stretched as the part of the picture its shape's middle is
 * in. */
void ink_draw_picture_stretched(ink_canvas *c, const ink_picture *pic, float x, float y, float width,
                                float height, float left, float top, float right, float bottom, float opacity);

/* A theme's pieces: pictures inside the picture with data-piece
 * (docs/theme-format-spec.md). Found by name and data-state (NULL or ""
 * for the normal one); at scale 1, a data-scale="1" one is picked if
 * there is one. -1 if there's none. */
int ink_find_piece(const ink_picture *pic, const char *name, const char *state, int scale);
/* Its own size, in the picture's units (points). */
void ink_piece_size(const ink_picture *pic, int piece, float *width, float *height);
/* Draw one piece on its own into the box (x, y, width, height), in
 * points. With data-edges its edges keep their size and its middle
 * stretches, or repeats like tiles with data-repeat (the last tile cut
 * off where the box ends). Without, it's fitted in, keeping its shape. */
void ink_draw_piece(ink_canvas *c, const ink_picture *pic, int piece, float x, float y, float width, float height,
                    float opacity);
/* The widest box no wider than `width` that shows only whole tiles
 * across (for a progress fill that lights a segment at a time). */
float ink_piece_whole_tiles(const ink_picture *pic, int piece, float width);
/* A piece drawn once into dots and kept (blur and all), for a canvas
 * with `scale` dots a point at text size `zoom` (ink_canvas's). Drawn,
 * the dots are cut into nine: the corners keep their size, the edges
 * stretch one way and the middle both, so a window's frame and shadow
 * needn't be blurred again on every frame of a resize. A piece with
 * data-repeat, one too big to keep, or a canvas of another scale or
 * zoom is drawn from its shapes instead. Keep it no longer than the
 * picture. NULL only if there's no memory. */
typedef struct ink_kept_piece ink_kept_piece;
ink_kept_piece *ink_keep_piece(const ink_picture *pic, int piece, int scale, float zoom);
void ink_draw_kept_piece(ink_canvas *c, const ink_kept_piece *k, float x, float y, float width, float height,
                         float opacity);
void ink_dispose_kept_piece(ink_kept_piece *k);
/* A theme's text sample (<text data-piece="label">, or button-label and
 * the like, with an optional data-state): the style the real words on
 * controls are drawn in. Found by name and state (NULL or "" for the
 * normal one); false if there's none. The font is the GS/OS font the
 * sample's font-family picks; sizes are in points; the colour is its
 * fill, with its opacity (clear if it has none). With upper, the words
 * go in capitals (ink_text_upper). A sample's filters (a glow) aren't
 * given yet. */
typedef struct {
    char  font[32];                            /* "Ada.64", "Ada.64 Mono" or "Woz.40" */
    float size;
    ink_colour colour;
    float spacing;                             /* letter-spacing, added after each letter */
    bool  upper;
} ink_text_style;
bool ink_find_text_sample(const ink_picture *pic, const char *name, const char *state, ink_text_style *out);
/* A piece's hidden circle (<circle data-hot>, or data-pivot if pivot):
 * its centre, in points from the piece's top left at its own size. False
 * if it has none. Those circles are never drawn. */
bool ink_piece_point(const ink_picture *pic, int piece, bool pivot, float *x, float *y);
/* A piece's data-turn: the angles in degrees for 0% and 100% (0 straight
 * up, turning clockwise). False if it has none. */
bool ink_piece_turn(const ink_picture *pic, int piece, float *from, float *to);
/* Draw a piece at its own size, its pivot (or else its middle) at (x, y)
 * in points, turned `degrees` clockwise about it: the wait hands, a
 * needle, a turn selector. Turned 0, it's just moved there: a marker
 * sliding along a bar. */
void ink_draw_piece_turned(ink_canvas *c, const ink_picture *pic, int piece, float x, float y, float degrees,
                           float opacity);

/* ---- The GS/OS look (userland/ink/look.c) ----
 * Pieces shared by the system's screens: the startup screen, the login
 * screen, and later the desktop's menu bar. */
extern const ink_colour ink_rainbow[6];      /* green, yellow, orange, red, purple, blue */
/* The disk badge, 72 by 80 badge units, centred on (cx, cy); a unit is
 * `unit` points (1.3 on the startup screen, 0.2 in a menu bar). */
void ink_badge(ink_canvas *c, float cx, float cy, float unit);
/* Every dot of `was` (a copy of the whole canvas), mixed toward a
 * colour: `keep` out of 256 (256 = unchanged, 0 = plain `toward`). One
 * step of a fade. */
void ink_dim(ink_canvas *c, const u32 *was, ink_colour toward, int keep);

#endif
