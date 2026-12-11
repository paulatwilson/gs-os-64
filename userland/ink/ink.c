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
    c->zoom = 1.0f;
    c->changed_x0 = c->changed_y0 = c->changed_x1 = c->changed_y1 = 0;
    c->engine = NULL;
    c->out_of_memory = false;
}

float ink_width(const ink_canvas *c)  { return (float)c->width / ink_dots(c); }
float ink_height(const ink_canvas *c) { return (float)c->height / ink_dots(c); }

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
    if (c->engine) {
        if (colour >> 24)
            c->engine->rect(c, 0, 0, (float)c->width, (float)c->height, colour);
        mark_changed(c, 0, 0, c->width, c->height);
        return;
    }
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
    u8    *closed;             /* each outline: closed with ink_close (for outlines drawn as lines) */
    int    outlines, outline_room;
    float  min_x, min_y, max_x, max_y;
    bool   has_bounds;
    bool   out_of_memory;      /* a point or outline couldn't be kept */
    bool   even_odd;           /* filled by the even-odd rule (ink_path_even_odd) */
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
    free(p->closed);
    free(p);
}

void ink_clear_path(ink_path *p)
{
    p->count = 0;
    p->outlines = 0;
    p->has_bounds = false;
    p->out_of_memory = false;
    p->even_odd = false;
}

void ink_path_even_odd(ink_path *p, bool on)
{
    p->even_odd = on;
}

/* How much of a dot a path covers, from its running sum of edges: the
 * non-zero rule (any winding is inside) or the even-odd rule (inside
 * where the winding is odd, so a shape inside another is a hole whichever
 * way it goes round). Edges a dot only partly crosses give fractions, so
 * both stay smooth. */
static inline float coverage(float sum, bool even_odd)
{
    float w = fabsf(sum);
    if (!even_odd)
        return w > 1 ? 1 : w;
    w -= 2 * floorf(w / 2);
    return w > 1 ? 2 - w : w;
}

bool ink_path_out_of_memory(const ink_path *p)
{
    return p->out_of_memory;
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
        if (!xy) {
            p->out_of_memory = true;   /* the shape loses detail, nothing worse */
            return;
        }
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
        if (!s) {
            p->out_of_memory = true;
            return;
        }
        p->starts = s;
        u8 *c = realloc(p->closed, (u64)room);
        if (!c) {
            p->out_of_memory = true;
            return;
        }
        p->closed = c;
        p->outline_room = room;
    }
    /* An outline with no lines yet is replaced, not kept. */
    if (p->outlines && p->starts[p->outlines - 1] == p->count - 1)
        p->count--;
    else
        p->starts[p->outlines++] = p->count;
    p->closed[p->outlines - 1] = 0;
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

