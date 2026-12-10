/* Ink: pictures from SVG files (Paul's choice: a standard format, read
 * by our own small reader, like Ada.64's TrueType files).
 *
 * SVG is a big standard. This reader takes the part of it that flat,
 * GS/OS-style pictures use, and refuses anything else with a reason
 * rather than drawing it wrong:
 *
 *   - elements: svg, g, defs, clipPath, rect, circle, ellipse, line,
 *     polyline, polygon, path; title, desc and metadata are skipped
 *   - paths: every command (M L H V C S Q T A Z, and their small letters)
 *   - fill and stroke: none, #rgb, #rrggbb, rgb(), a few colour names;
 *     stroke-width, -linecap, -linejoin, -miterlimit; opacity,
 *     fill-opacity, stroke-opacity; style="..." holding the same
 *   - transform: matrix, translate, scale, rotate, skewX, skewY
 *   - clip-path="url(#id)", to a clipPath defined before it
 *   - gradients: linearGradient and radialGradient with their stops
 *     (offset, stop-color, stop-opacity), gradientUnits,
 *     gradientTransform, spreadMethod (pad, reflect, repeat), a focal
 *     point, and href to borrow another's stops and settings; used as
 *     fill="url(#id)" or stroke="url(#id)", defined before the shape
 *
 * Refused: patterns, filters, masks, markers, dashes,
 * text, images, the even-odd fill rule, <style> sheets, entities. Group
 * opacity is passed down to each shape in the group, so where shapes in a
 * see-through group overlap, the overlap shows a little darker than a
 * browser would draw it.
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
#define MAX_GRADIENTS 128
#define MAX_NUMBER    1e6f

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
};

#define MAX_CLIP_DEPTH 4                       /* clips inside clips */

struct clip {
    u32   steps_from, steps_to, nums_from;
    int   outer;                               /* the clip it's inside, or -1 */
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
};

/* ---- Reading ---- */

typedef struct { float a, b, c, d, e, f; } matrix;   /* x' = a x + c y + e, y' = b x + d y + f */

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
    int    fill_paint, stroke_paint;           /* -1, or the gradient source used */
    bool   fill_none, stroke_none;
    float  width, opacity, fill_opacity, stroke_opacity, miter;
    u8     cap, join;
    int    clip;
};

/* A clipPath's own outlines, as written (moved by its children's
 * transforms only); copied, moved by where it's used, into a clip. */
