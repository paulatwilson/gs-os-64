/* Ink: GS/OS 64's drawing library (see ink.h for what it offers).
 *
 * How a shape is filled
 * ---------------------
 * Every shape becomes a path: closed outlines made of straight lines
 * (curves and arcs are cut into short straight pieces, too short to see).
 *
 * Then, a band of rows at a time, each line of the outline adds to an
 * "accumulation" row of numbers: how much the edge covers each dot, plus
 * or minus depending on which way the line runs (down or up). Adding the
 * numbers along a row from left to right gives, for every dot, how much
 * of it is inside the shape: 0 outside, 1 inside, a fraction on an edge.
 * That fraction is how much of the colour is mixed into the dot.
 *
 * This is the "signed area" method used by font-rs (Raph Levien) and by
 * stb_truetype's own filler; the line code below follows font-rs's
 * accumulate step, written afresh for Ink. It gives exact coverage for
 * straight edges, and it's the same filler that will draw our letters
 * (piece 4), so shapes and text look alike.
 *
 * A cut-out is a second path filled the same way; where it covers a dot,
 * that much is taken away from the shape. Filling "within" a second path
 * keeps only that much instead (a bar's fill inside its rounded track). */

#include "gs.h"
#include "ink.h"
#include "math.h"

#define BAND        64          /* rows filled at a time */
#define FLATNESS    0.05f       /* curves are cut into lines this close to the curve, in points */

/* ---- The canvas ---- */

void ink_canvas_init(ink_canvas *c, u32 *pixels, int width, int height, int stride, int scale)
{
    c->pixels = pixels;
    c->width = width;
    c->height = height;
    c->stride = stride;
    c->scale = scale > 0 ? scale : 1;
    c->changed_x0 = c->changed_y0 = c->changed_x1 = c->changed_y1 = 0;
}

float ink_width(const ink_canvas *c)  { return (float)c->width / c->scale; }
float ink_height(const ink_canvas *c) { return (float)c->height / c->scale; }

static void mark_changed(ink_canvas *c, int x0, int y0, int x1, int y1)
{
    if (x1 <= x0 || y1 <= y0)
        return;
    if (c->changed_x1 <= c->changed_x0) {
        c->changed_x0 = x0; c->changed_y0 = y0; c->changed_x1 = x1; c->changed_y1 = y1;
        return;
    }
    if (x0 < c->changed_x0) c->changed_x0 = x0;
    if (y0 < c->changed_y0) c->changed_y0 = y0;
    if (x1 > c->changed_x1) c->changed_x1 = x1;
    if (y1 > c->changed_y1) c->changed_y1 = y1;
}

bool ink_take_changed(ink_canvas *c, int *x, int *y, int *width, int *height)
{
    if (c->changed_x1 <= c->changed_x0 || c->changed_y1 <= c->changed_y0)
        return false;
    *x = c->changed_x0;
    *y = c->changed_y0;
    *width = c->changed_x1 - c->changed_x0;
    *height = c->changed_y1 - c->changed_y0;
    c->changed_x0 = c->changed_y0 = c->changed_x1 = c->changed_y1 = 0;
    return true;
}

/* Mix `amount` (0 to 1) of `src` into `dst`. The colour's own AA makes
 * it more see-through still. */
static inline u32 mix(u32 dst, u32 src, float amount)
{
    u32 a = (u32)(amount * (float)(src >> 24) * (256.0f / 255.0f) + 0.5f);   /* 0 to 256 */
    if (a >= 256)
        return src;
    if (a == 0)
        return dst;
    u32 out = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        int d = (dst >> shift) & 0xff, s = (src >> shift) & 0xff;
        out |= (u32)(d + (((s - d) * (int)a) >> 8)) << shift;
    }
    u32 da = dst >> 24;
    out |= (da + (((255 - da) * a) >> 8)) << 24;      /* solid stays solid */
    return out;
}

