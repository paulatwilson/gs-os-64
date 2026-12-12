/* Ink: pictures from SVG files (Paul's choice: a standard format, read
 * by our own small reader, like Ada.64's TrueType files).
 *
 * SVG is a big standard. This reader takes the part of it that flat,
 * GS/OS-style pictures use, and refuses anything else with a reason
 * rather than drawing it wrong:
 *
 *   - elements: svg, g, a, defs, clipPath, rect, circle, ellipse, line,
 *     polyline, polygon, path, use, symbol, style, text, tspan; title,
 *     desc, metadata, animation (animate, set and the like) and other
 *     namespaces' elements (an editor's own, as sodipodi:namedview) are
 *     skipped, as they're never drawn
 *   - paths: every command (M L H V C S Q T A Z, and their small letters)
 *   - fill and stroke: none, #rgb, #rgba, #rrggbb, #rrggbbaa, rgb(),
 *     rgba(), hsl(), hsla(), currentColor (with color) and the 148 CSS
 *     colour names; stroke-width, -linecap, -linejoin, -miterlimit,
 *     -dasharray (lengths, up to 16) and -dashoffset; opacity,
 *     fill-opacity, stroke-opacity; fill-rule and clip-rule (nonzero or
 *     evenodd)
 *   - transform: matrix, translate, scale, rotate, skewX, skewY
 *   - clip-path="url(#id)", to a clipPath defined before it
 *   - gradients: linearGradient and radialGradient with their stops
 *     (offset, stop-color, stop-opacity), gradientUnits,
 *     gradientTransform, spreadMethod (pad, reflect, repeat), a focal
 *     point, and href to borrow another's stops and settings; used as
 *     fill="url(#id)" or stroke="url(#id)", defined before the shape
 *   - <use href="#id"> (or xlink:href) of anything defined before it,
 *     moved by x and y; a <symbol> it shows is fitted into its width and
 *     height. Up to 8 uses inside uses, and never one inside itself
 *   - style sheets (<style>, anywhere in the file) and style="": tag,
 *     .class and #id selectors, inside (a b) and directly inside (a > b),
 *     several apart by commas. Presentation attributes, then the sheet's
 *     rules (by specificity, then order), then style="", as CSS says.
 *     Animation (@keyframes, @media for prefers-reduced-motion) and
 *     :hover and the like are skipped: a still picture never shows them
 *
 *   - text: <text> and <tspan> with x, y, dx and dy (one number each),
 *     font-family, font-size (px, pt, em, %), the font shorthand,
 *     text-anchor, letter-spacing, text-transform: uppercase and the
 *     middle, hanging and bottom
 *     baselines; &-codes. Text becomes outlines as it's read (see
 *     "Text", below)
 *
 *   - filters, for shadows and glows: feGaussianBlur, feDropShadow,
 *     feOffset, feFlood, feComposite, feMerge, feColorMatrix, feBlend
 *     (see "Filters", below)
 *
 * Refused: patterns, other filter steps, masks, markers, textPath, images, other
 * @-rules and selectors, scripts, entities.
 * Group opacity is passed down to each shape in the group, so where
 * shapes in a see-through group overlap, the overlap shows a little
 * darker than a browser would draw it.
 *
 * Nothing in the file is trusted: sizes, counts, nesting and numbers are
 * all limited, and every read stays inside the text. The file is read
 * once into a list of shapes, already moved by their transforms; drawing
 * scales that list into a box of any size, so pictures stay sharp at
 * every size and at 4K. */

#include "gs.h"
#include "ink.h"
#include "math.h"
#include "ink_files.h"

#define MAX_BYTES     (1u * 1024 * 1024)
#define MAX_ELEMENTS  8192
#define MAX_DEPTH     32
#define MAX_FLOATS    (1u << 20)              /* numbers kept for all the outlines together */
#define MAX_CLIPS     64
#define MAX_GRADIENTS 1024                    /* a painted room has hundreds (Little Foxcroft) */
#define MAX_NUMBER    1e6f
#define MAX_USE_DEPTH 8                       /* <use>s inside what other <use>s show */
#define MAX_RULES     1024                    /* style sheet rules (one a selector) */
#define MAX_NAMES     128                     /* colour names (--name) a picture sets */
#define MAX_MATCHES   64                      /* rules that match one element */
#define MAX_CLASSES   4                       /* .classes in one part of a selector */
#define MAX_PARTS     4                       /* parts of a selector (a b > c) */
#define MAX_DASHES    16                      /* numbers in a stroke-dasharray (once evened) */
#define MAX_DASH_CUTS 20000                   /* dashes in one line; past that it's drawn solid */
#define MAX_TEXT      4096                    /* bytes in one piece of text (between tags) */
#define MAX_PIECES    64                      /* pieces of text in one line (a run of tspans) */
#define MAX_FILTERS   32                      /* <filter>s */
#define MAX_PRIMS     16                      /* steps (primitives) in one filter */
#define MAX_MERGE     8                       /* inputs to one feMerge */
#define MAX_LAYERS    256                     /* filtered shapes and groups */
#define MAX_FILTER_DOTS (16u * 1024 * 1024)   /* dots in all of one filter's blocks together; past it, not filtered */

/* ---- What a picture holds ---- */

/* Outlines are kept as steps: one byte each, with its numbers. */
enum { STEP_MOVE, STEP_LINE, STEP_CUBIC, STEP_CLOSE };

struct geometry {
    u8    *steps;
    float *nums;
    u32    nsteps, nnums, step_room, num_room;
};

struct shape {
    u32   steps_from, steps_to;                /* its steps in the picture's geometry */
    u32   nums_from;
    bool  stroke;                              /* drawn as lines, not filled */
    ink_colour colour;
    float width;                               /* lines: in picture units */
    u8    cap, join;
    float miter;
    int   clip;                                /* -1, or a clip */
    int   paint;                               /* -1 (its colour), or a gradient */
    bool  even_odd;                            /* filled by the even-odd rule */
    u32   dash_from;                           /* lines: its dashes in the picture's list, */
    u8    ndash;                               /* how many (0: solid), */
    float dash_offset;                         /* and how far into them it starts; in picture units */
};

#define MAX_CLIP_DEPTH 4                       /* clips inside clips */

struct clip {
    u32   steps_from, steps_to, nums_from;
    int   outer;                               /* the clip it's inside, or -1 */
    bool  even_odd;                            /* clip-rule="evenodd" */
};

typedef struct { float a, b, c, d, e, f; } matrix;   /* x' = a x + c y + e, y' = b x + d y + f */

/* A filter (SVG's <filter>): steps (primitives), each making a block of
 * dots from earlier ones, the last one drawn. */
enum { FE_BLUR, FE_OFFSET, FE_FLOOD, FE_COMPOSITE, FE_MERGE, FE_MATRIX, FE_SHADOW, FE_BLEND };
enum { FROM_PREVIOUS = -1, FROM_SOURCE = -2, FROM_ALPHA = -3 };   /* or an earlier step's number */
enum { OP_OVER, OP_IN, OP_OUT, OP_ATOP, OP_XOR, OP_ARITHMETIC,
       OP_NORMAL, OP_MULTIPLY, OP_SCREEN, OP_DARKEN, OP_LIGHTEN };

struct prim {
    u8    type, op;
    signed char    in, in2;
    signed char    merge[MAX_MERGE];
    u8    nmerge;
    float v[20];                               /* blur: sx, sy; offset: dx, dy; shadow: dx, dy, sx, sy;
                                                  arithmetic: k1 to k4; matrix: its 20 numbers */
    ink_colour colour;                         /* flood and shadow: the colour, how solid as written */
};

struct filter {
    struct prim prims[MAX_PRIMS];
    int   nprims;
    bool  user_region;                         /* x, y, width, height in the shape's units, else */
    float rx, ry, rw, rh;                      /* fractions of the box round what's filtered */
};

/* Shapes from..to drawn together through a filter, with the transform of
 * the element that asked for it (the filter's lengths are in its units). */
struct layer {
    u32   from, to;
    int   filter;
    matrix m;
};

/* A theme's piece: a picture inside the picture with data-piece. Its
 * box is in the picture's units; its shapes are from..to. */
#define REPEAT_ACROSS 1
#define REPEAT_DOWN   2
struct piece_box {
    char  name[32], state[16];                 /* state "": the normal one */
    bool  one_x;                               /* data-scale="1": hand-tuned for 1x */
    bool  stretches;                           /* has data-edges */
    u8    repeat;                              /* REPEAT_... */
    float x, y, w, h;
    float edge[4];                             /* left, top, right, bottom, in its units */
    u32   from, to;
    bool  has_hot, has_pivot, has_turn;
    float hot[2], pivot[2];                    /* circles' centres, from the box's top left, in its units */
    float turn[2];                             /* data-turn: degrees for 0% and 100% */
};

/* A theme's text sample: the style its real words are drawn in. */
struct text_sample {
    char  name[32], state[16];
    ink_text_style style;
};

struct ink_picture {
    float vx, vy, vw, vh;                      /* its viewBox */
    struct geometry g;
    struct shape *shapes;
    u32   nshapes, shape_room;
    struct clip clips[MAX_CLIPS];
    int   nclips;
    ink_gradient *paints;                      /* placed in the picture's units */
    u32   npaints, paint_room;
    float *dashes;                             /* every line's dash lengths, in picture units */
    u32   ndashes, dash_room;
    struct filter *filters;
    int   nfilters;
    u32   filter_room;
    struct layer *layers;                      /* in the order they end: inner ones first */
    u32   nlayers, layer_room;
    struct piece_box *pieces;                  /* a theme's pieces (data-piece), in order */
    u32   npieces, piece_room;
    struct text_sample *samples;               /* a theme's text samples (<text data-piece>) */
    u32   nsamples, sample_room;
};

/* ---- Reading ---- */


static const matrix IDENTITY = { 1, 0, 0, 1, 0, 0 };

static matrix times(matrix m, matrix n)                /* m, then n inside it: m × n */
{
    return (matrix){ m.a * n.a + m.c * n.b, m.b * n.a + m.d * n.b,
                     m.a * n.c + m.c * n.d, m.b * n.c + m.d * n.d,
                     m.a * n.e + m.c * n.f + m.e, m.b * n.e + m.d * n.f + m.f };
}

/* What a shape inherits from the groups around it. */
struct style {
    matrix m;
    ink_colour fill, stroke;
    ink_colour color;                          /* the color property: what currentColor is */
    int    fill_paint, stroke_paint;           /* -1, or the gradient source used */
    bool   fill_none, stroke_none;
    float  width, opacity, fill_opacity, stroke_opacity, miter;
    u8     cap, join;
    int    clip;
    float  dash[MAX_DASHES];                   /* stroke-dasharray, evened; ndash 0: solid */
    int    ndash;
    float  dash_offset;
    const char *family, *family_end;           /* font-family, as written (NULL: Ada.64) */
    float  font_size;                          /* in the picture's units */
    u8     anchor;                             /* text-anchor: ANCHOR_... */
    u8     baseline;                           /* dominant-baseline: BASE_... */
    float  spacing;                            /* letter-spacing: in units, or ems if spacing_em */
    bool   spacing_em;
    bool   even_odd, clip_even_odd;            /* fill-rule and clip-rule: evenodd */
    int    filter;                             /* -1, or the filter (not passed down: see read_from) */
    bool   upper;                              /* text-transform: uppercase (last: base lists the others in order) */
};

enum { ANCHOR_START, ANCHOR_MIDDLE, ANCHOR_END };
enum { BASE_ALPHABETIC, BASE_MIDDLE, BASE_HANGING, BASE_BOTTOM };

/* A clipPath's own outlines, as written (moved by its children's
 * transforms only); copied, moved by where it's used, into a clip. */
struct clip_source {
    char  id[32];
    u32   steps_from, steps_to, nums_from;
    int   rule;                                /* -1 none yet, 0 non-zero, 1 even-odd */
};

/* A gradient as written: its own settings and stops, placed on each
 * shape that uses it. */
struct gradient_source {
    char  id[32];
    bool  radial, box_units;                   /* box: objectBoundingBox (the default) */
    float x1, y1, x2, y2;                      /* linear */
    float cx, cy, r, fx, fy;                   /* radial */
    bool  has_fx, has_fy;
    matrix m;                                  /* gradientTransform */
    int   spread;
    int   nstops;
    bool  own_stops;                           /* stops written in it, not borrowed */
    float offset[INK_MAX_STOPS];
    ink_colour colour[INK_MAX_STOPS];
};

/* A style sheet rule: one selector and its declarations, as written in
 * the file. A selector is up to MAX_PARTS parts, each a tag, #id and
 * .classes (any of them; tag NULL for any), joined by a space (inside)
 * or > (directly inside). */
struct part {
    const char *tag, *tag_end, *id, *id_end;
    const char *cls[MAX_CLASSES], *cls_end[MAX_CLASSES];
    int   ncls;
    bool  child;                               /* > before it: directly inside the part before */
};

struct rule {
    struct part parts[MAX_PARTS];
    int   nparts, specificity;
    const char *decls, *decls_end;
};

struct reader {
    const char *s, *end;
    const char *why;
    ink_picture *pic;
    struct geometry src;                       /* clipPath outlines, as written */
    struct clip_source sources[MAX_CLIPS];
    int    nsources;
    struct gradient_source gradients[MAX_GRADIENTS];
    int    ngradients;
    int    elements;
    bool   seen_svg;
    struct { const char *id, *id_end, *at; } *ids;   /* elements with an id, for <use> */
    u32    nids, ids_room;
    const char *using[MAX_USE_DEPTH];          /* the <use>s being read, innermost last */
    int    use_depth;
    const char *use_at;                        /* what the innermost <use> shows */
    float  use_w, use_h;                       /* its width and height (-1: none) */
    struct rule *rules;                        /* from <style> sheets, in order */
    u32    nrules, rules_room;
    /* Text: a line (from one x or y to the next) is kept in the text's own
     * units, piece by piece, until it ends; then it's anchored (moved by
     * its width for middle or end) and placed like any other shape. */
    struct geometry line;
    struct piece { u32 steps_from, steps_to, nums_from; struct style st; } pieces[MAX_PIECES];
    int    npieces;
    float  tx, ty;                             /* the text's pen, in its own units */
    float  line_x;                             /* where the line began */
    u8     line_anchor;
    int    line_where;                         /* IN_DRAW, IN_CLIP or IN_DEFS */
    bool   text_started, space_pending;        /* for SVG's spaces */
    char   filter_ids[MAX_FILTERS][32];
    char   results[MAX_PRIMS][32];             /* the filter being read: each step's result="" */
    /* Colour names: the picture's own, from :root in its style sheets
     * (light: inside @media (prefers-color-scheme: light)), and those the
     * program reading it gives (--accent and the like). */
    struct { const char *name, *name_end, *value, *value_end; bool light; } names[MAX_NAMES];
    int    nnames;
    const ink_picture_settings *settings;
    bool   reading_light;                      /* the style sheet's light set */
    int    name_depth;                         /* names naming names, to stop a loop */
};

static bool fail(struct reader *r, const char *why)
{
    if (!r->why)
        r->why = why;
    return false;
}

static bool grow(void **p, u32 *room, u32 need, u32 size)
{
    if (need <= *room)
        return true;
    u32 n = *room ? *room : 64;
    while (n < need)
        n *= 2;
    void *q = realloc(*p, (u64)n * size);
    if (!q)
        return false;
    *p = q;
    *room = n;
    return true;
}

static bool add_step(struct reader *r, struct geometry *g, u8 step, const float *nums, int n)
{
    if (g->nnums + n > MAX_FLOATS)
        return fail(r, "is too detailed");
    if (!grow((void **)&g->steps, &g->step_room, g->nsteps + 1, 1) ||
        !grow((void **)&g->nums, &g->num_room, g->nnums + (u32)n, sizeof(float)))
        return fail(r, ink_out_of_memory);
    g->steps[g->nsteps++] = step;
    for (int i = 0; i < n; i++)
        g->nums[g->nnums++] = nums[i];
    return true;
}

/* ---- Building outlines (in the element's own units, moved by m) ---- */

struct pen {
    struct reader *r;
    struct geometry *g;
    matrix m;
    float x, y, sx, sy;                        /* where the pen is, where this outline started */
    float cx, cy;                              /* the last control point, for S and T */
    char  last;                                /* the last command, for S and T */
    bool  started;
};

static void at(const struct pen *p, float x, float y, float *out)
{
    out[0] = p->m.a * x + p->m.c * y + p->m.e;
    out[1] = p->m.b * x + p->m.d * y + p->m.f;
}

static bool pen_move(struct pen *p, float x, float y)
{
    float o[2];
    at(p, x, y, o);
    p->x = p->sx = p->cx = x;
    p->y = p->sy = p->cy = y;
    p->started = true;
    return add_step(p->r, p->g, STEP_MOVE, o, 2);
}

static bool pen_line(struct pen *p, float x, float y)
{
    if (!p->started && !pen_move(p, p->x, p->y))
        return false;
    float o[2];
    at(p, x, y, o);
    p->x = p->cx = x;
    p->y = p->cy = y;
    return add_step(p->r, p->g, STEP_LINE, o, 2);
}

static bool pen_cubic(struct pen *p, float x1, float y1, float x2, float y2, float x, float y)
{
    if (!p->started && !pen_move(p, p->x, p->y))
        return false;
    float o[6];
    at(p, x1, y1, o);
    at(p, x2, y2, o + 2);
    at(p, x, y, o + 4);
    p->cx = x2;
    p->cy = y2;
    p->x = x;
    p->y = y;
    return add_step(p->r, p->g, STEP_CUBIC, o, 6);
}

/* A two-point curve is a three-point one with its controls two thirds
 * of the way to the one control point. */
static bool pen_quad(struct pen *p, float qx, float qy, float x, float y)
{
    float x0 = p->x, y0 = p->y;
    bool ok = pen_cubic(p, x0 + 2.0f / 3 * (qx - x0), y0 + 2.0f / 3 * (qy - y0),
                        x + 2.0f / 3 * (qx - x), y + 2.0f / 3 * (qy - y), x, y);
    p->cx = qx;                                /* T reflects the quad's own control point */
    p->cy = qy;
    return ok;
}

static bool pen_close(struct pen *p)
{
    if (!p->started)
        return true;
    p->x = p->cx = p->sx;
    p->y = p->cy = p->sy;
    p->started = false;
    return add_step(p->r, p->g, STEP_CLOSE, NULL, 0);
}

/* An elliptical arc (SVG's A), as up to four cubic curves (the method in
 * the SVG specification's implementation notes, F.6). */
static bool pen_arc(struct pen *p, float rx, float ry, float angle, bool large, bool sweep, float x, float y)
{
    float x0 = p->x, y0 = p->y;
    if (x0 == x && y0 == y)
        return true;
    rx = fabsf(rx);
    ry = fabsf(ry);
    if (rx < 1e-6f || ry < 1e-6f)
        return pen_line(p, x, y);
    float phi = angle * (float)(M_PI / 180), cs = cosf(phi), sn = sinf(phi);
    float dx = (x0 - x) / 2, dy = (y0 - y) / 2;
    float x1 = cs * dx + sn * dy, y1 = -sn * dx + cs * dy;
    float lambda = (x1 * x1) / (rx * rx) + (y1 * y1) / (ry * ry);
    if (lambda > 1) {
        float k = sqrtf(lambda);
        rx *= k;
        ry *= k;
    }
    float num = rx * rx * ry * ry - rx * rx * y1 * y1 - ry * ry * x1 * x1;
    float den = rx * rx * y1 * y1 + ry * ry * x1 * x1;
    float coef = den > 0 && num > 0 ? sqrtf(num / den) : 0;
    if (large == sweep)
        coef = -coef;
    float cx1 = coef * rx * y1 / ry, cy1 = -coef * ry * x1 / rx;
    float ccx = cs * cx1 - sn * cy1 + (x0 + x) / 2, ccy = sn * cx1 + cs * cy1 + (y0 + y) / 2;
    float ux = (x1 - cx1) / rx, uy = (y1 - cy1) / ry, vx = (-x1 - cx1) / rx, vy = (-y1 - cy1) / ry;
    float start = atan2f(uy, ux);
    float span = atan2f(ux * vy - uy * vx, ux * vx + uy * vy);
    if (!sweep && span > 0)
        span -= 2 * (float)M_PI;
    else if (sweep && span < 0)
        span += 2 * (float)M_PI;
    int pieces = (int)ceilf(fabsf(span) / ((float)M_PI / 2));
    if (pieces < 1)
        pieces = 1;
    float step = span / pieces, k = 4.0f / 3 * tanf(step / 4);
    for (int i = 0; i < pieces; i++) {
        float a0 = start + step * i, a1 = a0 + step;
        float c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
        float ex[3] = { c0 - k * s0, c1 + k * s1, c1 }, ey[3] = { s0 + k * c0, s1 - k * c1, s1 };
        float px[3], py[3];
        for (int j = 0; j < 3; j++) {
            float ox = rx * ex[j], oy = ry * ey[j];
            px[j] = cs * ox - sn * oy + ccx;
            py[j] = sn * ox + cs * oy + ccy;
        }
        if (i == pieces - 1) {                 /* land exactly on the end point */
            px[2] = x;
            py[2] = y;
        }
        if (!pen_cubic(p, px[0], py[0], px[1], py[1], px[2], py[2]))
            return false;
    }
    return true;
}

/* An ellipse (or a circle) as four cubic curves, clockwise from the right. */
static bool pen_ellipse(struct pen *p, float cx, float cy, float rx, float ry)
{
    const float k = 0.5522847f;
    return pen_move(p, cx + rx, cy) &&
           pen_cubic(p, cx + rx, cy + k * ry, cx + k * rx, cy + ry, cx, cy + ry) &&
           pen_cubic(p, cx - k * rx, cy + ry, cx - rx, cy + k * ry, cx - rx, cy) &&
           pen_cubic(p, cx - rx, cy - k * ry, cx - k * rx, cy - ry, cx, cy - ry) &&
           pen_cubic(p, cx + k * rx, cy - ry, cx + rx, cy - k * ry, cx + rx, cy) &&
           pen_close(p);
}

static bool pen_round_rect(struct pen *p, float x, float y, float w, float h, float rx, float ry)
{
    if (rx > w / 2) rx = w / 2;
    if (ry > h / 2) ry = h / 2;
    if (rx <= 0 || ry <= 0)
        return pen_move(p, x, y) && pen_line(p, x + w, y) && pen_line(p, x + w, y + h) &&
               pen_line(p, x, y + h) && pen_close(p);
    const float k = 0.5522847f;
    float kx = k * rx, ky = k * ry;
    return pen_move(p, x + rx, y) &&
           pen_line(p, x + w - rx, y) &&
           pen_cubic(p, x + w - rx + kx, y, x + w, y + ry - ky, x + w, y + ry) &&
           pen_line(p, x + w, y + h - ry) &&
           pen_cubic(p, x + w, y + h - ry + ky, x + w - rx + kx, y + h, x + w - rx, y + h) &&
           pen_line(p, x + rx, y + h) &&
           pen_cubic(p, x + rx - kx, y + h, x, y + h - ry + ky, x, y + h - ry) &&
           pen_line(p, x, y + ry) &&
           pen_cubic(p, x, y + ry - ky, x + rx - kx, y, x + rx, y) &&
           pen_close(p);
}

/* ---- Numbers and words ---- */

static bool is_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

static const char *skip_space(const char *s, const char *end)
{
    while (s < end && (is_space(*s) || *s == ','))
        s++;
    return s;
}

