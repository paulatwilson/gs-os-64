/* The Toolbox: games drawing with the GPU (toolbox.h, "Games";
 * docs/gpu-spec.md, step 4).
 *
 * A window with a GPU painter gets two GPU pictures made of its own two
 * pictures' shares, before its first show and again after each resize.
 * The window server, making its picture of the same share, borrows ours
 * (gs_api.h, "Lending"), so a frame goes from the GPU to the screen with
 * no copy through memory.
 *
 * Layers. Each layer is a share the size of the window, a GPU picture of
 * it, and a grid of 64-dot tiles with a few flags each:
 *   MARKED  drawn into this frame (tb_layer_changed)
 *   DRAWN   drawn into last frame: cleared at the next frame's start
 *   SEND    may differ from the GPU's copy: looked at in tb_draw_layer
 * A redrawn layer keeps a hash of each tile as the GPU has it, so a tile
 * drawn again exactly as before (a panel whose numbers didn't change) is
 * not sent. Tiles to send are joined into rectangles along each row of
 * tiles, and rows with the same rectangle are joined again, so a big
 * change is a few uploads and a small one costs a tile or two.
 *
 * Scrolling layers (TB_LAYER_SCROLL) are different: a picture the size
 * of the view that wraps round, a window onto a much bigger picture (a
 * map), in that picture's own dots ("world" dots). A world dot (x, y)
 * lives at (x mod width, y mod height), so when the view moves, the
 * dots still in view stay where they are and only the strips that came
 * into view are drawn (into the room the strips that left it freed),
 * then sent. The GPU draws the view in up to four pieces, split where
 * it wraps. No tiles: the parts to draw are rectangles (`todo`). */

#include "tb_private.h"
#include "ink.h"
#include "foundry.h"
#include "windowserver.h"

#define TILE 64
enum { MARKED = 1, DRAWN = 2, SEND = 4 };

struct tb_layer {
    tb_layer *next;
    tb_window *window;
    int flags;                      /* TB_LAYER_ */
    int share, pic;                 /* 0 until the first frame */
    u32 *dots;
    u32 width, height, scale;
    u32 tx, ty;                     /* tiles across and down */
    u8 *tile;                       /* MARKED, DRAWN, SEND */
    u64 *sent;                      /* redrawn layers: each tile's hash, as the GPU has it */
    ink_canvas canvas;
    /* Scrolling layers */
    struct gs_rect view;            /* where on the window */
    i32 sx, sy;                     /* the world dot at the view's top left */
    bool whole;                     /* the ring holds the view (but for `todo`) */
    struct wrect { i32 x, y, w, h; } todo[16];   /* world parts still to draw */
    int ntodo;
    struct gs_rect drawing;         /* the part handed out last, in the ring: sent next */
};

static int started = -1;            /* Foundry: -1 not tried, 0 no, 1 yes */
static u32 painting_scale;          /* the frame being painted: its dots per point */
static const tb_window *painting;   /* the window being painted now (NULL between frames) */
static u32 painting_width, painting_height;

static bool start(void)
{
    if (started < 0)
        started = foundry_start() == GS_OK;
    return started == 1;
}

bool tb_set_gpu_painter(tb_window *w, void (*paint)(const struct tb_gpu_frame *f))
{
    if (!w || !tbx_graphics || !start())
        return false;
    w->gpu_paint = paint;
    tb_redraw_window(w);
    return true;
}

/* ---- Frames (tb_want_frames) ---- */

enum { FRAME_IDLE_MS = 100 };       /* a frame not answered: asked again this often */

bool tb_want_frames(tb_window *w, bool on)
{
    if (!w || !tbx_graphics)
        return false;
    w->want_frames = on;
    w->frame_due = on;              /* the first as soon as a picture is free */
    return true;
}

