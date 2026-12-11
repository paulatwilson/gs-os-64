/* Ink.tnkl's functions (docs/tinker-spec.md, milestone 3): drawing on a
 * window's canvas with Ink (ink.h), from its onPaint handler (toolbox.c
 * hands the canvas over). Places and sizes are in points, as Ink's are;
 * a colour is 0xAARRGGBB, as Ink's is (AA is how solid: FF solid, 00
 * not drawn).
 *
 * A path is Ink's, freed once nothing holds it.
 *
 * Fonts are named, as in System/Fonts ("Ada.64", "Ada.64 Mono"): each is
 * opened the first time it's named and kept, so there's nothing for a
 * program to free. */

#include "runtime.h"
#include "ink.h"
#include "gs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* The canvas to draw on now: only while its window paints. */
static ink_canvas *drawing(const struct tk_handle *canvas)
{
    const struct tk_canvas *c = canvas->c;
    if (!c->ink)
        tk_rt_stop_here(TK_STOP_NOT_PAINTING);
    return c->ink;
}

/* Ink draws as much as it can when memory runs out, and marks the
 * canvas; Tinker stops, as it does wherever memory runs out. Checked
 * after every drawing call. */
static void drawn(const struct tk_handle *canvas)
{
    const struct tk_canvas *c = canvas->c;
    if (c->ink->out_of_memory)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
}

static ink_colour colour_of(i64 rgb)
{
    if (rgb < 0 || rgb > 0xffffffff)
        tk_rt_stop_here(TK_STOP_NOT_A_COLOUR);
    return (ink_colour)rgb;
}

void tinker_fill(struct tk_handle *c, i64 colour)
{
    ink_fill(drawing(c), colour_of(colour));
    drawn(c);
}

void tinker_rect(struct tk_handle *c, double x, double y, double width, double height, i64 colour)
{
    ink_rect(drawing(c), (float)x, (float)y, (float)width, (float)height, colour_of(colour));
    drawn(c);
}

void tinker_roundRect(struct tk_handle *c, double x, double y, double width, double height, double radius,
                      i64 colour)
{
    ink_round_rect(drawing(c), (float)x, (float)y, (float)width, (float)height, (float)radius,
                   colour_of(colour));
    drawn(c);
}

void tinker_circle(struct tk_handle *c, double x, double y, double radius, i64 colour)
{
    ink_circle(drawing(c), (float)x, (float)y, (float)radius, colour_of(colour));
    drawn(c);
}

/* ---- Fonts ---- */

/* Every font named so far, kept. */
static struct font {
    char *name;
    ink_font *font;
} *fonts;
static i64 font_count, font_room;

/* A font by its name in System/Fonts, opened once and kept. */
static ink_font *font_named(const struct tk_string *name)
{
    for (i64 i = 0; i < font_count; i++)
        if (strcmp(fonts[i].name, name->bytes) == 0)
            return fonts[i].font;
    struct gs_volume_info vol;
    if (strchr(name->bytes, '/') || gs_volume(&vol) != GS_OK)
        tk_rt_stop_here(TK_STOP_NO_FONT);
    char path[400], why[120];
    snprintf(path, sizeof(path), "/%s/System/Fonts/%s", vol.name, name->bytes);
    ink_font *f = ink_open_font(path, why, sizeof(why));
    if (!f)
        tk_rt_stop_here(strcmp(why, ink_out_of_memory) == 0 ? TK_STOP_OUT_OF_MEMORY : TK_STOP_NO_FONT);
    if (font_count == font_room) {
        i64 room = font_room ? font_room * 2 : 4;
        struct font *more = realloc(fonts, (usize)room * sizeof(*more));
        if (!more)
            tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
        fonts = more;
        font_room = room;
    }
    char *kept = malloc((usize)name->len + 1);
    if (!kept)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    memcpy(kept, name->bytes, (usize)name->len + 1);
    fonts[font_count++] = (struct font){ kept, f };
    return f;
}

/* The same for the rest of the runtime (Toolbox's drawCursor, toolbox.c). */
struct ink_font *tk_font_named(const struct tk_string *name)
{
    return font_named(name);
}

u32 tk_colour(i64 colour)
{
    return colour_of(colour);
}

/* Words with their baseline at y, starting at x; gives back how wide
 * they are. */
double tinker_text(struct tk_handle *c, double x, double y, struct tk_string *words, struct tk_string *font,
                   double size, i64 colour)
{
    ink_canvas *ink = drawing(c);
    ink_colour ink_c = colour_of(colour);
    double width = ink_text(ink, font_named(font), (float)size, (float)x, (float)y, words->bytes, ink_c);
    drawn(c);
    return width;
}

