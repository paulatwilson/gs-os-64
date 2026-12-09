/* Part of Beagle, the GS/OS 64 web browser: under the GNU General Public
 * License version 2 (NOTICES.md), as it is built on NetSurf.
 *
 * NetSurf's plotters, drawn with Ink: boxes, lines, shapes, words and
 * pictures. Positions come in page pixels, which are Ink points.
 *
 * Ink has no clipping, so each drawing goes onto a small canvas over just
 * the clip rectangle's dots (the same dots, with the clip's top left as
 * its 0, 0): nothing can land outside it. Dotted and dashed lines are
 * drawn solid for now. */
#include "beagle.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

#include "utils/utils.h"
#include "utils/log.h"
#include "netsurf/plotters.h"
#include "netsurf/plot_style.h"

void beagle_dbg(const char *fmt, ...);
static ink_canvas *canvas;        /* the window's, during a redraw */
static float clip_x0, clip_y0, clip_x1, clip_y1;   /* in points */
static ink_path *path, *outline;

void beagle_plot_begin(ink_canvas *c)
{
    canvas = c;
    clip_x0 = 0;
    clip_y0 = 0;
    clip_x1 = ink_width(c);
    clip_y1 = ink_height(c);
    if (!path)
        path = ink_new_path();
    if (!outline)
        outline = ink_new_path();
}

void beagle_plot_end(void)
{
    canvas = NULL;
}

/* NetSurf's colours are 0xBBGGRR. */
static ink_colour ink_of(colour c)
{
    return INK_RGB(c & 0xff, (c >> 8) & 0xff, (c >> 16) & 0xff);
}

/* The canvas over the clip rectangle, and where its 0, 0 is in points. */
struct part {
    ink_canvas c;
    int x0, y0;           /* its first dot on the window's canvas */
    float ox, oy;         /* its 0, 0, in the window's points */
};

static bool clip_part(struct part *p)
{
    if (!canvas || !canvas->pixels)
        return false;
    float d = ink_dots(canvas);
    int x0 = (int)floorf(clip_x0 * d), y0 = (int)floorf(clip_y0 * d);
    int x1 = (int)ceilf(clip_x1 * d), y1 = (int)ceilf(clip_y1 * d);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > canvas->width) x1 = canvas->width;
    if (y1 > canvas->height) y1 = canvas->height;
    if (x1 <= x0 || y1 <= y0)
        return false;
    ink_canvas_init(&p->c, canvas->pixels + (size_t)y0 * canvas->stride + x0, x1 - x0, y1 - y0,
                    canvas->stride, canvas->scale);
    p->c.zoom = canvas->zoom;
    p->x0 = x0;
    p->y0 = y0;
    p->ox = x0 / d;
    p->oy = y0 / d;
    return true;
}

/* What the part changed, added to the window canvas's changed area. */
static void part_done(struct part *p)
{
    int x, y, w, h;
    if (!ink_take_changed(&p->c, &x, &y, &w, &h))
        return;
    x += p->x0;
    y += p->y0;
    if (canvas->changed_x1 <= canvas->changed_x0) {
        canvas->changed_x0 = x;
        canvas->changed_y0 = y;
        canvas->changed_x1 = x + w;
        canvas->changed_y1 = y + h;
        return;
    }
    if (x < canvas->changed_x0) canvas->changed_x0 = x;
    if (y < canvas->changed_y0) canvas->changed_y0 = y;
    if (x + w > canvas->changed_x1) canvas->changed_x1 = x + w;
    if (y + h > canvas->changed_y1) canvas->changed_y1 = y + h;
}

static float pen(const plot_style_t *style)
{
    float w = plot_style_fixed_to_float(style->stroke_width);
    return w < 1 ? 1 : w;
}

/* Fill and/or outline whatever is in `path` (in part coordinates). */
static void draw_path(struct part *p, const plot_style_t *style, bool closed)
{
    if (closed && style->fill_type != PLOT_OP_TYPE_NONE)
        ink_fill_path(&p->c, path, ink_of(style->fill_colour));
    if (style->stroke_type != PLOT_OP_TYPE_NONE) {
        ink_clear_path(outline);
        ink_stroke(outline, path, pen(style), INK_CAP_BUTT, INK_JOIN_MITER, 4);
        ink_fill_path(&p->c, outline, ink_of(style->stroke_colour));
    }
}