bool tbgpu_frame(struct tb_event *e, u64 now, u64 *wait)
{
    *wait = TB_FOREVER;
    for (tb_window *w = tbw_back(); w; w = w->next) {
        if (!w->want_frames || !w->shown || !tbg_frame_free(w))
            continue;               /* a frame on its way: its picture coming back asks */
        if (w->frame_due || now - w->frame_at >= FRAME_IDLE_MS) {
            w->frame_due = false;
            w->frame_at = now;
            e->kind = TB_EVENT_FRAME;
            e->window = w;
            return true;
        }
        u64 left = w->frame_at + FRAME_IDLE_MS - now;
        if (left < *wait)
            *wait = left;
    }
    return false;
}

bool tbgpu_wanted(const tb_window *w)
{
    return w && w->gpu_paint && started == 1;
}

bool tb_window_on_gpu(const tb_window *w)
{
    return tbgpu_wanted(w) && tbg_on_gpu(w);
}

/* ---- The window's own pictures ---- */

void tbgpu_window_made(struct gs_window *gw, int pic[2])
{
    for (int k = 0; k < 2; k++) {
        int p = foundry_new_picture(gw->shares[k], 0, gw->width, gw->height, gw->width * 4,
                                    GS_GPU_BGRX, GS_GPU_DRAW_INTO | GS_GPU_DRAW_FROM);
        pic[k] = p > 0 ? p : 0;
    }
}

void tbgpu_window_gone(int pic[2])
{
    for (int k = 0; k < 2; k++) {
        if (pic[k] > 0)
            foundry_drop(pic[k]);  /* the window server may still show it: it's let go after */
        pic[k] = 0;
    }
}

/* ---- Layers ---- */

/* A tile's hash: four lanes, so the multiplies overlap. */
static u64 hash_tile(const tb_layer *l, u32 tx, u32 ty)
{
    u32 x0 = tx * TILE, y0 = ty * TILE;
    u32 w = l->width - x0 < TILE ? l->width - x0 : TILE, h = l->height - y0 < TILE ? l->height - y0 : TILE;
    u64 a = 0x9e3779b97f4a7c15ull, b = 0xc2b2ae3d27d4eb4full, c = 0x165667b19e3779f9ull, d = 0x27d4eb2f165667c5ull;
    const u64 K = 0xff51afd7ed558ccdull;
    for (u32 y = 0; y < h; y++) {
        const u32 *row = l->dots + (usize)(y0 + y) * l->width + x0;
        u32 i = 0;
        for (; i + 8 <= w; i += 8) {
            u64 q[4];
            memcpy(q, row + i, sizeof q);
            a = (a ^ q[0]) * K;
            b = (b ^ q[1]) * K;
            c = (c ^ q[2]) * K;
            d = (d ^ q[3]) * K;
        }
        for (; i < w; i++)
            a = (a ^ row[i]) * K;
        b ^= y;
    }
    return a ^ (b >> 7) ^ (c << 13) ^ (d >> 29) ^ ((u64)tx << 32 | ty);
}

static void free_parts(tb_layer *l)
{
    if (l->pic > 0)
        foundry_drop(l->pic);
    if (l->share > 0)
        gs_share_drop(l->share);
    free(l->tile);
    free(l->sent);
    l->pic = l->share = 0;
    l->dots = NULL;
    l->tile = NULL;
    l->sent = NULL;
    l->width = l->height = 0;
}

