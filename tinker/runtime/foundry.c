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

/* The sprite kept on a Foundry sheet, the first time it's asked for:
 * false if it can't be (no room, or no memory for a sheet). */
static bool kept_on_gpu(struct sprite *s)
{
    if (s->kept)
        return true;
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
    return true;
}

/* On the GPU's canvas (the only canvas with an engine is Foundry's, in a
 * window's onGpuPaint), from a Foundry sheet: kept there the first time.
 * False if it can't be (no room, or no memory for a sheet): then Ink
 * draws it, on the same canvas. */
static bool by_gpu(struct sprite *s, const ink_canvas *on, double x, double y, double width, double height,
                   float opacity, float turn, bool smooth)
{
    if (!on->engine || !kept_on_gpu(s))
        return false;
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

/* ---- 3D (milestone 3, Foundry step 4) ----
 *
 * Foundry's 3D, drawn only by the GPU (in onGpuPaint). A mesh keeps its
 * corners and triangles, and is sent to Foundry's pools the first time
 * it's drawn, as a sprite is kept on a sheet; both go once nothing
 * holds it (foundry_drop_mesh). Records are read by field place: the
 * order of their names (runtime.h). */

enum corner_field { C_COLOUR, C_NX, C_NY, C_NZ, C_U, C_V, C_X, C_Y, C_Z };
enum camera_field { K_FAR, K_FOV, K_NEAR, K_PITCH, K_X, K_Y, K_YAW, K_Z };
enum light_field { L_EVERYWHERE, L_HAZE, L_HAZE_HALF, L_SUN, L_SUN_X, L_SUN_Y, L_SUN_Z };
enum lamp_field { P_COLOUR, P_REACH, P_X, P_Y, P_Z };

static double decimal(i64 bits)
{
    double d;
    memcpy(&d, &bits, sizeof(d));
    return d;
}

static float radians(double degrees)
{
    return (float)(fmod(degrees, 360) * M_PI / 180);
}

/* A colour, checked as everywhere. */
static u32 colour_of(i64 c)
{
    if (c < 0 || c > 0xffffffffll)
        tk_rt_stop_here(TK_STOP_NOT_A_COLOUR);
    return (u32)c;
}

/* A light's colour, 0xRRGGBB for Foundry: less than solid is dimmer. */
static u32 light_of(i64 c)
{
    u32 v = colour_of(c), a = v >> 24, out = 0;
    for (int shift = 0; shift < 24; shift += 8)
        out |= (((v >> shift) & 0xff) * a + 127) / 255 << shift;
    return out;
}

struct mesh {
    foundry_corner *corners;
    u32 count;
    u32 *triangles;             /* NULL: every three corners */
    u32 triangle_count;
    foundry_mesh m;
    bool sent;                  /* in Foundry's pools */
};

static void give_up_mesh(void *c)
{
    struct mesh *m = c;
    if (m->sent)
        (void)0; /* LEAK ON PURPOSE */
    free(m->corners);
    free(m->triangles);
    free(m);
}

/* A mesh, checked as Foundry takes one; empty (no corners) draws
 * nothing. Sent to the GPU the first time it's drawn. */
struct tk_handle *tinker_newMesh(struct tk_list *corners, struct tk_list *triangles)
{
    i64 n = corners->len, t = triangles->len;
    if (t % 3 || (!t && n % 3) || n > 0xffffffffll)
        tk_rt_stop_here(TK_STOP_NOT_A_MESH);
    for (i64 i = 0; i < t; i++)
        if (triangles->items[i] < 0 || triangles->items[i] >= n)
            tk_rt_stop_here(TK_STOP_NOT_A_MESH);
    struct mesh *m = calloc(1, sizeof(*m));
    if (!m)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    struct tk_handle *h = tk_rt_handle(m, give_up_mesh);
    if (!n)
        return h;
    if (!(m->corners = malloc((usize)n * sizeof(*m->corners))) ||
        (t && !(m->triangles = malloc((usize)t * sizeof(u32)))))
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    for (i64 i = 0; i < n; i++) {
        const struct tk_record *r = (const struct tk_record *)corners->items[i];
        m->corners[i] = (foundry_corner){
            (float)decimal(r->fields[C_X]), (float)decimal(r->fields[C_Y]), (float)decimal(r->fields[C_Z]),
            (float)decimal(r->fields[C_NX]), (float)decimal(r->fields[C_NY]), (float)decimal(r->fields[C_NZ]),
            (float)decimal(r->fields[C_U]), (float)decimal(r->fields[C_V]), colour_of(r->fields[C_COLOUR]),
        };
    }
    for (i64 i = 0; i < t; i++)
        m->triangles[i] = (u32)triangles->items[i];
    m->count = (u32)n;
    m->triangle_count = (u32)(t / 3);
    return h;
}

/* A window's depth picture, the size of its frame, made the first time
 * and again at a new size. At most Foundry's 8: one for each window
 * drawn in 3D. 0 if there's no memory for it. */
#define DEPTHS 8
static struct { tb_window *window; int depth; u32 width, height; } depths[DEPTHS];

static int depth_for(tb_window *w, u32 width, u32 height)
{
    int free_slot = -1;
    for (int i = 0; i < DEPTHS; i++) {
        if (depths[i].window == w) {
            if (depths[i].width == width && depths[i].height == height)
                return depths[i].depth;
            foundry_drop_depth(depths[i].depth);
            depths[i].window = NULL;
            free_slot = i;
            break;
        }
        if (!depths[i].window && free_slot < 0)
            free_slot = i;
    }
    if (free_slot < 0)
        tk_rt_stop_here(TK_STOP_TOO_MANY_3D);
    int d = foundry_new_depth(width, height);
    if (d <= 0)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    depths[free_slot] = (typeof(depths[0])){ w, d, width, height };
    return d;
}

/* The scene draw3d hands its function: live only while it runs. */
struct scene {
    bool live;
};

/* An i32's limits, for the view's dots. */
#define VIEW_LOW (-2147483648.0)
#define VIEW_HIGH 2147483647.0

i64 tinker_draw3d(struct tk_handle *canvas, double x, double y, double width, double height,
                  struct tk_record *camera, struct tk_record *light, struct tk_list *lamps,
                  struct tk_function *draw)
{
    struct tk_canvas *c = canvas->c;
    if (!c->ink)
        tk_rt_stop_here(TK_STOP_NOT_PAINTING);
    ink_canvas *on = c->ink;
    if (!on->engine)
        tk_rt_stop_here(TK_STOP_NEEDS_GPU);
    /* The camera, the light and the lamps, checked as Foundry takes them. */
    double fov = decimal(camera->fields[K_FOV]), near = decimal(camera->fields[K_NEAR]);
    double far = decimal(camera->fields[K_FAR]);
    if (!(fov > 0 && fov < 180 && near > 0 && far > near))
        tk_rt_stop_here(TK_STOP_NOT_A_CAMERA);
    if (lamps->len > FOUNDRY_LAMPS)
        tk_rt_stop_here(TK_STOP_TOO_MANY_LAMPS);
    foundry_lamp lamp[FOUNDRY_LAMPS];
    for (i64 i = 0; i < lamps->len; i++) {
        const struct tk_record *r = (const struct tk_record *)lamps->items[i];
        lamp[i] = (foundry_lamp){ (float)decimal(r->fields[P_X]), (float)decimal(r->fields[P_Y]),
                                  (float)decimal(r->fields[P_Z]), (float)decimal(r->fields[P_REACH]),
                                  light_of(r->fields[P_COLOUR]) };
    }
    float sun_to[3] = { (float)decimal(light->fields[L_SUN_X]), (float)decimal(light->fields[L_SUN_Y]),
                        (float)decimal(light->fields[L_SUN_Z]) };
    u32 sun = light_of(light->fields[L_SUN]), everywhere = light_of(light->fields[L_EVERYWHERE]);
    u32 haze = light_of(light->fields[L_HAZE]);
    double haze_half = decimal(light->fields[L_HAZE_HALF]);
    /* The view in dots, to the nearest, cut to the canvas. */
    float per = ink_dots(on);
    double vx0 = floor(x * per + 0.5), vy0 = floor(y * per + 0.5);
    double vx1 = floor((x + width) * per + 0.5), vy1 = floor((y + height) * per + 0.5);
    vx0 = vx0 > 0 ? vx0 : 0;
    vy0 = vy0 > 0 ? vy0 : 0;
    vx1 = vx1 < on->width ? vx1 : on->width;
    vy1 = vy1 < on->height ? vy1 : on->height;
    if (!(vx1 > vx0) || !(vy1 > vy0))
        return 0;                       /* nothing in view */
    /* The camera sees the whole view as asked for, even where it's cut. */
    double fw = floor((x + width) * per + 0.5) - floor(x * per + 0.5);
    double fh = floor((y + height) * per + 0.5) - floor(y * per + 0.5);
    double ax = floor(x * per + 0.5), ay = floor(y * per + 0.5);
    if (ax < VIEW_LOW || ay < VIEW_LOW || fw > VIEW_HIGH || fh > VIEW_HIGH)
        return 0;
    int depth = depth_for(c->window, (u32)on->width, (u32)on->height);
    struct gs_rect area = { (u32)(i32)ax, (u32)(i32)ay, (u32)fw, (u32)fh };
    foundry_3d(depth, &area);
    foundry_camera((float)decimal(camera->fields[K_X]), (float)decimal(camera->fields[K_Y]),
                   (float)decimal(camera->fields[K_Z]), radians(decimal(camera->fields[K_YAW])),
                   radians(decimal(camera->fields[K_PITCH])), radians(fov), (float)near, (float)far,
                   (float)(fw / fh));
    foundry_light(sun_to, sun, everywhere, haze, haze_half > 0 ? (float)haze_half : 0);
    foundry_lamps(lamp, (int)lamps->len);
    /* The scene, live for draw only; the canvas can't be drawn on meanwhile. */
    struct scene *s = malloc(sizeof(*s));
    if (!s)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    s->live = true;
    struct tk_handle *scene = tk_rt_handle(s, free);
    tk_rt_retain_as((i64)scene, &tk_rt_shape_handle);      /* draw takes this one over */
    c->ink = NULL;
    const i64 values[1] = { (i64)scene };
    const struct tk_shape *const shapes[1] = { &tk_rt_shape_handle };
    i64 err = tk_rt_hand(draw, values, shapes, 1);
    c->ink = on;
    s->live = false;                    /* if draw kept it, it can't be drawn into again */
    tk_rt_release(scene);
    foundry_2d();
    return err;
}

/* A mesh drawn into the scene, sent to the GPU the first time. */
void tinker_drawMesh(struct tk_handle *scene, struct tk_handle *mesh, double x, double y, double z, double yaw,
                     double pitch, double scale, struct tk_handle *texture, i64 smooth)
{
    const struct scene *s = scene->c;
    if (!s->live)
        tk_rt_stop_here(TK_STOP_NOT_IN_3D);
    struct mesh *m = mesh->c;
    if (!m->count)
        return;
    if (!m->sent) {
        if (foundry_new_mesh(m->corners, m->count, m->triangles, m->triangle_count, &m->m) != GS_OK)
            tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
        m->sent = true;
    }
    const foundry_kept *k = NULL;
    if (texture) {
        struct sprite *t = texture->c;
        if (!t->dots)
            return;                     /* an empty sprite: nothing to lay on it */
        if (!kept_on_gpu(t))
            tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
        k = &t->k;
    }
    foundry_place p;
    foundry_place_at(&p, (float)x, (float)y, (float)z, radians(yaw), radians(pitch), (float)scale);
    foundry_smooth_3d(smooth != 0);
    foundry_draw_mesh(&m->m, &p, k);
    foundry_smooth_3d(false);
}