void ink_cubic_to(ink_path *p, float c1x, float c1y, float c2x, float c2y, float x, float y)
{
    float x0, y0;
    if (!last_point(p, &x0, &y0)) {
        ink_move_to(p, x, y);
        return;
    }
    /* As for ink_quad_to: the bigger of the two bends sets the pieces. */
    float ax = x0 - 2 * c1x + c2x, ay = y0 - 2 * c1y + c2y;
    float bx = c1x - 2 * c2x + x, by = c1y - 2 * c2y + y;
    float ba = ax * ax + ay * ay, bb = bx * bx + by * by;
    float bend = sqrtf(ba > bb ? ba : bb);
    int pieces = 1 + (int)sqrtf(3 * bend / (4 * FLATNESS));
    if (pieces > 200)
        pieces = 200;
    for (int i = 1; i <= pieces; i++) {
        float t = (float)i / pieces, u = 1 - t;
        float a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
        add_point(p, a * x0 + b * c1x + c * c2x + d * x, a * y0 + b * c1y + c * c2y + d * y);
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
    /* Outlines are always treated as closed when filled; this only
     * matters when one is drawn as a line (ink_stroke). */
    if (p->outlines)
        p->closed[p->outlines - 1] = 1;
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

/* Four cubic curves, clockwise from the right, as svg.c's pen_ellipse. */
void ink_add_ellipse(ink_path *p, float cx, float cy, float rx, float ry)
{
    const float k = 0.5522847f;
    ink_move_to(p, cx + rx, cy);
    ink_cubic_to(p, cx + rx, cy + k * ry, cx + k * rx, cy + ry, cx, cy + ry);
    ink_cubic_to(p, cx - k * rx, cy + ry, cx - rx, cy + k * ry, cx - rx, cy);
    ink_cubic_to(p, cx - rx, cy - k * ry, cx - k * rx, cy - ry, cx, cy - ry);
    ink_cubic_to(p, cx + k * rx, cy - ry, cx + rx, cy - k * ry, cx + rx, cy);
    ink_close(p);
}

/* ---- Lines: an outline drawn with a pen of some width ----
 * Each piece (a band along every straight part, the joins and the
 * ends) is added as its own outline, all turning the same way, so where
 * they overlap they simply add up to "inside": filled, the pieces make
 * one shape. */

/* Turn the newest outline round if it runs the other way to the rest. */
static void same_way(ink_path *p)
{
    if (!p->outlines)
        return;
    int first = p->starts[p->outlines - 1], n = p->count - first;
    float *v = p->xy + first * 2, area = 0;
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        area += v[i * 2] * v[j * 2 + 1] - v[j * 2] * v[i * 2 + 1];
    }
    if (area >= 0)
        return;
    for (int i = 0, j = n - 1; i < j; i++, j--) {
        float tx = v[i * 2], ty = v[i * 2 + 1];
        v[i * 2] = v[j * 2];
        v[i * 2 + 1] = v[j * 2 + 1];
        v[j * 2] = tx;
        v[j * 2 + 1] = ty;
    }
}

static void piece(ink_path *out, const float *pts, int n)
{
    ink_move_to(out, pts[0], pts[1]);
    for (int i = 1; i < n; i++)
        ink_line_to(out, pts[i * 2], pts[i * 2 + 1]);
    same_way(out);
}

static void dot(ink_path *out, float x, float y, float r)
{
    ink_add_circle(out, x, y, r);
    same_way(out);
}

/* The join at point (x, y) between a line coming in along (dx1, dy1) and
 * one going out along (dx2, dy2), both of length 1; h is half the width. */
static void join(ink_path *out, float x, float y, float dx1, float dy1, float dx2, float dy2,
                 float h, int how, float miter_limit)
{
    float turn = dx1 * dy2 - dy1 * dx2;          /* which way it bends */
    if (fabsf(turn) < 1e-6f && dx1 * dx2 + dy1 * dy2 > 0)
        return;                                   /* straight on: the bands already meet */
    if (how == INK_JOIN_ROUND) {
        dot(out, x, y, h);
        return;
    }
    /* The outer side: the normals that point away from the bend. */
    float s = turn > 0 ? -1 : 1;
    float n1x = -dy1 * h * s, n1y = dx1 * h * s, n2x = -dy2 * h * s, n2y = dx2 * h * s;
    float cosine = dx1 * dx2 + dy1 * dy2;         /* the angle between the two lines */
    float half = sqrtf((1 + cosine) / 2);         /* cos of half the angle between the normals */
    if (how == INK_JOIN_MITER && half > 1e-4f && 1 / half <= miter_limit) {
        float bx = n1x + n2x, by = n1y + n2y, len = sqrtf(bx * bx + by * by);
        if (len > 1e-6f) {
            float reach = h / half;
            float pts[8] = { x, y, x + n1x, y + n1y, x + bx / len * reach, y + by / len * reach, x + n2x, y + n2y };
            piece(out, pts, 4);
            return;
        }
    }
    float pts[6] = { x, y, x + n1x, y + n1y, x + n2x, y + n2y };     /* bevel */
    piece(out, pts, 3);
}

void ink_stroke(ink_path *out, const ink_path *line, float width, int cap, int how, float miter_limit)
{
    float h = width / 2;
    if (!(h > 0) || !line)
        return;
    for (int o = 0; o < line->outlines; o++) {
        int first = line->starts[o];
        int last = o + 1 < line->outlines ? line->starts[o + 1] : line->count;
        bool closed = line->closed[o];
        /* The corners, leaving out points on top of the one before. */
        int n = 0;
        float *v = malloc((u64)(last - first) * 2 * sizeof(float));
        if (!v) {
            out->out_of_memory = true;
            return;
        }
        for (int i = first; i < last; i++) {
            float x = line->xy[i * 2], y = line->xy[i * 2 + 1];
            if (n && fabsf(x - v[n * 2 - 2]) < 1e-5f && fabsf(y - v[n * 2 - 1]) < 1e-5f)
                continue;
            v[n * 2] = x;
            v[n * 2 + 1] = y;
            n++;
        }
        if (closed && n > 2 && fabsf(v[0] - v[n * 2 - 2]) < 1e-5f && fabsf(v[1] - v[n * 2 - 1]) < 1e-5f)
            n--;                                  /* back at the start: that's the closing line */
        if (n == 1) {
            if (cap == INK_CAP_ROUND)
                dot(out, v[0], v[1], h);
            else if (cap == INK_CAP_SQUARE) {
                float pts[8] = { v[0] - h, v[1] - h, v[0] + h, v[1] - h, v[0] + h, v[1] + h, v[0] - h, v[1] + h };
                piece(out, pts, 4);
            }
            free(v);
            continue;
        }
        int lines = closed ? n : n - 1;
        for (int i = 0; i < lines; i++) {
            int j = (i + 1) % n;
            float ax = v[i * 2], ay = v[i * 2 + 1], bx = v[j * 2], by = v[j * 2 + 1];
            float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy);
            dx /= len;
            dy /= len;
            float nx = -dy * h, ny = dx * h;
            /* A square end stretches the band by half the width. */
            if (!closed && cap == INK_CAP_SQUARE) {
                if (i == 0)         { ax -= dx * h; ay -= dy * h; }
                if (i == lines - 1) { bx += dx * h; by += dy * h; }
            }
            float pts[8] = { ax + nx, ay + ny, bx + nx, by + ny, bx - nx, by - ny, ax - nx, ay - ny };
            piece(out, pts, 4);
            /* The join at this line's end, with the next one. */
            if (closed || i < lines - 1) {
                int k = (j + 1) % n;
                float ex = v[k * 2] - bx, ey = v[k * 2 + 1] - by, elen = sqrtf(ex * ex + ey * ey);
                if (!closed && i == lines - 1 && cap == INK_CAP_SQUARE)
                    ;                             /* the end has no join */
                else
                    join(out, v[j * 2], v[j * 2 + 1], dx, dy, ex / elen, ey / elen, h, how, miter_limit);
            }
        }
        if (!closed && cap == INK_CAP_ROUND) {
            dot(out, v[0], v[1], h);
            dot(out, v[(n - 1) * 2], v[(n - 1) * 2 + 1], h);
        }
        free(v);
    }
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

#define MAX_WITHIN 4

/* ---- Gradients ---- */

/* A gradient made ready to draw: 256 colours along it, and the way back
 * from a dot to the gradient's own space. */
#define SHADES 256
struct shading {
    ink_colour shade[SHADES];
    float a, b, c, d, e, f;                  /* a dot's middle to gradient space */
    float fx, fy, fa;                        /* radial: the focal point; fx² + fy² - 1 */
    bool  radial;
    int   spread;
};

static bool prepare(struct shading *sh, const ink_gradient *g, float opacity, float scale)
{
    if (!g || g->stops < 1 || g->stops > INK_MAX_STOPS)
        return false;
    if (opacity > 1)
        opacity = 1;
    /* Gradient space to dots, then turned round. */
    float a = g->a * scale, b = g->b * scale, c = g->c * scale, d = g->d * scale;
    float e = g->e * scale, f = g->f * scale;
    float det = a * d - b * c;
    if (!(fabsf(det) > 1e-12f))
        return false;
    sh->a = d / det;
    sh->b = -b / det;
    sh->c = -c / det;
    sh->d = a / det;
    sh->e = (c * f - d * e) / det;
    sh->f = (b * e - a * f) / det;
    sh->radial = g->radial;
    sh->spread = g->spread;
    sh->fx = g->fx;
    sh->fy = g->fy;
    float r2 = sh->fx * sh->fx + sh->fy * sh->fy;
    if (r2 > 0.99f * 0.99f) {                /* keep the focal point inside, as browsers do */
        float k = 0.99f / sqrtf(r2);
        sh->fx *= k;
        sh->fy *= k;
    }
    sh->fa = sh->fx * sh->fx + sh->fy * sh->fy - 1;
    /* The colours, mixed with their see-through amounts taken in (so a
     * fade to clear doesn't go grey on the way), then put back. */
    for (int i = 0; i < SHADES; i++) {
        float t = (float)i / (SHADES - 1);
        int k = 0;
        while (k + 1 < g->stops && g->offset[k + 1] <= t)
            k++;
        ink_colour c0 = g->colour[k], c1 = k + 1 < g->stops ? g->colour[k + 1] : c0;
        float o0 = g->offset[k], o1 = k + 1 < g->stops ? g->offset[k + 1] : o0;
        float u = t <= o0 ? 0 : o1 > o0 ? (t - o0) / (o1 - o0) : 1;
        if (u > 1) u = 1;
        float a0 = (float)(c0 >> 24) / 255, a1 = (float)(c1 >> 24) / 255;
        float al = a0 + (a1 - a0) * u, out[3];
        for (int ch = 0; ch < 3; ch++) {
            int shift = 16 - ch * 8;
            float v0 = (float)((c0 >> shift) & 0xff) * a0, v1 = (float)((c1 >> shift) & 0xff) * a1;
            float v = v0 + (v1 - v0) * u;
            out[ch] = al > 0 ? v / al : 0;
        }
        u32 alpha = (u32)(al * opacity * 255 + 0.5f);
        sh->shade[i] = alpha << 24 | (INK_RGB((u32)(out[0] + 0.5f), (u32)(out[1] + 0.5f), (u32)(out[2] + 0.5f)) & 0x00ffffffu);
    }
    return true;
}

/* The colour at dot (x, y). */
static ink_colour shade_at(const struct shading *sh, int x, int y)
{
    float px = (float)x + 0.5f, py = (float)y + 0.5f;
    float gx = sh->a * px + sh->c * py + sh->e, gy = sh->b * px + sh->d * py + sh->f;
    float t;
    if (!sh->radial) {
        t = gx;
    } else {
        /* The circles grow from the focal point (radius 0) out to the
         * unit circle: where along them is this dot? Solve
         * |D + t F| = t with D = dot - F, a quadratic in t. */
        float dx = gx - sh->fx, dy = gy - sh->fy;
        float b = dx * sh->fx + dy * sh->fy, cc = dx * dx + dy * dy;
        float disc = b * b - sh->fa * cc;
        t = sh->fa < -1e-6f ? (b + sqrtf(disc > 0 ? disc : 0)) / -sh->fa : sqrtf(cc);
    }
    if (sh->spread == INK_SPREAD_REPEAT)
        t -= floorf(t);
    else if (sh->spread == INK_SPREAD_REFLECT) {
        t = fabsf(t);
        t -= 2 * floorf(t / 2);
        if (t > 1)
            t = 2 - t;
    }
    int i = (int)(t * (SHADES - 1) + 0.5f);
    return sh->shade[i < 0 ? 0 : i >= SHADES ? SHADES - 1 : i];
}

/* ---- Filling through an engine (ink_engine, in ink.h) ----
 * The same cover as fill() works out, but kept as bytes (0 to 255) and
 * handed to the engine, which mixes it in. Before working it out, the
 * engine is asked whether it has the same shape already: the key is a
 * hash of every outline's points as the rasteriser will see them (in
 * dots from the box's corner), so the same shape in the same place
 * within a dot, anywhere on the canvas, has the same key. A gradient's
 * key has its place on the canvas and the gradient in it too. */

/* Set by ink_text around its fill: the words' key, the dot it's seen
 * from, and whether the canvas's edge cut the shape (fill sets that). */
static u64 engine_key;
static int engine_ax, engine_ay;
static bool engine_cut;

static inline u64 hash_word(u64 h, u64 v)
{
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    return h * 0xff51afd7ed558ccdull;
}

static u64 hash_path(u64 h, const ink_path *p, float scale, int left, int top)
{
    union { float f; u32 u; } x, y;
    h = hash_word(h, (u64)(u32)p->count << 32 | (u32)p->outlines | (u64)p->even_odd << 63);
    for (int o = 0; o < p->outlines; o++)
        h = hash_word(h, (u64)(u32)p->starts[o]);
    for (int i = 0; i < p->count; i++) {
        x.f = p->xy[i * 2] * scale - left;
        y.f = p->xy[i * 2 + 1] * scale - top;
        h = hash_word(h, (u64)x.u << 32 | y.u);
    }
    return h;
}

/* For ink_text (font.c): words drawn through an engine. */
u64 ink_engine_hash(u64 h, u64 v) { return hash_word(h, v); }
void ink_engine_words(u64 key, int ax, int ay)
{
    engine_key = key;
    engine_ax = ax;
    engine_ay = ay;
}

static void engine_fill(ink_canvas *c, const ink_path *shape, const ink_path *cut,
                        const ink_path *const *within, int n, ink_colour colour,
                        const struct shading *paint, int x0, int y0, int x1, int y1)
{
    float s = ink_dots(c);
    int w = x1 - x0, h = y1 - y0;
    bool cutting = cut && cut->count;
    int masks = n + (cutting ? 1 : 0);
    const ink_path *mask_path[MAX_WITHIN + 1];
    for (int i = 0; i < n; i++)
        mask_path[i] = within[i];
    if (cutting)
        mask_path[n] = cut;

    /* The key, and the dot it's seen from: the box's corner, or what
     * ink_text gave (engine_key). A shape cut by the canvas's edge isn't
     * kept by ink_text's key, which doesn't know where the edge is. */
    u64 key;
    int ax = x0, ay = y0;
    if (engine_key) {
        key = engine_key;
        ax = engine_ax;
        ay = engine_ay;
        if (engine_cut)
            key = 0;
    } else {
        key = hash_word(0, (u64)(u32)w << 32 | (u32)h);
        key = hash_path(key, shape, s, x0, y0);
        for (int m = 0; m < masks; m++)
            key = hash_path(hash_word(key, (u64)(m + 1) << 40 | (u32)(cutting && m == n)),
                            mask_path[m], s, x0, y0);
        if (paint) {
            /* A gradient's dots depend on where they are on the canvas, and
             * on every number of the gradient. */
            key = hash_word(key, (u64)(u32)x0 << 32 | (u32)y0);
            const u32 *words = (const u32 *)paint;
            for (u64 i = 0; i < sizeof(*paint) / 4; i++)
                key = hash_word(key, words[i]);
        }
        key |= 1;                                  /* never 0 */
        if (c->engine->again(c, key, ax, ay, paint ? 0 : colour))
            return;
    }

    u64 band_size = (u64)(w + 2) * BAND;
    float *a = malloc(band_size * sizeof(float) * (u64)(1 + masks));
    void *out = malloc((u64)w * h * (paint ? 4 : 1));
    if (!a || !out) {
        free(a);
        free(out);
        c->out_of_memory = true;
        return;
    }
    u8 *cover8 = out;
    u32 *dots = out;
    for (int top = y0; top < y1; top += BAND) {
        int bh = y1 - top < BAND ? y1 - top : BAND;
        u64 used = (u64)(w + 2) * bh;
        memset(a, 0, used * sizeof(float));
        rasterise(a, w, bh, shape, s, x0, top);
        for (int m = 0; m < masks; m++) {
            float *b = a + band_size * (u64)(m + 1);
            memset(b, 0, used * sizeof(float));
            rasterise(b, w, bh, mask_path[m], s, x0, top);
        }
        for (int y = 0; y < bh; y++) {
            float *ra = a + (u64)y * (w + 2);
            float sum = 0, sums[MAX_WITHIN + 1] = { 0 };
            u64 at = (u64)(top - y0 + y) * w;
            for (int x = 0; x < w; x++) {
                sum += ra[x];
                float cover = coverage(sum, shape->even_odd);
                for (int m = 0; m < masks; m++) {
                    sums[m] += a[band_size * (u64)(m + 1) + (u64)y * (w + 2) + x];
                    float cc = coverage(sums[m], mask_path[m]->even_odd);
                    cover *= (cutting && m == n) ? 1 - cc : cc;
                }
                if (paint)
                    dots[at + x] = cover > 0.002f ? mix(0, shade_at(paint, x0 + x, top + y), cover) : 0;
                else
                    cover8[at + x] = cover >= 0.998f ? 255 : cover <= 0.002f ? 0 : (u8)(cover * 255 + 0.5f);
            }
        }
    }
    free(a);
    if (paint)
        c->engine->dots(c, key, ax, ay, x0, y0, w, h, dots, w);
    else
        c->engine->cover(c, key, ax, ay, x0, y0, w, h, cover8, w, colour);
    free(out);
}

/* Fill `shape`, with `cut` taken out of it (may be NULL), keeping only
 * the part inside every one of `within` (n of them, up to MAX_WITHIN),
 * in `colour`, or with the gradient `paint` when there is one. */
static void fill(ink_canvas *c, const ink_path *shape, const ink_path *cut, const ink_path *const *within, int n,
                 ink_colour colour, const struct shading *paint)
{
    if (!shape || n > MAX_WITHIN)
        return;
    /* A path that lost points to memory running out is drawn as far as
     * it goes, but the drawing is missing part of it. */
    if (shape->out_of_memory || (cut && cut->out_of_memory))
        c->out_of_memory = true;
    for (int i = 0; i < n; i++)
        if (within[i] && within[i]->out_of_memory)
            c->out_of_memory = true;
    if (!shape->count || (!paint && !(colour >> 24)))
        return;
    float s = ink_dots(c);

    /* The box the shape covers, in dots, kept on the canvas. */
    int x0 = (int)floorf(shape->min_x * s), y0 = (int)floorf(shape->min_y * s);
    int x1 = (int)ceilf(shape->max_x * s), y1 = (int)ceilf(shape->max_y * s);
    engine_cut = x0 < 0 || y0 < 0 || x1 > c->width || y1 > c->height;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > c->width) x1 = c->width;
    if (y1 > c->height) y1 = c->height;
    if (x1 <= x0 || y1 <= y0)
        return;
    for (int i = 0; i < n; i++)
        if (!within[i] || !within[i]->count)
            return;                               /* inside nothing: nothing to draw */
    if (c->engine) {
        engine_fill(c, shape, cut, within, n, colour, paint, x0, y0, x1, y1);
        mark_changed(c, x0, y0, x1, y1);
        return;
    }
    int w = x1 - x0;
    bool cutting = cut && cut->count;
    int masks = n + (cutting ? 1 : 0);

    u64 band_size = (u64)(w + 2) * BAND;
    float *a = malloc(band_size * sizeof(float) * (u64)(1 + masks));
    if (!a) {
        c->out_of_memory = true;
        return;
    }
    const ink_path *mask_path[MAX_WITHIN + 1];
    for (int i = 0; i < n; i++)
        mask_path[i] = within[i];
    if (cutting)
        mask_path[n] = cut;

    bool solid = !paint && (colour >> 24) == 0xff && masks == 0;   /* fully covered dots are just set */
    for (int top = y0; top < y1; top += BAND) {
        int h = y1 - top < BAND ? y1 - top : BAND;
        u64 used = (u64)(w + 2) * h;
        memset(a, 0, used * sizeof(float));
        rasterise(a, w, h, shape, s, x0, top);
        for (int m = 0; m < masks; m++) {
            float *b = a + band_size * (u64)(m + 1);
            memset(b, 0, used * sizeof(float));
            rasterise(b, w, h, mask_path[m], s, x0, top);
        }
        for (int y = 0; y < h; y++) {
            u32 *dots = c->pixels + (u64)(top + y) * c->stride + x0;
            float *ra = a + (u64)y * (w + 2);
            float sum = 0, sums[MAX_WITHIN + 1] = { 0 };
            if (solid) {
                for (int x = 0; x < w; x++) {
                    sum += ra[x];
                    float cover = coverage(sum, shape->even_odd);
                    if (cover >= 0.998f)
                        dots[x] = colour;
                    else if (cover > 0.002f)
                        dots[x] = mix(dots[x], colour, cover);
                }
                continue;
            }
            for (int x = 0; x < w; x++) {
                sum += ra[x];
                float cover = coverage(sum, shape->even_odd);
                for (int m = 0; m < masks; m++) {
                    sums[m] += a[band_size * (u64)(m + 1) + (u64)y * (w + 2) + x];
                    float cc = coverage(sums[m], mask_path[m]->even_odd);
                    cover *= (cutting && m == n) ? 1 - cc : cc;
                }
                if (cover > 0.002f)
                    dots[x] = mix(dots[x], paint ? shade_at(paint, x0 + x, top + y) : colour, cover);
            }
        }
    }
    free(a);
    mark_changed(c, x0, y0, x1, y1);
}