/* Sized to the window: made (clear) the first time and at each new size. */
static bool fit_layer(tb_layer *l, u32 width, u32 height, u32 scale)
{
    if (l->dots && l->width == width && l->height == height && l->scale == scale)
        return true;
    free_parts(l);
    struct gs_share_info info;
    if (gs_share_make((usize)width * height * 4, &info) < 0)
        return false;
    l->share = info.number;
    l->dots = (u32 *)info.address;     /* fresh shares are clear */
    l->width = width;
    l->height = height;
    l->scale = scale;
    l->tx = (width + TILE - 1) / TILE;
    l->ty = (height + TILE - 1) / TILE;
    l->tile = calloc((usize)l->tx * l->ty, 1);
    l->sent = (l->flags & (TB_LAYER_KEPT | TB_LAYER_SCROLL)) ? NULL : malloc((usize)l->tx * l->ty * sizeof(u64));
    l->pic = foundry_new_picture(l->share, 0, width, height, width * 4,
                                 (l->flags & TB_LAYER_SOLID) ? GS_GPU_BGRX : GS_GPU_BGRA, GS_GPU_DRAW_FROM);
    if (!l->tile || (!(l->flags & (TB_LAYER_KEPT | TB_LAYER_SCROLL)) && !l->sent) || l->pic <= 0) {
        free_parts(l);
        return false;
    }
    /* The GPU's copy starts unknown: all of it goes with the first draw. */
    for (u32 t = 0; t < l->tx * l->ty; t++) {
        l->tile[t] = SEND;
        if (l->sent)
            l->sent[t] = ~hash_tile(l, t % l->tx, t / l->tx);   /* never equal: sent */
    }
    ink_canvas_init(&l->canvas, l->dots, (int)width, (int)height, (int)width, (int)scale);
    return true;
}

/* A window-sized layer made (or first drawn) during its window's frame:
 * made then, so it can be drawn in that frame. False: it has no dots. */
static bool ready(tb_layer *l)
{
    if (!l->dots && !(l->flags & TB_LAYER_SCROLL) && painting == l->window)
        fit_layer(l, painting_width, painting_height, painting_scale);
    return l->dots != NULL;
}

tb_layer *tb_new_layer(tb_window *w, int flags)
{
    if (!w)
        return NULL;
    tb_layer *l = calloc(1, sizeof(*l));
    if (!l)
        return NULL;
    l->window = w;
    l->flags = flags;
    l->next = w->layers;
    w->layers = l;
    return l;
}

void tb_dispose_layer(tb_layer *l)
{
    if (!l)
        return;
    for (tb_layer **p = &l->window->layers; *p; p = &(*p)->next)
        if (*p == l) {
            *p = l->next;
            break;
        }
    free_parts(l);
    free(l);
}

void tbgpu_forget(tb_window *w)
{
    while (w->layers)
        tb_dispose_layer(w->layers);
}

struct ink_canvas *tb_layer_canvas(tb_layer *l)
{
    return l && !(l->flags & TB_LAYER_SCROLL) && ready(l) ? &l->canvas : NULL;
}

static void scroll_todo(tb_layer *l, i32 x, i32 y, i32 w, i32 h);

void tb_layer_changed(tb_layer *l, i32 x, i32 y, i32 width, i32 height)
{
    if (!l || width <= 0 || height <= 0 || !ready(l))
        return;
    if (l->flags & TB_LAYER_SCROLL) {   /* on the window: into world dots */
        scroll_todo(l, x - (i32)l->view.x + l->sx, y - (i32)l->view.y + l->sy, width, height);
        return;
    }
    i64 x0 = x, y0 = y, x1 = x0 + width, y1 = y0 + height;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > l->width) x1 = l->width;
    if (y1 > l->height) y1 = l->height;
    if (x0 >= x1 || y0 >= y1)
        return;
    for (u32 ty = (u32)y0 / TILE; ty <= (u32)(y1 - 1) / TILE; ty++)
        for (u32 tx = (u32)x0 / TILE; tx <= (u32)(x1 - 1) / TILE; tx++)
            l->tile[ty * l->tx + tx] |= MARKED | SEND;
}

/* A redrawn layer, at the frame's start: clear every tile drawn last frame
 * (and any marked but never drawn). */