static nserror clip(const struct redraw_context *ctx, const struct rect *r)
{
    (void)ctx;
    clip_x0 = r->x0;
    clip_y0 = r->y0;
    clip_x1 = r->x1;
    clip_y1 = r->y1;
    if (canvas) {
        if (clip_x0 < 0) clip_x0 = 0;
        if (clip_y0 < 0) clip_y0 = 0;
        if (clip_x1 > ink_width(canvas)) clip_x1 = ink_width(canvas);
        if (clip_y1 > ink_height(canvas)) clip_y1 = ink_height(canvas);
    }
    return NSERROR_OK;
}

static nserror arc(const struct redraw_context *ctx, const plot_style_t *style, int x, int y, int radius,
                   int angle1, int angle2)
{
    (void)ctx;
    struct part p;
    if (!path || !clip_part(&p))
        return NSERROR_OK;
    /* NetSurf: degrees anticlockwise from the right, y up. Ink: degrees
     * clockwise from the right, as the screen's y goes down. */
    if (angle2 < angle1)
        angle2 += 360;
    ink_clear_path(path);
    ink_arc(path, x - p.ox, y - p.oy, radius, (float)-angle1, (float)-angle2);
    plot_style_t line = *style;
    line.fill_type = PLOT_OP_TYPE_NONE;
    if (line.stroke_type == PLOT_OP_TYPE_NONE) {
        line.stroke_type = PLOT_OP_TYPE_SOLID;
        line.stroke_colour = style->fill_colour;
    }
    draw_path(&p, &line, false);
    part_done(&p);
    return NSERROR_OK;
}

static nserror disc(const struct redraw_context *ctx, const plot_style_t *style, int x, int y, int radius)
{
    (void)ctx;
    struct part p;
    if (!path || !clip_part(&p))
        return NSERROR_OK;
    ink_clear_path(path);
    ink_add_circle(path, x - p.ox, y - p.oy, radius);
    draw_path(&p, style, true);
    part_done(&p);
    return NSERROR_OK;
}

static nserror line(const struct redraw_context *ctx, const plot_style_t *style, const struct rect *l)
{
    (void)ctx;
    struct part p;
    if (style->stroke_type == PLOT_OP_TYPE_NONE || !path || !clip_part(&p))
        return NSERROR_OK;
    float w = pen(style);
    ink_colour colour = ink_of(style->stroke_colour);
    float x0 = l->x0 - p.ox, y0 = l->y0 - p.oy, x1 = l->x1 - p.ox, y1 = l->y1 - p.oy;
    if (y0 == y1) {                          /* across: a sharp box */
        float a = x0 < x1 ? x0 : x1, b = x0 < x1 ? x1 : x0;
        ink_rect(&p.c, a, y0 - w / 2, b - a, w, colour);
    } else if (x0 == x1) {                   /* down */
        float a = y0 < y1 ? y0 : y1, b = y0 < y1 ? y1 : y0;
        ink_rect(&p.c, x0 - w / 2, a, w, b - a, colour);
    } else {
        ink_clear_path(path);
        ink_move_to(path, x0, y0);
        ink_line_to(path, x1, y1);
        ink_clear_path(outline);
        ink_stroke(outline, path, w, INK_CAP_BUTT, INK_JOIN_MITER, 4);
        ink_fill_path(&p.c, outline, colour);
    }
    part_done(&p);
    return NSERROR_OK;
}

static nserror rectangle(const struct redraw_context *ctx, const plot_style_t *style, const struct rect *r)
{
    (void)ctx;
    struct part p;
    beagle_dbg("DEBUG rect %d %d %d %d fill %d %06x", r->x0, r->y0, r->x1, r->y1, style->fill_type, style->fill_colour);
    if (!clip_part(&p))
        return NSERROR_OK;
    float x = r->x0 - p.ox, y = r->y0 - p.oy, w = r->x1 - r->x0, h = r->y1 - r->y0;
    if (style->fill_type != PLOT_OP_TYPE_NONE)
        ink_rect(&p.c, x, y, w, h, ink_of(style->fill_colour));
    if (style->stroke_type != PLOT_OP_TYPE_NONE) {
        /* The outline is centred on the rectangle's edge. */
        float s = pen(style), half = s / 2;
        ink_colour colour = ink_of(style->stroke_colour);
        ink_rect(&p.c, x - half, y - half, w + s, s, colour);
        ink_rect(&p.c, x - half, y + h - half, w + s, s, colour);
        ink_rect(&p.c, x - half, y + half, s, h - s, colour);
        ink_rect(&p.c, x + w - half, y + half, s, h - s, colour);
    }
    part_done(&p);
    return NSERROR_OK;
}