double tinker_textWidth(struct tk_string *words, struct tk_string *font, double size)
{
    return ink_text_width(font_named(font), (float)size, words->bytes);
}

/* ---- Pictures ---- */

static void give_up_picture(void *pic)
{
    ink_dispose_picture(pic);
}

/* An SVG file, read and checked (one using what GS/OS can't draw is
 * refused, with why), or none and the error. Freed once nothing holds
 * it. No memory left stops the program, as anywhere in Tinker. */
struct tk_two tinker_openPicture(struct tk_string *file)
{
    char why[160];
    ink_picture *pic = ink_open_picture(file->bytes, why, sizeof(why));
    struct tk_two r = { 0, 0 };
    if (pic)
        r.a = (i64)tk_rt_handle(pic, give_up_picture);
    else if (strcmp(why, ink_out_of_memory) == 0)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    else
        r.b = (i64)tk_rt_error_about(file->bytes, (usize)file->len, why);
    return r;
}

/* An SVG picture from its text, as an SVG file holding it is read. */
struct tk_two tinker_pictureOf(struct tk_string *svg)
{
    const char *why = NULL;
    ink_picture *pic = ink_picture_from_memory(svg->bytes, (u64)svg->len, &why);
    struct tk_two r = { 0, 0 };
    if (pic)
        r.a = (i64)tk_rt_handle(pic, give_up_picture);
    else if (why && strcmp(why, ink_out_of_memory) == 0)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    else
        r.b = (i64)tk_rt_error_about("the picture", strlen("the picture"), why ? why : "can't be read");
    return r;
}

/* Drawn fitted into the box, centred, keeping its shape; opacity 1 is
 * solid, 0 not there at all. */
void tinker_drawPicture(struct tk_handle *c, struct tk_handle *picture, double x, double y, double width,
                        double height, double opacity)
{
    ink_draw_picture(drawing(c), picture->c, (float)x, (float)y, (float)width, (float)height, (float)opacity);
    drawn(c);
}

/* Drawn to fill the box, its edges (in its own units, a point each)
 * keeping their size; only the part between stretches. */
void tinker_drawPictureStretched(struct tk_handle *c, struct tk_handle *picture, double x, double y, double width,
                                 double height, double left, double top, double right, double bottom,
                                 double opacity)
{
    ink_draw_picture_stretched(drawing(c), picture->c, (float)x, (float)y, (float)width, (float)height,
                               (float)left, (float)top, (float)right, (float)bottom, (float)opacity);
    drawn(c);
}

/* Its own size, in its own units (the SVG's viewBox). */
struct tk_two tinker_pictureSize(struct tk_handle *picture)
{
    float width, height;
    ink_picture_size(picture->c, &width, &height);
    double w = width, h = height;
    struct tk_two r;
    memcpy(&r.a, &w, sizeof(r.a));
    memcpy(&r.b, &h, sizeof(r.b));
    return r;
}

/* ---- Paths: any outline, as Ink's ---- */

static void give_up_path(void *path)
{
    ink_dispose_path(path);
}

/* Ink keeps going when a path can't grow, missing part of its shape;
 * Tinker stops, as it does wherever memory runs out. */
static void kept(const struct tk_handle *path)
{
    if (ink_path_out_of_memory(path->c))
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
}

/* An empty path, freed once nothing holds it. */
struct tk_handle *tinker_newPath(void)
{
    return tk_rt_handle(ink_new_path(), give_up_path);
}

void tinker_clearPath(struct tk_handle *path)
{
    ink_clear_path(path->c);
}

void tinker_moveTo(struct tk_handle *path, double x, double y)
{
    ink_move_to(path->c, (float)x, (float)y);
    kept(path);
}

void tinker_lineTo(struct tk_handle *path, double x, double y)
{
    ink_line_to(path->c, (float)x, (float)y);
    kept(path);
}

void tinker_quadTo(struct tk_handle *path, double cx, double cy, double x, double y)
{
    ink_quad_to(path->c, (float)cx, (float)cy, (float)x, (float)y);
    kept(path);
}

void tinker_cubicTo(struct tk_handle *path, double c1x, double c1y, double c2x, double c2y, double x, double y)
{
    ink_cubic_to(path->c, (float)c1x, (float)c1y, (float)c2x, (float)c2y, (float)x, (float)y);
    kept(path);
}

void tinker_arc(struct tk_handle *path, double cx, double cy, double radius, double from, double to)
{
    ink_arc(path->c, (float)cx, (float)cy, (float)radius, (float)from, (float)to);
    kept(path);
}

void tinker_close(struct tk_handle *path)
{
    ink_close(path->c);
}