static void clear_drawn(tb_layer *l)
{
    for (u32 ty = 0; ty < l->ty; ty++) {
        u32 y0 = ty * TILE, h = l->height - y0 < TILE ? l->height - y0 : TILE;
        for (u32 tx = 0; tx < l->tx; tx++) {
            u8 *t = &l->tile[ty * l->tx + tx];
            if (!(*t & (MARKED | DRAWN)))
                continue;
            /* A run of tiles to clear, in one go along each dot row. */
            u32 run = 1;
            while (tx + run < l->tx && (t[run] & (MARKED | DRAWN)))
                run++;
            u32 x0 = tx * TILE, x1 = (tx + run) * TILE < l->width ? (tx + run) * TILE : l->width;
            for (u32 y = y0; y < y0 + h; y++)
                memset(l->dots + (usize)y * l->width + x0, 0, (usize)(x1 - x0) * 4);
            for (u32 k = 0; k < run; k++)
                t[k] = (u8)((t[k] & ~(MARKED | DRAWN)) | SEND);
            tx += run - 1;
        }
    }
}

/* Send the tiles that need it, joined into rectangles. */
static void send(tb_layer *l)
{
    bool redrawn = !(l->flags & TB_LAYER_KEPT);
    /* First decide which tiles really go: a redrawn tile that's the same
     * as the GPU's copy doesn't. */
    for (u32 t = 0; t < l->tx * l->ty; t++) {
        u8 *f = &l->tile[t];
        if (!(*f & SEND))
            continue;
        if (redrawn) {
            u64 h = hash_tile(l, t % l->tx, t / l->tx);
            if (h == l->sent[t])
                *f &= (u8)~SEND;
            else
                l->sent[t] = h;
        }
    }
    /* Runs along each row of tiles; a run the same as one in the row
     * above makes that one taller instead. */
    struct gs_rect open[64];
    int nopen = 0;
    for (u32 ty = 0; ty <= l->ty; ty++) {
        struct gs_rect row[64];
        int nrow = 0;
        for (u32 tx = 0; ty < l->ty && tx < l->tx; tx++) {
            if (!(l->tile[ty * l->tx + tx] & SEND))
                continue;
            u32 run = 1;
            while (tx + run < l->tx && (l->tile[ty * l->tx + tx + run] & SEND))
                run++;
            for (u32 k = 0; k < run; k++)
                l->tile[ty * l->tx + tx + k] &= (u8)~SEND;
            u32 x0 = tx * TILE, x1 = (tx + run) * TILE < l->width ? (tx + run) * TILE : l->width;
            u32 y0 = ty * TILE, y1 = (ty + 1) * TILE < l->height ? (ty + 1) * TILE : l->height;
            if (nrow == 64) {           /* very ragged: one run to the row's end */
                row[63].width = x1 - row[63].x;
            } else {
                row[nrow++] = (struct gs_rect){ x0, y0, x1 - x0, y1 - y0 };
            }
            tx += run - 1;
        }
        /* Carry on the open rectangles this row continues; send the rest. */
        int keep = 0;
        for (int i = 0; i < nopen; i++) {
            bool goes_on = false;
            for (int j = 0; j < nrow; j++)
                if (row[j].width && row[j].x == open[i].x && row[j].width == open[i].width) {
                    open[i].height += row[j].height;
                    row[j].width = 0;   /* taken */
                    goes_on = true;
                    break;
                }
            if (goes_on)
                open[keep++] = open[i];
            else
                foundry_upload(l->pic, &open[i]);
        }
        nopen = keep;
        for (int j = 0; j < nrow; j++)
            if (row[j].width) {
                if (nopen == 64)
                    foundry_upload(l->pic, &row[j]);
                else
                    open[nopen++] = row[j];
            }
    }
}

static void draw_scroll(tb_layer *l, float opacity);

void tb_draw_layer(tb_layer *l, float opacity)
{
    if (!l || !ready(l))
        return;
    if (l->flags & TB_LAYER_SCROLL) {
        draw_scroll(l, opacity);
        return;
    }
    send(l);
    if (!(l->flags & TB_LAYER_KEPT))
        for (u32 t = 0; t < l->tx * l->ty; t++)
            if (l->tile[t] & MARKED)
                l->tile[t] = (u8)((l->tile[t] & ~MARKED) | DRAWN);
    struct gs_rect all = { 0, 0, l->width, l->height };
    foundry_premultiplied(!(l->flags & TB_LAYER_SOLID));   /* Ink drew on clear dots */
    foundry_picture(l->pic, NULL, &all, opacity);
    foundry_premultiplied(false);
}