/* A number, SVG style (sign, digits, a point, an exponent). */
static bool number(const char **ps, const char *end, float *out)
{
    const char *s = skip_space(*ps, end);
    double v = 0, sign = 1;
    if (s < end && (*s == '+' || *s == '-')) {
        if (*s == '-')
            sign = -1;
        s++;
    }
    bool digits = false;
    while (s < end && *s >= '0' && *s <= '9') {
        v = v * 10 + (*s++ - '0');
        digits = true;
        if (v > 1e12)
            return false;
    }
    if (s < end && *s == '.') {
        s++;
        double place = 0.1;
        while (s < end && *s >= '0' && *s <= '9') {
            v += (*s++ - '0') * place;
            place /= 10;
            digits = true;
        }
    }
    if (!digits)
        return false;
    if (s < end && (*s == 'e' || *s == 'E') && s + 1 < end &&
        (s[1] == '-' || s[1] == '+' || (s[1] >= '0' && s[1] <= '9'))) {
        s++;
        int esign = 1, e = 0;
        if (*s == '-' || *s == '+') {
            if (*s == '-')
                esign = -1;
            s++;
        }
        if (s >= end || *s < '0' || *s > '9')
            return false;
        while (s < end && *s >= '0' && *s <= '9') {
            e = e * 10 + (*s++ - '0');
            if (e > 40)
                return false;
        }
        while (e--)
            v = esign > 0 ? v * 10 : v / 10;
    }
    v *= sign;
    if (!(v <= MAX_NUMBER && v >= -MAX_NUMBER))
        return false;
    *out = (float)v;
    *ps = s;
    return true;
}

/* A length: a number, with no unit or "px" (all GS/OS pictures are in
 * their own units). */
static bool length(const char *s, const char *end, float *out)
{
    if (!number(&s, end, out))
        return false;
    if (end - s >= 2 && s[0] == 'p' && s[1] == 'x')
        s += 2;
    return skip_space(s, end) == end;
}

static bool word_is(const char *s, const char *end, const char *w)
{
    usize n = strlen(w);
    return (usize)(end - s) == n && memcmp(s, w, n) == 0;
}

/* ---- Colours ---- */

static int hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* The numbers in rgb(...) or hsl(...): up to four, apart by commas,
 * spaces or a "/" (before the alpha). Each may end in % (pct set) or,
 * the first, "deg". Returns how many, or -1 if it's not that. */
static int colour_numbers(const char *s, const char *end, float v[4], bool pct[4])
{
    int n = 0;
    for (;;) {
        s = skip_space(s, end);
        if (s == end)
            return n;
        if (n == 4 || !number(&s, end, &v[n]))
            return -1;
        pct[n] = false;
        if (s < end && *s == '%')
            pct[n] = true, s++;
        else if (n == 0 && end - s >= 3 && memcmp(s, "deg", 3) == 0)
            s += 3;
        n++;
        s = skip_space(s, end);
        if (s < end && (*s == ',' || *s == '/'))
            s++;
    }
}

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float least(float a, float b) { return a < b ? a : b; }
static float most(float a, float b) { return a > b ? a : b; }
static int nearest(float v) { return (int)floorf(v + 0.5f); }

static u32 channel(float v) { return (u32)(clamp01(v) * 255 + 0.5f); }

static float hue_part(float p, float q, float t)
{
    if (t < 0) t += 1;
    if (t > 1) t -= 1;
    if (t < 1.0f / 6) return p + (q - p) * 6 * t;
    if (t < 0.5f) return q;
    if (t < 2.0f / 3) return p + (q - p) * (2.0f / 3 - t) * 6;
    return p;
}

/* Two words the same, whatever their case (CSS's colour names are). */
static bool word_is_any_case(const char *s, const char *end, const char *w)
{
    for (; s < end && *w; s++, w++) {
        char c = *s >= 'A' && *s <= 'Z' ? (char)(*s - 'A' + 'a') : *s;
        if (c != *w)
            return false;
    }
    return s == end && !*w;
}

/* A colour, as CSS writes them: none, #rgb, #rgba, #rrggbb, #rrggbbaa,
 * rgb() and rgba(), hsl() and hsla() (numbers or percentages, apart by
 * commas or spaces, the alpha after a comma or a "/"), currentColor (the
 * `current` colour: the color property where it's written) and the 148
 * CSS colour names. Returns false if it's not one (why says so). */
static bool colour(struct reader *r, const char *s, const char *end, ink_colour current, ink_colour *out, bool *none);

static bool same(const char *a, const char *ae, const char *b, const char *be);

/* The colour names only the system sets, filled in by the program
 * reading the picture (the window server, from Appearance). */
static bool system_name(const char *n, const char *ne)
{
    return word_is(n, ne, "--accent") || word_is(n, ne, "--accent-light") || word_is(n, ne, "--wait");
}

/* var(--name) or var(--name, otherwise): s is just past "var(", end at
 * the closing ). The program's names first, then the picture's own (its
 * light set's, when asked for and it has one), then the otherwise. */
static bool named_colour(struct reader *r, const char *s, const char *end, ink_colour current, ink_colour *out,
                         bool *none)
{
    if (end <= s || end[-1] != ')')
        return fail(r, "has a colour that isn't one");
    end--;
    const char *n = s;
    while (n < end && is_space(*n)) n++;
    const char *ne = n;
    while (ne < end && *ne != ',' && !is_space(*ne)) ne++;
    const char *after = ne;
    while (after < end && is_space(*after)) after++;
    if (ne - n < 3 || n[0] != '-' || n[1] != '-' || (after < end && *after != ','))
        return fail(r, "has a colour name (var) that isn't one");
    const char *otherwise = after < end ? after + 1 : NULL;
    const ink_picture_settings *set = r->settings;
    for (int i = 0; set && i < set->ncolours; i++)
        if (set->colours[i].name && word_is(n, ne, set->colours[i].name)) {
            *none = false;
            *out = set->colours[i].colour;
            return true;
        }
    if (system_name(n, ne)) {
        if (otherwise)
            return colour(r, otherwise, end, current, out, none);
        return fail(r, "uses the system's colours (var(--accent) and the like), which weren't given");
    }
    bool light = set && set->light;
    int found = -1;
    for (int i = r->nnames - 1; i >= 0 && found < 0; i--)
        if (r->names[i].light && light && same(r->names[i].name, r->names[i].name_end, n, ne))
            found = i;
    for (int i = r->nnames - 1; i >= 0 && found < 0; i--)
        if (!r->names[i].light && same(r->names[i].name, r->names[i].name_end, n, ne))
            found = i;
    if (found < 0) {
        if (otherwise)
            return colour(r, otherwise, end, current, out, none);
        return fail(r, "uses a colour name (var) its style sheet doesn't set");
    }
    if (r->name_depth == 8)
        return fail(r, "has colour names that name each other round in a loop");
    r->name_depth++;
    bool ok = colour(r, r->names[found].value, r->names[found].value_end, current, out, none);
    r->name_depth--;
    return ok;
}

static bool colour(struct reader *r, const char *s, const char *end, ink_colour current, ink_colour *out, bool *none)
{
    while (s < end && is_space(*s)) s++;
    while (end > s && is_space(end[-1])) end--;
    *none = false;
    if (word_is(s, end, "none") || word_is_any_case(s, end, "transparent")) {
        *none = true;
        return true;
    }
    if (end - s >= 4 && memcmp(s, "url(", 4) == 0)
        return fail(r, "uses a paint where only a colour will do");
    if (word_is_any_case(s, end, "currentcolor")) {
        *out = current;
        return true;
    }
    if (end - s >= 4 && memcmp(s, "var(", 4) == 0)
        return named_colour(r, s + 4, end, current, out, none);
    if (*s == '#') {
        int n = (int)(end - s - 1), v[8];
        if (n != 3 && n != 4 && n != 6 && n != 8)
            return fail(r, "has a colour that isn't one");
        for (int i = 0; i < n; i++)
            if ((v[i] = hex(s[1 + i])) < 0)
                return fail(r, "has a colour that isn't one");
        u32 c[4] = { 0, 0, 0, 255 };
        for (int i = 0; i < (n <= 4 ? n : n / 2); i++)
            c[i] = n <= 4 ? (u32)v[i] * 17 : (u32)(v[2 * i] * 16 + v[2 * i + 1]);
        *out = c[3] << 24 | c[0] << 16 | c[1] << 8 | c[2];
        return true;
    }
    const char *open = s;
    while (open < end && *open != '(')
        open++;
    if (open < end && end[-1] == ')') {
        bool rgb = word_is_any_case(s, open, "rgb") || word_is_any_case(s, open, "rgba");
        bool hsl = word_is_any_case(s, open, "hsl") || word_is_any_case(s, open, "hsla");
        float v[4];
        bool pct[4];
        int n = colour_numbers(open + 1, end - 1, v, pct);
        if ((!rgb && !hsl) || (n != 3 && n != 4))
            return fail(r, rgb || hsl ? "has a colour that isn't one" : "has a colour GS/OS doesn't know");
        float alpha = n == 4 ? (pct[3] ? v[3] / 100 : v[3]) : 1, cr, cg, cb;
        if (rgb) {
            cr = pct[0] ? v[0] / 100 : v[0] / 255;
            cg = pct[1] ? v[1] / 100 : v[1] / 255;
            cb = pct[2] ? v[2] / 100 : v[2] / 255;
        } else {
            float h = v[0] / 360, sat = clamp01(v[1] / 100), light = clamp01(v[2] / 100);
            h -= floorf(h);
            float q = light < 0.5f ? light * (1 + sat) : light + sat - light * sat, p = 2 * light - q;
            cr = hue_part(p, q, h + 1.0f / 3);
            cg = hue_part(p, q, h);
            cb = hue_part(p, q, h - 1.0f / 3);
        }
        *out = channel(alpha) << 24 | channel(cr) << 16 | channel(cg) << 8 | channel(cb);
        return true;
    }
    static const struct { const char *name; u32 rgb; } names[] = {
        { "aliceblue", 0xf0f8ff }, { "antiquewhite", 0xfaebd7 }, { "aqua", 0x00ffff },
        { "aquamarine", 0x7fffd4 }, { "azure", 0xf0ffff }, { "beige", 0xf5f5dc },
        { "bisque", 0xffe4c4 }, { "black", 0x000000 }, { "blanchedalmond", 0xffebcd },
        { "blue", 0x0000ff }, { "blueviolet", 0x8a2be2 }, { "brown", 0xa52a2a },
        { "burlywood", 0xdeb887 }, { "cadetblue", 0x5f9ea0 }, { "chartreuse", 0x7fff00 },
        { "chocolate", 0xd2691e }, { "coral", 0xff7f50 }, { "cornflowerblue", 0x6495ed },
        { "cornsilk", 0xfff8dc }, { "crimson", 0xdc143c }, { "cyan", 0x00ffff },
        { "darkblue", 0x00008b }, { "darkcyan", 0x008b8b },
        { "darkgoldenrod", 0xb8860b }, { "darkgray", 0xa9a9a9 },
        { "darkgreen", 0x006400 }, { "darkgrey", 0xa9a9a9 }, { "darkkhaki", 0xbdb76b },
        { "darkmagenta", 0x8b008b }, { "darkolivegreen", 0x556b2f },
        { "darkorange", 0xff8c00 }, { "darkorchid", 0x9932cc }, { "darkred", 0x8b0000 },
        { "darksalmon", 0xe9967a }, { "darkseagreen", 0x8fbc8f },
        { "darkslateblue", 0x483d8b }, { "darkslategray", 0x2f4f4f },
        { "darkslategrey", 0x2f4f4f }, { "darkturquoise", 0x00ced1 },
        { "darkviolet", 0x9400d3 }, { "deeppink", 0xff1493 },
        { "deepskyblue", 0x00bfff }, { "dimgray", 0x696969 }, { "dimgrey", 0x696969 },
        { "dodgerblue", 0x1e90ff }, { "firebrick", 0xb22222 },
        { "floralwhite", 0xfffaf0 }, { "forestgreen", 0x228b22 },
        { "fuchsia", 0xff00ff }, { "gainsboro", 0xdcdcdc }, { "ghostwhite", 0xf8f8ff },
        { "gold", 0xffd700 }, { "goldenrod", 0xdaa520 }, { "gray", 0x808080 },
        { "green", 0x008000 }, { "greenyellow", 0xadff2f }, { "grey", 0x808080 },
        { "honeydew", 0xf0fff0 }, { "hotpink", 0xff69b4 }, { "indianred", 0xcd5c5c },
        { "indigo", 0x4b0082 }, { "ivory", 0xfffff0 }, { "khaki", 0xf0e68c },
        { "lavender", 0xe6e6fa }, { "lavenderblush", 0xfff0f5 },
        { "lawngreen", 0x7cfc00 }, { "lemonchiffon", 0xfffacd },
        { "lightblue", 0xadd8e6 }, { "lightcoral", 0xf08080 }, { "lightcyan", 0xe0ffff },
        { "lightgoldenrodyellow", 0xfafad2 }, { "lightgray", 0xd3d3d3 },
        { "lightgreen", 0x90ee90 }, { "lightgrey", 0xd3d3d3 }, { "lightpink", 0xffb6c1 },
        { "lightsalmon", 0xffa07a }, { "lightseagreen", 0x20b2aa },
        { "lightskyblue", 0x87cefa }, { "lightslategray", 0x778899 },
        { "lightslategrey", 0x778899 }, { "lightsteelblue", 0xb0c4de },
        { "lightyellow", 0xffffe0 }, { "lime", 0x00ff00 }, { "limegreen", 0x32cd32 },
        { "linen", 0xfaf0e6 }, { "magenta", 0xff00ff }, { "maroon", 0x800000 },
        { "mediumaquamarine", 0x66cdaa }, { "mediumblue", 0x0000cd },
        { "mediumorchid", 0xba55d3 }, { "mediumpurple", 0x9370db },
        { "mediumseagreen", 0x3cb371 }, { "mediumslateblue", 0x7b68ee },
        { "mediumspringgreen", 0x00fa9a }, { "mediumturquoise", 0x48d1cc },
        { "mediumvioletred", 0xc71585 }, { "midnightblue", 0x191970 },
        { "mintcream", 0xf5fffa }, { "mistyrose", 0xffe4e1 }, { "moccasin", 0xffe4b5 },
        { "navajowhite", 0xffdead }, { "navy", 0x000080 }, { "oldlace", 0xfdf5e6 },
        { "olive", 0x808000 }, { "olivedrab", 0x6b8e23 }, { "orange", 0xffa500 },
        { "orangered", 0xff4500 }, { "orchid", 0xda70d6 }, { "palegoldenrod", 0xeee8aa },
        { "palegreen", 0x98fb98 }, { "paleturquoise", 0xafeeee },
        { "palevioletred", 0xdb7093 }, { "papayawhip", 0xffefd5 },
        { "peachpuff", 0xffdab9 }, { "peru", 0xcd853f }, { "pink", 0xffc0cb },
        { "plum", 0xdda0dd }, { "powderblue", 0xb0e0e6 }, { "purple", 0x800080 },
        { "rebeccapurple", 0x663399 }, { "red", 0xff0000 }, { "rosybrown", 0xbc8f8f },
        { "royalblue", 0x4169e1 }, { "saddlebrown", 0x8b4513 }, { "salmon", 0xfa8072 },
        { "sandybrown", 0xf4a460 }, { "seagreen", 0x2e8b57 }, { "seashell", 0xfff5ee },
        { "sienna", 0xa0522d }, { "silver", 0xc0c0c0 }, { "skyblue", 0x87ceeb },
        { "slateblue", 0x6a5acd }, { "slategray", 0x708090 }, { "slategrey", 0x708090 },
        { "snow", 0xfffafa }, { "springgreen", 0x00ff7f }, { "steelblue", 0x4682b4 },
        { "tan", 0xd2b48c }, { "teal", 0x008080 }, { "thistle", 0xd8bfd8 },
        { "tomato", 0xff6347 }, { "turquoise", 0x40e0d0 }, { "violet", 0xee82ee },
        { "wheat", 0xf5deb3 }, { "white", 0xffffff }, { "whitesmoke", 0xf5f5f5 },
        { "yellow", 0xffff00 }, { "yellowgreen", 0x9acd32 },
    };
    for (usize i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (word_is_any_case(s, end, names[i].name)) {
            *out = INK_HEX(names[i].rgb);
            return true;
        }
    return fail(r, "has a colour GS/OS doesn't know");
}

/* ---- Transforms ---- */

static bool transform(struct reader *r, const char *s, const char *end, matrix *m)
{
    for (;;) {
        s = skip_space(s, end);
        if (s == end)
            return true;
        const char *name = s;
        while (s < end && ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z')))
            s++;
        const char *name_end = s;
        s = skip_space(s, end);
        if (s == end || *s != '(')
            return fail(r, "has a transform that isn't one");
        s++;
        float v[6];
        int n = 0;
        for (;;) {
            s = skip_space(s, end);
            if (s < end && *s == ')') {
                s++;
                break;
            }
            if (n == 6 || !number(&s, end, &v[n++]))
                return fail(r, "has a transform that isn't one");
        }
        matrix t = IDENTITY;
        if (word_is(name, name_end, "matrix") && n == 6) {
            t = (matrix){ v[0], v[1], v[2], v[3], v[4], v[5] };
        } else if (word_is(name, name_end, "translate") && (n == 1 || n == 2)) {
            t.e = v[0];
            t.f = n == 2 ? v[1] : 0;
        } else if (word_is(name, name_end, "scale") && (n == 1 || n == 2)) {
            t.a = v[0];
            t.d = n == 2 ? v[1] : v[0];
        } else if (word_is(name, name_end, "rotate") && (n == 1 || n == 3)) {
            float a = v[0] * (float)(M_PI / 180), cs = cosf(a), sn = sinf(a);
            t = (matrix){ cs, sn, -sn, cs, 0, 0 };
            if (n == 3) {
                matrix to = { 1, 0, 0, 1, v[1], v[2] }, back = { 1, 0, 0, 1, -v[1], -v[2] };
                t = times(times(to, t), back);
            }
        } else if (word_is(name, name_end, "skewX") && n == 1) {
            t.c = tanf(v[0] * (float)(M_PI / 180));
        } else if (word_is(name, name_end, "skewY") && n == 1) {
            t.b = tanf(v[0] * (float)(M_PI / 180));
        } else {
            return fail(r, "has a transform that isn't one");
        }
        *m = times(*m, t);
    }
}

/* ---- Path data ---- */

static bool flag(const char **ps, const char *end, bool *out)
{
    const char *s = skip_space(*ps, end);
    if (s == end || (*s != '0' && *s != '1'))
        return false;
    *out = *s == '1';
    *ps = s + 1;
    return true;
}

static bool path_data(struct pen *p, const char *s, const char *end)
{
    struct reader *r = p->r;
    char cmd = 0;
    for (;;) {
        s = skip_space(s, end);
        if (s == end)
            return true;
        char c = *s;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
            cmd = c;
            s++;
        } else if (!cmd) {
            return fail(r, "has a path that doesn't start with M");
        } else if ((cmd | 0x20) == 'z') {
            return fail(r, "has a path that isn't one");    /* numbers after Z: Z takes none */
        }
        if (!p->started && cmd != 'M' && cmd != 'm' && p->last == 0)
            return fail(r, "has a path that doesn't start with M");
        bool rel = cmd >= 'a';
        float ox = rel ? p->x : 0, oy = rel ? p->y : 0;
        float v[7];
        switch (cmd | 0x20) {
        case 'z':
            if (!pen_close(p))
                return false;
            p->last = 'z';
            continue;
        case 'm':
            if (!number(&s, end, &v[0]) || !number(&s, end, &v[1]))
                return fail(r, "has a path that isn't one");
            if (!pen_move(p, ox + v[0], oy + v[1]))
                return false;
            cmd = rel ? 'l' : 'L';             /* more pairs after M are lines */
            p->last = 'm';
            continue;
        case 'l':
            if (!number(&s, end, &v[0]) || !number(&s, end, &v[1]))
                return fail(r, "has a path that isn't one");
            if (!pen_line(p, ox + v[0], oy + v[1]))
                return false;
            break;
        case 'h':
            if (!number(&s, end, &v[0]))
                return fail(r, "has a path that isn't one");
            if (!pen_line(p, ox + v[0], p->y))
                return false;
            break;
        case 'v':
            if (!number(&s, end, &v[0]))
                return fail(r, "has a path that isn't one");
            if (!pen_line(p, p->x, oy + v[0]))
                return false;
            break;
        case 'c':
            for (int i = 0; i < 6; i++)
                if (!number(&s, end, &v[i]))
                    return fail(r, "has a path that isn't one");
            if (!pen_cubic(p, ox + v[0], oy + v[1], ox + v[2], oy + v[3], ox + v[4], oy + v[5]))
                return false;
            break;
        case 's': {
            for (int i = 0; i < 4; i++)
                if (!number(&s, end, &v[i]))
                    return fail(r, "has a path that isn't one");
            bool after = p->last == 'c' || p->last == 's';
            float x1 = after ? 2 * p->x - p->cx : p->x, y1 = after ? 2 * p->y - p->cy : p->y;
            if (!pen_cubic(p, x1, y1, ox + v[0], oy + v[1], ox + v[2], oy + v[3]))
                return false;
            break;
        }
        case 'q':
            for (int i = 0; i < 4; i++)
                if (!number(&s, end, &v[i]))
                    return fail(r, "has a path that isn't one");
            if (!pen_quad(p, ox + v[0], oy + v[1], ox + v[2], oy + v[3]))
                return false;
            break;
        case 't': {
            if (!number(&s, end, &v[0]) || !number(&s, end, &v[1]))
                return fail(r, "has a path that isn't one");
            bool after = p->last == 'q' || p->last == 't';
            float qx = after ? 2 * p->x - p->cx : p->x, qy = after ? 2 * p->y - p->cy : p->y;
            if (!pen_quad(p, qx, qy, ox + v[0], oy + v[1]))
                return false;
            break;
        }
        case 'a': {
            bool large, sweep;
            if (!number(&s, end, &v[0]) || !number(&s, end, &v[1]) || !number(&s, end, &v[2]) ||
                !flag(&s, end, &large) || !flag(&s, end, &sweep) ||
                !number(&s, end, &v[3]) || !number(&s, end, &v[4]))
                return fail(r, "has a path that isn't one");
            if (!pen_arc(p, v[0], v[1], v[2], large, sweep, ox + v[3], oy + v[4]))
                return false;
            break;
        }
        default:
            return fail(r, "has a path that isn't one");
        }
        p->last = (char)(cmd | 0x20);
    }
}

/* Points for polyline and polygon. */
static bool points(struct pen *p, const char *s, const char *end, bool close)
{
    float x, y;
    bool first = true;
    for (;;) {
        s = skip_space(s, end);
        if (s == end)
            break;
        if (!number(&s, end, &x) || !number(&s, end, &y))
            return fail(p->r, "has points that aren't numbers");
        if (!(first ? pen_move(p, x, y) : pen_line(p, x, y)))
            return false;
        first = false;
    }
    return close ? pen_close(p) : true;
}

/* ---- Elements and their attributes ---- */

struct attr {
    const char *name, *name_end, *value, *value_end;
};

#define MAX_ATTRS 48

struct element {
    const char *name, *name_end;
    struct attr attrs[MAX_ATTRS];
    int    nattrs;
    bool   empty;                              /* <x/> */
};

static const struct attr *find(const struct element *e, const char *name)
{
    for (int i = 0; i < e->nattrs; i++)
        if (word_is(e->attrs[i].name, e->attrs[i].name_end, name))
            return &e->attrs[i];
    return NULL;
}

static bool get_number(struct reader *r, const struct element *e, const char *name, float *out, float otherwise)
{
    const struct attr *a = find(e, name);
    if (!a) {
        *out = otherwise;
        return true;
    }
    if (!length(a->value, a->value_end, out))
        return fail(r, "has a size that isn't a plain number");
    return true;
}

/* Attribute values may hold &amp; and friends; GS/OS pictures have no
 * use for them, and other entities (defined in the file) aren't read. */
static bool plain_value(struct reader *r, const struct attr *a)
{
    for (const char *s = a->value; s < a->value_end; s++)
        if (*s == '&')
            return fail(r, "uses &-codes in its attributes, which GS/OS doesn't read");
    return true;
}

static float opacity_value(const char *s, const char *end, bool *ok)
{
    float v;
    *ok = length(s, end, &v);
    if (v < 0) v = 0;
    if (v > 1) v = 1;
    return v;
}

/* fill or stroke: a colour, or url(#id) of a gradient defined before
 * (anything after the url is a stand-in colour, not needed here). */
static bool paint(struct reader *r, const char *s, const char *end, ink_colour current, ink_colour *c, bool *none,
                  int *grad)
{
    *grad = -1;
    if (end - s < 4 || memcmp(s, "url(", 4) != 0)
        return colour(r, s, end, current, c, none);
    const char *q = s + 4;
    while (q < end && is_space(*q)) q++;
    const char *close = q;
    while (close < end && *close != ')')
        close++;
    const char *ide = close;
    while (ide > q && is_space(ide[-1])) ide--;
    if (close == end || q == ide || *q != '#')
        return fail(r, "has a paint that isn't url(#name)");
    for (int i = 0; i < r->ngradients; i++)
        if (word_is(q + 1, ide, r->gradients[i].id)) {
            *grad = i;
            *none = false;
            return true;
        }
    return fail(r, "uses a gradient before it's defined, or one GS/OS can't draw (a pattern?)");
}

/* font-size: a number (px), pt, em or % of the size around it. */
static bool font_size(struct reader *r, struct style *st, const char *v, const char *ve)
{
    float n;
    const char *q = v;
    if (word_is(v, ve, "medium")) {
        st->font_size = 16;
        return true;
    }
    if (!number(&q, ve, &n) || n < 0)
        return fail(r, "has a font-size GS/OS can't read");
    if (q == ve || word_is(q, ve, "px"))
        st->font_size = n;
    else if (word_is(q, ve, "pt"))
        st->font_size = n * 4 / 3;
    else if (word_is(q, ve, "em"))
        st->font_size *= n;
    else if (word_is(q, ve, "%"))
        st->font_size *= n / 100;
    else
        return fail(r, "has a font-size GS/OS can't read");
    if (st->font_size > 10000)
        return fail(r, "has a font-size GS/OS can't read");
    return true;
}

/* One presentation property, from an attribute or from style="...". */
static bool property(struct reader *r, struct style *st, const char *n, const char *ne, const char *v, const char *ve)
{
    while (v < ve && is_space(*v)) v++;
    while (ve > v && is_space(ve[-1])) ve--;
    bool ok = true;
    if (word_is(n, ne, "fill"))
        return paint(r, v, ve, st->color, &st->fill, &st->fill_none, &st->fill_paint);
    if (word_is(n, ne, "stroke"))
        return paint(r, v, ve, st->color, &st->stroke, &st->stroke_none, &st->stroke_paint);
    if (word_is(n, ne, "color")) {
        bool none;
        ink_colour c;
        if (!colour(r, v, ve, st->color, &c, &none))
            return false;
        if (!none)
            st->color = c;
        return true;
    }
    if (word_is(n, ne, "stroke-width")) {
        if (!length(v, ve, &st->width) || st->width < 0)
            return fail(r, "has a line width that isn't one");
        return true;
    }
    if (word_is(n, ne, "stroke-linecap")) {
        if (word_is(v, ve, "butt")) st->cap = INK_CAP_BUTT;
        else if (word_is(v, ve, "round")) st->cap = INK_CAP_ROUND;
        else if (word_is(v, ve, "square")) st->cap = INK_CAP_SQUARE;
        else return fail(r, "has a line end GS/OS doesn't know");
        return true;
    }
    if (word_is(n, ne, "stroke-linejoin")) {
        if (word_is(v, ve, "miter") || word_is(v, ve, "miter-clip") || word_is(v, ve, "arcs"))
            st->join = INK_JOIN_MITER;
        else if (word_is(v, ve, "round")) st->join = INK_JOIN_ROUND;
        else if (word_is(v, ve, "bevel")) st->join = INK_JOIN_BEVEL;
        else return fail(r, "has a line corner GS/OS doesn't know");
        return true;
    }
    if (word_is(n, ne, "stroke-miterlimit")) {
        if (!length(v, ve, &st->miter) || st->miter < 1)
            return fail(r, "has a mitre limit that isn't one");
        return true;
    }
    if (word_is(n, ne, "opacity")) {
        st->opacity *= opacity_value(v, ve, &ok);
        return ok ? true : fail(r, "has an opacity that isn't a number");
    }
    if (word_is(n, ne, "fill-opacity")) {
        st->fill_opacity = opacity_value(v, ve, &ok);
        return ok ? true : fail(r, "has an opacity that isn't a number");
    }
    if (word_is(n, ne, "stroke-opacity")) {
        st->stroke_opacity = opacity_value(v, ve, &ok);
        return ok ? true : fail(r, "has an opacity that isn't a number");
    }
    if (word_is(n, ne, "fill-rule") || word_is(n, ne, "clip-rule")) {
        bool *rule = word_is(n, ne, "fill-rule") ? &st->even_odd : &st->clip_even_odd;
        if (word_is(v, ve, "nonzero"))
            *rule = false;
        else if (word_is(v, ve, "evenodd"))
            *rule = true;
        else
            return fail(r, "has a fill rule GS/OS doesn't know");
        return true;
    }
    if (word_is(n, ne, "stroke-dasharray")) {
        /* Lengths apart by commas or spaces; an odd list is said twice.
         * none, or all of them 0: a solid line. */
        st->ndash = 0;
        if (word_is(v, ve, "none"))
            return true;
        float d[MAX_DASHES], sum = 0;
        int count = 0;
        const char *q = v;
        for (;;) {
            q = skip_space(q, ve);
            if (q == ve)
                break;
            if (count == MAX_DASHES || !number(&q, ve, &d[count]) || d[count] < 0)
                return fail(r, "has dashes GS/OS can't read (lengths apart by commas, up to 16)");
            if (q < ve && *q == '%')
                return fail(r, "has dashes in percentages, which GS/OS can't draw yet");
            if (q + 1 < ve && q[0] == 'p' && q[1] == 'x')
                q += 2;
            sum += d[count++];
            q = skip_space(q, ve);
            if (q < ve && *q == ',')
                q++;
        }
        if (count % 2) {
            if (count * 2 > MAX_DASHES)
                return fail(r, "has dashes GS/OS can't read (lengths apart by commas, up to 16)");
            for (int i = 0; i < count; i++)
                d[count + i] = d[i];
            count *= 2;
        }
        if (!(sum > 0))
            return true;                       /* all 0: solid */
        memcpy(st->dash, d, sizeof(float) * (usize)count);
        st->ndash = count;
        return true;
    }
    if (word_is(n, ne, "font-family")) {
        st->family = v, st->family_end = ve;
        return true;
    }
    if (word_is(n, ne, "font-size"))
        return font_size(r, st, v, ve);
    if (word_is(n, ne, "font")) {
        /* The shorthand: [style] [weight] size[/line-height] family. Only
         * the size and family matter here (GS/OS has one weight). */
        const char *q = v;
        while (q < ve) {
            const char *w = q;
            while (q < ve && !is_space(*q)) q++;
            if (w < q && ((*w >= '0' && *w <= '9') || *w == '.')) {
                const char *size_end = w;
                while (size_end < q && *size_end != '/') size_end++;
                const char *unit = size_end;
                while (unit > w && !((unit[-1] >= '0' && unit[-1] <= '9') || unit[-1] == '.')) unit--;
                if (unit < size_end) {         /* a size has a unit: the weights (400, 700) don't */
                    if (!font_size(r, st, w, size_end))
                        return false;
                    while (q < ve && is_space(*q)) q++;
                    st->family = q, st->family_end = ve;
                    return true;
                }
            }
            while (q < ve && is_space(*q)) q++;
        }
        return fail(r, "has a font shorthand with no size");
    }
    if (word_is(n, ne, "text-anchor")) {
        if (word_is(v, ve, "start")) st->anchor = ANCHOR_START;
        else if (word_is(v, ve, "middle")) st->anchor = ANCHOR_MIDDLE;
        else if (word_is(v, ve, "end")) st->anchor = ANCHOR_END;
        else return fail(r, "has a text-anchor GS/OS doesn't know");
        return true;
    }
    if (word_is(n, ne, "dominant-baseline") || word_is(n, ne, "alignment-baseline")) {
        if (word_is(v, ve, "middle") || word_is(v, ve, "central"))
            st->baseline = BASE_MIDDLE;
        else if (word_is(v, ve, "hanging") || word_is(v, ve, "text-before-edge") || word_is(v, ve, "text-top"))
            st->baseline = BASE_HANGING;
        else if (word_is(v, ve, "text-after-edge") || word_is(v, ve, "ideographic") || word_is(v, ve, "text-bottom"))
            st->baseline = BASE_BOTTOM;
        else
            st->baseline = BASE_ALPHABETIC;    /* auto, alphabetic, baseline */
        return true;
    }
    if (word_is(n, ne, "text-transform")) {
        if (word_is(v, ve, "uppercase")) st->upper = true;
        else if (word_is(v, ve, "none")) st->upper = false;
        else return fail(r, "has a text-transform other than uppercase, which GS/OS can't do yet");
        return true;
    }
    if (word_is(n, ne, "letter-spacing")) {
        st->spacing = 0, st->spacing_em = false;
        if (word_is(v, ve, "normal"))
            return true;
        const char *q = v;
        if (!number(&q, ve, &st->spacing))
            return fail(r, "has a letter-spacing that isn't a length");
        if (word_is(q, ve, "em"))
            st->spacing_em = true;
        else if (q != ve && !word_is(q, ve, "px"))
            return fail(r, "has a letter-spacing that isn't a length");
        return true;
    }
    if (word_is(n, ne, "stroke-dashoffset")) {
        if (!length(v, ve, &st->dash_offset))
            return fail(r, "has a dash offset that isn't a number");
        return true;
    }
    if (word_is(n, ne, "filter")) {
        if (word_is(v, ve, "none")) {
            st->filter = -1;
            return true;
        }
        if (ve - v < 6 || memcmp(v, "url(#", 5) != 0 || ve[-1] != ')')
            return fail(r, "uses a filter GS/OS can't draw (only url(#name) of a <filter>)");
        for (int i = 0; i < r->pic->nfilters; i++)
            if (word_is(v + 5, ve - 1, r->filter_ids[i])) {
                st->filter = i;
                return true;
            }
        return fail(r, "uses a filter before it's defined, or one that isn't there");
    }
    if (word_is(n, ne, "mask") || word_is(n, ne, "marker-start") ||
        word_is(n, ne, "marker-mid") || word_is(n, ne, "marker-end") || word_is(n, ne, "marker")) {
        if (word_is(v, ve, "none"))
            return true;
        return fail(r, "uses masks or markers, which GS/OS can't draw yet");
    }
    return true;                               /* anything else doesn't change the drawing */
}

static int find_clip(struct reader *r, const char *s, const char *end)
{
    while (s < end && is_space(*s)) s++;
    while (end > s && is_space(end[-1])) end--;
    if (end - s < 6 || memcmp(s, "url(#", 5) != 0 || end[-1] != ')')
        return -2;
    s += 5;
    end--;
    for (int i = 0; i < r->nsources; i++)
        if (word_is(s, end, r->sources[i].id))
            return i;
    return -1;
}

/* Copy clip source i into the picture, moved by m: a new clip, inside
 * `outer` (or -1). */
static int make_clip(struct reader *r, int i, matrix m, int outer)
{
    ink_picture *pic = r->pic;
    if (pic->nclips == MAX_CLIPS)
        return fail(r, "has too many clips"), -1;
    int depth = 1;
    for (int o = outer; o >= 0; o = pic->clips[o].outer)
        depth++;
    if (depth > MAX_CLIP_DEPTH)
        return fail(r, "has clips nested too deeply"), -1;
    struct clip_source *src = &r->sources[i];
    struct clip *c = &pic->clips[pic->nclips];
    c->steps_from = pic->g.nsteps;
    c->nums_from = pic->g.nnums;
    u32 n = src->nums_from;
    for (u32 k = src->steps_from; k < src->steps_to; k++) {
        u8 step = r->src.steps[k];
        int count = step == STEP_CUBIC ? 6 : step == STEP_CLOSE ? 0 : 2;
        float o[6];
        for (int j = 0; j < count; j += 2) {
            float x = r->src.nums[n + j], y = r->src.nums[n + j + 1];
            o[j] = m.a * x + m.c * y + m.e;
            o[j + 1] = m.b * x + m.d * y + m.f;
        }
        n += (u32)count;
        if (!add_step(r, &pic->g, step, o, count))
            return -1;
    }
    c->steps_to = pic->g.nsteps;
    c->outer = outer;
    c->even_odd = src->rule == 1;
    return pic->nclips++;
}

enum { IN_DRAW, IN_DEFS, IN_CLIP, IN_SKIP, IN_GRADIENT, IN_FILTER, IN_MERGE };

struct level {
    const char *name, *name_end;
    const char *id, *id_end, *cls, *cls_end;   /* its id and class (NULL: none), for style sheets */
    bool text, text_root;                      /* inside <text>; the <text> itself */
    int  layer_filter;                         /* filtered: its filter, else -1 */
    u32  layer_from;                           /* and the first of its shapes */
    matrix layer_m;
    struct style st;
    int  where;                                /* IN_... */
    int  source;                               /* IN_CLIP: the clip source being filled; IN_GRADIENT: the gradient */
    int  piece;                                /* a theme's piece: its number, else -1 */
};

/* The levels open, from <svg> in: one picture is read at a time (Ink
 * isn't shared between threads). */
static struct level stack[MAX_DEPTH + 1];
static int depth;

/* ---- Style sheets: <style> and style="" ----
 * The rules GS/OS reads: tag, .class and #id selectors (any together,
 * such as path.edge), inside (a b) and directly inside (a > b), several
 * apart by commas, and * for everything. Not
 * read (refused, with the reason): + and ~, [attributes], :first-child
 * and the like, and @-rules other than animation. Animation (@keyframes,
 * @media for prefers-reduced-motion) and rules for :hover and the like
 * are skipped: a still picture never shows them. Every sheet is read
 * before the picture, wherever it is in the file. */

/* The next "name: value" of a declaration list ("fill: red; stroke:
 * none"), trimmed, with any !important taken off (it's treated as
 * ordinary). False at the end. */
static bool next_declaration(const char **q, const char *end, const char **n, const char **ne,
                             const char **v, const char **ve)
{
    while (*q < end) {
        const char *s = *q, *semi = s;
        while (semi < end && *semi != ';')
            semi++;
        *q = semi < end ? semi + 1 : semi;
        const char *colon = s;
        while (colon < semi && *colon != ':')
            colon++;
        if (colon == semi)
            continue;
        *n = s, *ne = colon, *v = colon + 1, *ve = semi;
        while (*n < *ne && is_space(**n)) (*n)++;
        while (*ne > *n && is_space((*ne)[-1])) (*ne)--;
        while (*v < *ve && is_space(**v)) (*v)++;
        while (*ve > *v && is_space((*ve)[-1])) (*ve)--;
        if (*ve - *v >= 10 && word_is(*ve - 10, *ve, "!important")) {
            *ve -= 10;
            while (*ve > *v && is_space((*ve)[-1])) (*ve)--;
        }
        if (*n < *ne)
            return true;
    }
    return false;
}

static bool css_name_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
}

