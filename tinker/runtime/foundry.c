/* Foundry.tnkl's functions (docs/tinker-spec.md, milestone 3, Foundry
 * step 2): sprites, pictures drawn once with Ink and drawn often after,
 * by the GPU where it draws the window (as Foundry's kept pictures) and
 * by Ink where it doesn't, moved, stretched, turned and see-through, so
 * a program's onPaint and onGpuPaint can draw the same picture.
 *
 * A sprite keeps its own dots, drawn at its window's dots per point, so
 * it's as sharp as the window's other drawing. On the GPU it's also kept
 * on one of Foundry's sheets the first time it's drawn there; both go
 * when nothing holds it. It holds no function: draw is run once, by
 * newSprite, so a sprite can never hold the arrow that holds it. */

#include "runtime.h"
#include "ink.h"
#include "foundry.h"
#include "toolbox.h"
#include "gs.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* An i32's limits (libgs has no stdint.h). */
#define I32_MAX ((double)0x7fffffff)
#define I32_MIN (-(double)0x80000000u)

struct sprite {
    u32 *dots;                  /* premultiplied, as Ink draws on clear dots; NULL: empty */
    int width, height;          /* in dots */
    foundry_kept k;
    bool kept;                  /* on a Foundry sheet */
};

static void give_up_sprite(void *c)
{
    struct sprite *s = c;
    if (s->kept)
        foundry_drop_kept(&s->k);
    free(s->dots);
    free(s);
}

/* A sprite width by height points, drawn now by draw on a clear canvas
 * of its own, at the window's dots per point. Gives back draw's error,
 * with the sprite as far as draw got. A width or height of 0 or less is
 * an empty sprite, as Ink draws nothing for such a box. */
struct tk_two tinker_newSprite(struct tk_handle *window, double width, double height, struct tk_function *draw)
{
    struct sprite *s = calloc(1, sizeof(*s));
    if (!s)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    struct tk_two r = { (i64)tk_rt_handle(s, give_up_sprite), 0 };
    if (!(width > 0) || !(height > 0))
        return r;
    tb_window *w = window->c;
    float per = tb_window_dots(w);
    double dw = ceil(width * per), dh = ceil(height * per);
    /* More dots than memory could hold is running out of memory. */
    if (!(dw <= I32_MAX && dh <= I32_MAX && dw * dh <= (double)((usize)-1 / sizeof(u32))))
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    s->width = (int)dw;
    s->height = (int)dh;
    if (!(s->dots = calloc((usize)s->width * (usize)s->height, sizeof(u32))))
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    ink_canvas own;
    ink_canvas_init(&own, s->dots, s->width, s->height, s->width, 1);
    own.zoom = per;                  /* so a point is per dots, as on the window */
    /* draw's canvas: Tinker's own small record, live only for the call,
     * as a window's is while it paints. */
    struct tk_canvas *c = malloc(sizeof(*c));
    if (!c)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    *c = (struct tk_canvas){ w, &own };
    struct tk_handle *canvas = tk_rt_handle(c, free);
    tk_rt_retain_as((i64)canvas, &tk_rt_shape_handle);     /* draw takes this one over */
    const i64 values[1] = { (i64)canvas };
    const struct tk_shape *const shapes[1] = { &tk_rt_shape_handle };
    r.b = tk_rt_hand(draw, values, shapes, 1);
    c->ink = NULL;                   /* if draw kept it, it can't be drawn on again */
    tk_rt_release(canvas);
    if (own.out_of_memory)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    return r;
}

/* On the GPU's canvas (the only canvas with an engine is Foundry's, in a
 * window's onGpuPaint), from a Foundry sheet: kept there the first time.
 * False if it can't be (no room, or no memory for a sheet): then Ink
 * draws it, on the same canvas. */
static bool by_gpu(struct sprite *s, const ink_canvas *on, double x, double y, double width, double height,
                   float opacity, float turn, bool smooth)
{
    if (!on->engine)
        return false;
    if (!s->kept) {
        u32 row, *to = foundry_keep((u32)s->width, (u32)s->height, &s->k, &row);
        if (!to)
            return false;
        for (int j = 0; j < s->height; j++)
            memcpy(to + (usize)j * row, s->dots + (usize)j * (usize)s->width, (usize)s->width * sizeof(u32));
        if (foundry_kept_done(&s->k) != GS_OK) {
            foundry_drop_kept(&s->k);
            return false;
        }
        s->kept = true;
    }
    float per = ink_dots(on);
    double x0 = floor(x * per + 0.5), y0 = floor(y * per + 0.5);
    double x1 = floor((x + width) * per + 0.5), y1 = floor((y + height) * per + 0.5);
    if (x1 <= x0 || y1 <= y0)
        return true;                 /* nothing to draw */
    /* Foundry's box may hang off the canvas by as much as an i32 holds;
     * one further out than that is Ink's to draw, cut to the canvas. */
    if (x0 < I32_MIN || y0 < I32_MIN || x0 > I32_MAX || y0 > I32_MAX || x1 - x0 > I32_MAX || y1 - y0 > I32_MAX)
        return false;
    struct gs_rect to = { (u32)(i32)x0, (u32)(i32)y0, (u32)(x1 - x0), (u32)(y1 - y0) };
    /* Foundry's settings held for this one draw, then as each frame starts. */
    foundry_premultiplied(true);     /* Ink drew it on clear dots */
    foundry_smooth(smooth);
    foundry_draw_kept_turned(&s->k, &to, opacity, turn);
    foundry_smooth(false);
    foundry_premultiplied(false);
    return true;
}

/* Drawn to fill the box, turned `turn` degrees clockwise round its
 * middle (as arc's angles go), opacity 1 solid and 0 not there at all.
 * smooth: dots blended when stretched or turned, with smooth edges;
 * false: each dot kept square and sharp, for pixel art. */
void tinker_drawSprite(struct tk_handle *canvas, struct tk_handle *sprite, double x, double y, double width,
                       double height, double opacity, double turn, i64 smooth)
{
    const struct tk_canvas *c = canvas->c;
    if (!c->ink)
        tk_rt_stop_here(TK_STOP_NOT_PAINTING);
    struct sprite *s = sprite->c;
    if (!s->dots)
        return;
    float o = opacity < 0 ? 0 : opacity > 1 ? 1 : (float)opacity;
    float radians = (float)(fmod(turn, 360) * M_PI / 180);
    if (!by_gpu(s, c->ink, x, y, width, height, o, radians, smooth != 0))
        ink_draw_dots_turned(c->ink, s->dots, s->width, s->height, s->width, (float)x, (float)y, (float)width,
                             (float)height, o, radians, smooth != 0);
    if (c->ink->out_of_memory)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
}