void ink_fill_cut(ink_canvas *c, const ink_path *shape, const ink_path *cut, ink_colour colour)
{
    fill(c, shape, cut, NULL, 0, colour, NULL);
}

void ink_fill_within(ink_canvas *c, const ink_path *shape, const ink_path *within, ink_colour colour)
{
    fill(c, shape, NULL, &within, 1, colour, NULL);
}

void ink_fill_within_all(ink_canvas *c, const ink_path *shape, const ink_path *const *within, int n,
                         ink_colour colour)
{
    fill(c, shape, NULL, within, n, colour, NULL);
}

void ink_fill_gradient(ink_canvas *c, const ink_path *shape, const ink_path *const *within, int n,
                       const ink_gradient *g, float opacity)
{
    static struct shading sh;                /* Ink isn't shared between threads */
    if (opacity > 0 && prepare(&sh, g, opacity, ink_dots(c)))
        fill(c, shape, NULL, within, n, 0, &sh);
}

void ink_fill_path(ink_canvas *c, const ink_path *p, ink_colour colour)
{
    fill(c, p, NULL, NULL, 0, colour, NULL);
}

/* ---- Simple shapes ---- */

static void fill_one(ink_canvas *c, void (*add)(ink_path *, float, float, float, float, float),
                     float a, float b, float d, float e, float f, ink_colour colour)
{
    ink_path *p = ink_new_path();
    if (!p) {
        c->out_of_memory = true;
        return;
    }
    add(p, a, b, d, e, f);
    ink_fill_path(c, p, colour);
    ink_dispose_path(p);
}