struct clip_source {
    char  id[32];
    u32   steps_from, steps_to, nums_from;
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

/* Returns false if it's not a colour GS/OS can draw (why says which). */
static bool colour(struct reader *r, const char *s, const char *end, ink_colour *out, bool *none)
{
    while (s < end && is_space(*s)) s++;
    while (end > s && is_space(end[-1])) end--;
    *none = false;
    if (word_is(s, end, "none") || word_is(s, end, "transparent")) {
        *none = true;
        return true;
    }
    if (end - s >= 4 && memcmp(s, "url(", 4) == 0)
        return fail(r, "uses a paint where only a colour will do");
    if (*s == '#' && (end - s == 4 || end - s == 7)) {
        int v[6];
        int n = (int)(end - s - 1);
        for (int i = 0; i < n; i++)
            if ((v[i] = hex(s[1 + i])) < 0)
                return fail(r, "has a colour that isn't one");
        u32 cr, cg, cb;
        if (n == 3) {
            cr = (u32)v[0] * 17; cg = (u32)v[1] * 17; cb = (u32)v[2] * 17;
        } else {
            cr = (u32)(v[0] * 16 + v[1]); cg = (u32)(v[2] * 16 + v[3]); cb = (u32)(v[4] * 16 + v[5]);
        }
        *out = INK_RGB(cr, cg, cb);
        return true;
    }
    if (end - s > 5 && memcmp(s, "rgb(", 4) == 0 && end[-1] == ')') {
        const char *q = s + 4;
        float c[3];
        for (int i = 0; i < 3; i++) {
            if (!number(&q, end - 1, &c[i]))
                return fail(r, "has a colour that isn't one");
            if (q < end - 1 && *q == '%') {
                c[i] *= 2.55f;
                q++;
            }
            if (c[i] < 0) c[i] = 0;
            if (c[i] > 255) c[i] = 255;
        }
        if (skip_space(q, end - 1) != end - 1)
            return fail(r, "has a colour that isn't one");
        *out = INK_RGB((u32)(c[0] + 0.5f), (u32)(c[1] + 0.5f), (u32)(c[2] + 0.5f));
        return true;
    }
    static const struct { const char *name; u32 rgb; } names[] = {
        { "black", 0x000000 }, { "white", 0xffffff }, { "red", 0xff0000 }, { "green", 0x008000 },
        { "blue", 0x0000ff }, { "yellow", 0xffff00 }, { "orange", 0xffa500 }, { "purple", 0x800080 },
        { "grey", 0x808080 }, { "gray", 0x808080 }, { "silver", 0xc0c0c0 }, { "navy", 0x000080 },
    };
    for (usize i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (word_is(s, end, names[i].name)) {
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
static bool paint(struct reader *r, const char *s, const char *end, ink_colour *c, bool *none, int *grad)
{
    *grad = -1;
    if (end - s < 4 || memcmp(s, "url(", 4) != 0)
        return colour(r, s, end, c, none);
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

/* One presentation property, from an attribute or from style="...". */
static bool property(struct reader *r, struct style *st, const char *n, const char *ne, const char *v, const char *ve)
{
    while (v < ve && is_space(*v)) v++;
    while (ve > v && is_space(ve[-1])) ve--;
    bool ok = true;
    if (word_is(n, ne, "fill"))
        return paint(r, v, ve, &st->fill, &st->fill_none, &st->fill_paint);
    if (word_is(n, ne, "stroke"))
        return paint(r, v, ve, &st->stroke, &st->stroke_none, &st->stroke_paint);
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
    if (word_is(n, ne, "fill-rule")) {
        if (word_is(v, ve, "nonzero"))
            return true;
        return fail(r, "uses the even-odd fill rule, which GS/OS can't draw yet");
    }
    if (word_is(n, ne, "stroke-dasharray")) {
        if (word_is(v, ve, "none"))
            return true;
        return fail(r, "uses dashed lines, which GS/OS can't draw yet");
    }
    if (word_is(n, ne, "filter") || word_is(n, ne, "mask") || word_is(n, ne, "marker-start") ||
        word_is(n, ne, "marker-mid") || word_is(n, ne, "marker-end") || word_is(n, ne, "marker")) {
        if (word_is(v, ve, "none"))
            return true;
        return fail(r, "uses filters, masks or markers, which GS/OS can't draw yet");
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
    return pic->nclips++;
}

/* Apply the element's own presentation attributes and style="". */
static bool styled(struct reader *r, const struct element *e, struct style *st, bool in_clip)
{
    for (int i = 0; i < e->nattrs; i++) {
        const struct attr *a = &e->attrs[i];
        if (!plain_value(r, a))
            return false;
        if (word_is(a->name, a->name_end, "transform")) {
            if (!transform(r, a->value, a->value_end, &st->m))
                return false;
        } else if (word_is(a->name, a->name_end, "style")) {
            /* "fill:#fff; stroke:none" */
            const char *s = a->value;
            while (s < a->value_end) {
                const char *semi = s;
                while (semi < a->value_end && *semi != ';')
                    semi++;
                const char *colon = s;
                while (colon < semi && *colon != ':')
                    colon++;
                if (colon < semi) {
                    const char *n = s, *ne = colon;
                    while (n < ne && is_space(*n)) n++;
                    while (ne > n && is_space(ne[-1])) ne--;
                    if (!property(r, st, n, ne, colon + 1, semi))
                        return false;
                }
                s = semi < a->value_end ? semi + 1 : semi;
            }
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
    bool none = false, ok = true;
    if (!get_amount(r, e, "offset", 1, &offset))
        return false;
    for (int i = 0; i < e->nattrs; i++) {
        const struct attr *a = &e->attrs[i];
        const char *n = a->name, *ne = a->name_end, *v = a->value, *ve = a->value_end;
        if (!plain_value(r, a))
            return false;
        /* style="stop-color:#fff; stop-opacity:0.5", or the attributes. */
        const char *pieces[2][4];
        int count = 0;
        if (word_is(n, ne, "style")) {
            const char *q = v;
            while (q < ve) {
                const char *semi = q;
                while (semi < ve && *semi != ';')
                    semi++;
                const char *colon = q;
                while (colon < semi && *colon != ':')
                    colon++;
                if (colon < semi && count < 2) {
                    const char *pn = q, *pne = colon;
                    while (pn < pne && is_space(*pn)) pn++;
                    while (pne > pn && is_space(pne[-1])) pne--;
                    if (word_is(pn, pne, "stop-color") || word_is(pn, pne, "stop-opacity")) {
                        pieces[count][0] = pn, pieces[count][1] = pne;
                        pieces[count][2] = colon + 1, pieces[count][3] = semi;
                        count++;
                    }
                }
                q = semi < ve ? semi + 1 : semi;
            }
        } else {
            pieces[0][0] = n, pieces[0][1] = ne, pieces[0][2] = v, pieces[0][3] = ve;
            count = 1;
        }
        for (int k = 0; k < count; k++) {
            const char *pn = pieces[k][0], *pne = pieces[k][1], *pv = pieces[k][2], *pve = pieces[k][3];
            while (pv < pve && is_space(*pv)) pv++;
            while (pve > pv && is_space(pve[-1])) pve--;
            if (word_is(pn, pne, "stop-color")) {
                if (!colour(r, pv, pve, &c, &none))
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
        return true;                           /* clip outlines are only kept */

    ink_picture *pic = r->pic;
    bool fills = !st->fill_none && !word_is(n, ne, "line") && !word_is(n, ne, "polyline");
    if (word_is(n, ne, "polyline"))
        fills = !st->fill_none;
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

enum { IN_DRAW, IN_DEFS, IN_CLIP, IN_SKIP, IN_GRADIENT };

struct level {
    const char *name, *name_end;
    struct style st;
    int  where;                                /* IN_... */
    int  source;                               /* IN_CLIP: the clip source being filled; IN_GRADIENT: the gradient */
};

static bool read_svg(struct reader *r)
{
    static struct level stack[MAX_DEPTH + 1];  /* one picture at a time (Ink isn't shared between threads) */
    int depth = 0;
    struct style base = { IDENTITY, INK_HEX(0x000000), INK_HEX(0x000000), -1, -1, false, true,
                          1, 1, 1, 1, 4, INK_CAP_BUTT, INK_JOIN_MITER, -1 };
    while (r->s < r->end) {
        const char *s = r->s;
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
            if (!depth || (usize)(e.name_end - e.name) != (usize)(stack[depth - 1].name_end - stack[depth - 1].name) ||
                memcmp(e.name, stack[depth - 1].name, (usize)(e.name_end - e.name)) != 0)
                return fail(r, "isn't a proper SVG file");
            depth--;
            if (stack[depth].where == IN_CLIP && (depth == 0 || stack[depth - 1].where != IN_CLIP))
                r->sources[stack[depth].source].steps_to = r->src.nsteps;
            if (!depth)
                return true;                   /* the end of <svg> */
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

        struct level *l = &stack[depth];
        l->name = n;
        l->name_end = ne;
        l->st = up ? up->st : base;
        l->where = up ? up->where : IN_DRAW;
        l->source = up ? up->source : -1;
        if (l->where == IN_SKIP) {
            if (!e.empty)
                depth++;
            continue;
        }

        bool gradient = word_is(n, ne, "linearGradient") || word_is(n, ne, "radialGradient");
        if (l->where == IN_GRADIENT) {         /* inside a gradient, only its stops */
            if (!word_is(n, ne, "stop"))
                return fail(r, "has something inside a gradient GS/OS doesn't know");
            if (!gradient_stop(r, &e, &r->gradients[l->source]))
                return false;
            l->where = IN_SKIP;
            if (!e.empty)
                depth++;
            continue;
        }
        if (gradient) {
            if (!gradient_start(r, &e, word_is(n, ne, "radialGradient")))
                return false;
            l->where = IN_GRADIENT;
            l->source = r->ngradients - 1;
            if (!e.empty)
                depth++;
            continue;
        }
        bool container = word_is(n, ne, "svg") || word_is(n, ne, "g") || word_is(n, ne, "defs") ||
                         word_is(n, ne, "clipPath");
        bool drawable = word_is(n, ne, "rect") || word_is(n, ne, "circle") || word_is(n, ne, "ellipse") ||
                        word_is(n, ne, "line") || word_is(n, ne, "polyline") || word_is(n, ne, "polygon") ||
                        word_is(n, ne, "path");
        if (word_is(n, ne, "title") || word_is(n, ne, "desc") || word_is(n, ne, "metadata")) {
            l->where = IN_SKIP;
        } else if (word_is(n, ne, "svg") && up) {
            return fail(r, "has a picture inside a picture, which GS/OS can't draw yet");
        } else if (word_is(n, ne, "style") || word_is(n, ne, "script")) {
            return fail(r, "has style sheets or scripts, which GS/OS doesn't read");
        } else if (word_is(n, ne, "text") || word_is(n, ne, "tspan")) {
            return fail(r, "has text, which GS/OS can't draw in pictures yet");
        } else if (word_is(n, ne, "image")) {
            return fail(r, "has an image inside it, which GS/OS can't draw yet");
        } else if (!container && !drawable) {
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
            l->source = r->nsources++;
            l->where = IN_CLIP;
            l->st.m = IDENTITY;                /* its outlines are moved where it's used */
            l->st.clip = -1;
        } else if (word_is(n, ne, "defs")) {
            if (l->where == IN_DRAW)
                l->where = IN_DEFS;
        }
        if (l->where != IN_SKIP) {
            if (!styled(r, &e, &l->st, l->where == IN_CLIP))
                return false;
            if (drawable && l->where == IN_DRAW && !shape(r, &e, &l->st, &r->pic->g, false))
                return false;
            if (drawable && l->where == IN_CLIP && !shape(r, &e, &l->st, &r->src, true))
                return false;
        }
        if (word_is(n, ne, "clipPath") && e.empty)
            r->sources[l->source].steps_to = r->src.nsteps;
        if (!e.empty)
            depth++;
        else if (!up)
            return true;                       /* <svg/>: an empty picture */
    }
    return fail(r, "is cut short");
}

ink_picture *ink_picture_from_memory(const void *data, u64 length, const char **why)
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
    bool ok = read_svg(r);
    if (ok && !r->seen_svg)
        ok = fail(r, "isn't an SVG file");
    for (int i = 0; ok && i < r->nsources; i++)
        if (r->sources[i].steps_to < r->sources[i].steps_from)
            ok = fail(r, "is cut short");
    *why = r->why;
    free(r->src.steps);
    free(r->src.nums);
    free(r);
    if (!ok) {
        ink_dispose_picture(pic);
        return NULL;
    }
    return pic;
}

ink_picture *ink_open_picture(const char *path, char *why, int why_size)
{
    u8 *buf;
    u64 length;
    ink_picture *pic = NULL;
    const char *reason = ink_read_file(path, MAX_BYTES, &buf, &length);
    if (reason && strcmp(reason, "is too big") == 0)
        reason = "is too big (over 1 MB)";
    if (!reason)
        pic = ink_picture_from_memory(buf, length, &reason);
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

static void draw(ink_canvas *c, const ink_picture *pic, const struct placing *at, float opacity)
{
    ink_path *p = ink_new_path(), *line = ink_new_path();
    ink_path *clips[MAX_CLIP_DEPTH] = { 0 };
    int built[MAX_CLIP_DEPTH];                 /* which clip each holds, -1 none */
    bool ok = p && line;
    for (int i = 0; i < MAX_CLIP_DEPTH; i++) {
        clips[i] = ink_new_path();
        built[i] = -1;
        ok = ok && clips[i];
    }
    if (opacity > 1)
        opacity = 1;
    for (u32 i = 0; ok && opacity > 0 && i < pic->nshapes; i++) {
        const struct shape *sh = &pic->shapes[i];
        ink_colour colour = (sh->colour & 0x00ffffffu) | (u32)((sh->colour >> 24) * opacity + 0.5f) << 24;
        if (sh->stroke) {
            /* The line is placed, then given its width: so it keeps its
             * width where the picture stretches. */
            build(line, &pic->g, sh->steps_from, sh->steps_to, sh->nums_from, at);
            ink_clear_path(p);
            ink_stroke(p, line, sh->width * at->lines, sh->cap, sh->join, sh->miter);
        } else {
            build(p, &pic->g, sh->steps_from, sh->steps_to, sh->nums_from, at);
        }
        /* Its clips, innermost first, each built once while it's in use. */
        int n = 0;
        for (int cl = sh->clip; cl >= 0 && n < MAX_CLIP_DEPTH; cl = pic->clips[cl].outer, n++) {
            if (built[n] != cl) {
                const struct clip *k = &pic->clips[cl];
                build(clips[n], &pic->g, k->steps_from, k->steps_to, k->nums_from, at);
                built[n] = cl;
            }
        }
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
            ink_fill_gradient(c, p, (const ink_path *const *)clips, n, &gr, (float)(colour >> 24) / 255);
        } else {
            ink_fill_within_all(c, p, (const ink_path *const *)clips, n, colour);
        }
    }
    ink_dispose_path(p);
    ink_dispose_path(line);
    for (int i = 0; i < MAX_CLIP_DEPTH; i++)
        ink_dispose_path(clips[i]);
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