static nserror polygon(const struct redraw_context *ctx, const plot_style_t *style, const int *points,
                       unsigned int n)
{
    (void)ctx;
    struct part p;
    if (n < 2 || !path || !clip_part(&p))
        return NSERROR_OK;
    ink_clear_path(path);
    ink_move_to(path, points[0] - p.ox, points[1] - p.oy);
    for (unsigned int i = 1; i < n; i++)
        ink_line_to(path, points[2 * i] - p.ox, points[2 * i + 1] - p.oy);
    ink_close(path);
    draw_path(&p, style, true);
    part_done(&p);
    return NSERROR_OK;
}

static nserror plot_path(const struct redraw_context *ctx, const plot_style_t *style, const float *cmd,
                         unsigned int n, const float t[6])
{
    (void)ctx;
    struct part p;
    if (!path || !clip_part(&p))
        return NSERROR_OK;
    ink_clear_path(path);
    bool closed = false;
#define TX(x, y) (t[0] * (x) + t[2] * (y) + t[4] - p.ox)
#define TY(x, y) (t[1] * (x) + t[3] * (y) + t[5] - p.oy)
    for (unsigned int i = 0; i < n;) {
        switch ((int)cmd[i]) {
        case PLOTTER_PATH_MOVE:
            if (i + 2 >= n)
                goto done;
            ink_move_to(path, TX(cmd[i + 1], cmd[i + 2]), TY(cmd[i + 1], cmd[i + 2]));
            i += 3;
            break;
        case PLOTTER_PATH_LINE:
            if (i + 2 >= n)
                goto done;
            ink_line_to(path, TX(cmd[i + 1], cmd[i + 2]), TY(cmd[i + 1], cmd[i + 2]));
            i += 3;
            break;
        case PLOTTER_PATH_BEZIER:
            if (i + 6 >= n)
                goto done;
            ink_cubic_to(path, TX(cmd[i + 1], cmd[i + 2]), TY(cmd[i + 1], cmd[i + 2]),
                         TX(cmd[i + 3], cmd[i + 4]), TY(cmd[i + 3], cmd[i + 4]),
                         TX(cmd[i + 5], cmd[i + 6]), TY(cmd[i + 5], cmd[i + 6]));
            i += 7;
            break;
        case PLOTTER_PATH_CLOSE:
            ink_close(path);
            closed = true;
            i += 1;
            break;
        default:
            goto done;
        }
    }
done:
#undef TX
#undef TY
    draw_path(&p, style, closed || style->fill_type != PLOT_OP_TYPE_NONE);
    part_done(&p);
    return NSERROR_OK;
}

/* One copy of the picture into the box at (x, y), w by h points, on the
 * part: each dot takes the picture dot under its middle. */
static void blit(struct part *p, const struct bitmap *b, float x, float y, float w, float h)
{
    float d = ink_dots(&p->c);
    int bx0 = (int)floorf(x * d), by0 = (int)floorf(y * d);
    int bx1 = (int)ceilf((x + w) * d), by1 = (int)ceilf((y + h) * d);
    int dx0 = bx0 < 0 ? 0 : bx0, dy0 = by0 < 0 ? 0 : by0;
    int dx1 = bx1 > p->c.width ? p->c.width : bx1, dy1 = by1 > p->c.height ? p->c.height : by1;
    if (dx1 <= dx0 || dy1 <= dy0)
        return;
    float sx = b->width / (w * d), sy = b->height / (h * d);
    for (int dy = dy0; dy < dy1; dy++) {
        int row = (int)((dy - y * d + 0.5f) * sy);
        if (row < 0) row = 0;
        if (row >= b->height) row = b->height - 1;
        const u32 *src = b->dots + (size_t)row * b->width;
        u32 *dst = p->c.pixels + (size_t)dy * p->c.stride;
        for (int dx = dx0; dx < dx1; dx++) {
            int col = (int)((dx - x * d + 0.5f) * sx);
            if (col < 0) col = 0;
            if (col >= b->width) col = b->width - 1;
            u32 s = src[col];
            u32 a = s >> 24;
            if (a == 255 || b->opaque) {
                dst[dx] = s | 0xff000000u;
            } else if (a) {
                u32 t = dst[dx], out = 0xff000000u;
                for (int shift = 0; shift < 24; shift += 8) {
                    u32 sc = (s >> shift) & 0xff, tc = (t >> shift) & 0xff;
                    out |= ((sc * a + tc * (255 - a) + 127) / 255) << shift;
                }
                dst[dx] = out;
            }
        }
    }
    /* Say what changed: drawing an empty box adds it to the part's area. */
    int cx0 = dx0, cy0 = dy0, cx1 = dx1, cy1 = dy1;
    if (p->c.changed_x1 <= p->c.changed_x0) {
        p->c.changed_x0 = cx0;
        p->c.changed_y0 = cy0;
        p->c.changed_x1 = cx1;
        p->c.changed_y1 = cy1;
    } else {
        if (cx0 < p->c.changed_x0) p->c.changed_x0 = cx0;
        if (cy0 < p->c.changed_y0) p->c.changed_y0 = cy0;
        if (cx1 > p->c.changed_x1) p->c.changed_x1 = cx1;
        if (cy1 > p->c.changed_y1) p->c.changed_y1 = cy1;
    }
}