/* ---- Scrolling layers ---- */

static i32 wrap(i32 v, u32 n)
{
    i32 m = v % (i32)n;
    return m < 0 ? m + (i32)n : m;
}

/* Add a world rectangle to draw, cut to the view. Too many: all of it. */
static void scroll_todo(tb_layer *l, i32 x, i32 y, i32 w, i32 h)
{
    i32 x0 = x > l->sx ? x : l->sx, y0 = y > l->sy ? y : l->sy;
    i32 x1 = x + w < l->sx + (i32)l->width ? x + w : l->sx + (i32)l->width;
    i32 y1 = y + h < l->sy + (i32)l->height ? y + h : l->sy + (i32)l->height;
    if (x0 >= x1 || y0 >= y1)
        return;
    if (l->ntodo == 16) {
        l->ntodo = 0;
        x0 = l->sx; y0 = l->sy; x1 = x0 + (i32)l->width; y1 = y0 + (i32)l->height;
    }
    l->todo[l->ntodo++] = (struct wrect){ x0, y0, x1 - x0, y1 - y0 };
}

bool tb_scroll_layer(tb_layer *l, const struct gs_rect *view, i32 x, i32 y)
{
    if (!l || !view || !(l->flags & TB_LAYER_SCROLL) || !view->width || !view->height || !tbgpu_wanted(l->window))
        return false;
    u32 scale = painting_scale ? painting_scale : 1;
    if (!l->dots || l->width != view->width || l->height != view->height || l->scale != scale) {
        if (!fit_layer(l, view->width, view->height, scale))
            return false;
        l->whole = false;
    }
    l->view = *view;
    i32 dx = x - l->sx, dy = y - l->sy;
    l->sx = x;
    l->sy = y;
    if (!l->whole || dx >= (i32)l->width || -dx >= (i32)l->width || dy >= (i32)l->height || -dy >= (i32)l->height) {
        l->ntodo = 0;
        scroll_todo(l, x, y, (i32)l->width, (i32)l->height);
        l->whole = true;
        return true;
    }
    /* Parts not yet drawn stay (cut to the new view); then the strips that came in. */
    int n = l->ntodo;
    l->ntodo = 0;
    struct wrect old[16];
    memcpy(old, l->todo, sizeof old);
    for (int i = 0; i < n; i++)
        scroll_todo(l, old[i].x, old[i].y, old[i].w, old[i].h);
    if (dx > 0) scroll_todo(l, x + (i32)l->width - dx, y, dx, (i32)l->height);
    if (dx < 0) scroll_todo(l, x, y, -dx, (i32)l->height);
    if (dy > 0) scroll_todo(l, x, y + (i32)l->height - dy, (i32)l->width, dy);
    if (dy < 0) scroll_todo(l, x, y, (i32)l->width, -dy);
    return true;
}

/* Send the part handed out last, now it's drawn. */
static void send_drawing(tb_layer *l)
{
    if (l->drawing.width)
        foundry_upload(l->pic, &l->drawing);
    l->drawing.width = 0;
}