/* One selector, s..end, trimmed: into rule. False with no reason set:
 * it can never match a still picture (:hover and the like). */
static bool css_selector(struct reader *r, const char *s, const char *end, struct rule *rule, bool *never)
{
    static const char *const moving[] = { ":hover", ":focus", ":active", ":visited", ":focus-visible",
                                          ":focus-within", ":target" };
    memset(rule, 0, sizeof(*rule));
    *never = false;
    if (s == end)
        return fail(r, "has a style rule with no selector");
    bool child = false;
    while (s < end) {
        if (rule->nparts == MAX_PARTS)
            return fail(r, "has a style rule GS/OS can't read (too many parts)");
        struct part *p = &rule->parts[rule->nparts++];
        p->child = child;
        if (*s == '*') {
            s++;
        } else if (css_name_char(*s)) {
            p->tag = s;
            while (s < end && css_name_char(*s))
                s++;
            p->tag_end = s;
            rule->specificity += 1;
        }
        while (s < end && !is_space(*s) && *s != '>') {
            char kind = *s++;
            if (kind == ':') {
                bool known = false;
                for (usize i = 0; i < sizeof(moving) / sizeof(moving[0]); i++) {
                    const char *w = moving[i] + 1;
                    usize n = strlen(w);
                    if ((usize)(end - s) >= n && memcmp(s, w, n) == 0 && (s + n == end || !css_name_char(s[n]))) {
                        s += n;
                        known = true;
                    }
                }
                if (!known)
                    return fail(r, "has style rules GS/OS can't read (only tag, .class, #id, inside and >)");
                *never = true;
                continue;
            }
            const char *name = s;
            while (s < end && css_name_char(*s))
                s++;
            if ((kind != '.' && kind != '#') || s == name)
                return fail(r, "has style rules GS/OS can't read (only tag, .class, #id, inside and >)");
            if (kind == '#') {
                if (p->id)
                    return fail(r, "has style rules GS/OS can't read (only tag, .class, #id, inside and >)");
                p->id = name, p->id_end = s;
                rule->specificity += 100;
            } else {
                if (p->ncls == MAX_CLASSES)
                    return fail(r, "has a style rule with too many classes");
                p->cls[p->ncls] = name, p->cls_end[p->ncls] = s;
                p->ncls++;
                rule->specificity += 10;
            }
        }
        /* What joins it to the next part: spaces, or a >. */
        child = false;
        while (s < end && (is_space(*s) || *s == '>')) {
            if (*s == '>') {
                if (child)
                    return fail(r, "has style rules GS/OS can't read (only tag, .class, #id, inside and >)");
                child = true;
            }
            s++;
        }
        if (s == end && child)
            return fail(r, "has a style rule that ends in >");
    }
    return true;
}

/* The end of a { } block that starts at open (nested blocks inside). */
static const char *block_end(const char *open, const char *end)
{
    int nest = 0;
    for (const char *q = open; q < end; q++) {
        if (*q == '{')
            nest++;
        else if (*q == '}' && --nest == 0)
            return q;
    }
    return NULL;
}

static bool starts(const char *s, const char *end, const char *w);

/* A style sheet's text, s..end (CDATA markers and comments taken as
 * spaces). */
/* "(prefers-color-scheme: light)", spaces anywhere: the light set. */
static bool light_query(const char *s, const char *end)
{
    const char *want = "(prefers-color-scheme:light)";
    for (; s < end; s++) {
        if (is_space(*s))
            continue;
        if (*want != *s)
            return false;
        want++;
    }
    return *want == '\0';
}

/* :root { --name: colour; ... }: the picture's colour names. Nothing
 * else may be set there, and not the system's own names. */
static bool colour_names(struct reader *r, const char *s, const char *end)
{
    while (s < end) {
        while (s < end && (is_space(*s) || *s == ';')) s++;
        if (s == end)
            break;
        const char *n = s;
        while (s < end && *s != ':' && *s != ';') s++;
        const char *ne = s;
        while (ne > n && is_space(ne[-1])) ne--;
        if (s == end || *s != ':' || ne - n < 3 || n[0] != '-' || n[1] != '-')
            return fail(r, "has :root style rules other than colour names (--name: colour)");
        if (system_name(n, ne))
            return fail(r, "sets the system's own colours (--accent, --accent-light or --wait)");
        const char *v = ++s;
        while (s < end && *s != ';') s++;
        const char *ve = s;
        while (v < ve && is_space(*v)) v++;
        while (ve > v && is_space(ve[-1])) ve--;
        if (r->nnames == MAX_NAMES)
            return fail(r, "has too many colour names");
        r->names[r->nnames].name = n, r->names[r->nnames].name_end = ne;
        r->names[r->nnames].value = v, r->names[r->nnames].value_end = ve;
        r->names[r->nnames].light = r->reading_light;
        r->nnames++;
    }
    return true;
}

static bool style_sheet(struct reader *r, const char *s, const char *end)
{
    while (s < end) {
        /* Skip spaces, comments and CDATA's <![CDATA[ and ]]>. */
        if (is_space(*s)) { s++; continue; }
        if (starts(s, end, "/*")) {
            const char *c = s + 2;
            while (c + 1 < end && !(c[0] == '*' && c[1] == '/'))
                c++;
            if (c + 1 >= end)
                return fail(r, "has a style sheet that's cut short");
            s = c + 2;
            continue;
        }
        if (starts(s, end, "<![CDATA[")) { s += 9; continue; }
        if (starts(s, end, "]]>")) { s += 3; continue; }
        if (*s == '@') {
            /* Animation only: nothing a still picture shows. */
            const char *open = s;
            while (open < end && *open != '{' && *open != ';')
                open++;
            bool keyframes = starts(s, end, "@keyframes") || starts(s, end, "@-webkit-keyframes");
            bool motion = starts(s, end, "@media");
            if (motion && !r->reading_light && light_query(s + 6, open) && open < end && *open == '{') {
                const char *close = block_end(open, end);
                if (!close)
                    return fail(r, "has a style sheet that's cut short");
                r->reading_light = true;
                bool ok = style_sheet(r, open + 1, close);
                r->reading_light = false;
                if (!ok)
                    return false;
                s = close + 1;
                continue;
            }
            if (motion) {
                motion = false;
                for (const char *q = s; q + 22 <= open; q++)
                    if (memcmp(q, "prefers-reduced-motion", 22) == 0)
                        motion = true;
            }
            const char *close = open < end && *open == '{' ? block_end(open, end) : NULL;
            if ((!keyframes && !motion) || !close)
                return fail(r, "has @-rules in its style sheet, which GS/OS doesn't read");
            s = close + 1;
            continue;
        }
        const char *open = s;
        while (open < end && *open != '{' && *open != '}')
            open++;
        if (open == end || *open != '{')
            return fail(r, "has a style sheet GS/OS can't read");
        const char *close = open + 1;
        while (close < end && *close != '}' && *close != '{')
            close++;
        if (close == end || *close != '}')
            return fail(r, "has a style sheet GS/OS can't read");
        const char *sa = s, *sb = open;
        while (sa < sb && is_space(*sa)) sa++;
        while (sb > sa && is_space(sb[-1])) sb--;
        if (word_is(sa, sb, ":root")) {
            if (!colour_names(r, open + 1, close))
                return false;
            s = close + 1;
            continue;
        }
        if (r->reading_light)
            return fail(r, "has style rules for light mode other than its colour names (:root)");
        /* Each selector before the { is a rule of its own. */
        const char *sel = s;
        while (sel < open) {
            const char *comma = sel;
            while (comma < open && *comma != ',')
                comma++;
            const char *a = sel, *b = comma;
            while (a < b && is_space(*a)) a++;
            while (b > a && is_space(b[-1])) b--;
            sel = comma < open ? comma + 1 : comma;
            if (r->nrules == MAX_RULES)
                return fail(r, "has too many style rules");
            if (!grow((void **)&r->rules, &r->rules_room, r->nrules + 1, sizeof(struct rule)))
                return fail(r, ink_out_of_memory);
            struct rule *rule = &r->rules[r->nrules];
            bool never;
            if (!css_selector(r, a, b, rule, &never))
                return false;
            if (never)
                continue;
            rule->decls = open + 1, rule->decls_end = close;
            r->nrules++;
        }
        s = close + 1;
    }
    return true;
}

static bool in_list(const char *list, const char *list_end, const char *c, const char *ce)
{
    const char *q = list;
    while (q && q < list_end) {
        while (q < list_end && is_space(*q)) q++;
        const char *w = q;
        while (q < list_end && !is_space(*q)) q++;
        if (q - w == ce - c && w < q && memcmp(w, c, (usize)(ce - c)) == 0)
            return true;
    }
    return false;
}

static bool same(const char *a, const char *ae, const char *b, const char *be)
{
    return a && b && ae - a == be - b && memcmp(a, b, (usize)(ae - a)) == 0;
}

/* Does the part match the element at level i? */
static bool part_matches(const struct part *p, int i)
{
    const struct level *l = &stack[i];
    if (p->tag && !same(p->tag, p->tag_end, l->name, l->name_end))
        return false;
    if (p->id && !same(p->id, p->id_end, l->id, l->id_end))
        return false;
    for (int k = 0; k < p->ncls; k++)
        if (!in_list(l->cls, l->cls_end, p->cls[k], p->cls_end[k]))
            return false;
    return true;
}

/* Does the rule match the element at level i, its parts from the last
 * back to the first walking out through the levels around it? */