void ink_fill(ink_canvas *c, ink_colour colour)
{
    for (int y = 0; y < c->height; y++) {
        u32 *row = c->pixels + (u64)y * c->stride;
        if ((colour >> 24) == 0xff) {
            for (int x = 0; x < c->width; x++)
                row[x] = colour;
        } else {
            for (int x = 0; x < c->width; x++)
                row[x] = mix(row[x], colour, 1.0f);
        }
    }
    mark_changed(c, 0, 0, c->width, c->height);
}

/* ---- Paths ---- */

struct ink_path {
    float *xy;                 /* points, x then y, in points */
    int    count, room;        /* how many points, and room for */
    int   *starts;             /* where each outline starts in xy */
    int    outlines, outline_room;
    float  min_x, min_y, max_x, max_y;
    bool   has_bounds;
};

ink_path *ink_new_path(void)
{
    ink_path *p = calloc(1, sizeof(*p));
    return p;
}

void ink_dispose_path(ink_path *p)
{
    if (!p)
        return;
    free(p->xy);
    free(p->starts);
    free(p);
}

void ink_clear_path(ink_path *p)
{
    p->count = 0;
    p->outlines = 0;
    p->has_bounds = false;
}

/* Points far off any screen (or not numbers at all, from a damaged
 * font) are brought within a million points, so every sum stays sound. */
static float sane(float v)
{
    if (!(v == v))
        return 0;
    if (v > 1e6f)
        return 1e6f;
    if (v < -1e6f)
        return -1e6f;
    return v;
}

static void add_point(ink_path *p, float x, float y)
{
    x = sane(x);
    y = sane(y);
    if (p->count == p->room) {
        int room = p->room ? p->room * 2 : 64;
        float *xy = realloc(p->xy, (u64)room * 2 * sizeof(float));
        if (!xy)
            return;                /* out of memory: the shape loses detail, nothing worse */
        p->xy = xy;
        p->room = room;
    }
    if (!p->has_bounds) {
        p->min_x = p->max_x = x;
        p->min_y = p->max_y = y;
        p->has_bounds = true;
    }
    if (x < p->min_x) p->min_x = x;
    if (x > p->max_x) p->max_x = x;
    if (y < p->min_y) p->min_y = y;
    if (y > p->max_y) p->max_y = y;
    p->xy[p->count * 2] = x;
    p->xy[p->count * 2 + 1] = y;
    p->count++;
}

void ink_move_to(ink_path *p, float x, float y)
{
    if (p->outlines == p->outline_room) {
        int room = p->outline_room ? p->outline_room * 2 : 8;
        int *s = realloc(p->starts, (u64)room * sizeof(int));
        if (!s)
            return;
        p->starts = s;
        p->outline_room = room;
    }
    /* An outline with no lines yet is replaced, not kept. */
    if (p->outlines && p->starts[p->outlines - 1] == p->count - 1)
        p->count--;
    else
        p->starts[p->outlines++] = p->count;
    add_point(p, x, y);
}

static bool last_point(const ink_path *p, float *x, float *y)
{
    if (!p->count)
        return false;
    *x = p->xy[p->count * 2 - 2];
    *y = p->xy[p->count * 2 - 1];
    return true;
}

void ink_line_to(ink_path *p, float x, float y)
{
    if (!p->outlines) {
        ink_move_to(p, x, y);
        return;
    }
    add_point(p, x, y);
}

void ink_quad_to(ink_path *p, float cx, float cy, float x, float y)
{
    float x0, y0;
    if (!last_point(p, &x0, &y0)) {
        ink_move_to(p, x, y);
        return;
    }
    /* How far the curve bends from a straight line decides how many
     * pieces it needs. */
    float dx = x0 - 2 * cx + x, dy = y0 - 2 * cy + y;
    float bend = sqrtf(dx * dx + dy * dy);
    int pieces = 1 + (int)sqrtf(bend / (8 * FLATNESS));
    if (pieces > 100)
        pieces = 100;
    for (int i = 1; i <= pieces; i++) {
        float t = (float)i / pieces, u = 1 - t;
        add_point(p, u * u * x0 + 2 * u * t * cx + t * t * x,
                     u * u * y0 + 2 * u * t * cy + t * t * y);
    }
}