bool tb_layer_part(tb_layer *l, struct tb_layer_part *p)
{
    if (!l || !p || !(l->flags & TB_LAYER_SCROLL) || !l->dots)
        return false;
    send_drawing(l);
    if (!l->ntodo)
        return false;
    struct wrect r = l->todo[--l->ntodo];
    /* Only as far as the ring's edge: the rest is another part. */
    i32 rx = wrap(r.x, l->width), ry = wrap(r.y, l->height);
    if (rx + r.w > (i32)l->width) {
        i32 w = (i32)l->width - rx;
        l->todo[l->ntodo++] = (struct wrect){ r.x + w, r.y, r.w - w, r.h };
        r.w = w;
    }
    if (ry + r.h > (i32)l->height) {
        i32 h = (i32)l->height - ry;
        l->todo[l->ntodo++] = (struct wrect){ r.x, r.y + h, r.w, r.h - h };   /* at most 3 more: there's room */
        r.h = h;
    }
    p->x = r.x;
    p->y = r.y;
    p->width = (u32)r.w;
    p->height = (u32)r.h;
    /* Handed out clear: the ring still holds what was there before. */
    for (i32 j = 0; j < r.h; j++)
        memset(l->dots + (usize)(ry + j) * l->width + rx, 0, (usize)r.w * 4);
    ink_canvas_init(&l->canvas, l->dots + (usize)ry * l->width + rx, r.w, r.h, (int)l->width, (int)l->scale);
    p->canvas = &l->canvas;
    l->drawing = (struct gs_rect){ (u32)rx, (u32)ry, (u32)r.w, (u32)r.h };
    return true;
}

static void draw_scroll(tb_layer *l, float opacity)
{
    send_drawing(l);
    u32 rx = (u32)wrap(l->sx, l->width), ry = (u32)wrap(l->sy, l->height);
    u32 xs[2][2] = { { rx, l->width - rx }, { 0, rx } };      /* ring x, width: before and after the wrap */
    u32 ys[2][2] = { { ry, l->height - ry }, { 0, ry } };
    foundry_premultiplied(!(l->flags & TB_LAYER_SOLID));
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            if (!xs[i][1] || !ys[j][1])
                continue;
            struct gs_rect from = { xs[i][0], ys[j][0], xs[i][1], ys[j][1] };
            struct gs_rect to = { l->view.x + (i ? xs[0][1] : 0), l->view.y + (j ? ys[0][1] : 0), xs[i][1], ys[j][1] };
            foundry_picture(l->pic, &from, &to, opacity);
        }
    foundry_premultiplied(false);
}

/* ---- A frame ---- */

tb_window *tbgpu_painting_window(void)
{
    return (tb_window *)painting;
}

bool tbgpu_paint(tb_window *w, struct gs_window *gw, int pic)
{
    bool fresh = false;
    for (tb_layer *l = w->layers; l; l = l->next) {
        if (l->flags & TB_LAYER_SCROLL)
            continue;                   /* sized to its view: tb_scroll_layer */
        bool had = l->dots && l->width == gw->width && l->height == gw->height && l->scale == gw->scale;
        if (!fit_layer(l, gw->width, gw->height, gw->scale))
            return false;
        if (!had)
            fresh = true;
        else if (!(l->flags & TB_LAYER_KEPT))
            clear_drawn(l);
    }
    foundry_frame(pic);
    painting_scale = gw->scale;
    painting = w;
    painting_width = gw->width;
    painting_height = gw->height;
    foundry_premultiplied(false);
    foundry_smooth(false);
    ink_canvas ink;
    foundry_ink_canvas(&ink, gw->scale);
    ink.zoom = tbx_zoom;                /* Text Size, as the window's own canvas */
    struct tb_gpu_frame f = { gw->width, gw->height, gw->scale, fresh, &ink, w };
    memset(w->cursor_box, 0, sizeof(w->cursor_box));   /* drawn again if it's still there (cursor.c) */
    w->gpu_paint(&f);
    /* Its controls over the game's frame, as the Ink painter has them
     * under its own drawing on the CPU: a game with a text field and a
     * button (Little Code Person). Nothing to draw with none shown. */
    bool controls = false;
    for (tb_control *c = w->controls; c && !controls; c = c->next)
        controls = !c->hidden;
    if (controls) {
        tbgd_begin(&ink, false);
        tbw_paint_controls(w);
        tbgd_end(w == tb_front_window());
    }
    painting = NULL;
    return foundry_frame_done() == GS_OK;
}