static void add_circle5(ink_path *p, float cx, float cy, float r, float u1, float u2)
{
    (void)u1;
    (void)u2;
    ink_add_circle(p, cx, cy, r);
}

/* A rectangle needs no shape filling: each dot's share of it is the
 * product of how much of its row and its column the rectangle covers,
 * so only the edges are mixed and the rest is set straight. */
void ink_rect(ink_canvas *c, float x, float y, float w, float h, ink_colour colour)
{
    if (!(colour >> 24) || w <= 0 || h <= 0)
        return;
    float s = ink_dots(c);
    float fx0 = x * s, fy0 = y * s, fx1 = (x + w) * s, fy1 = (y + h) * s;
    int x0 = (int)floorf(fx0), y0 = (int)floorf(fy0), x1 = (int)ceilf(fx1), y1 = (int)ceilf(fy1);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > c->width) x1 = c->width;
    if (y1 > c->height) y1 = c->height;
    if (x1 <= x0 || y1 <= y0)
        return;
    if (c->engine) {
        float l = fx0 > 0 ? fx0 : 0, t = fy0 > 0 ? fy0 : 0;
        float r = fx1 < c->width ? fx1 : (float)c->width, b = fy1 < c->height ? fy1 : (float)c->height;
        c->engine->rect(c, l, t, r, b, colour);
        mark_changed(c, x0, y0, x1, y1);
        return;
    }
    bool opaque = (colour >> 24) == 0xff;
    /* The fully covered columns: everything between needs no mixing. */
    int in0 = (int)ceilf(fx0), in1 = (int)floorf(fx1);
    if (in0 < x0) in0 = x0;
    if (in1 > x1) in1 = x1;
    for (int py = y0; py < y1; py++) {
        float top = fy0 > py ? fy0 : (float)py, bottom = fy1 < py + 1 ? fy1 : (float)(py + 1);
        float cy = bottom - top;
        if (cy <= 0)
            continue;
        u32 *row = c->pixels + (u64)py * c->stride;
        for (int px = x0; px < x1; px++) {
            float cover = cy;
            if (px < in0 || px >= in1) {
                float l = fx0 > px ? fx0 : (float)px, r = fx1 < px + 1 ? fx1 : (float)(px + 1);
                cover *= r - l > 0 ? r - l : 0;
            } else if (cy >= 0.998f && opaque) {
                int run = in1 - px;          /* the middle of a whole row: set straight */
                for (int k = 0; k < run; k++)
                    row[px + k] = colour;
                px = in1 - 1;
                continue;
            }
            if (cover > 0.002f)
                row[px] = mix(row[px], colour, cover);
        }
    }
    mark_changed(c, x0, y0, x1, y1);
}