void ink_arc(ink_path *p, float cx, float cy, float radius, float from, float to)
{
    float a0 = from * (float)(M_PI / 180), a1 = to * (float)(M_PI / 180);
    float sweep = fabsf(a1 - a0);
    /* Each piece's middle stays within FLATNESS of the circle. */
    float step = radius > FLATNESS ? 2 * sqrtf(2 * FLATNESS / radius) : sweep;
    int pieces = step > 0 ? (int)ceilf(sweep / step) : 1;
    if (pieces < 1)
        pieces = 1;
    if (pieces > 1000)
        pieces = 1000;
    for (int i = 0; i <= pieces; i++) {
        float a = a0 + (a1 - a0) * i / pieces;
        float x = cx + radius * cosf(a), y = cy + radius * sinf(a);
        if (i == 0)
            ink_line_to(p, x, y);  /* joins the outline so far (or starts one) */
        else
            add_point(p, x, y);
    }
}

void ink_close(ink_path *p)
{
    /* Outlines are always treated as closed when filled; nothing to add. */
    (void)p;
}

void ink_add_rect(ink_path *p, float x, float y, float w, float h)
{
    ink_move_to(p, x, y);
    ink_line_to(p, x + w, y);
    ink_line_to(p, x + w, y + h);
    ink_line_to(p, x, y + h);
}

void ink_add_round_rect(ink_path *p, float x, float y, float w, float h, float r)
{
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    if (r <= 0) {
        ink_add_rect(p, x, y, w, h);
        return;
    }
    ink_move_to(p, x + r, y);
    ink_arc(p, x + w - r, y + r, r, 270, 360);
    ink_arc(p, x + w - r, y + h - r, r, 0, 90);
    ink_arc(p, x + r, y + h - r, r, 90, 180);
    ink_arc(p, x + r, y + r, r, 180, 270);
}

void ink_add_circle(ink_path *p, float cx, float cy, float r)
{
    ink_move_to(p, cx + r, cy);
    ink_arc(p, cx, cy, r, 0, 360);
}

/* ---- Filling ---- */

/* Add one line's coverage to the accumulation rows `a` (w + 2 wide, h
 * high). The line is in dots, already inside 0 <= x <= w. */
static void accumulate(float *a, int w, int h, float x0, float y0, float x1, float y1)
{
    if (y0 == y1)
        return;
    float dir = 1;
    if (y0 > y1) {
        float t;
        t = x0; x0 = x1; x1 = t;
        t = y0; y0 = y1; y1 = t;
        dir = -1;
    }
    if (y1 <= 0 || y0 >= h)
        return;
    float dxdy = (x1 - x0) / (y1 - y0);
    float x = x0;
    if (y0 < 0) {
        x -= y0 * dxdy;
        y0 = 0;
        if (!(x >= 0))
            x = 0;
        if (x > w)
            x = (float)w;
    }
    int y_end = (int)ceilf(y1);
    if (y_end > h)
        y_end = h;
    int stride = w + 2;
    for (int y = (int)y0; y < y_end; y++) {
        float *row = a + (u64)y * stride;
        float top = (float)y > y0 ? (float)y : y0;
        float bottom = (float)(y + 1) < y1 ? (float)(y + 1) : y1;
        float dy = bottom - top;
        float xnext = x + dxdy * dy;
        /* The line lies within 0..w (add_line saw to that), but adding
         * up a steep slope row by row can drift a little past: keep it in. */
        if (!(xnext >= 0))
            xnext = 0;
        if (xnext > w)
            xnext = (float)w;
        float d = dy * dir;
        float xa = x < xnext ? x : xnext, xb = x < xnext ? xnext : x;
        float xa_floor = floorf(xa);
        int xai = (int)xa_floor;
        float xb_ceil = ceilf(xb);
        int xbi = (int)xb_ceil;
        if (xbi <= xai + 1) {
            /* Within one dot: share between it and the next. */
            float xmf = 0.5f * (x + xnext) - xa_floor;
            row[xai] += d - d * xmf;
            row[xai + 1] += d * xmf;
        } else {
            float s = 1 / (xb - xa);
            float xaf = xa - xa_floor;
            float a0 = 0.5f * s * (1 - xaf) * (1 - xaf);
            float xbf = xb - xb_ceil + 1;
            float am = 0.5f * s * xbf * xbf;
            row[xai] += d * a0;
            if (xbi == xai + 2) {
                row[xai + 1] += d * (1 - a0 - am);
            } else {
                float a1 = s * (1.5f - xaf);
                row[xai + 1] += d * (a1 - a0);
                for (int xi = xai + 2; xi < xbi - 1; xi++)
                    row[xi] += d * s;
                float a2 = a1 + (float)(xbi - xai - 3) * s;
                row[xbi - 1] += d * (1 - a2 - am);
            }
            row[xbi] += d * am;
        }
        x = xnext;
    }
}