static bool rule_matches(const struct rule *rule, int last, int i)
{
    if (!part_matches(&rule->parts[last], i))
        return false;
    if (last == 0)
        return true;
    if (rule->parts[last].child)
        return i > 0 && rule_matches(rule, last - 1, i - 1);
    for (int j = i - 1; j >= 0; j--)
        if (rule_matches(rule, last - 1, j))
            return true;
    return false;
}

/* The rules that match the element at the top level (stack[depth], its
 * name, id and class filled in), weakest first: by specificity, then by
 * where they were written. */
static int css_matches(const struct reader *r, const struct rule **out)
{
    int n = 0;
    for (u32 i = 0; i < r->nrules && n < MAX_MATCHES; i++) {
        const struct rule *rule = &r->rules[i];
        if (!rule_matches(rule, rule->nparts - 1, depth))
            continue;
        int at = n++;
        while (at > 0 && out[at - 1]->specificity > rule->specificity) {
            out[at] = out[at - 1];
            at--;
        }
        out[at] = rule;
    }
    return n;
}

/* Apply the element's own presentation attributes, then the style sheet
 * rules that match it, then its style="" (each overriding the last, as
 * CSS says). color is worked out first, for currentColor. */
static bool styled(struct reader *r, const struct element *e, struct style *st, bool in_clip)
{
    const struct rule *matched[MAX_MATCHES];
    int nmatched = css_matches(r, matched);
    const struct attr *style_attr = find(e, "style");
    const char *q, *n, *ne, *v, *ve;
    for (int pass = 0; pass < 2; pass++) {     /* pass 0: color only; 1: everything */
        for (int i = 0; i < e->nattrs; i++) {
            const struct attr *a = &e->attrs[i];
            if (!plain_value(r, a))
                return false;
            if (word_is(a->name, a->name_end, "style"))
                continue;
            if (pass == 0) {
                if (word_is(a->name, a->name_end, "color") &&
                    !property(r, st, a->name, a->name_end, a->value, a->value_end))
                    return false;
            } else if (word_is(a->name, a->name_end, "transform")) {
                if (!transform(r, a->value, a->value_end, &st->m))
                    return false;
            } else if (word_is(a->name, a->name_end, "clip-path")) {
                if (word_is(a->value, a->value_end, "none"))
                    continue;
                if (in_clip)
                    return fail(r, "has a clip inside a clip, which GS/OS can't draw yet");
                int i_src = find_clip(r, a->value, a->value_end);
                if (i_src == -2)
                    return fail(r, "has a clip-path that isn't url(#name)");
                if (i_src < 0)
                    return fail(r, "uses a clipPath before it's defined, or one that isn't there");
                st->clip = make_clip(r, i_src, st->m, st->clip);
                if (st->clip < 0)
                    return false;
            } else if (!property(r, st, a->name, a->name_end, a->value, a->value_end)) {
                return false;
            }
        }
        for (int k = 0; k <= nmatched; k++) {  /* the sheet's rules, then style="" */
            if (k == nmatched && !style_attr)
                break;
            q = k < nmatched ? matched[k]->decls : style_attr->value;
            const char *end = k < nmatched ? matched[k]->decls_end : style_attr->value_end;
            while (next_declaration(&q, end, &n, &ne, &v, &ve))
                if ((pass == 1 || word_is(n, ne, "color")) && !property(r, st, n, ne, v, ve))
                    return false;
        }
    }
    return true;
}

/* ---- Gradients ---- */

/* A number, or a percentage of `whole`. */
static bool amount(const char *s, const char *end, float whole, float *out)
{
    if (!number(&s, end, out))
        return false;
    if (s < end && *s == '%') {
        *out = *out / 100 * whole;
        s++;
    } else if (end - s >= 2 && s[0] == 'p' && s[1] == 'x') {
        s += 2;
    }
    return skip_space(s, end) == end;
}

static bool get_amount(struct reader *r, const struct element *e, const char *name, float whole, float *out)
{
    const struct attr *a = find(e, name);
    if (a && !amount(a->value, a->value_end, whole, out))
        return fail(r, "has a gradient setting that isn't a number");
    return true;
}

/* <linearGradient> or <radialGradient>: a new gradient source, its
 * stops still to come. */
static bool gradient_start(struct reader *r, const struct element *e, bool radial)
{
    if (r->ngradients == MAX_GRADIENTS)
        return fail(r, "has too many gradients");
    struct gradient_source *g = &r->gradients[r->ngradients];
    memset(g, 0, sizeof(*g));
    g->radial = radial;
    g->box_units = true;
    g->x2 = 1;
    g->cx = g->cy = g->r = 0.5f;
    g->m = IDENTITY;
    g->spread = INK_SPREAD_PAD;

    /* href: start from another gradient (its stops, and its settings). */
    const struct attr *href = find(e, "href");
    if (!href)
        href = find(e, "xlink:href");
    if (href) {
        const char *q = href->value, *qe = href->value_end;
        if (q == qe || *q != '#')
            return fail(r, "borrows from a gradient that isn't #name");
        int from = -1;
        for (int i = 0; i < r->ngradients; i++)
            if (word_is(q + 1, qe, r->gradients[i].id))
                from = i;
        if (from < 0)
            return fail(r, "borrows from a gradient that isn't defined before it");
        const struct gradient_source *f = &r->gradients[from];
        if (f->radial == radial) {
            *g = *f;
        } else {                               /* the other kind: only what both have */
            g->box_units = f->box_units;
            g->m = f->m;
            g->spread = f->spread;
            g->nstops = f->nstops;
            memcpy(g->offset, f->offset, sizeof(g->offset));
            memcpy(g->colour, f->colour, sizeof(g->colour));
        }
        g->own_stops = false;
        g->id[0] = '\0';
    }
    const struct attr *id = find(e, "id");
    if (id) {
        if (id->value_end - id->value >= (long)sizeof(g->id))
            return fail(r, "has a gradient name that's too long");
        memcpy(g->id, id->value, (usize)(id->value_end - id->value));
        g->id[id->value_end - id->value] = '\0';
    }
    const struct attr *units = find(e, "gradientUnits");
    if (units) {
        if (word_is(units->value, units->value_end, "userSpaceOnUse"))
            g->box_units = false;
        else if (word_is(units->value, units->value_end, "objectBoundingBox"))
            g->box_units = true;
        else
            return fail(r, "has gradient units GS/OS doesn't know");
    }
    /* Percentages are of the shape's box (1), or of the picture's size. */
    float vw = g->box_units ? 1 : r->pic->vw, vh = g->box_units ? 1 : r->pic->vh;
    float diag = g->box_units ? 1 : sqrtf((vw * vw + vh * vh) / 2);
    bool ok = radial ? get_amount(r, e, "cx", vw, &g->cx) && get_amount(r, e, "cy", vh, &g->cy) &&
                       get_amount(r, e, "r", diag, &g->r) && get_amount(r, e, "fx", vw, &g->fx) &&
                       get_amount(r, e, "fy", vh, &g->fy)
                     : get_amount(r, e, "x1", vw, &g->x1) && get_amount(r, e, "y1", vh, &g->y1) &&
                       get_amount(r, e, "x2", vw, &g->x2) && get_amount(r, e, "y2", vh, &g->y2);
    if (!ok)
        return false;
    if (radial) {
        g->has_fx = g->has_fx || find(e, "fx");
        g->has_fy = g->has_fy || find(e, "fy");
        if (g->r < 0)
            return fail(r, "has a gradient with a radius less than nothing");
    }
    const struct attr *gt = find(e, "gradientTransform");
    if (gt) {
        g->m = IDENTITY;
        if (!transform(r, gt->value, gt->value_end, &g->m))
            return false;
    }
    const struct attr *spread = find(e, "spreadMethod");
    if (spread) {
        if (word_is(spread->value, spread->value_end, "pad")) g->spread = INK_SPREAD_PAD;
        else if (word_is(spread->value, spread->value_end, "reflect")) g->spread = INK_SPREAD_REFLECT;
        else if (word_is(spread->value, spread->value_end, "repeat")) g->spread = INK_SPREAD_REPEAT;
        else return fail(r, "has a gradient spread GS/OS doesn't know");
    }
    r->ngradients++;
    return true;
}

/* A <stop>: its offset, colour and how solid, as attributes or in
 * style="...". */
static bool gradient_stop(struct reader *r, const struct element *e, struct gradient_source *g)
{
    if (!g->own_stops) {                       /* its own stops replace borrowed ones */
        g->own_stops = true;
        g->nstops = 0;
    }
    if (g->nstops == INK_MAX_STOPS)
        return fail(r, "has a gradient with too many stops");
    float offset = 0, opacity = 1;
    ink_colour c = INK_HEX(0x000000);
    ink_colour current = INK_HEX(0x000000);   /* currentColor: the stop's own color, if it has one */
    const struct attr *ca = find(e, "color");
    bool cnone;
    if (ca && !colour(r, ca->value, ca->value_end, current, &current, &cnone))
        return false;
    bool none = false, ok = true;
    if (!get_amount(r, e, "offset", 1, &offset))
        return false;
    /* stop-color and stop-opacity: the attributes, then the sheet's rules,
     * then style="". */
    const struct rule *matched[MAX_MATCHES];
    int nmatched = css_matches(r, matched);
    const struct attr *style_attr = find(e, "style");
    for (int k = -1; k <= nmatched; k++) {
        const char *q = NULL, *end = NULL, *pn, *pne, *pv, *pve;
        int ai = 0;
        if (k >= 0) {
            if (k == nmatched && !style_attr)
                break;
            q = k < nmatched ? matched[k]->decls : style_attr->value;
            end = k < nmatched ? matched[k]->decls_end : style_attr->value_end;
        }
        for (;;) {
            if (k < 0) {                       /* the attributes */
                if (ai == e->nattrs)
                    break;
                const struct attr *a = &e->attrs[ai++];
                if (!plain_value(r, a))
                    return false;
                pn = a->name, pne = a->name_end, pv = a->value, pve = a->value_end;
                while (pv < pve && is_space(*pv)) pv++;
                while (pve > pv && is_space(pve[-1])) pve--;
            } else if (!next_declaration(&q, end, &pn, &pne, &pv, &pve)) {
                break;
            }
            if (word_is(pn, pne, "stop-color")) {
                if (!colour(r, pv, pve, current, &c, &none))
                    return false;
            } else if (word_is(pn, pne, "stop-opacity")) {
                opacity = opacity_value(pv, pve, &ok);
                if (!ok)
                    return fail(r, "has a stop opacity that isn't a number");
            }
        }
    }
    if (offset < 0) offset = 0;
    if (offset > 1) offset = 1;
    if (g->nstops && offset < g->offset[g->nstops - 1])
        offset = g->offset[g->nstops - 1];     /* never back along */
    if (none)
        opacity = 0;
    g->offset[g->nstops] = offset;
    g->colour[g->nstops] = (c & 0x00ffffffu) | (u32)((float)(c >> 24) * opacity + 0.5f) << 24;
    g->nstops++;
    return true;
}

static bool invert(matrix m, matrix *out)
{
    float det = m.a * m.d - m.b * m.c;
    if (!(fabsf(det) > 1e-12f))
        return false;
    *out = (matrix){ m.d / det, -m.b / det, -m.c / det, m.a / det,
                     (m.c * m.f - m.d * m.e) / det, (m.b * m.e - m.a * m.f) / det };
    return true;
}

/* Gradient source gi, placed on the shape whose outline starts at
 * nums_from in g (already moved by m). Returns the picture's new paint,
 * or -1 with *flat set to a plain colour to use (where the gradient
 * comes to one colour), or -2 to draw nothing. */
static int place_gradient(struct reader *r, int gi, matrix m, const struct geometry *g, u32 nums_from, ink_colour *flat)
{
    const struct gradient_source *gs = &r->gradients[gi];
    if (!gs->nstops)
        return -2;                             /* no stops: nothing, as SVG says */
    *flat = gs->colour[gs->nstops - 1];
    matrix place = m;
    if (gs->box_units) {
        /* The shape's box, in its own units: its points, moved back. */
        matrix back;
        if (!invert(m, &back))
            return -2;
        float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
        for (u32 k = nums_from; k + 1 < g->nnums; k += 2) {
            float x = g->nums[k], y = g->nums[k + 1];
            float ux = back.a * x + back.c * y + back.e, uy = back.b * x + back.d * y + back.f;
            if (ux < x0) x0 = ux;
            if (ux > x1) x1 = ux;
            if (uy < y0) y0 = uy;
            if (uy > y1) y1 = uy;
        }
        if (!(x1 > x0) || !(y1 > y0))
            return -2;                         /* a box with no size: nothing */
        place = times(place, (matrix){ x1 - x0, 0, 0, y1 - y0, x0, y0 });
    }
    place = times(place, gs->m);
    ink_gradient out;
    memset(&out, 0, sizeof(out));
    if (gs->radial) {
        if (gs->nstops == 1 || !(gs->r > 0))
            return -1;
        float fx = gs->has_fx ? gs->fx : gs->cx, fy = gs->has_fy ? gs->fy : gs->cy;
        place = times(place, (matrix){ gs->r, 0, 0, gs->r, gs->cx, gs->cy });
        out.radial = true;
        out.fx = (fx - gs->cx) / gs->r;
        out.fy = (fy - gs->cy) / gs->r;
    } else {
        float dx = gs->x2 - gs->x1, dy = gs->y2 - gs->y1;
        if (gs->nstops == 1 || !(dx * dx + dy * dy > 0))
            return -1;
        place = times(place, (matrix){ dx, dy, -dy, dx, gs->x1, gs->y1 });
    }
    matrix check;
    if (!invert(place, &check))
        return -1;
    out.spread = gs->spread;
    out.a = place.a, out.b = place.b, out.c = place.c, out.d = place.d, out.e = place.e, out.f = place.f;
    out.stops = gs->nstops;
    memcpy(out.offset, gs->offset, sizeof(out.offset));
    memcpy(out.colour, gs->colour, sizeof(out.colour));
    ink_picture *pic = r->pic;
    if (pic->npaints == MAX_ELEMENTS * 2)
        return fail(r, "is too detailed"), -2;
    if (!grow((void **)&pic->paints, &pic->paint_room, pic->npaints + 1, sizeof(ink_gradient)))
        return fail(r, ink_out_of_memory), -2;
    pic->paints[pic->npaints] = out;
    return (int)pic->npaints++;
}

static float scale_of(matrix m)                /* how much a length grows, on average */
{
    return sqrtf(fabsf(m.a * m.d - m.b * m.c));
}

/* A drawable element's outline, then its fill and its lines. */
static bool add_paints(struct reader *r, const struct style *st, struct geometry *g, u32 steps_from,
                       u32 nums_from, bool fills);

/* A clipPath's shapes are kept as one outline, so they share one rule:
 * the clip-rule of the first, and the rest must agree. */
static bool clip_rule(struct reader *r, const struct style *st)
{
    struct clip_source *src = &r->sources[r->nsources - 1];
    int rule = st->clip_even_odd ? 1 : 0;
    if (src->rule >= 0 && src->rule != rule)
        return fail(r, "has a clipPath whose shapes use different clip rules, which GS/OS can't draw");
    src->rule = rule;
    return true;
}

static bool shape(struct reader *r, const struct element *e, const struct style *st, struct geometry *g,
                  bool in_clip)
{
    struct pen p = { r, g, st->m, 0, 0, 0, 0, 0, 0, 0, false };
    u32 steps_from = g->nsteps, nums_from = g->nnums;
    const char *n = e->name, *ne = e->name_end;
    float x, y, w, h, rx, ry, cx, cy, rad;
    bool ok;
    if (word_is(n, ne, "rect")) {
        ok = get_number(r, e, "x", &x, 0) && get_number(r, e, "y", &y, 0) &&
             get_number(r, e, "width", &w, 0) && get_number(r, e, "height", &h, 0) &&
             get_number(r, e, "rx", &rx, -1) && get_number(r, e, "ry", &ry, -1);
        if (!ok)
            return false;
        if (w <= 0 || h <= 0)
            return true;                       /* nothing to draw */
        if (rx < 0) rx = ry < 0 ? 0 : ry;
        if (ry < 0) ry = rx;
        if (!pen_round_rect(&p, x, y, w, h, rx, ry))
            return false;
    } else if (word_is(n, ne, "circle")) {
        if (!get_number(r, e, "cx", &cx, 0) || !get_number(r, e, "cy", &cy, 0) || !get_number(r, e, "r", &rad, 0))
            return false;
        if (rad <= 0)
            return true;
        if (!pen_ellipse(&p, cx, cy, rad, rad))
            return false;
    } else if (word_is(n, ne, "ellipse")) {
        if (!get_number(r, e, "cx", &cx, 0) || !get_number(r, e, "cy", &cy, 0) ||
            !get_number(r, e, "rx", &rx, 0) || !get_number(r, e, "ry", &ry, 0))
            return false;
        if (rx <= 0 || ry <= 0)
            return true;
        if (!pen_ellipse(&p, cx, cy, rx, ry))
            return false;
    } else if (word_is(n, ne, "line")) {
        float x2, y2;
        if (!get_number(r, e, "x1", &x, 0) || !get_number(r, e, "y1", &y, 0) ||
            !get_number(r, e, "x2", &x2, 0) || !get_number(r, e, "y2", &y2, 0))
            return false;
        if (!pen_move(&p, x, y) || !pen_line(&p, x2, y2))
            return false;
    } else if (word_is(n, ne, "polyline") || word_is(n, ne, "polygon")) {
        const struct attr *a = find(e, "points");
        if (a && !points(&p, a->value, a->value_end, word_is(n, ne, "polygon")))
            return false;
    } else {                                   /* path */
        const struct attr *a = find(e, "d");
        if (a && !path_data(&p, a->value, a->value_end))
            return false;
    }
    if (g->nsteps == steps_from)
        return true;
    if (in_clip)
        return clip_rule(r, st);               /* clip outlines are only kept */
    bool fills = !st->fill_none && !word_is(n, ne, "line");
    return add_paints(r, st, g, steps_from, nums_from, fills);
}

/* The outline from steps_from (nums_from) to the end of g, painted as st
 * says: filled (if `fills`), then lined. */
static bool add_paints(struct reader *r, const struct style *st, struct geometry *g, u32 steps_from,
                       u32 nums_from, bool fills)
{
    ink_picture *pic = r->pic;
    bool lines = !st->stroke_none && st->width > 0;
    for (int pass = 0; pass < 2; pass++) {
        bool stroke = pass == 1;
        if (stroke ? !lines : !fills)
            continue;
        float alpha = st->opacity * (stroke ? st->stroke_opacity : st->fill_opacity);
        ink_colour c = stroke ? st->stroke : st->fill;
        int grad = stroke ? st->stroke_paint : st->fill_paint, paint_index = -1;
        if (grad >= 0) {
            paint_index = place_gradient(r, grad, st->m, g, nums_from, &c);
            if (r->why)
                return false;
            if (paint_index == -2)
                continue;
            if (paint_index >= 0)
                c = INK_HEX(0xffffff);         /* the gradient has the colours; this, how solid */
        }
        u32 a = (u32)(((c >> 24) & 0xff) * alpha + 0.5f);
        if (!a)
            continue;
        if (pic->nshapes == MAX_ELEMENTS * 2)
            return fail(r, "is too detailed");
        if (!grow((void **)&pic->shapes, &pic->shape_room, pic->nshapes + 1, sizeof(struct shape)))
            return fail(r, ink_out_of_memory);
        struct shape *sh = &pic->shapes[pic->nshapes++];
        sh->steps_from = steps_from;
        sh->steps_to = g->nsteps;
        sh->nums_from = nums_from;
        sh->stroke = stroke;
        sh->colour = (c & 0x00ffffffu) | a << 24;
        sh->width = st->width * scale_of(st->m);
        sh->cap = st->cap;
        sh->join = st->join;
        sh->miter = st->miter;
        sh->clip = st->clip;
        sh->paint = paint_index;
        sh->even_odd = !stroke && st->even_odd;
        sh->ndash = 0;
        sh->dash_offset = 0;
        if (stroke && st->ndash) {
            if (!grow((void **)&pic->dashes, &pic->dash_room, pic->ndashes + (u32)st->ndash, sizeof(float)))
                return fail(r, ink_out_of_memory);
            float k = scale_of(st->m);
            sh->dash_from = pic->ndashes;
            for (int i = 0; i < st->ndash; i++)
                pic->dashes[pic->ndashes++] = st->dash[i] * k;
            sh->ndash = (u8)st->ndash;
            sh->dash_offset = st->dash_offset * k;
        }
    }
    return true;
}

/* ---- The XML around it all ---- */

static bool starts(const char *s, const char *end, const char *w)
{
    usize n = strlen(w);
    return (usize)(end - s) >= n && memcmp(s, w, n) == 0;
}

static bool name_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           c == '-' || c == '_' || c == ':' || c == '.';
}

/* Reads one tag after its '<'. Sets *closing for </x>. */
static bool tag(struct reader *r, struct element *e, bool *closing)
{
    const char *s = r->s, *end = r->end;
    *closing = false;
    if (s < end && *s == '/') {
        *closing = true;
        s++;
    }
    e->name = s;
    while (s < end && name_char(*s))
        s++;
    e->name_end = s;
    if (e->name == e->name_end)
        return fail(r, "isn't a proper SVG file");
    e->nattrs = 0;
    e->empty = false;
    for (;;) {
        while (s < end && is_space(*s))
            s++;
        if (s == end)
            return fail(r, "is cut short");
        if (*s == '>') {
            s++;
            break;
        }
        if (*s == '/' && s + 1 < end && s[1] == '>') {
            e->empty = true;
            s += 2;
            break;
        }
        if (*closing)
            return fail(r, "isn't a proper SVG file");
        if (e->nattrs == MAX_ATTRS)
            return fail(r, "has an element with too many attributes");
        struct attr *a = &e->attrs[e->nattrs++];
        a->name = s;
        while (s < end && name_char(*s))
            s++;
        a->name_end = s;
        while (s < end && is_space(*s))
            s++;
        if (a->name == a->name_end || s == end || *s != '=')
            return fail(r, "isn't a proper SVG file");
        s++;
        while (s < end && is_space(*s))
            s++;
        if (s == end || (*s != '"' && *s != '\''))
            return fail(r, "isn't a proper SVG file");
        char q = *s++;
        a->value = s;
        while (s < end && *s != q) {
            if (*s == '<')
                return fail(r, "isn't a proper SVG file");
            s++;
        }
        if (s == end)
            return fail(r, "is cut short");
        a->value_end = s++;
    }
    r->s = s;
    return true;
}

/* Skip to just after `w`. */
static bool skip_past(struct reader *r, const char *w)
{
    usize n = strlen(w);
    for (const char *s = r->s; s + n <= r->end; s++)
        if (memcmp(s, w, n) == 0) {
            r->s = s + n;
            return true;
        }
    return fail(r, "is cut short");
}


/* Remember where an element with an id starts, for <use>. */
static bool name_it(struct reader *r, const struct element *e, const char *at)
{
    const struct attr *id = find(e, "id");
    if (!id || id->value == id->value_end || r->use_depth)
        return true;                           /* (used again: its ids are already known) */
    if (!grow((void **)&r->ids, &r->ids_room, r->nids + 1, sizeof(r->ids[0])))
        return fail(r, ink_out_of_memory);
    r->ids[r->nids].id = id->value;
    r->ids[r->nids].id_end = id->value_end;
    r->ids[r->nids].at = at;
    r->nids++;
    return true;
}

static const char *named(const struct reader *r, const char *s, const char *end)
{
    for (u32 i = 0; i < r->nids; i++)
        if (r->ids[i].id_end - r->ids[i].id == end - s && memcmp(r->ids[i].id, s, (usize)(end - s)) == 0)
            return r->ids[i].at;
    return NULL;
}

/* A symbol shown by a <use>: its viewBox fitted into the use's width and
 * height (its own size if the use has none), centred, keeping its shape. */