static nserror plot_bitmap(const struct redraw_context *ctx, struct bitmap *b, int x, int y, int width,
                           int height, colour bg, bitmap_flags_t flags)
{
    (void)ctx;
    (void)bg;
    struct part p;
    if (!b || width <= 0 || height <= 0 || !clip_part(&p))
        return NSERROR_OK;
    float px = x - p.ox, py = y - p.oy;
    float right = (clip_x1 - p.ox), bottom = (clip_y1 - p.oy);
    float left = clip_x0 - p.ox, top = clip_y0 - p.oy;
    /* Tiles: start at the copy that covers the clip's left and top edge. */
    float x0 = px, y0 = py;
    if (flags & BITMAPF_REPEAT_X)
        while (x0 > left)
            x0 -= width;
    if (flags & BITMAPF_REPEAT_Y)
        while (y0 > top)
            y0 -= height;
    if (flags & BITMAPF_REPEAT_X)
        while (x0 + width <= left)
            x0 += width;
    if (flags & BITMAPF_REPEAT_Y)
        while (y0 + height <= top)
            y0 += height;
    for (float ty = y0; ty < bottom; ty += height) {
        for (float tx = x0; tx < right; tx += width) {
            blit(&p, b, tx, ty, width, height);
            if (!(flags & BITMAPF_REPEAT_X))
                break;
        }
        if (!(flags & BITMAPF_REPEAT_Y))
            break;
    }
    part_done(&p);
    return NSERROR_OK;
}

static nserror text(const struct redraw_context *ctx, const plot_font_style_t *style, int x, int y,
                    const char *words, size_t length)
{
    (void)ctx;
    struct part p;
    beagle_dbg("DEBUG text call %d,%d len %d clip %f %f %f %f", x, y, (int)length, clip_x0, clip_y0, clip_x1, clip_y1);
    if (!length || !clip_part(&p))
        return NSERROR_OK;
    float size;
    bool bold;
    ink_font *f = beagle_font(style, &size, &bold);
    if (!f)
        return NSERROR_OK;
    char small[256];
    char *s = length < sizeof small ? small : malloc(length + 1);
    if (!s)
        return NSERROR_NOMEM;
    memcpy(s, words, length);
    s[length] = 0;
    ink_colour colour = ink_of(style->foreground);
    beagle_dbg("DEBUG text %d,%d size %f part %d,%d %dx%d '%s'", x, y, size, p.x0, p.y0, p.c.width, p.c.height, s);
    ink_text(&p.c, f, size, x - p.ox, y - p.oy, s, colour);
    if (bold)
        ink_text(&p.c, f, size, x - p.ox + size / 28 + 0.25f, y - p.oy, s, colour);
    if (s != small)
        free(s);
    part_done(&p);
    return NSERROR_OK;
}

const struct plotter_table beagle_plotters = {
    .clip = clip,
    .arc = arc,
    .disc = disc,
    .line = line,
    .rectangle = rectangle,
    .polygon = polygon,
    .path = plot_path,
    .bitmap = plot_bitmap,
    .text = text,
    .option_knockout = true,
};