/* Add a line, in dots relative to the box, keeping it inside 0 <= x <= w:
 * parts to the left run straight down x = 0 (they still count, as every
 * dot to their right is inside), parts to the right run down x = w. */
static void add_line(float *a, int w, int h, float x0, float y0, float x1, float y1)
{
    /* Where the line crosses x = 0 and x = w, as fractions along it. */
    float ts[4] = { 0 };
    int n = 1;
    for (int edge = 0; edge < 2; edge++) {
        float e = edge ? (float)w : 0;
        if ((x0 < e && x1 > e) || (x0 > e && x1 < e))
            ts[n++] = (e - x0) / (x1 - x0);
    }
    if (n == 3 && ts[2] < ts[1]) {
        float t = ts[1]; ts[1] = ts[2]; ts[2] = t;
    }
    ts[n] = 1;
    for (int i = 0; i < n; i++) {
        float ta = ts[i], tb = ts[i + 1];
        float ax = x0 + (x1 - x0) * ta, ay = y0 + (y1 - y0) * ta;
        float bx = x0 + (x1 - x0) * tb, by = y0 + (y1 - y0) * tb;
        float mid = 0.5f * (ax + bx);
        if (mid <= 0)
            ax = bx = 0;
        else if (mid >= w)
            ax = bx = (float)w;
        else {
            if (ax < 0) ax = 0;
            if (ax > w) ax = (float)w;
            if (bx < 0) bx = 0;
            if (bx > w) bx = (float)w;
        }
        accumulate(a, w, h, ax, ay, bx, by);
    }
}

/* Fill rows for one path into `a`, for the band of dots starting at
 * (left, top), w by h. */
static void rasterise(float *a, int w, int h, const ink_path *p, float scale, int left, int top)
{
    for (int o = 0; o < p->outlines; o++) {
        int first = p->starts[o];
        int last = o + 1 < p->outlines ? p->starts[o + 1] : p->count;
        if (last - first < 2)
            continue;
        for (int i = first; i < last; i++) {
            int j = i + 1 < last ? i + 1 : first;          /* the last point joins the first */
            add_line(a, w, h,
                     p->xy[i * 2] * scale - left, p->xy[i * 2 + 1] * scale - top,
                     p->xy[j * 2] * scale - left, p->xy[j * 2 + 1] * scale - top);
        }
    }
}

/* Fill `shape`, with `other` either cut out of it (within = false) or
 * keeping only the part inside it (within = true). */