static bool symbol_box(struct reader *r, const struct element *e, matrix *m)
{
    const struct attr *vb = find(e, "viewBox");
    if (!vb)
        return true;
    float vx, vy, vw, vh;
    const char *q = vb->value;
    if (!number(&q, vb->value_end, &vx) || !number(&q, vb->value_end, &vy) ||
        !number(&q, vb->value_end, &vw) || !number(&q, vb->value_end, &vh) ||
        skip_space(q, vb->value_end) != vb->value_end || !(vw > 0) || !(vh > 0))
        return fail(r, "has a viewBox that isn't four numbers");
    float w = r->use_w > 0 ? r->use_w : vw, h = r->use_h > 0 ? r->use_h : vh;
    float k = w / vw < h / vh ? w / vw : h / vh;
    matrix fit = { k, 0, 0, k, (w - vw * k) / 2 - vx * k, (h - vh * k) / 2 - vy * k };
    *m = times(*m, fit);
    return true;
}

/* A picture inside a picture (a theme's pieces): its x, y, width and
 * height are its box, and what's inside counts from the box's top left.
 * A viewBox is fitted into the box as a symbol's is. Only one that lets
 * its drawing spill past the box (overflow="visible", as a theme's pieces
 * do) is drawn: cutting it off at the box isn't done yet. */
static bool last_value(const struct reader *r, const struct element *e, const char *name, const char **v,
                       const char **ve);

static bool nested_box(struct reader *r, const struct element *e, matrix *m, float box[6])
{
    const char *v, *ve;
    if (!last_value(r, e, "overflow", &v, &ve) ||
        !(word_is(v, ve, "visible") || word_is(v, ve, "auto")))
        return fail(r, "has a picture inside a picture that's cut off at its box (not overflow=\"visible\"), "
                       "which GS/OS can't draw yet");
    float x, y, w, h;
    if (!get_number(r, e, "x", &x, 0) || !get_number(r, e, "y", &y, 0) ||
        !get_number(r, e, "width", &w, -1) || !get_number(r, e, "height", &h, -1))
        return false;
    if (m->b != 0 || m->c != 0)
        return fail(r, "has a picture inside a picture that's turned or slanted, which GS/OS can't draw yet");
    box[0] = m->a * x + m->e, box[1] = m->d * y + m->f;
    box[2] = w > 0 ? w * m->a : 0, box[3] = h > 0 ? h * m->d : 0;
    box[4] = m->a, box[5] = m->d;              /* the picture's units for one of the box's */
    matrix move = { 1, 0, 0, 1, x, y };
    *m = times(*m, move);
    float was_w = r->use_w, was_h = r->use_h;
    r->use_w = w, r->use_h = h;
    bool ok = symbol_box(r, e, m);
    r->use_w = was_w, r->use_h = was_h;
    return ok;
}

/* Copy an attribute's value into a short name; false if it's too long. */
static bool short_name(const struct attr *a, char *out, usize size)
{
    usize n = a ? (usize)(a->value_end - a->value) : 0;
    if (n >= size)
        return false;
    if (n)
        memcpy(out, a->value, n);
    out[n] = '\0';
    return true;
}

/* A theme's piece (data-piece on a picture inside the picture): kept
 * with its settings, so it can be found and drawn on its own. Only one
 * drawn where it stands (not in <defs>, nor shown by a <use>). */
static bool theme_piece(struct reader *r, const struct element *e, struct level *l, const float box[6])
{
    if (l->where != IN_DRAW || r->use_depth)
        return true;
    if (!(box[2] > 0) || !(box[3] > 0))
        return fail(r, "has a piece (data-piece) with no width or height");
    ink_picture *pic = r->pic;
    if (!grow((void **)&pic->pieces, &pic->piece_room, pic->npieces + 1, sizeof(struct piece_box)))
        return fail(r, ink_out_of_memory);
    struct piece_box *p = &pic->pieces[pic->npieces];
    memset(p, 0, sizeof *p);
    if (!short_name(find(e, "data-piece"), p->name, sizeof p->name) || !p->name[0])
        return fail(r, "has a piece (data-piece) with no proper name");
    if (!short_name(find(e, "data-state"), p->state, sizeof p->state))
        return fail(r, "has a piece with a data-state that isn't one");
    const struct attr *scale = find(e, "data-scale");
    if (scale && !word_is(scale->value, scale->value_end, "1"))
        return fail(r, "has a piece with a data-scale other than 1");
    p->one_x = scale != NULL;
    const struct attr *edges = find(e, "data-edges");
    if (edges) {
        const char *q = edges->value;
        for (int i = 0; i < 4; i++)
            if (!number(&q, edges->value_end, &p->edge[i]) || p->edge[i] < 0)
                return fail(r, "has a piece whose data-edges aren't four numbers");
        if (skip_space(q, edges->value_end) != edges->value_end)
            return fail(r, "has a piece whose data-edges aren't four numbers");
        /* In the picture's units, as the box is. */
        p->edge[0] *= box[4], p->edge[2] *= box[4];
        p->edge[1] *= box[5], p->edge[3] *= box[5];
        p->stretches = true;
    }
    const struct attr *repeat = find(e, "data-repeat");
    if (repeat) {
        if (word_is(repeat->value, repeat->value_end, "across")) p->repeat = REPEAT_ACROSS;
        else if (word_is(repeat->value, repeat->value_end, "down")) p->repeat = REPEAT_DOWN;
        else if (word_is(repeat->value, repeat->value_end, "both")) p->repeat = REPEAT_ACROSS | REPEAT_DOWN;
        else return fail(r, "has a piece whose data-repeat isn't across, down or both");
        if (!edges)
            return fail(r, "has a piece with data-repeat but no data-edges");
    }
    const struct attr *turn = find(e, "data-turn");
    if (turn) {
        const char *q = turn->value;
        if (!number(&q, turn->value_end, &p->turn[0]) || !number(&q, turn->value_end, &p->turn[1]) ||
            skip_space(q, turn->value_end) != turn->value_end)
            return fail(r, "has a piece whose data-turn isn't two angles");
        p->has_turn = true;
    }
    p->x = box[0], p->y = box[1], p->w = box[2], p->h = box[3];
    p->from = p->to = pic->nshapes;
    l->piece = (int)pic->npieces++;
    return true;
}

/* A hidden circle in a piece (<circle data-hot> or data-pivot): its
 * centre kept, the circle itself never drawn. True if e is one. */
static bool marker_circle(struct reader *r, const struct element *e, const struct level *l, bool *is)
{
    const struct attr *hot = find(e, "data-hot"), *pivot = find(e, "data-pivot");
    *is = hot || pivot;
    if (!*is)
        return true;
    if (!word_is(l->name, l->name_end, "circle"))
        return fail(r, "has data-hot or data-pivot on something other than a circle");
    if (hot && pivot)
        return fail(r, "has a circle that's both data-hot and data-pivot");
    if (l->where != IN_DRAW || r->use_depth)
        return true;
    int piece = -1;
    for (int i = depth; i >= 0 && piece < 0; i--)
        piece = stack[i].piece;
    if (piece < 0)
        return fail(r, "has a data-hot or data-pivot circle outside a piece");
    struct piece_box *p = &r->pic->pieces[piece];
    if (hot ? p->has_hot : p->has_pivot)
        return fail(r, hot ? "has a piece with two data-hot circles" : "has a piece with two data-pivot circles");
    float cx, cy;
    if (!get_number(r, e, "cx", &cx, 0) || !get_number(r, e, "cy", &cy, 0))
        return false;
    const matrix *m = &l->st.m;
    float *at = hot ? p->hot : p->pivot;
    at[0] = m->a * cx + m->c * cy + m->e - p->x;
    at[1] = m->b * cx + m->d * cy + m->f - p->y;
    if (hot) p->has_hot = true;
    else p->has_pivot = true;
    return true;
}

/* ---- Filters ----
 * For soft shadows and glows: <filter> with feGaussianBlur, feDropShadow,
 * feOffset, feFlood, feComposite, feMerge, feColorMatrix and feBlend
 * (normal, multiply, screen, darken, lighten). Inputs: SourceGraphic,
 * SourceAlpha and earlier results. Refused: the other primitives, and
 * BackgroundImage and the like. Not read: primitives' own x, y, width
 * and height, and color-interpolation-filters (colours are mixed as they
 * are, sRGB, not as linearRGB, SVG's default: blurs between two strong
 * colours come out a little darker in the middle than in a browser). A
 * filter must be defined before what uses it, as gradients are. */

/* The last value of a property for e: its attribute, then the style
 * sheet's rules, then style="". False if it has none. */
static bool last_value(const struct reader *r, const struct element *e, const char *name, const char **v,
                       const char **ve)
{
    bool found = false;
    const struct attr *a = find(e, name);
    if (a)
        *v = a->value, *ve = a->value_end, found = true;
    const struct rule *matched[MAX_MATCHES];
    int nmatched = css_matches(r, matched);
    const struct attr *style_attr = find(e, "style");
    for (int k = 0; k <= nmatched; k++) {
        if (k == nmatched && !style_attr)
            break;
        const char *q = k < nmatched ? matched[k]->decls : style_attr->value;
        const char *end = k < nmatched ? matched[k]->decls_end : style_attr->value_end;
        const char *n, *ne, *dv, *dve;
        while (next_declaration(&q, end, &n, &ne, &dv, &dve))
            if (word_is(n, ne, name))
                *v = dv, *ve = dve, found = true;
    }
    if (found) {
        while (*v < *ve && is_space(**v)) (*v)++;
        while (*ve > *v && is_space((*ve)[-1])) (*ve)--;
    }
    return found;
}

static bool filter_start(struct reader *r, const struct element *e)
{
    ink_picture *pic = r->pic;
    if (pic->nfilters == MAX_FILTERS)
        return fail(r, "has too many filters");
    const struct attr *id = find(e, "id"), *units = find(e, "filterUnits"), *punits = find(e, "primitiveUnits");
    if (!id || id->value == id->value_end || id->value_end - id->value >= 32)
        return fail(r, "has a filter with no proper name");
    if (punits && !word_is(punits->value, punits->value_end, "userSpaceOnUse"))
        return fail(r, "has a filter measured by its shape's box, which GS/OS can't draw yet");
    if (!grow((void **)&pic->filters, &pic->filter_room, (u32)pic->nfilters + 1, sizeof(struct filter)))
        return fail(r, ink_out_of_memory);
    struct filter *f = &pic->filters[pic->nfilters];
    memset(f, 0, sizeof(*f));
    f->user_region = units && word_is(units->value, units->value_end, "userSpaceOnUse");
    if (units && !f->user_region && !word_is(units->value, units->value_end, "objectBoundingBox"))
        return fail(r, "has filterUnits GS/OS doesn't know");
    float vw = f->user_region ? pic->vw : 1, vh = f->user_region ? pic->vh : 1;
    if (!get_amount(r, e, "x", vw, &f->rx) || !get_amount(r, e, "y", vh, &f->ry) ||
        !get_amount(r, e, "width", vw, &f->rw) || !get_amount(r, e, "height", vh, &f->rh))
        return false;
    if (!find(e, "x")) f->rx = f->user_region ? -0.1f * vw : -0.1f;
    if (!find(e, "y")) f->ry = f->user_region ? -0.1f * vh : -0.1f;
    if (!find(e, "width")) f->rw = f->user_region ? 1.2f * vw : 1.2f;
    if (!find(e, "height")) f->rh = f->user_region ? 1.2f * vh : 1.2f;
    memcpy(r->filter_ids[pic->nfilters], id->value, (usize)(id->value_end - id->value));
    r->filter_ids[pic->nfilters][id->value_end - id->value] = '\0';
    pic->nfilters++;
    return true;
}

/* in="..." (or in2): what a step reads. */
static bool prim_input(struct reader *r, const struct element *e, const char *name, int here, signed char *out)
{
    const struct attr *a = find(e, name);
    if (!a) {
        *out = FROM_PREVIOUS;
        return true;
    }
    if (word_is(a->value, a->value_end, "SourceGraphic")) { *out = FROM_SOURCE; return true; }
    if (word_is(a->value, a->value_end, "SourceAlpha")) { *out = FROM_ALPHA; return true; }
    for (int i = here - 1; i >= 0; i--)
        if (r->results[i][0] && word_is(a->value, a->value_end, r->results[i])) {
            *out = (signed char)i;
            return true;
        }
    if (word_is(a->value, a->value_end, "BackgroundImage") || word_is(a->value, a->value_end, "BackgroundAlpha") ||
        word_is(a->value, a->value_end, "FillPaint") || word_is(a->value, a->value_end, "StrokePaint"))
        return fail(r, "has a filter that reads the background or paint, which GS/OS can't draw");
    return fail(r, "has a filter step reading a result that isn't there");
}

/* Up to `max` numbers apart by commas or spaces; how many. -1 if not. */
static int numbers(const char *s, const char *end, float *out, int max)
{
    int n = 0;
    for (;;) {
        s = skip_space(s, end);
        if (s < end && *s == ',')
            s = skip_space(s + 1, end);
        if (s == end)
            return n;
        if (n == max || !number(&s, end, &out[n]))
            return -1;
        n++;
    }
}

static bool prim_numbers(struct reader *r, const struct element *e, const char *name, float *out, int want,
                         float otherwise)
{
    const struct attr *a = find(e, name);
    for (int i = 0; i < want; i++)
        out[i] = otherwise;
    if (!a)
        return true;
    int n = numbers(a->value, a->value_end, out, want);
    if (n < 1)
        return fail(r, "has a filter step with numbers GS/OS can't read");
    for (int i = n; i < want; i++)
        out[i] = out[n - 1];                   /* "2" is "2 2" */
    return true;
}

/* flood-color and flood-opacity, as one colour. */
static bool flood(struct reader *r, const struct element *e, ink_colour *out)
{
    const char *v, *ve;
    ink_colour c = INK_HEX(0x000000);
    bool none = false, ok = true;
    float o = 1;
    if (last_value(r, e, "flood-color", &v, &ve) && !colour(r, v, ve, INK_HEX(0x000000), &c, &none))
        return false;
    if (last_value(r, e, "flood-opacity", &v, &ve)) {
        o = opacity_value(v, ve, &ok);
        if (!ok)
            return fail(r, "has a flood-opacity that isn't a number");
    }
    *out = none ? 0 : (c & 0x00ffffffu) | (u32)((float)(c >> 24) * o + 0.5f) << 24;
    return true;
}

/* One step of filter fi. */
static bool filter_prim(struct reader *r, const struct element *e, int fi)
{
    struct filter *f = &r->pic->filters[fi];
    const char *n = e->name, *ne = e->name_end;
    if (f->nprims == MAX_PRIMS)
        return fail(r, "has a filter with too many steps");
    int here = f->nprims;
    struct prim *p = &f->prims[here];
    memset(p, 0, sizeof(*p));
    p->in = p->in2 = FROM_PREVIOUS;
    if (!prim_input(r, e, "in", here, &p->in))
        return false;
    if (word_is(n, ne, "feGaussianBlur")) {
        p->type = FE_BLUR;
        if (!prim_numbers(r, e, "stdDeviation", p->v, 2, 0))
            return false;
    } else if (word_is(n, ne, "feOffset")) {
        p->type = FE_OFFSET;
        if (!prim_numbers(r, e, "dx", p->v, 1, 0) || !prim_numbers(r, e, "dy", p->v + 1, 1, 0))
            return false;
    } else if (word_is(n, ne, "feFlood")) {
        p->type = FE_FLOOD;
        if (!flood(r, e, &p->colour))
            return false;
    } else if (word_is(n, ne, "feDropShadow")) {
        p->type = FE_SHADOW;
        if (!prim_numbers(r, e, "dx", p->v, 1, 2) || !prim_numbers(r, e, "dy", p->v + 1, 1, 2) ||
            !prim_numbers(r, e, "stdDeviation", p->v + 2, 2, 2) || !flood(r, e, &p->colour))
            return false;
    } else if (word_is(n, ne, "feComposite") || word_is(n, ne, "feBlend")) {
        bool blend = word_is(n, ne, "feBlend");
        p->type = blend ? FE_BLEND : FE_COMPOSITE;
        if (!prim_input(r, e, "in2", here, &p->in2))
            return false;
        const struct attr *a = find(e, blend ? "mode" : "operator");
        static const char *const ops[] = { "over", "in", "out", "atop", "xor", "arithmetic",
                                           "normal", "multiply", "screen", "darken", "lighten" };
        p->op = blend ? OP_NORMAL : OP_OVER;
        if (a) {
            int found = -1;
            for (int i = blend ? OP_NORMAL : 0; i <= (blend ? OP_LIGHTEN : OP_ARITHMETIC); i++)
                if (word_is(a->value, a->value_end, ops[i]))
                    found = i;
            if (found < 0)
                return fail(r, blend ? "has a blend mode GS/OS can't draw yet" : "has a composite operator GS/OS doesn't know");
            p->op = (u8)found;
        }
        if (p->op == OP_ARITHMETIC)
            for (int k = 0; k < 4; k++) {
                char kn[3] = { 'k', (char)('1' + k), 0 };
                if (!prim_numbers(r, e, kn, p->v + k, 1, 0))
                    return false;
            }
    } else if (word_is(n, ne, "feMerge")) {
        p->type = FE_MERGE;
    } else if (word_is(n, ne, "feColorMatrix")) {
        p->type = FE_MATRIX;
        const struct attr *t = find(e, "type"), *vals = find(e, "values");
        float *m = p->v;
        static const float same[20] = { 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0 };
        memcpy(m, same, sizeof(same));
        if (!t || word_is(t->value, t->value_end, "matrix")) {
            if (vals && numbers(vals->value, vals->value_end, m, 20) != 20)
                return fail(r, "has a colour matrix that isn't 20 numbers");
        } else if (word_is(t->value, t->value_end, "saturate") || word_is(t->value, t->value_end, "hueRotate")) {
            float k = word_is(t->value, t->value_end, "saturate") ? 1 : 0;
            if (vals && numbers(vals->value, vals->value_end, &k, 1) != 1)
                return fail(r, "has a colour matrix value that isn't a number");
            float a[9];
            if (word_is(t->value, t->value_end, "saturate")) {
                float sat[9] = { 0.213f + 0.787f * k, 0.715f - 0.715f * k, 0.072f - 0.072f * k,
                                 0.213f - 0.213f * k, 0.715f + 0.285f * k, 0.072f - 0.072f * k,
                                 0.213f - 0.213f * k, 0.715f - 0.715f * k, 0.072f + 0.928f * k };
                memcpy(a, sat, sizeof(a));
            } else {
                float c = cosf(k * 3.14159265f / 180), sn = sinf(k * 3.14159265f / 180);
                float hue[9] = { 0.213f + c * 0.787f - sn * 0.213f, 0.715f - c * 0.715f - sn * 0.715f,
                                 0.072f - c * 0.072f + sn * 0.928f, 0.213f - c * 0.213f + sn * 0.143f,
                                 0.715f + c * 0.285f + sn * 0.140f, 0.072f - c * 0.072f - sn * 0.283f,
                                 0.213f - c * 0.213f - sn * 0.787f, 0.715f - c * 0.715f + sn * 0.715f,
                                 0.072f + c * 0.928f + sn * 0.072f };
                memcpy(a, hue, sizeof(a));
            }
            for (int row = 0; row < 3; row++)
                for (int col = 0; col < 3; col++)
                    m[row * 5 + col] = a[row * 3 + col];
        } else if (word_is(t->value, t->value_end, "luminanceToAlpha")) {
            static const float lum[20] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                                           0.2125f, 0.7154f, 0.0721f, 0, 0 };
            memcpy(m, lum, sizeof(lum));
        } else {
            return fail(r, "has a colour matrix type GS/OS doesn't know");
        }
    } else {
        return fail(r, "uses a filter step GS/OS can't draw yet (only blurs, shadows, offsets, floods, "
                       "composites, merges, colour matrices and blends)");
    }
    const struct attr *res = find(e, "result");
    r->results[here][0] = '\0';
    if (res && res->value_end - res->value < 32) {
        memcpy(r->results[here], res->value, (usize)(res->value_end - res->value));
        r->results[here][res->value_end - res->value] = '\0';
    }
    f->nprims++;
    return true;
}

static bool merge_node(struct reader *r, const struct element *e, int fi)
{
    struct filter *f = &r->pic->filters[fi];
    struct prim *p = &f->prims[f->nprims - 1];
    if (p->nmerge == MAX_MERGE)
        return fail(r, "has an feMerge with too many inputs");
    if (!prim_input(r, e, "in", f->nprims - 1, &p->merge[p->nmerge]))
        return false;
    p->nmerge++;
    return true;
}

static bool add_layer(struct reader *r, const struct level *l)
{
    ink_picture *pic = r->pic;
    if (l->layer_filter < 0 || pic->nshapes == l->layer_from)
        return true;
    if (pic->nlayers == MAX_LAYERS)
        return fail(r, "has too many filtered shapes");
    if (!grow((void **)&pic->layers, &pic->layer_room, pic->nlayers + 1, sizeof(struct layer)))
        return fail(r, ink_out_of_memory);
    pic->layers[pic->nlayers++] = (struct layer){ l->layer_from, pic->nshapes, l->layer_filter, l->layer_m };
    return true;
}

/* ---- Text ----
 * <text> and <tspan> become outlines when the picture is read, so text
 * is moved, clipped, stretched, dashed and filled like any shape. The
 * fonts are GS/OS's own, from System/Fonts: a font-family naming one of
 * them gets it; any other gets Ada.64 (Paul's choice, 10 Dec 2026). GS/OS
 * has one weight and style of each, so bold and italic draw as they are.
 * Spaces are as a browser shows them: runs of spaces, tabs and new lines
 * become one space, none at the start or end. */

static const char *const font_names[] = { "Ada.64", "Ada.64 Mono", "Woz.40" };
static ink_font *fonts[3];                     /* read once, kept for every picture after */

static bool same_any_case(const char *a, const char *b, const char *w)
{
    for (; a < b && *w; a++, w++) {
        char x = *a >= 'A' && *a <= 'Z' ? (char)(*a - 'A' + 'a') : *a;
        char y = *w >= 'A' && *w <= 'Z' ? (char)(*w - 'A' + 'a') : *w;
        if (x != y)
            return false;
    }
    return a == b && !*w;
}

/* Which of GS/OS's fonts a font-family names: the first it knows (Ada.64
 * if none). */
static int font_choice(const struct style *st)
{
    int which = 0;
    const char *q = st->family, *end = st->family_end;
    while (q && q < end && !which) {
        const char *comma = q;
        while (comma < end && *comma != ',')
            comma++;
        const char *a = q, *b = comma;
        while (a < b && (is_space(*a) || *a == '\'' || *a == '"')) a++;
        while (b > a && (is_space(b[-1]) || b[-1] == '\'' || b[-1] == '"')) b--;
        for (int i = 0; i < 3; i++)
            if (same_any_case(a, b, font_names[i]))
                which = i;
        if (same_any_case(a, b, font_names[0]))
            break;                             /* Ada.64 itself, named first */
        q = comma < end ? comma + 1 : comma;
    }
    return which;
}

static ink_font *font_for(struct reader *r, const struct style *st)
{
    int which = font_choice(st);
    for (;;) {
        if (!fonts[which]) {
            struct gs_volume_info vol;
            char path[300], why[120];
            if (gs_volume(&vol) == GS_OK) {
                snprintf(path, sizeof(path), "/%s/System/Fonts/%s", vol.name, font_names[which]);
                fonts[which] = ink_open_font(path, why, sizeof(why));
            }
        }
        if (fonts[which])
            return fonts[which];
        if (!which)
            return fail(r, "has text, but GS/OS couldn't read its font, Ada.64"), NULL;
        which = 0;                             /* that one missing: Ada.64 */
    }
}

/* A theme's text sample (<text data-piece="label">): its style kept, for
 * the real words on controls. Only one drawn where it stands. */