void ink_round_rect(ink_canvas *c, float x, float y, float w, float h, float radius, ink_colour colour)
{
    fill_one(c, ink_add_round_rect, x, y, w, h, radius, colour);
}

void ink_circle(ink_canvas *c, float cx, float cy, float radius, ink_colour colour)
{
    fill_one(c, add_circle5, cx, cy, radius, 0, 0, colour);
}

/* ---- Blur, and dots laid on a canvas ---- */

/* One line of dots, through a box `r` dots either side: what's off the
 * ends is clear. in and out are different lines; step is how far apart
 * the dots are. */
static void box_line(const u32 *in, u32 *out, int n, int r)
{
    u32 sum[4] = { 0, 0, 0, 0 }, d = (u32)(2 * r + 1);
    for (int i = 0; i < r && i < n; i++)
        for (int k = 0; k < 4; k++)
            sum[k] += in[i] >> (k * 8) & 0xff;
    for (int i = 0; i < n; i++) {
        if (i + r < n)
            for (int k = 0; k < 4; k++)
                sum[k] += in[i + r] >> (k * 8) & 0xff;
        u32 v = 0;
        for (int k = 0; k < 4; k++)
            v |= ((sum[k] + d / 2) / d) << (k * 8);
        out[i] = v;
        if (i - r >= 0)
            for (int k = 0; k < 4; k++)
                sum[k] -= in[i - r] >> (k * 8) & 0xff;
    }
}