void tinker_pathEvenOdd(struct tk_handle *path, i64 on)
{
    ink_path_even_odd(path->c, on != 0);
}

void tinker_addRect(struct tk_handle *path, double x, double y, double width, double height)
{
    ink_add_rect(path->c, (float)x, (float)y, (float)width, (float)height);
    kept(path);
}

void tinker_addRoundRect(struct tk_handle *path, double x, double y, double width, double height, double radius)
{
    ink_add_round_rect(path->c, (float)x, (float)y, (float)width, (float)height, (float)radius);
    kept(path);
}

void tinker_addCircle(struct tk_handle *path, double cx, double cy, double radius)
{
    ink_add_circle(path->c, (float)cx, (float)cy, (float)radius);
    kept(path);
}

void tinker_addEllipse(struct tk_handle *path, double cx, double cy, double rx, double ry)
{
    ink_add_ellipse(path->c, (float)cx, (float)cy, (float)rx, (float)ry);
    kept(path);
}

/* One step of a letter's outline (ink_text_outline), added to the path. */
static bool outline_step(void *path, int kind, const float *p)
{
    if (kind == INK_OUTLINE_MOVE)
        ink_move_to(path, p[0], p[1]);
    else if (kind == INK_OUTLINE_LINE)
        ink_line_to(path, p[0], p[1]);
    else
        ink_quad_to(path, p[0], p[1], p[2], p[3]);
    return true;
}

/* Words' outlines, added to the path as text would draw them; how wide
 * they are. A letter Ink couldn't read into memory stops, as anywhere. */
double tinker_addText(struct tk_handle *path, double x, double y, struct tk_string *words, struct tk_string *font,
                      double size, double spacing)
{
    float width = ink_text_outline(font_named(font), (float)size, (float)x, (float)y, (float)spacing, words->bytes,
                                   outline_step, path->c);
    if (width < 0)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    kept(path);
    return width;
}

void tinker_fillPath(struct tk_handle *c, struct tk_handle *path, i64 colour)
{
    ink_fill_path(drawing(c), path->c, colour_of(colour));
    drawn(c);
}

/* The outlines of `line` drawn with a pen `width` wide, added to `out`
 * as a shape to fill. Ends and corners are Ink's own numbers (capButt
 * and the rest in Ink.tnkl); anything else stops, as a colour does. */
void tinker_stroke(struct tk_handle *out, struct tk_handle *line, double width, i64 cap, i64 join,
                   double miterLimit)
{
    if (cap != INK_CAP_BUTT && cap != INK_CAP_ROUND && cap != INK_CAP_SQUARE)
        tk_rt_stop_here(TK_STOP_NOT_A_CAP);
    if (join != INK_JOIN_MITER && join != INK_JOIN_ROUND && join != INK_JOIN_BEVEL)
        tk_rt_stop_here(TK_STOP_NOT_A_JOIN);
    if (out == line)
        tk_rt_stop_here(TK_STOP_SAME_PATH);
    ink_stroke(out->c, line->c, (float)width, (int)cap, (int)join, (float)miterLimit);
    kept(out);
}

/* ---- Filling with a cut-out, within other paths, and with gradients ---- */

void tinker_fillCut(struct tk_handle *c, struct tk_handle *shape, struct tk_handle *cut, i64 colour)
{
    ink_fill_cut(drawing(c), shape->c, cut->c, colour_of(colour));
    drawn(c);
}

/* Ink's paths from a Tinker list of them, up to the 4 Ink takes. */
#define MOST_WITHIN 4
static int within_of(const struct tk_list *within, const ink_path *out[MOST_WITHIN])
{
    if (within->len > MOST_WITHIN)
        tk_rt_stop_here(TK_STOP_TOO_MANY_WITHIN);
    for (i64 i = 0; i < within->len; i++)
        out[i] = ((const struct tk_handle *)within->items[i])->c;
    return (int)within->len;
}

void tinker_fillWithinAll(struct tk_handle *c, struct tk_handle *shape, struct tk_list *within, i64 colour)
{
    const ink_path *in[MOST_WITHIN];
    int n = within_of(within, in);
    ink_fill_within_all(drawing(c), shape->c, in, n, colour_of(colour));
    drawn(c);
}

/* Ink.tnkl's Gradient, a record: its fields are kept in the order of
 * their names (runtime.h), so these are their places. */
enum gradient_field {
    G_A, G_B, G_C, G_COLOURS, G_D, G_E, G_F, G_FX, G_FY, G_OFFSETS, G_RADIAL, G_SPREAD,
};

static double decimal(i64 bits)
{
    double d;
    memcpy(&d, &bits, sizeof(d));
    return d;
}