static void fill(ink_canvas *c, const ink_path *shape, const ink_path *other, bool within, ink_colour colour)
{
    if (!shape || !shape->count || !(colour >> 24))
        return;
    float s = (float)c->scale;

    /* The box the shape covers, in dots, kept on the canvas. */
    int x0 = (int)floorf(shape->min_x * s), y0 = (int)floorf(shape->min_y * s);
    int x1 = (int)ceilf(shape->max_x * s), y1 = (int)ceilf(shape->max_y * s);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > c->width) x1 = c->width;
    if (y1 > c->height) y1 = c->height;
    if (x1 <= x0 || y1 <= y0)
        return;
    int w = x1 - x0;
    if (within && (!other || !other->count))
        return;                               /* inside nothing: nothing to draw */
    const ink_path *cut = other;
    bool cutting = cut && cut->count;

    u64 band_size = (u64)(w + 2) * BAND;
    float *a = malloc(band_size * sizeof(float) * (cutting ? 2 : 1));
    if (!a)
        return;
    float *b = cutting ? a + band_size : NULL;

    for (int top = y0; top < y1; top += BAND) {
        int h = y1 - top < BAND ? y1 - top : BAND;
        u64 used = (u64)(w + 2) * h;
        memset(a, 0, used * sizeof(float));
        rasterise(a, w, h, shape, s, x0, top);
        if (cutting) {
            memset(b, 0, used * sizeof(float));
            rasterise(b, w, h, cut, s, x0, top);
        }
        for (int y = 0; y < h; y++) {
            u32 *dots = c->pixels + (u64)(top + y) * c->stride + x0;
            float *ra = a + (u64)y * (w + 2), *rb = cutting ? b + (u64)y * (w + 2) : NULL;
            float sum = 0, sum_cut = 0;
            for (int x = 0; x < w; x++) {
                sum += ra[x];
                float cover = fabsf(sum);
                if (cover > 1)
                    cover = 1;
                if (cutting) {
                    sum_cut += rb[x];
                    float cc = fabsf(sum_cut);
                    if (cc > 1)
                        cc = 1;
                    cover *= within ? cc : 1 - cc;
                }
                if (cover > 0.002f)
                    dots[x] = mix(dots[x], colour, cover);
            }
        }
    }
    free(a);
    mark_changed(c, x0, y0, x1, y1);
}

void ink_fill_cut(ink_canvas *c, const ink_path *shape, const ink_path *cut, ink_colour colour)
{
    fill(c, shape, cut, false, colour);
}

void ink_fill_within(ink_canvas *c, const ink_path *shape, const ink_path *within, ink_colour colour)
{
    fill(c, shape, within, true, colour);
}

void ink_fill_path(ink_canvas *c, const ink_path *p, ink_colour colour)
{
    fill(c, p, NULL, false, colour);
}

/* ---- Simple shapes ---- */

static void fill_one(ink_canvas *c, void (*add)(ink_path *, float, float, float, float, float),
                     float a, float b, float d, float e, float f, ink_colour colour)
{
    ink_path *p = ink_new_path();
    if (!p)
        return;
    add(p, a, b, d, e, f);
    ink_fill_path(c, p, colour);
    ink_dispose_path(p);
}

static void add_rect5(ink_path *p, float x, float y, float w, float h, float unused)
{
    (void)unused;
    ink_add_rect(p, x, y, w, h);
}

static void add_circle5(ink_path *p, float cx, float cy, float r, float u1, float u2)
{
    (void)u1;
    (void)u2;
    ink_add_circle(p, cx, cy, r);
}

void ink_rect(ink_canvas *c, float x, float y, float w, float h, ink_colour colour)
{
    fill_one(c, add_rect5, x, y, w, h, 0, colour);
}

void ink_round_rect(ink_canvas *c, float x, float y, float w, float h, float radius, ink_colour colour)
{
    fill_one(c, ink_add_round_rect, x, y, w, h, radius, colour);
}

void ink_circle(ink_canvas *c, float cx, float cy, float radius, ink_colour colour)
{
    fill_one(c, add_circle5, cx, cy, radius, 0, 0, colour);
}