/* The three box widths that together blur as a Gaussian of `sigma`. */
static void boxes_for(float sigma, int r[3])
{
    float ideal = sqrtf(12 * sigma * sigma / 3 + 1);
    int lo = (int)floorf(ideal);
    if (lo % 2 == 0)
        lo--;
    int hi = lo + 2;
    float m_ideal = (12 * sigma * sigma - 3.0f * lo * lo - 12.0f * lo - 9) / (-4.0f * lo - 4);
    int m = (int)(m_ideal + 0.5f);
    for (int i = 0; i < 3; i++)
        r[i] = ((i < m ? lo : hi) - 1) / 2;
}

bool ink_blur(u32 *dots, int width, int height, int row, float sx, float sy)
{
    int n = width > height ? width : height;
    u32 *a = malloc((u64)n * 2 * sizeof(u32));
    if (!a)
        return false;
    u32 *b = a + n;
    int r[3];
    if (sx > 0.1f) {
        boxes_for(sx, r);
        for (int y = 0; y < height; y++) {
            u32 *line = dots + (u64)y * row;
            box_line(line, a, width, r[0]);
            box_line(a, b, width, r[1]);
            box_line(b, line, width, r[2]);
        }
    }
    if (sy > 0.1f) {
        boxes_for(sy, r);
        for (int x = 0; x < width; x++) {
            for (int y = 0; y < height; y++)
                b[y] = dots[(u64)y * row + x];
            box_line(b, a, height, r[0]);
            box_line(a, b, height, r[1]);
            box_line(b, a, height, r[2]);
            for (int y = 0; y < height; y++)
                dots[(u64)y * row + x] = a[y];
        }
    }
    free(a);
    return true;
}