/* Ink's gradient from Tinker's, checked as Ink needs it. */
static void gradient_of(const struct tk_record *r, ink_gradient *g)
{
    const struct tk_list *offsets = (const struct tk_list *)r->fields[G_OFFSETS];
    const struct tk_list *colours = (const struct tk_list *)r->fields[G_COLOURS];
    i64 spread = r->fields[G_SPREAD];
    if (offsets->len < 1 || offsets->len > INK_MAX_STOPS || offsets->len != colours->len ||
        (spread != INK_SPREAD_PAD && spread != INK_SPREAD_REFLECT && spread != INK_SPREAD_REPEAT))
        tk_rt_stop_here(TK_STOP_NOT_A_GRADIENT);
    *g = (ink_gradient){
        .radial = r->fields[G_RADIAL] != 0,
        .spread = (int)spread,
        .a = (float)decimal(r->fields[G_A]), .b = (float)decimal(r->fields[G_B]),
        .c = (float)decimal(r->fields[G_C]), .d = (float)decimal(r->fields[G_D]),
        .e = (float)decimal(r->fields[G_E]), .f = (float)decimal(r->fields[G_F]),
        .fx = (float)decimal(r->fields[G_FX]), .fy = (float)decimal(r->fields[G_FY]),
        .stops = (int)offsets->len,
    };
    for (i64 i = 0; i < offsets->len; i++) {
        double at = decimal(offsets->items[i]);
        if (!(at >= 0 && at <= 1) || (i && at < g->offset[i - 1]))
            tk_rt_stop_here(TK_STOP_NOT_A_GRADIENT);
        g->offset[i] = (float)at;
        g->colour[i] = colour_of(colours->items[i]);
    }
}

/* Filled within every one of within (none: all of it), with the gradient,
 * all of it made opacity see-through (1: as its colours say). */
void tinker_fillGradient(struct tk_handle *c, struct tk_handle *shape, struct tk_list *within,
                         struct tk_record *gradient, double opacity)
{
    const ink_path *in[MOST_WITHIN];
    int n = within_of(within, in);
    ink_gradient g;
    gradient_of(gradient, &g);
    ink_fill_gradient(drawing(c), shape->c, in, n, &g, (float)opacity);
    drawn(c);
}

/* ---- Blurred: drawn on clear dots of its own, blurred, then laid over ---- */

/* Everything draw draws comes out blurred: the canvas lends it a clear
 * block of dots the canvas's size (its canvas for the call), then only
 * what it drew, and room for the blur round it, is blurred and laid on
 * the canvas, which may be the GPU's (ink_draw_dots works on either).
 * sx and sy are in points. Hands back draw's error. */
i64 tinker_blurred(struct tk_handle *canvas, double sx, double sy, struct tk_function *draw)
{
    ink_canvas *under = drawing(canvas);
    struct tk_canvas *c = canvas->c;
    if (!(sx >= 0) || !(sy >= 0))
        tk_rt_stop_here(TK_STOP_BELOW_ZERO);
    int w = under->width, h = under->height;
    u32 *block = calloc((usize)w * (usize)h, sizeof(*block));
    if (!block)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    ink_canvas own;
    ink_canvas_init(&own, block, w, h, w, under->scale);
    own.zoom = under->zoom;
    c->ink = &own;
    tk_rt_retain_as((i64)canvas, &tk_rt_shape_handle);     /* draw takes this one over */
    const i64 values[1] = { (i64)canvas };
    const struct tk_shape *const shapes[1] = { &tk_rt_shape_handle };
    i64 err = tk_rt_hand(draw, values, shapes, 1);
    c->ink = under;
    if (own.out_of_memory) {
        free(block);
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    }
    int x, y, dw, dh;
    if (ink_take_changed(&own, &x, &y, &dw, &dh)) {
        /* Room round it for the blur to spread into: three of its
         * standard deviations, kept on the block. */
        float dots = ink_dots(under);
        int mx = (int)ceilf(3 * (float)sx * dots), my = (int)ceilf(3 * (float)sy * dots);
        int x0 = x - mx > 0 ? x - mx : 0, y0 = y - my > 0 ? y - my : 0;
        int x1 = x + dw + mx < w ? x + dw + mx : w, y1 = y + dh + my < h ? y + dh + my : h;
        u32 *part = block + (usize)y0 * (usize)w + (usize)x0;
        if (!ink_blur(part, x1 - x0, y1 - y0, w, (float)sx * dots, (float)sy * dots)) {
            free(block);
            tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
        }
        ink_draw_dots(under, x0, y0, part, x1 - x0, y1 - y0, w);
    }
    free(block);
    drawn(canvas);
    return err;
}