static bool text_sample(struct reader *r, const struct element *e, const struct level *l)
{
    if (l->where != IN_DRAW || r->use_depth)
        return true;
    ink_picture *pic = r->pic;
    if (!grow((void **)&pic->samples, &pic->sample_room, pic->nsamples + 1, sizeof(struct text_sample)))
        return fail(r, ink_out_of_memory);
    struct text_sample *t = &pic->samples[pic->nsamples];
    memset(t, 0, sizeof *t);
    if (!short_name(find(e, "data-piece"), t->name, sizeof t->name) || !t->name[0])
        return fail(r, "has a text sample (data-piece) with no proper name");
    if (!short_name(find(e, "data-state"), t->state, sizeof t->state))
        return fail(r, "has a text sample with a data-state that isn't one");
    const struct style *st = &l->st;
    /* Sizes in the picture's units (points), as its pieces are. */
    float k = sqrtf(fabsf(st->m.a * st->m.d - st->m.b * st->m.c));
    ink_text_style *ts = &t->style;
    snprintf(ts->font, sizeof ts->font, "%s", font_names[font_choice(st)]);
    ts->size = st->font_size * k;
    ts->spacing = (st->spacing_em ? st->spacing * st->font_size : st->spacing) * k;
    ts->upper = st->upper;
    float a = (float)(st->fill >> 24) / 255 * st->fill_opacity * st->opacity;
    ts->colour = st->fill_none ? 0 : (st->fill & 0x00ffffffu) | (u32)(a * 255 + 0.5f) << 24;
    pic->nsamples++;
    return true;
}

bool ink_find_text_sample(const ink_picture *pic, const char *name, const char *state, ink_text_style *out)
{
    if (!pic || !name)
        return false;
    for (u32 i = 0; i < pic->nsamples; i++)
        if (strcmp(pic->samples[i].name, name) == 0 && strcmp(pic->samples[i].state, state ? state : "") == 0) {
            *out = pic->samples[i].style;
            return true;
        }
    return false;
}

/* A letter's outline into the line, as the font gives it. */
struct letters { struct reader *r; float x, y; bool open; };

static bool letter_step(void *ctx, int kind, const float *p)
{
    struct letters *k = ctx;
    if (kind == INK_OUTLINE_MOVE) {
        if (k->open && !add_step(k->r, &k->r->line, STEP_CLOSE, NULL, 0))
            return false;
        k->open = true;
        k->x = p[0], k->y = p[1];
        return add_step(k->r, &k->r->line, STEP_MOVE, p, 2);
    }
    if (kind == INK_OUTLINE_LINE) {
        k->x = p[0], k->y = p[1];
        return add_step(k->r, &k->r->line, STEP_LINE, p, 2);
    }
    /* A quad as the cubic that's the same curve. */
    float c[6] = { k->x + 2.0f / 3 * (p[0] - k->x), k->y + 2.0f / 3 * (p[1] - k->y),
                   p[2] + 2.0f / 3 * (p[0] - p[2]), p[3] + 2.0f / 3 * (p[1] - p[3]), p[2], p[3] };
    k->x = p[2], k->y = p[3];
    return add_step(k->r, &k->r->line, STEP_CUBIC, c, 6);
}

/* Words in one style, at the text's pen: into the line. */
static bool words(struct reader *r, const struct style *st, const char *text)
{
    ink_font *f = font_for(r, st);
    if (!f)
        return false;
    float size = st->font_size;
    if (!(size > 0))
        return true;
    if (r->npieces == MAX_PIECES)
        return fail(r, "has a line of text in too many pieces");
    float ascent, descent;
    ink_font_metrics(f, size, &ascent, &descent, NULL);
    float y = r->ty + (st->baseline == BASE_MIDDLE ? (ascent - descent) / 2 : st->baseline == BASE_HANGING ? ascent :
                       st->baseline == BASE_BOTTOM ? -descent : 0);
    struct piece *pc = &r->pieces[r->npieces];
    pc->steps_from = r->line.nsteps;
    pc->nums_from = r->line.nnums;
    static char capitals[2 * MAX_TEXT + 8];    /* ß becomes SS: up to twice as long */
    if (st->upper) {
        ink_text_upper(text, capitals, (int)sizeof capitals);
        text = capitals;
    }
    struct letters k = { r, 0, 0, false };
    float w = ink_text_outline(f, size, r->tx, y, st->spacing_em ? st->spacing * size : st->spacing, text,
                               letter_step, &k);
    if (w < 0)
        return r->why ? false : fail(r, ink_out_of_memory);
    if (k.open && !add_step(r, &r->line, STEP_CLOSE, NULL, 0))
        return false;
    r->tx += w;
    pc->steps_to = r->line.nsteps;
    pc->st = *st;
    r->npieces++;
    return true;
}

/* The line ends: anchored, placed and painted, then started again. */
static bool end_line(struct reader *r)
{
    float w = r->tx - r->line_x;
    float shift = r->line_anchor == ANCHOR_MIDDLE ? -w / 2 : r->line_anchor == ANCHOR_END ? -w : 0;
    for (int i = 0; i < r->npieces && r->line_where != IN_DEFS; i++) {
        const struct piece *pc = &r->pieces[i];
        bool clip = r->line_where == IN_CLIP;
        struct geometry *g = clip ? &r->src : &r->pic->g;
        struct pen p = { r, g, pc->st.m, 0, 0, 0, 0, 0, 0, 0, false };
        u32 steps_from = g->nsteps, nums_from = g->nnums, n = pc->nums_from;
        bool ok = true;
        for (u32 k = pc->steps_from; ok && k < pc->steps_to; k++) {
            const float *v = r->line.nums + n;
            switch (r->line.steps[k]) {
            case STEP_MOVE:  ok = pen_move(&p, v[0] + shift, v[1]); n += 2; break;
            case STEP_LINE:  ok = pen_line(&p, v[0] + shift, v[1]); n += 2; break;
            case STEP_CUBIC: ok = pen_cubic(&p, v[0] + shift, v[1], v[2] + shift, v[3], v[4] + shift, v[5]); n += 6; break;
            case STEP_CLOSE: ok = pen_close(&p); break;
            }
        }
        if (!ok)
            return false;
        if (clip && g->nsteps > steps_from && !clip_rule(r, &pc->st))
            return false;
        if (!clip && g->nsteps > steps_from && !add_paints(r, &pc->st, g, steps_from, nums_from, !pc->st.fill_none))
            return false;
    }
    r->line.nsteps = r->line.nnums = 0;
    r->npieces = 0;
    r->line_x = r->tx;
    return true;
}

/* A text position: one number (a list, a place for each letter, isn't
 * read). */
static bool text_place(struct reader *r, const struct element *e, const char *name, float *out, bool *has)
{
    const struct attr *a = find(e, name);
    *has = a != NULL;
    if (!a)
        return true;
    const char *q = a->value;
    if (!number(&q, a->value_end, out))
        return fail(r, "has a text position that isn't a number");
    if (q < a->value_end && word_is(q, a->value_end, "px"))
        q = a->value_end;
    if (skip_space(q, a->value_end) != a->value_end)
        return fail(r, "places its letters one by one, which GS/OS can't draw yet");
    return true;
}

/* The words between tags inside <text>: &-codes read, spaces as a browser
 * shows them, then into the line in the style around them. */
static bool text_run(struct reader *r, const struct style *st)
{
    static char buf[MAX_TEXT + 8];
    usize n = 0;
    while (r->s < r->end && *r->s != '<') {
        u32 c = (u8)*r->s++;
        bool coded = c == '&';
        if (coded) {
            const char *semi = r->s;
            while (semi < r->end && semi - r->s < 10 && *semi != ';')
                semi++;
            if (semi == r->end || *semi != ';')
                return fail(r, "has a & in its text that isn't a &-code");
            const char *w = r->s;
            r->s = semi + 1;
            if (word_is(w, semi, "amp")) c = '&';
            else if (word_is(w, semi, "lt")) c = '<';
            else if (word_is(w, semi, "gt")) c = '>';
            else if (word_is(w, semi, "quot")) c = '"';
            else if (word_is(w, semi, "apos")) c = '\'';
            else if (*w == '#') {
                c = 0;
                bool hexed = w + 1 < semi && (w[1] == 'x' || w[1] == 'X');
                for (const char *q = w + (hexed ? 2 : 1); q < semi; q++) {
                    int d = hexed ? hex(*q) : (*q >= '0' && *q <= '9' ? *q - '0' : -1);
                    if (d < 0 || c > 0x10ffff)
                        return fail(r, "has a &-code in its text GS/OS doesn't know");
                    c = c * (hexed ? 16 : 10) + (u32)d;
                }
                if (!c || c > 0x10ffff)
                    return fail(r, "has a &-code in its text GS/OS doesn't know");
            } else {
                return fail(r, "has a &-code in its text GS/OS doesn't know");
            }
        }
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            if (r->text_started)
                r->space_pending = true;
            continue;
        }
        if (n + 5 >= MAX_TEXT)
            return fail(r, "has too much text in one piece");
        if (r->space_pending) {
            buf[n++] = ' ';
            r->space_pending = false;
        }
        r->text_started = true;
        if (c < 0x80) {
            buf[n++] = (char)c;
        } else if (!coded) {
            buf[n++] = (char)c;                /* a byte of UTF-8, kept as it is */
        } else if (c < 0x800) {
            buf[n++] = (char)(0xc0 | c >> 6), buf[n++] = (char)(0x80 | (c & 0x3f));
        } else if (c < 0x10000) {
            buf[n++] = (char)(0xe0 | c >> 12), buf[n++] = (char)(0x80 | (c >> 6 & 0x3f));
            buf[n++] = (char)(0x80 | (c & 0x3f));
        } else {
            buf[n++] = (char)(0xf0 | c >> 18), buf[n++] = (char)(0x80 | (c >> 12 & 0x3f));
            buf[n++] = (char)(0x80 | (c >> 6 & 0x3f)), buf[n++] = (char)(0x80 | (c & 0x3f));
        }
    }
    buf[n] = '\0';
    return n ? words(r, st, buf) : true;
}

/* Read elements until the one open at level `floor` ends (floor 0: the
 * whole <svg>). <use> reads the element it names again, from where it
 * starts, one level up. */
static bool read_from(struct reader *r, int floor)
{
    static const struct style base = { IDENTITY, INK_HEX(0x000000), INK_HEX(0x000000), INK_HEX(0x000000), -1, -1,
                                       false, true, 1, 1, 1, 1, 4, INK_CAP_BUTT, INK_JOIN_MITER, -1, { 0 }, 0, 0,
                                       NULL, NULL, 16, ANCHOR_START, BASE_ALPHABETIC, 0, false, false, false, -1,
                                       false };
    while (r->s < r->end) {
        const char *s = r->s;
        if (*s != '<' && depth && stack[depth - 1].text && stack[depth - 1].where != IN_SKIP) {
            if (!text_run(r, &stack[depth - 1].st))
                return false;
            continue;
        }
        if (*s != '<') {
            if (!depth && !is_space(*s) && !(s == r->s && (u8)*s == 0xEF))   /* a UTF-8 mark at the start is fine */
                return fail(r, "isn't an SVG file");
            r->s++;
            continue;
        }
        r->s++;
        if (starts(r->s, r->end, "?")) {
            if (!skip_past(r, "?>"))
                return false;
            continue;
        }
        if (starts(r->s, r->end, "!--")) {
            if (!skip_past(r, "-->"))
                return false;
            continue;
        }
        if (starts(r->s, r->end, "![CDATA["))
            return fail(r, "has style sheets or scripts, which GS/OS doesn't read");
        if (starts(r->s, r->end, "!")) {           /* <!DOCTYPE ...> */
            for (const char *q = r->s; q < r->end && *q != '>'; q++)
                if (*q == '[')
                    return fail(r, "defines its own entities, which GS/OS doesn't read");
            if (!skip_past(r, ">"))
                return false;
            continue;
        }
        struct element e;
        bool closing;
        if (!tag(r, &e, &closing))
            return false;
        if (closing) {
            if (depth <= floor || (usize)(e.name_end - e.name) != (usize)(stack[depth - 1].name_end - stack[depth - 1].name) ||
                memcmp(e.name, stack[depth - 1].name, (usize)(e.name_end - e.name)) != 0)
                return fail(r, "isn't a proper SVG file");
            depth--;
            if (stack[depth].text_root && !end_line(r))
                return false;
            if (!add_layer(r, &stack[depth]))
                return false;
            if (stack[depth].piece >= 0)
                r->pic->pieces[stack[depth].piece].to = r->pic->nshapes;
            if (stack[depth].where == IN_CLIP && (depth == 0 || stack[depth - 1].where != IN_CLIP))
                r->sources[stack[depth].source].steps_to = r->src.nsteps;
            if (depth == floor)
                return true;                   /* the end of <svg>, or of what a <use> shows */
            continue;
        }
        if (++r->elements > MAX_ELEMENTS)
            return fail(r, "is too detailed");

        const char *n = e.name, *ne = e.name_end;
        struct level *up = depth ? &stack[depth - 1] : NULL;
        if (!up) {
            if (!word_is(n, ne, "svg") || r->seen_svg)
                return fail(r, "isn't an SVG file");
            r->seen_svg = true;
            /* The picture's own units: viewBox, or else width and height. */
            const struct attr *vb = find(&e, "viewBox");
            ink_picture *pic = r->pic;
            if (vb) {
                const char *q = vb->value;
                if (!number(&q, vb->value_end, &pic->vx) || !number(&q, vb->value_end, &pic->vy) ||
                    !number(&q, vb->value_end, &pic->vw) || !number(&q, vb->value_end, &pic->vh) ||
                    skip_space(q, vb->value_end) != vb->value_end)
                    return fail(r, "has a viewBox that isn't four numbers");
            } else {
                pic->vx = pic->vy = 0;
                if (!get_number(r, &e, "width", &pic->vw, 0) || !get_number(r, &e, "height", &pic->vh, 0))
                    return false;
            }
            if (!(pic->vw > 0) || !(pic->vh > 0))
                return fail(r, "has no size");
        }
        if (depth == MAX_DEPTH)
            return fail(r, "is nested too deeply");
        if (!name_it(r, &e, s))
            return false;

        struct level *l = &stack[depth];
        l->name = n;
        l->name_end = ne;
        const struct attr *id_attr = find(&e, "id"), *class_attr = find(&e, "class");
        l->id = id_attr ? id_attr->value : NULL, l->id_end = id_attr ? id_attr->value_end : NULL;
        l->cls = class_attr ? class_attr->value : NULL, l->cls_end = class_attr ? class_attr->value_end : NULL;
        l->st = up ? up->st : base;
        l->where = up ? up->where : IN_DRAW;
        l->source = up ? up->source : -1;
        l->text = up ? up->text : false;
        l->text_root = false;
        l->st.filter = -1;                     /* a filter isn't passed down: it's for the whole group */
        l->piece = -1;
        l->layer_filter = -1;
        if (l->where == IN_SKIP)
            goto next;
        if (word_is(n, ne, "style")) {
            /* A style sheet: read before anything else (style_sheets); its
             * text is skipped here. */
            if (!e.empty) {
                const char *q = r->s;
                while (q < r->end && !starts(q, r->end, "</style"))
                    q++;
                r->s = q;                      /* on to its </style> */
            }
            l->where = IN_SKIP;
            goto next;
        }

        if (l->where == IN_FILTER) {           /* inside a filter, only its steps */
            if (word_is(n, ne, "title") || word_is(n, ne, "desc")) {
                l->where = IN_SKIP;
                goto next;
            }
            if (!filter_prim(r, &e, l->source))
                return false;
            l->where = word_is(n, ne, "feMerge") ? IN_MERGE : IN_SKIP;
            goto next;
        }
        if (l->where == IN_MERGE) {
            if (!word_is(n, ne, "feMergeNode"))
                return fail(r, "has something inside an feMerge GS/OS doesn't know");
            if (!merge_node(r, &e, l->source))
                return false;
            l->where = IN_SKIP;
            goto next;
        }
        if (word_is(n, ne, "filter")) {
            if (r->use_depth) {                /* read again by a <use>: already known */
                l->where = IN_SKIP;
                goto next;
            }
            if (!filter_start(r, &e))
                return false;
            l->where = IN_FILTER;
            l->source = r->pic->nfilters - 1;
            goto next;
        }
        bool gradient = word_is(n, ne, "linearGradient") || word_is(n, ne, "radialGradient");
        if (l->where == IN_GRADIENT) {         /* inside a gradient, only its stops */
            if (!word_is(n, ne, "stop"))
                return fail(r, "has something inside a gradient GS/OS doesn't know");
            if (!gradient_stop(r, &e, &r->gradients[l->source]))
                return false;
            l->where = IN_SKIP;
            goto next;
        }
        if (gradient) {
            if (!gradient_start(r, &e, word_is(n, ne, "radialGradient")))
                return false;
            l->where = IN_GRADIENT;
            l->source = r->ngradients - 1;
            goto next;
        }
        /* A symbol is drawn only where a <use> shows it. */
        bool shown_symbol = word_is(n, ne, "symbol") && r->use_depth && s == r->use_at;
        bool use = word_is(n, ne, "use");
        bool container = word_is(n, ne, "svg") || word_is(n, ne, "g") || word_is(n, ne, "defs") ||
                         word_is(n, ne, "clipPath") || shown_symbol;
        bool drawable = word_is(n, ne, "rect") || word_is(n, ne, "circle") || word_is(n, ne, "ellipse") ||
                        word_is(n, ne, "line") || word_is(n, ne, "polyline") || word_is(n, ne, "polygon") ||
                        word_is(n, ne, "path");
        bool text = word_is(n, ne, "text"), tspan = word_is(n, ne, "tspan");
        if (word_is(n, ne, "a"))
            container = true;                  /* a link: a group here */
        if (l->text && !tspan && !word_is(n, ne, "a") && !word_is(n, ne, "title") && !word_is(n, ne, "desc") &&
            !word_is(n, ne, "animate") && !word_is(n, ne, "set"))
            return fail(r, text ? "has text inside text" : "has something inside text GS/OS can't draw (a textPath?)");
        if (tspan && !l->text)
            return fail(r, "has a tspan outside text");
        /* Never drawn, so safely skipped: an editor's own data (its own
         * namespace, as Inkscape's sodipodi:namedview) and animation (a
         * still picture shows things as they stand). */
        bool foreign = false;
        for (const char *q = n; q < ne; q++)
            foreign = foreign || *q == ':';
        bool animation = word_is(n, ne, "animate") || word_is(n, ne, "animateMotion") ||
                         word_is(n, ne, "animateTransform") || word_is(n, ne, "set");
        if (word_is(n, ne, "title") || word_is(n, ne, "desc") || word_is(n, ne, "metadata") || foreign || animation ||
            (word_is(n, ne, "symbol") && !shown_symbol)) {
            l->where = IN_SKIP;
        } else if (word_is(n, ne, "script")) {
            return fail(r, "has scripts, which GS/OS doesn't read");
        } else if (word_is(n, ne, "image")) {
            return fail(r, "has an image inside it, which GS/OS can't draw yet");
        } else if (!container && !drawable && !use && !text && !tspan) {
            return fail(r, "uses SVG parts GS/OS can't draw yet (patterns, filters, masks or the like)");
        }

        if (word_is(n, ne, "clipPath")) {
            if (l->where == IN_CLIP)
                return fail(r, "has a clip inside a clip, which GS/OS can't draw yet");
            const struct attr *id = find(&e, "id"), *units = find(&e, "clipPathUnits");
            if (units && !word_is(units->value, units->value_end, "userSpaceOnUse"))
                return fail(r, "has a clip measured by its shape's box, which GS/OS can't draw yet");
            if (!id || id->value_end - id->value >= (long)sizeof(r->sources[0].id) || id->value == id->value_end)
                return fail(r, "has a clipPath with no proper name");
            if (r->nsources == MAX_CLIPS)
                return fail(r, "has too many clips");
            struct clip_source *src = &r->sources[r->nsources];
            memcpy(src->id, id->value, (usize)(id->value_end - id->value));
            src->id[id->value_end - id->value] = '\0';
            src->steps_from = src->steps_to = r->src.nsteps;
            src->nums_from = r->src.nnums;
            src->rule = -1;
            l->source = r->nsources++;
            l->where = IN_CLIP;
            l->st.m = IDENTITY;                /* its outlines are moved where it's used */
            l->st.clip = -1;
        } else if (word_is(n, ne, "defs")) {
            if (l->where == IN_DRAW)
                l->where = IN_DEFS;
        }
        if (shown_symbol && !symbol_box(r, &e, &l->st.m))
            return false;
        if (l->where != IN_SKIP) {
            if (!styled(r, &e, &l->st, l->where == IN_CLIP))
                return false;
            float box[6];
            if (word_is(n, ne, "svg") && up && !nested_box(r, &e, &l->st.m, box))
                return false;
            if (word_is(n, ne, "svg") && up && find(&e, "data-piece") && !theme_piece(r, &e, l, box))
                return false;
            if (l->st.filter >= 0 && l->where == IN_DRAW && !tspan) {
                l->layer_filter = l->st.filter;  /* its shapes, and its children's, through the filter */
                l->layer_from = r->pic->nshapes;
                l->layer_m = l->st.m;
            }
            bool marker;
            if (drawable && !marker_circle(r, &e, l, &marker))
                return false;
            if (drawable && l->where == IN_DRAW && !marker && !shape(r, &e, &l->st, &r->pic->g, false))
                return false;
            if (drawable && l->where == IN_CLIP && !shape(r, &e, &l->st, &r->src, true))
                return false;
        }
        if ((text || tspan) && l->where != IN_SKIP) {
            /* Where its words go: x and y start a new line (anchored on
             * its own); dx and dy move the pen. */
            float x, y, dx, dy;
            bool has_x, has_y, has_dx, has_dy;
            if (!text_place(r, &e, "x", &x, &has_x) || !text_place(r, &e, "y", &y, &has_y) ||
                !text_place(r, &e, "dx", &dx, &has_dx) || !text_place(r, &e, "dy", &dy, &has_dy))
                return false;
            if (text && find(&e, "data-piece") && !text_sample(r, &e, l))
                return false;
            if (text) {
                l->text = l->text_root = true;
                r->tx = r->ty = 0;
                r->npieces = 0;
                r->line.nsteps = r->line.nnums = 0;
                r->text_started = r->space_pending = false;
                r->line_where = l->where;
            }
            if ((has_x || has_y || text) && !end_line(r))
                return false;
            if (has_x) r->tx = x;
            if (has_y) r->ty = y;
            if (has_dx) r->tx += dx;
            if (has_dy) r->ty += dy;
            if (has_x || has_y || text) {
                r->line_x = r->tx;
                r->line_anchor = l->st.anchor;
            }
        }
        if (use && l->where != IN_SKIP) {
            /* <use href="#id" x y width height>: the element named, read
             * again from where it starts, moved by x and y. */
            const struct attr *href = find(&e, "href");
            if (!href)
                href = find(&e, "xlink:href");
            if (!href || href->value_end - href->value < 2 || href->value[0] != '#')
                return fail(r, "has a <use> that doesn't name a shape with #");
            const char *at = named(r, href->value + 1, href->value_end);
            if (!at)
                return fail(r, "uses a shape before it's defined, or one that isn't there");
            for (int i = 0; i < r->use_depth; i++)
                if (r->using[i] == at)
                    return fail(r, "uses a shape inside itself");
            if (r->use_depth == MAX_USE_DEPTH)
                return fail(r, "has shapes used inside each other too deeply");
            float x, y, w, h;
            if (!get_number(r, &e, "x", &x, 0) || !get_number(r, &e, "y", &y, 0) ||
                !get_number(r, &e, "width", &w, -1) || !get_number(r, &e, "height", &h, -1))
                return false;
            matrix move = { 1, 0, 0, 1, x, y };
            l->st.m = times(l->st.m, move);
            if (l->where != IN_DEFS) {
                const char *was = r->s, *was_at = r->use_at;
                float was_w = r->use_w, was_h = r->use_h;
                r->using[r->use_depth++] = at;
                r->use_at = at;
                r->use_w = w, r->use_h = h;
                r->s = at;
                depth++;                       /* the use is the level above what it shows */
                bool ok = read_from(r, depth);
                depth--;
                r->use_depth--;
                r->s = was;
                r->use_at = was_at;
                r->use_w = was_w, r->use_h = was_h;
                if (!ok)
                    return false;
            }
            l->where = IN_SKIP;                /* anything inside the <use> itself */
        }
        if (word_is(n, ne, "clipPath") && e.empty)
            r->sources[l->source].steps_to = r->src.nsteps;
    next:
        if (e.empty && !add_layer(r, l))
            return false;
        if (!e.empty)
            depth++;
        else if (depth == floor)
            return true;                       /* <svg/>, or an empty element a <use> shows */
    }
    return fail(r, "is cut short");
}