void ink_draw_dots(ink_canvas *c, int x, int y, const u32 *dots, int width, int height, int row)
{
    /* Only the part on the canvas. */
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + width > c->width ? c->width : x + width, y1 = y + height > c->height ? c->height : y + height;
    if (x1 <= x0 || y1 <= y0)
        return;
    const u32 *from = dots + (u64)(y0 - y) * row + (x0 - x);
    if (c->engine) {
        c->engine->dots(c, 0, x0, y0, x0, y0, x1 - x0, y1 - y0, from, row);
    } else {
        for (int j = 0; j < y1 - y0; j++) {
            u32 *to = c->pixels + (u64)(y0 + j) * c->stride + x0;
            const u32 *src = from + (u64)j * row;
            for (int i = 0; i < x1 - x0; i++) {
                u32 s = src[i], a = s >> 24;
                if (!a)
                    continue;
                if (a == 255) {
                    to[i] = s;
                    continue;
                }
                u32 d = to[i], out = 0;
                for (int k = 0; k < 32; k += 8) {
                    u32 v = (s >> k & 0xff) + ((d >> k & 0xff) * (255 - a) + 127) / 255;
                    out |= (v > 255 ? 255 : v) << k;
                }
                to[i] = out;
            }
        }
    }
    mark_changed(c, x0, y0, x1, y1);
}

/* Dot (x, y) of a block, or clear off its edges. */
static inline u32 dot_or_clear(const u32 *dots, int width, int height, int row, int x, int y)
{
    return x < 0 || y < 0 || x >= width || y >= height ? 0 : dots[(u64)y * row + x];
}

/* The block's colour at (sx, sy), in its dots: the dot it falls in
 * (sharp), or the four round it blended by how near each is (smooth), so
 * a stretched or turned edge fades over a dot rather than stepping. */
static u32 dot_at(const u32 *dots, int width, int height, int row, float sx, float sy, bool smooth)
{
    if (!smooth)
        return dot_or_clear(dots, width, height, row, (int)floorf(sx), (int)floorf(sy));
    float fx = sx - 0.5f, fy = sy - 0.5f;
    int x = (int)floorf(fx), y = (int)floorf(fy);
    float ax = fx - (float)x, ay = fy - (float)y;
    u32 d00 = dot_or_clear(dots, width, height, row, x, y), d10 = dot_or_clear(dots, width, height, row, x + 1, y);
    u32 d01 = dot_or_clear(dots, width, height, row, x, y + 1), d11 = dot_or_clear(dots, width, height, row, x + 1, y + 1);
    u32 out = 0;
    for (int k = 0; k < 32; k += 8) {
        float top = (float)(d00 >> k & 0xff) * (1 - ax) + (float)(d10 >> k & 0xff) * ax;
        float bottom = (float)(d01 >> k & 0xff) * (1 - ax) + (float)(d11 >> k & 0xff) * ax;
        out |= (u32)(top * (1 - ay) + bottom * ay + 0.5f) << k;
    }
    return out;
}

void ink_draw_dots_turned(ink_canvas *c, const u32 *dots, int width, int height, int row, float x, float y,
                          float w, float h, float opacity, float turn, bool smooth)
{
    if (opacity > 1)
        opacity = 1;
    if (!dots || width <= 0 || height <= 0 || !(w > 0) || !(h > 0) || !(opacity > 0))
        return;
    float k = ink_dots(c);
    float hw = w * k / 2, hh = h * k / 2, cx = x * k + hw, cy = y * k + hh;
    float cs = cosf(turn), sn = sinf(turn);
    /* The turned box's reach from its middle, in dots: its x side is
     * (cos, sin), its y side (-sin, cos), as Foundry turns pictures. */
    float rx = fabsf(cs) * hw + fabsf(sn) * hh, ry = fabsf(sn) * hw + fabsf(cs) * hh;
    int x0 = (int)floorf(cx - rx), y0 = (int)floorf(cy - ry);
    int x1 = (int)ceilf(cx + rx), y1 = (int)ceilf(cy + ry);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > c->width) x1 = c->width;
    if (y1 > c->height) y1 = c->height;
    if (x1 <= x0 || y1 <= y0)
        return;
    int bw = x1 - x0, bh = y1 - y0;
    u32 *block = malloc((usize)bw * (usize)bh * sizeof(*block));
    if (!block) {
        c->out_of_memory = true;
        return;
    }
    /* Each dot's middle, turned back into the box, then into the block. */
    float to_x = (float)width / (2 * hw), to_y = (float)height / (2 * hh);
    u32 a = (u32)(opacity * 256 + 0.5f);       /* 0 to 256 */
    for (int j = 0; j < bh; j++) {
        float dy = (float)(y0 + j) + 0.5f - cy;
        for (int i = 0; i < bw; i++) {
            float dx = (float)(x0 + i) + 0.5f - cx;
            float u = dx * cs + dy * sn + hw, v = -dx * sn + dy * cs + hh;
            u32 d = dot_at(dots, width, height, row, u * to_x, v * to_y, smooth);
            if (a < 256) {
                u32 out = 0;
                for (int s = 0; s < 32; s += 8)
                    out |= ((d >> s & 0xff) * a >> 8) << s;
                d = out;
            }
            block[(usize)j * (usize)bw + (usize)i] = d;
        }
    }
    ink_draw_dots(c, x0, y0, block, bw, bh, bw);
    free(block);
}