/* Every <style> sheet in the file, read first: a sheet styles the whole
 * picture, wherever in the file it is. */
static bool style_sheets(struct reader *r)
{
    const char *start = r->s;
    for (const char *q = r->s; q < r->end; q++) {
        if (starts(q, r->end, "<!--")) {
            while (q < r->end && !starts(q, r->end, "-->"))
                q++;
            continue;
        }
        if (!starts(q, r->end, "<style") || q + 6 >= r->end ||
            !(is_space(q[6]) || q[6] == '>' || q[6] == '/'))
            continue;
        struct element e;
        bool closing;
        r->s = q + 1;
        if (!tag(r, &e, &closing))
            return false;
        const struct attr *type = find(&e, "type");
        if (type && !word_is(type->value, type->value_end, "text/css"))
            return fail(r, "has a style sheet that isn't CSS");
        if (e.empty)
            continue;
        const char *body = r->s, *close = body;
        while (close < r->end && !starts(close, r->end, "</style"))
            close++;
        if (close == r->end)
            return fail(r, "is cut short");
        if (!style_sheet(r, body, close))
            return false;
        q = close;
    }
    r->s = start;
    return true;
}

static bool read_svg(struct reader *r)
{
    depth = 0;
    return style_sheets(r) && read_from(r, 0);
}

ink_picture *ink_picture_from_memory(const void *data, u64 length, const char **why)
{
    return ink_picture_from_memory_with(data, length, NULL, why);
}

ink_picture *ink_picture_from_memory_with(const void *data, u64 length, const ink_picture_settings *settings,
                                          const char **why)
{
    *why = NULL;
    if (length > MAX_BYTES) {
        *why = "is too big (over 1 MB)";
        return NULL;
    }
    ink_picture *pic = calloc(1, sizeof(*pic));
    if (!pic) {
        *why = ink_out_of_memory;
        return NULL;
    }
    struct reader *r = calloc(1, sizeof(*r));
    if (!r) {
        free(pic);
        *why = ink_out_of_memory;
        return NULL;
    }
    r->s = data;
    r->end = r->s + length;
    r->pic = pic;
    r->settings = settings;
    bool ok = read_svg(r);
    if (ok && !r->seen_svg)
        ok = fail(r, "isn't an SVG file");
    for (int i = 0; ok && i < r->nsources; i++)
        if (r->sources[i].steps_to < r->sources[i].steps_from)
            ok = fail(r, "is cut short");
    *why = r->why;
    free(r->src.steps);
    free(r->src.nums);
    free(r->ids);
    free(r->rules);
    free(r->line.steps);
    free(r->line.nums);
    free(r);
    if (!ok) {
        ink_dispose_picture(pic);
        return NULL;
    }
    return pic;
}

ink_picture *ink_open_picture(const char *path, char *why, int why_size)
{
    return ink_open_picture_with(path, NULL, why, why_size);
}

ink_picture *ink_open_picture_with(const char *path, const ink_picture_settings *settings, char *why, int why_size)
{
    u8 *buf;
    u64 length;
    ink_picture *pic = NULL;
    const char *reason = ink_read_file(path, MAX_BYTES, &buf, &length);
    if (reason && strcmp(reason, "is too big") == 0)
        reason = "is too big (over 1 MB)";
    if (!reason)
        pic = ink_picture_from_memory_with(buf, length, settings, &reason);
    free(buf);
    if (why && why_size > 0)
        strlcpy(why, reason ? reason : "", (usize)why_size);
    return pic;
}

void ink_dispose_picture(ink_picture *pic)
{
    if (!pic)
        return;
    free(pic->g.steps);
    free(pic->g.nums);
    free(pic->shapes);
    free(pic->paints);
    free(pic->dashes);
    free(pic->filters);
    free(pic->layers);
    free(pic->pieces);
    free(pic->samples);
    free(pic);
}

void ink_picture_size(const ink_picture *pic, float *width, float *height)
{
    *width = pic->vw;
    *height = pic->vh;
}

/* ---- Drawing ---- */

/* Where the picture goes, along one side (across or down). The picture
 * starts at `start` in its own units and is `units` long; it's placed at
 * `to` in points. Its first `lo` and last `hi` units are `edge` points
 * each, the part between `mid` points each. Drawn fitted, `lo` and `hi`
 * are 0, so every unit is the same size. Each part is one scale and one
 * move (`base`), worked out once, so a fitted picture's sums are what
 * they always were. */
struct side { float start, lo, hi, units, edge, mid, lo_base, mid_base, hi_base; };

static struct side make_side(float to, float start, float units, float lo, float hi, float edge, float mid)
{
    struct side d = { start, lo, hi, units, edge, mid, 0, 0, 0 };
    float end = to + (lo + hi) * edge + (units - lo - hi) * mid;
    d.lo_base = to - start * edge;
    d.mid_base = to + lo * edge - (start + lo) * mid;
    d.hi_base = end - (start + units) * edge;
    return d;
}

/* Which part v (in the picture's units) is in: its scale and move. Points
 * beyond the picture go on as the nearest part does. */
static void place_line(const struct side *d, float v, float *scale, float *move)
{
    if (d->lo > 0 && v < d->start + d->lo)
        *scale = d->edge, *move = d->lo_base;
    else if (d->hi > 0 && v > d->start + d->units - d->hi)
        *scale = d->edge, *move = d->hi_base;
    else
        *scale = d->mid, *move = d->mid_base;
}

static float place(const struct side *d, float v)
{
    float scale, move;
    place_line(d, v, &scale, &move);
    return v * scale + move;
}

struct placing { struct side x, y; float lines; };

/* Steps from..to of the picture, placed in points, into path p. */
static void build(ink_path *p, const struct geometry *g, u32 from, u32 to, u32 nums, const struct placing *at)
{
#define PX(v) place(&at->x, v)
#define PY(v) place(&at->y, v)
    ink_clear_path(p);
    for (u32 k = from; k < to; k++) {
        const float *v = g->nums + nums;
        switch (g->steps[k]) {
        case STEP_MOVE:
            ink_move_to(p, PX(v[0]), PY(v[1]));
            nums += 2;
            break;
        case STEP_LINE:
            ink_line_to(p, PX(v[0]), PY(v[1]));
            nums += 2;
            break;
        case STEP_CUBIC:
            ink_cubic_to(p, PX(v[0]), PY(v[1]), PX(v[2]), PY(v[3]), PX(v[4]), PY(v[5]));
            nums += 6;
            break;
        case STEP_CLOSE:
            ink_close(p);
            break;
        }
    }
#undef PX
#undef PY
}

/* The middle of a shape's outline, in the picture's units. */
static void middle_of(const struct geometry *g, u32 from, u32 to, u32 nums, float *mx, float *my)
{
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
    for (u32 k = from; k < to; k++) {
        int n = g->steps[k] == STEP_CUBIC ? 6 : g->steps[k] == STEP_CLOSE ? 0 : 2;
        for (int i = 0; i < n; i += 2) {
            float x = g->nums[nums + i], y = g->nums[nums + i + 1];
            x0 = x < x0 ? x : x0, x1 = x > x1 ? x : x1;
            y0 = y < y0 ? y : y0, y1 = y > y1 ? y : y1;
        }
        nums += (u32)n;
    }
    *mx = x0 <= x1 ? (x0 + x1) / 2 : 0;
    *my = y0 <= y1 ? (y0 + y1) / 2 : 0;
}

/* Cutting a line into dashes, as it's placed: each outline flattened
 * into short straight pieces (curves too), walked along, and only the
 * dashes kept, as open lines for ink_stroke to give width and ends. The
 * pattern starts again at each outline, as SVG says. */
struct dasher {
    ink_path *out;
    const float *d;                            /* dash, gap, dash, gap ... in points */
    int   n, at;                               /* how many, and which we're in */
    float left;                                /* how much of it is left */
    bool  pen_down;                            /* in a dash, with a piece started */
    u32   cuts;
};

static void dash_start(struct dasher *k, float offset)
{
    float total = 0;
    for (int i = 0; i < k->n; i++)
        total += k->d[i];
    offset -= floorf(offset / total) * total;  /* 0 up to total (total > 0) */
    k->at = 0;
    for (int i = 0; i < 2 * k->n && offset >= k->d[k->at]; i++) {
        offset -= k->d[k->at];
        k->at = (k->at + 1) % k->n;
    }
    if (offset < 0)
        offset = 0;
    k->left = k->d[k->at] - offset;
    k->pen_down = false;
}

/* Walk the straight piece from (x0, y0) to (x1, y1). */
static void dash_line(struct dasher *k, float x0, float y0, float x1, float y1)
{
    float len = sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0)), done = 0;
    while (len - done > 0 && k->cuts <= MAX_DASH_CUTS) {
        float step = k->left < len - done ? k->left : len - done;
        bool dash = !(k->at & 1);
        if (dash) {
            if (!k->pen_down) {
                float t = done / len;
                ink_move_to(k->out, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t);
                k->pen_down = true;
                k->cuts++;
            }
            float t = (done + step) / len;
            ink_line_to(k->out, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t);
        }
        done += step;
        k->left -= step;
        if (k->left <= 0) {
            k->at = (k->at + 1) % k->n;
            k->left = k->d[k->at];
            k->pen_down = false;
        }
    }
}

/* The steps of a line, placed, cut into dashes into out. False if there
 * would be too many dashes (then the caller draws it solid). */
static bool dashed(ink_path *out, const struct geometry *g, u32 from, u32 to, u32 nums, const struct placing *at,
                   const float *d, int n, float offset, float dots)
{
    struct dasher k = { out, d, n, 0, 0, false, 0 };
    float sx = 0, sy = 0, x = 0, y = 0;        /* the outline's start, and where we are, in points */
    ink_clear_path(out);
    for (u32 i = from; i < to; i++) {
        const float *v = g->nums + nums;
        switch (g->steps[i]) {
        case STEP_MOVE:
            sx = x = place(&at->x, v[0]);
            sy = y = place(&at->y, v[1]);
            dash_start(&k, offset);
            nums += 2;
            break;
        case STEP_LINE: {
            float nx = place(&at->x, v[0]), ny = place(&at->y, v[1]);
            dash_line(&k, x, y, nx, ny);
            x = nx, y = ny;
            nums += 2;
            break;
        }
        case STEP_CUBIC: {
            float x1 = place(&at->x, v[0]), y1 = place(&at->y, v[1]);
            float x2 = place(&at->x, v[2]), y2 = place(&at->y, v[3]);
            float x3 = place(&at->x, v[4]), y3 = place(&at->y, v[5]);
            /* Pieces about a dot long: enough that the dashes follow the curve. */
            float hull = sqrtf((x1 - x) * (x1 - x) + (y1 - y) * (y1 - y)) +
                         sqrtf((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1)) +
                         sqrtf((x3 - x2) * (x3 - x2) + (y3 - y2) * (y3 - y2));
            int pieces = (int)(hull * dots) + 1;
            if (pieces > 256)
                pieces = 256;
            float px = x, py = y;
            for (int j = 1; j <= pieces; j++) {
                float t = (float)j / (float)pieces, u = 1 - t;
                float qx = u * u * u * x + 3 * u * u * t * x1 + 3 * u * t * t * x2 + t * t * t * x3;
                float qy = u * u * u * y + 3 * u * u * t * y1 + 3 * u * t * t * y2 + t * t * t * y3;
                dash_line(&k, px, py, qx, qy);
                px = qx, py = qy;
            }
            x = x3, y = y3;
            nums += 6;
            break;
        }
        case STEP_CLOSE:
            dash_line(&k, x, y, sx, sy);
            x = sx, y = sy;
            break;
        }
        if (k.cuts > MAX_DASH_CUTS)
            return false;
    }
    return true;
}

/* What drawing a shape needs, made once for the whole picture. */
struct tools {
    ink_path *p, *line, *clips[MAX_CLIP_DEPTH];
    int  built[MAX_CLIP_DEPTH];                /* which clip each holds, -1 none */
    ink_path *tile;                            /* a box everything is cut to (a piece's tile), or NULL */
};

static void draw_shape(ink_canvas *c, const ink_picture *pic, const struct placing *at, float opacity, u32 i,
                       struct tools *t)
{
    const struct shape *sh = &pic->shapes[i];
    ink_path *p = t->p, *line = t->line, **clips = t->clips;
    ink_colour colour = (sh->colour & 0x00ffffffu) | (u32)((sh->colour >> 24) * opacity + 0.5f) << 24;
    if (sh->stroke) {
        /* The line is placed (and cut into dashes), then given its
         * width: so it keeps its width where the picture stretches. */
        float d[MAX_DASHES];
        for (int k = 0; k < sh->ndash; k++)
            d[k] = pic->dashes[sh->dash_from + k] * at->lines;
        if (!sh->ndash || !dashed(line, &pic->g, sh->steps_from, sh->steps_to, sh->nums_from, at, d,
                                  sh->ndash, sh->dash_offset * at->lines, ink_dots(c)))
            build(line, &pic->g, sh->steps_from, sh->steps_to, sh->nums_from, at);
        ink_clear_path(p);
        ink_stroke(p, line, sh->width * at->lines, sh->cap, sh->join, sh->miter);
    } else {
        build(p, &pic->g, sh->steps_from, sh->steps_to, sh->nums_from, at);
        ink_path_even_odd(p, sh->even_odd);
    }
    /* Its clips, innermost first, each built once while it's in use. */
    int n = 0;
    for (int cl = sh->clip; cl >= 0 && n < MAX_CLIP_DEPTH; cl = pic->clips[cl].outer, n++) {
        if (t->built[n] != cl) {
            const struct clip *k = &pic->clips[cl];
            build(clips[n], &pic->g, k->steps_from, k->steps_to, k->nums_from, at);
            ink_path_even_odd(clips[n], k->even_odd);
            t->built[n] = cl;
        }
    }
    /* And a piece's tile, if it's being cut to one (with as many clips
     * as Ink takes already, the tile is left out). */
    const ink_path *within[MAX_CLIP_DEPTH];
    for (int k = 0; k < n; k++)
        within[k] = clips[k];
    if (t->tile && n < MAX_CLIP_DEPTH)
        within[n++] = t->tile;
    if (sh->paint >= 0) {
        /* The gradient, moved from the picture's units into points, as
         * the part of the picture the shape's middle is in is placed. */
        float mx, my, sx, ex, sy, ey;
        middle_of(&pic->g, sh->steps_from, sh->steps_to, sh->nums_from, &mx, &my);
        place_line(&at->x, mx, &sx, &ex);
        place_line(&at->y, my, &sy, &ey);
        ink_gradient gr = pic->paints[sh->paint];
        gr.a *= sx, gr.b *= sy, gr.c *= sx, gr.d *= sy;
        gr.e = gr.e * sx + ex;
        gr.f = gr.f * sy + ey;
        ink_fill_gradient(c, p, within, n, &gr, (float)(colour >> 24) / 255);
    } else {
        ink_fill_within_all(c, p, within, n, colour);
    }
}

/* ---- Running a filter ----
 * Blocks of premultiplied dots, w by h, as Ink draws onto clear dots.
 * Each step makes a new block from earlier ones. */

static void unpack(u32 v, float out[4])        /* a, r, g, b: 0 to 1, premultiplied */
{
    out[0] = (float)(v >> 24) / 255, out[1] = (float)(v >> 16 & 0xff) / 255;
    out[2] = (float)(v >> 8 & 0xff) / 255, out[3] = (float)(v & 0xff) / 255;
}

static u32 pack(const float in[4])
{
    u32 a = channel(in[0]), v = a << 24;
    for (int k = 1; k < 4; k++) {
        u32 c = channel(in[k]);
        v |= (c > a ? a : c) << (24 - 8 * k);  /* premultiplied: no channel above how solid */
    }
    return v;
}

static u32 premultiplied(ink_colour c)
{
    float a = (float)(c >> 24) / 255;
    float f[4] = { a, (float)(c >> 16 & 0xff) / 255 * a, (float)(c >> 8 & 0xff) / 255 * a, (float)(c & 0xff) / 255 * a };
    return pack(f);
}

/* Two dots by an operator: `a` (in) with `b` (in2). */
static u32 combine(u32 a, u32 b, int op, const float *k)
{
    float x[4], y[4], o[4];
    unpack(a, x), unpack(b, y);
    float xa = x[0], ya = y[0];
    for (int i = 0; i < 4; i++) {
        float u = x[i], v = y[i];
        switch (op) {
        case OP_OVER: case OP_NORMAL: o[i] = u + v * (1 - xa); break;
        case OP_IN:   o[i] = u * ya; break;
        case OP_OUT:  o[i] = u * (1 - ya); break;
        case OP_ATOP: o[i] = u * ya + v * (1 - xa); break;
        case OP_XOR:  o[i] = u * (1 - ya) + v * (1 - xa); break;
        case OP_ARITHMETIC: o[i] = k[0] * u * v + k[1] * u + k[2] * v + k[3]; break;
        case OP_MULTIPLY: o[i] = i ? (1 - xa) * v + (1 - ya) * u + u * v : xa + ya - xa * ya; break;
        case OP_SCREEN:   o[i] = u + v - u * v; break;
        case OP_DARKEN:   o[i] = i ? least((1 - xa) * v + u, (1 - ya) * u + v) : xa + ya - xa * ya; break;
        case OP_LIGHTEN:  o[i] = i ? most((1 - xa) * v + u, (1 - ya) * u + v) : xa + ya - xa * ya; break;
        }
    }
    return pack(o);
}

/* A step's input block: made on demand (SourceAlpha), or found. */
static const u32 *input(signed char from, int here, const u32 *source, u32 **alpha, u32 *const *res, u64 n)
{
    if (from == FROM_PREVIOUS)
        from = here ? (signed char)(here - 1) : FROM_SOURCE;
    if (from == FROM_SOURCE)
        return source;
    if (from == FROM_ALPHA) {
        if (!*alpha && (*alpha = malloc(n * 4)))
            for (u64 i = 0; i < n; i++)
                (*alpha)[i] = source[i] & 0xff000000u;
        return *alpha;
    }
    return res[(int)from];
}

/* Move a block by whole dots (dx, dy); what's uncovered is clear. */
static void moved(const u32 *in, u32 *out, int w, int h, int dx, int dy)
{
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int sx = x - dx, sy = y - dy;
            out[(u64)y * w + x] = sx >= 0 && sx < w && sy >= 0 && sy < h ? in[(u64)sy * w + sx] : 0;
        }
}

/* Run filter f on the source block; `k` dots a unit of the filter's
 * lengths. Returns the block to draw (its own, to free), or NULL if
 * memory ran out. */
static u32 *run_filter(const struct filter *f, const u32 *source, int w, int h, float k)
{
    u64 n = (u64)w * h;
    u32 *res[MAX_PRIMS] = { 0 }, *alpha = NULL;
    bool ok = true;
    for (int i = 0; ok && i < f->nprims; i++) {
        const struct prim *p = &f->prims[i];
        u32 *out = calloc(n, 4);
        const u32 *in = input(p->in, i, source, &alpha, res, n);
        if (!out || !in) {
            free(out);
            ok = false;
            break;
        }
        res[i] = out;
        switch (p->type) {
        case FE_BLUR:
            memcpy(out, in, n * 4);
            ok = ink_blur(out, w, h, w, p->v[0] * k, p->v[1] * k);
            break;
        case FE_OFFSET:
            moved(in, out, w, h, nearest(p->v[0] * k), nearest(p->v[1] * k));
            break;
        case FE_FLOOD: {
            u32 c = premultiplied(p->colour);
            for (u64 j = 0; j < n; j++)
                out[j] = c;
            break;
        }
        case FE_COMPOSITE: case FE_BLEND: {
            const u32 *in2 = input(p->in2, i, source, &alpha, res, n);
            if (!in2) {
                ok = false;
                break;
            }
            for (u64 j = 0; j < n; j++)
                out[j] = combine(in[j], in2[j], p->op, p->v);
            break;
        }
        case FE_MERGE:
            for (int m = 0; ok && m < p->nmerge; m++) {
                const u32 *layer = input(p->merge[m], i, source, &alpha, res, n);
                if (!layer) {
                    ok = false;
                    break;
                }
                for (u64 j = 0; j < n; j++)
                    out[j] = combine(layer[j], out[j], OP_OVER, NULL);
            }
            break;
        case FE_MATRIX:
            for (u64 j = 0; j < n; j++) {
                float c[4], s[4], o[4];
                unpack(in[j], c);
                float a = c[0];
                s[0] = c[1] / (a > 0 ? a : 1), s[1] = c[2] / (a > 0 ? a : 1), s[2] = c[3] / (a > 0 ? a : 1), s[3] = a;
                const float *m = p->v;
                float rr = m[0] * s[0] + m[1] * s[1] + m[2] * s[2] + m[3] * s[3] + m[4];
                float gg = m[5] * s[0] + m[6] * s[1] + m[7] * s[2] + m[8] * s[3] + m[9];
                float bb = m[10] * s[0] + m[11] * s[1] + m[12] * s[2] + m[13] * s[3] + m[14];
                float aa = clamp01(m[15] * s[0] + m[16] * s[1] + m[17] * s[2] + m[18] * s[3] + m[19]);
                o[0] = aa, o[1] = clamp01(rr) * aa, o[2] = clamp01(gg) * aa, o[3] = clamp01(bb) * aa;
                out[j] = pack(o);
            }
            break;
        case FE_SHADOW: {
            /* The source's shape, blurred, moved and coloured, under it. */
            u32 *shade = malloc(n * 4);
            if (!shade) {
                ok = false;
                break;
            }
            for (u64 j = 0; j < n; j++)
                shade[j] = in[j] & 0xff000000u;
            if (!ink_blur(shade, w, h, w, p->v[2] * k, p->v[3] * k)) {
                free(shade);
                ok = false;
                break;
            }
            moved(shade, out, w, h, nearest(p->v[0] * k), nearest(p->v[1] * k));
            u32 c = premultiplied(p->colour);
            for (u64 j = 0; j < n; j++) {
                float t = (float)(out[j] >> 24) / 255, cc[4];
                unpack(c, cc);
                for (int q = 0; q < 4; q++)
                    cc[q] *= t;
                out[j] = combine(in[j], pack(cc), OP_OVER, NULL);
            }
            free(shade);
            break;
        }
        }
    }
    free(alpha);
    u32 *result = NULL;
    if (ok && f->nprims) {
        result = res[f->nprims - 1];
        res[f->nprims - 1] = NULL;
    } else if (ok && (result = malloc(n * 4))) {
        memcpy(result, source, n * 4);         /* no steps: as it is */
    }
    for (int i = 0; i < MAX_PRIMS; i++)
        free(res[i]);
    return result;
}

static void draw_range(ink_canvas *c, const ink_picture *pic, const struct placing *at, float opacity, u32 from,
                       u32 to, u32 below, struct tools *t, int nest);

/* How far a filter can reach out from what it's given, in its units. */
static float filter_reach(const struct filter *f)
{
    float reach = 0;
    for (int i = 0; i < f->nprims; i++) {
        const struct prim *p = &f->prims[i];
        float r = p->type == FE_BLUR ? 3 * most(p->v[0], p->v[1]) :
                  p->type == FE_OFFSET ? fabsf(p->v[0]) + fabsf(p->v[1]) :
                  p->type == FE_SHADOW ? 3 * most(p->v[2], p->v[3]) + fabsf(p->v[0]) + fabsf(p->v[1]) : 0;
        reach += r;
    }
    return reach;
}

/* Layer li: its shapes drawn onto a clear block the size of the filter's
 * region, run through the filter, then laid on the canvas. */
static void draw_layer(ink_canvas *c, const ink_picture *pic, const struct placing *at, float opacity, u32 li,
                       struct tools *t, int nest)
{
    const struct layer *L = &pic->layers[li];
    const struct filter *f = &pic->filters[L->filter];
    float dots = ink_dots(c);
    /* The box round its shapes, in dots (lines by half their width). */
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
    for (u32 i = L->from; i < L->to; i++) {
        const struct shape *sh = &pic->shapes[i];
        float edge = sh->stroke ? sh->width * at->lines * (sh->join == INK_JOIN_MITER ? sh->miter : 1) / 2 * dots : 0;
        u32 nums = sh->nums_from;
        for (u32 k = sh->steps_from; k < sh->steps_to; k++) {
            int cnt = pic->g.steps[k] == STEP_CUBIC ? 6 : pic->g.steps[k] == STEP_CLOSE ? 0 : 2;
            for (int j = 0; j < cnt; j += 2) {
                float x = place(&at->x, pic->g.nums[nums + j]) * dots, y = place(&at->y, pic->g.nums[nums + j + 1]) * dots;
                x0 = least(x0, x - edge), x1 = most(x1, x + edge);
                y0 = least(y0, y - edge), y1 = most(y1, y + edge);
            }
            nums += (u32)cnt;
        }
    }
    if (!(x1 >= x0))
        return;
    /* The filter's region: its own box in the shape's units, or a part of
     * the box round what's filtered. */
    float rx0, ry0, rx1, ry1;
    if (f->user_region) {
        rx0 = ry0 = 1e30f, rx1 = ry1 = -1e30f;
        for (int corner = 0; corner < 4; corner++) {
            float ux = f->rx + (corner & 1 ? f->rw : 0), uy = f->ry + (corner & 2 ? f->rh : 0);
            float px = L->m.a * ux + L->m.c * uy + L->m.e, py = L->m.b * ux + L->m.d * uy + L->m.f;
            float x = place(&at->x, px) * dots, y = place(&at->y, py) * dots;
            rx0 = least(rx0, x), rx1 = most(rx1, x), ry0 = least(ry0, y), ry1 = most(ry1, y);
        }
    } else {
        float bw = x1 - x0, bh = y1 - y0;
        rx0 = x0 + f->rx * bw, ry0 = y0 + f->ry * bh;
        rx1 = rx0 + f->rw * bw, ry1 = ry0 + f->rh * bh;
    }
    /* No more of it than can reach the canvas. */
    float k = sqrtf(fabsf(L->m.a * L->m.d - L->m.b * L->m.c)) * at->lines * dots;
    float reach = filter_reach(f) * k + 2;
    rx0 = most(rx0, -reach), ry0 = most(ry0, -reach);
    rx1 = least(rx1, (float)c->width + reach), ry1 = least(ry1, (float)c->height + reach);
    int X0 = (int)floorf(rx0), Y0 = (int)floorf(ry0), X1 = (int)ceilf(rx1), Y1 = (int)ceilf(ry1);
    if (X1 <= X0 || Y1 <= Y0)
        return;
    int w = X1 - X0, h = Y1 - Y0;
    u64 n = (u64)w * h;
    u32 *source = n * (u64)(f->nprims + 3) <= MAX_FILTER_DOTS ? calloc(n, 4) : NULL;
    if (!source) {
        draw_range(c, pic, at, opacity, L->from, L->to, li, t, nest);   /* too big: drawn as it is */
        return;
    }
    ink_canvas off;
    ink_canvas_init(&off, source, w, h, w, c->scale);
    off.zoom = c->zoom;
    struct placing moved_at = *at;
    float mx = (float)X0 / dots, my = (float)Y0 / dots;
    moved_at.x.lo_base -= mx, moved_at.x.mid_base -= mx, moved_at.x.hi_base -= mx;
    moved_at.y.lo_base -= my, moved_at.y.mid_base -= my, moved_at.y.hi_base -= my;
    for (int i = 0; i < MAX_CLIP_DEPTH; i++)
        t->built[i] = -1;                      /* clips built for the canvas are in the wrong place here */
    draw_range(&off, pic, &moved_at, opacity, L->from, L->to, li, t, nest);
    for (int i = 0; i < MAX_CLIP_DEPTH; i++)
        t->built[i] = -1;
    if (off.out_of_memory)
        c->out_of_memory = true;
    u32 *out = run_filter(f, source, w, h, k);
    if (!out)
        c->out_of_memory = true;
    ink_draw_dots(c, X0, Y0, out ? out : source, w, h, w);
    free(out);
    free(source);
}

/* Shapes from..to; a filtered group among them (one of the first `below`
 * layers) drawn through its filter. */
static void draw_range(ink_canvas *c, const ink_picture *pic, const struct placing *at, float opacity, u32 from,
                       u32 to, u32 below, struct tools *t, int nest)
{
    for (u32 i = from; i < to;) {
        int best = -1;
        for (u32 k = 0; k < below; k++)
            if (pic->layers[k].from == i && pic->layers[k].to <= to)
                best = (int)k;                 /* the last to end that starts here: the outermost */
        if (best >= 0 && nest < MAX_CLIP_DEPTH * 2) {
            draw_layer(c, pic, at, opacity, (u32)best, t, nest + 1);
            i = pic->layers[best].to;
        } else {
            draw_shape(c, pic, at, opacity, i++, t);
        }
    }
}

/* Shapes from..to, cut to the box tile (x, y, w, h, in points) if given.
 * A filtered group is laid on uncut. */
static void draw_some(ink_canvas *c, const ink_picture *pic, const struct placing *at, float opacity, u32 from,
                      u32 to, const float *tile)
{
    struct tools t;
    t.tile = NULL;
    t.p = ink_new_path(), t.line = ink_new_path();
    bool ok = t.p && t.line;
    for (int i = 0; i < MAX_CLIP_DEPTH; i++) {
        t.clips[i] = ink_new_path();
        t.built[i] = -1;
        ok = ok && t.clips[i];
    }
    if (ok && tile) {
        ok = (t.tile = ink_new_path()) != NULL;
        if (ok)
            ink_add_rect(t.tile, tile[0], tile[1], tile[2], tile[3]);
    }
    if (!ok)
        c->out_of_memory = true;               /* nothing of it can be drawn */
    if (opacity > 1)
        opacity = 1;
    if (ok && opacity > 0)
        draw_range(c, pic, at, opacity, from, to, pic->nlayers, &t, 0);
    ink_dispose_path(t.tile);
    ink_dispose_path(t.p);
    ink_dispose_path(t.line);
    for (int i = 0; i < MAX_CLIP_DEPTH; i++)
        ink_dispose_path(t.clips[i]);
}

static void draw(ink_canvas *c, const ink_picture *pic, const struct placing *at, float opacity)
{
    draw_some(c, pic, at, opacity, 0, pic->nshapes, NULL);
}

void ink_draw_picture(ink_canvas *c, const ink_picture *pic, float x, float y, float width, float height,
                      float opacity)
{
    if (!pic || !(width > 0) || !(height > 0))
        return;
    /* Fit the picture's box into ours, centred, keeping its shape (SVG's
     * usual "meet"). */
    float s = width / pic->vw < height / pic->vh ? width / pic->vw : height / pic->vh;
    struct placing at = {
        make_side(x + (width - pic->vw * s) / 2, pic->vx, pic->vw, 0, 0, s, s),
        make_side(y + (height - pic->vh * s) / 2, pic->vy, pic->vh, 0, 0, s, s),
        s,
    };
    draw(c, pic, &at, opacity);
}

void ink_draw_picture_stretched(ink_canvas *c, const ink_picture *pic, float x, float y, float width,
                                float height, float left, float top, float right, float bottom, float opacity)
{
    if (!pic || !(width > 0) || !(height > 0))
        return;
    /* Edges outside the picture, or overlapping, are cut back to fit. */
    left = left > 0 ? left : 0, right = right > 0 ? right : 0;
    top = top > 0 ? top : 0, bottom = bottom > 0 ? bottom : 0;
    if (left + right > pic->vw)
        left = pic->vw * left / (left + right), right = pic->vw - left;
    if (top + bottom > pic->vh)
        top = pic->vh * top / (top + bottom), bottom = pic->vh - top;
    /* A unit is a point, unless the box is too small for the edges: then
     * the edges (and the lines) shrink to fit. */
    float k = 1;
    if (left + right > 0 && width / (left + right) < k)
        k = width / (left + right);
    if (top + bottom > 0 && height / (top + bottom) < k)
        k = height / (top + bottom);
    float mw = pic->vw - left - right, mh = pic->vh - top - bottom;
    struct placing at = {
        make_side(x, pic->vx, pic->vw, left, right, k, mw > 0 ? (width - (left + right) * k) / mw : 0),
        make_side(y, pic->vy, pic->vh, top, bottom, k, mh > 0 ? (height - (top + bottom) * k) / mh : 0),
        k,
    };
    draw(c, pic, &at, opacity);
}

/* ---- A theme's pieces ---- */

int ink_find_piece(const ink_picture *pic, const char *name, const char *state, int scale)
{
    if (!pic || !name)
        return -1;
    int found = -1;
    for (u32 i = 0; i < pic->npieces; i++) {
        const struct piece_box *p = &pic->pieces[i];
        if (strcmp(p->name, name) != 0 || strcmp(p->state, state ? state : "") != 0)
            continue;
        if (p->one_x && scale == 1)
            return (int)i;                     /* hand-tuned for 1x: the best there is */
        if (!p->one_x && found < 0)
            found = (int)i;
    }
    return found;
}

void ink_piece_size(const ink_picture *pic, int piece, float *width, float *height)
{
    *width = *height = 0;
    if (pic && piece >= 0 && (u32)piece < pic->npieces)
        *width = pic->pieces[piece].w, *height = pic->pieces[piece].h;
}

float ink_piece_whole_tiles(const ink_picture *pic, int piece, float width)
{
    if (!pic || piece < 0 || (u32)piece >= pic->npieces)
        return width;
    const struct piece_box *p = &pic->pieces[piece];
    float ends = p->edge[0] + p->edge[2], tile = p->w - ends;
    if (!(p->repeat & REPEAT_ACROSS) || !(tile > 0) || width <= ends)
        return width;
    return ends + floorf((width - ends) / tile + 0.001f) * tile;
}

/* One way across a piece: where each part of it goes. A part is placed
 * by `side` and cut to from..to (points). Without repeating, one part,
 * stretched; repeating, its edges and as many tiles as fit between. */
#define MAX_TILES 1024
struct stretch_part { struct side side; float from, to; };

static int stretch_parts(struct stretch_part *out, float to, float width, float start, float units, float lo, float hi, float k,
                 bool repeat)
{
    const float far = 1e6f;
    float mid = units - lo - hi;
    if (!repeat || !(mid * k > 0.01f)) {
        out[0].side = make_side(to, start, units, lo, hi, k, mid > 0 ? (width - (lo + hi) * k) / mid : 0);
        out[0].from = -far, out[0].to = far;
        return 1;
    }
    int n = 0;
    float a = to + lo * k, b = to + width - hi * k;   /* the middle, in points */
    out[n].side = make_side(to, start, units, 0, 0, k, k);
    out[n].from = -far, out[n].to = a;
    n++;
    for (float at = a; at < b - 0.001f && n < MAX_TILES - 1; at += mid * k) {
        out[n].side = make_side(at - lo * k, start, units, 0, 0, k, k);
        out[n].from = at, out[n].to = at + mid * k < b ? at + mid * k : b;
        n++;
    }
    out[n].side = make_side(to + width - units * k, start, units, 0, 0, k, k);
    out[n].from = b, out[n].to = far;
    return n + 1;
}

void ink_draw_piece(ink_canvas *c, const ink_picture *pic, int piece, float x, float y, float width, float height,
                    float opacity)
{
    if (!pic || piece < 0 || (u32)piece >= pic->npieces || !(width > 0) || !(height > 0))
        return;
    const struct piece_box *p = &pic->pieces[piece];
    if (!p->stretches) {
        /* It never stretches: fitted into the box, keeping its shape. */
        float s = width / p->w < height / p->h ? width / p->w : height / p->h;
        struct placing at = {
            make_side(x + (width - p->w * s) / 2, p->x, p->w, 0, 0, s, s),
            make_side(y + (height - p->h * s) / 2, p->y, p->h, 0, 0, s, s),
            s,
        };
        draw_some(c, pic, &at, opacity, p->from, p->to, NULL);
        return;
    }
    /* As ink_draw_picture_stretched: edges cut back to fit the piece, and
     * shrunk (with its lines) if the box is too small for them. */
    float left = p->edge[0], top = p->edge[1], right = p->edge[2], bottom = p->edge[3];
    if (left + right > p->w)
        left = p->w * left / (left + right), right = p->w - left;
    if (top + bottom > p->h)
        top = p->h * top / (top + bottom), bottom = p->h - top;
    float k = 1;
    if (left + right > 0 && width / (left + right) < k)
        k = width / (left + right);
    if (top + bottom > 0 && height / (top + bottom) < k)
        k = height / (top + bottom);
    static struct stretch_part across[MAX_TILES], down[MAX_TILES];
    int na = stretch_parts(across, x, width, p->x, p->w, left, right, k, p->repeat & REPEAT_ACROSS);
    int nd = stretch_parts(down, y, height, p->y, p->h, top, bottom, k, p->repeat & REPEAT_DOWN);
    bool cut = na > 1 || nd > 1;
    for (int j = 0; j < nd; j++)
        for (int i = 0; i < na; i++) {
            struct placing at = { across[i].side, down[j].side, k };
            float tile[4] = { across[i].from, down[j].from, across[i].to - across[i].from, down[j].to - down[j].from };
            if (tile[2] > 0 && tile[3] > 0)
                draw_some(c, pic, &at, opacity, p->from, p->to, cut ? tile : NULL);
        }
}

/* ---- Kept pieces ----
 * A piece drawn once into dots and kept, then cut into nine and
 * stretched each time it's drawn: for a window's frame and shadow, too
 * slow to blur again on every frame of a resize. Its straight edges are
 * the same all along, so the kept dots stretch as the shapes would. */
struct ink_kept_piece {
    const ink_picture *pic;
    int   piece;
    int   scale;                               /* the canvas it was drawn for */
    float zoom;
    u32  *dots;                                /* premultiplied, w by h */
    int   w, h;
    float margin[4];                           /* what spills past its box, in points: left, top, right, bottom */
};

/* The box round a piece's shapes and what its filters reach, in the
 * picture's units, measured from its own box: how far it spills. */
static void piece_spill(const ink_picture *pic, const struct piece_box *p, float spill[4])
{
    float x0 = p->x, y0 = p->y, x1 = p->x + p->w, y1 = p->y + p->h;
    for (u32 i = p->from; i < p->to; i++) {
        const struct shape *sh = &pic->shapes[i];
        float edge = sh->stroke ? sh->width * (sh->join == INK_JOIN_MITER ? sh->miter : 1) / 2 : 0;
        u32 nums = sh->nums_from;
        for (u32 k = sh->steps_from; k < sh->steps_to; k++) {
            int cnt = pic->g.steps[k] == STEP_CUBIC ? 6 : pic->g.steps[k] == STEP_CLOSE ? 0 : 2;
            for (int j = 0; j < cnt; j += 2) {
                float x = pic->g.nums[nums + j], y = pic->g.nums[nums + j + 1];
                x0 = least(x0, x - edge), x1 = most(x1, x + edge);
                y0 = least(y0, y - edge), y1 = most(y1, y + edge);
            }
            nums += (u32)cnt;
        }
    }
    float reach = 0;
    for (u32 i = 0; i < pic->nlayers; i++) {
        const struct layer *L = &pic->layers[i];
        if (L->from >= p->from && L->to <= p->to && L->to > L->from)
            reach += filter_reach(&pic->filters[L->filter]) * sqrtf(fabsf(L->m.a * L->m.d - L->m.b * L->m.c));
    }
    spill[0] = p->x - x0 + reach, spill[1] = p->y - y0 + reach;
    spill[2] = x1 - (p->x + p->w) + reach, spill[3] = y1 - (p->y + p->h) + reach;
}

ink_kept_piece *ink_keep_piece(const ink_picture *pic, int piece, int scale, float zoom)
{
    if (!pic || piece < 0 || (u32)piece >= pic->npieces)
        return NULL;
    ink_kept_piece *k = calloc(1, sizeof *k);
    if (!k)
        return NULL;
    k->pic = pic, k->piece = piece, k->scale = scale < 1 ? 1 : scale, k->zoom = zoom > 0 ? zoom : 1;
    const struct piece_box *p = &pic->pieces[piece];
    if (p->repeat)
        return k;                              /* tiles: drawn from its shapes each time */
    ink_canvas probe;
    ink_canvas_init(&probe, NULL, 0, 0, 0, k->scale);
    probe.zoom = k->zoom;
    float d = ink_dots(&probe), spill[4];
    piece_spill(pic, p, spill);
    for (int i = 0; i < 4; i++)
        k->margin[i] = ceilf(most(spill[i], 0) * d + 1) / d;   /* whole dots, and one to spare */
    k->w = (int)ceilf((p->w + k->margin[0] + k->margin[2]) * d);
    k->h = (int)ceilf((p->h + k->margin[1] + k->margin[3]) * d);
    if ((u64)k->w * (u64)k->h > MAX_FILTER_DOTS || !(k->dots = calloc((usize)k->w * (usize)k->h, 4)))
        return k;                              /* too big to keep: drawn from its shapes */
    ink_canvas c;
    ink_canvas_init(&c, k->dots, k->w, k->h, k->w, k->scale);
    c.zoom = k->zoom;
    ink_draw_piece(&c, pic, piece, k->margin[0], k->margin[1], p->w, p->h, 1);
    if (c.out_of_memory) {
        free(k->dots);
        k->dots = NULL;
    }
    return k;
}

void ink_dispose_kept_piece(ink_kept_piece *k)
{
    if (!k)
        return;
    free(k->dots);
    free(k);
}

/* One way across: the kept dots' three parts (from, length, in dots) and
 * where each goes (from, length, in points). */
static void nine_way(int dots, float d, float margin_lo, float margin_hi, float lo, float hi, float units,
                     float to, float size, int from[3], int len[3], float at[3], float span[3])
{
    float k = 1;
    if (lo + hi > 0 && size / (lo + hi) < k)
        k = size / (lo + hi);
    int a = (int)floorf((margin_lo + lo) * d + 0.5f), b = dots - (int)floorf((margin_hi + hi) * d + 0.5f);
    if (b < a)
        b = a;
    from[0] = 0, len[0] = a;
    from[1] = a, len[1] = b - a;
    from[2] = b, len[2] = dots - b;
    at[0] = to - margin_lo * k, span[0] = (margin_lo + lo) * k;
    at[1] = to + lo * k, span[1] = size - (lo + hi) * k;
    at[2] = to + size - hi * k, span[2] = (hi + margin_hi) * k;
    (void)units;
}

void ink_draw_kept_piece(ink_canvas *c, const ink_kept_piece *k, float x, float y, float width, float height,
                         float opacity)
{
    if (!k || !(width > 0) || !(height > 0))
        return;
    const struct piece_box *p = &k->pic->pieces[k->piece];
    if (!k->dots || c->scale != k->scale || c->zoom != k->zoom || p->repeat) {
        ink_draw_piece(c, k->pic, k->piece, x, y, width, height, opacity);   /* not kept for this canvas */
        return;
    }
    float d = ink_dots(c);
    /* Kept dots only ever stretch along straight runs; anything bigger or
     * smaller (a piece that doesn't stretch, not at its own size, or a box
     * too small for the edges) is drawn from its shapes, to stay sharp. */
    float s = width / p->w < height / p->h ? width / p->w : height / p->h;
    if (!p->stretches) {
        if (fabsf(s - 1) > 0.001f) {
            ink_draw_piece(c, k->pic, k->piece, x, y, width, height, opacity);
            return;
        }
        float bx = x + (width - p->w) / 2, by = y + (height - p->h) / 2;
        ink_draw_dots_turned(c, k->dots, k->w, k->h, k->w, bx - k->margin[0], by - k->margin[1],
                             (float)k->w / d, (float)k->h / d, opacity, 0, false);
        return;
    }
    float left = p->edge[0], top = p->edge[1], right = p->edge[2], bottom = p->edge[3];
    if (left + right > p->w)
        left = p->w * left / (left + right), right = p->w - left;
    if (top + bottom > p->h)
        top = p->h * top / (top + bottom), bottom = p->h - top;
    if ((left + right > 0 && width < left + right) || (top + bottom > 0 && height < top + bottom)) {
        ink_draw_piece(c, k->pic, k->piece, x, y, width, height, opacity);
        return;
    }
    int fx[3], lx[3], fy[3], ly[3];
    float ax[3], sx[3], ay[3], sy[3];
    nine_way(k->w, d, k->margin[0], k->margin[2], left, right, p->w, x, width, fx, lx, ax, sx);
    nine_way(k->h, d, k->margin[1], k->margin[3], top, bottom, p->h, y, height, fy, ly, ay, sy);
    /* Sharp, not smoothed: smoothing fades each part's border to clear,
     * which shows as a seam where parts meet. Each part is the same all
     * along the way it stretches, so nothing is lost. */
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++)
            if (lx[i] > 0 && ly[j] > 0 && sx[i] > 0 && sy[j] > 0)
                ink_draw_dots_turned(c, k->dots + (usize)fy[j] * (usize)k->w + (usize)fx[i], lx[i], ly[j], k->w,
                                     ax[i], ay[j], sx[i], sy[j], opacity, 0, false);
}

/* ---- Pieces turned about a point ---- */

bool ink_piece_point(const ink_picture *pic, int piece, bool pivot, float *x, float *y)
{
    *x = *y = 0;
    if (!pic || piece < 0 || (u32)piece >= pic->npieces)
        return false;
    const struct piece_box *p = &pic->pieces[piece];
    if (pivot ? !p->has_pivot : !p->has_hot)
        return false;
    *x = pivot ? p->pivot[0] : p->hot[0];
    *y = pivot ? p->pivot[1] : p->hot[1];
    return true;
}

bool ink_piece_turn(const ink_picture *pic, int piece, float *from, float *to)
{
    *from = *to = 0;
    if (!pic || piece < 0 || (u32)piece >= pic->npieces || !pic->pieces[piece].has_turn)
        return false;
    *from = pic->pieces[piece].turn[0], *to = pic->pieces[piece].turn[1];
    return true;
}

void ink_draw_piece_turned(ink_canvas *c, const ink_picture *pic, int piece, float x, float y, float degrees,
                           float opacity)
{
    if (!pic || piece < 0 || (u32)piece >= pic->npieces)
        return;
    const struct piece_box *p = &pic->pieces[piece];
    /* About its pivot, or else its middle. */
    float px = p->has_pivot ? p->pivot[0] : p->w / 2, py = p->has_pivot ? p->pivot[1] : p->h / 2;
    if (fabsf(degrees) < 0.001f) {
        ink_draw_piece(c, pic, piece, x - px, y - py, p->w, p->h, opacity);   /* just moved */
        return;
    }
    /* Drawn at its own size into a square of dots centred on the pivot,
     * big enough for all of it turned any way, then laid on turned. */
    float spill[4];
    piece_spill(pic, p, spill);
    float x0 = -spill[0] - px, y0 = -spill[1] - py, x1 = p->w + spill[2] - px, y1 = p->h + spill[3] - py;
    float reach = 0;
    for (int i = 0; i < 4; i++) {
        float cx = i & 1 ? x1 : x0, cy = i & 2 ? y1 : y0;
        reach = most(reach, sqrtf(cx * cx + cy * cy));
    }
    float d = ink_dots(c);
    int n = (int)ceilf(reach * d) + 2;         /* half the square, in dots, with room for smoothing */
    int side = 2 * n;
    if ((u64)side * (u64)side > MAX_FILTER_DOTS)
        return;
    u32 *dots = calloc((usize)side * (usize)side, 4);
    if (!dots) {
        c->out_of_memory = true;
        return;
    }
    ink_canvas off;
    ink_canvas_init(&off, dots, side, side, side, c->scale);
    off.zoom = c->zoom;
    float half = (float)n / d;
    ink_draw_piece(&off, pic, piece, half - px, half - py, p->w, p->h, 1);
    if (off.out_of_memory)
        c->out_of_memory = true;
    ink_draw_dots_turned(c, dots, side, side, side, x - half, y - half, 2 * half, 2 * half, opacity,
                         degrees * 3.14159265f / 180, true);
    free(dots);
}
