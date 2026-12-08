/* The window server on the GPU: see gpu.h. */

#include "gs.h"
#include "ink.h"
#include "foundry.h"
#include "gpu.h"

#define WINDOWS 32                       /* windowserver.c's MAX_WINDOWS */

/* A picture made from (part of) a share. */
struct pic {
    int id;                              /* 0: none */
    int share;
    u32 offset, w, h;
};

struct area { i32 x0, y0, x1, y1; };     /* empty when x0 >= x1 */

static bool ready, failed;
static struct gs_screen_info scr;
static u32 stride;                       /* dots a row, in the screen-sized pictures */

static struct gs_share_info target_s, overlay_s, backdrop_s, atlas_s;
static int target, overlay, backdrop;
static struct gs_share_info peek_s;
static int peek_pic;
static u32 peek_width, peek_height, peek_key;
static u32 backdrop_version;
static bool backdrop_up;                 /* the backdrop picture has the desktop picture */
static struct gs_rect overlay_area;      /* where wsgpu_overlay is drawing */
static u32 overlay_rows;                 /* how tall the overlay is now: 0 to the screen's */
static u64 overlay_used_at;              /* when menus or the peek last used it */
#define OVERLAY_REST_MS 5000

/* Each window's two insides, the areas of each changed since uploaded,
 * and its chrome (frame and glow) in the atlas. */
static struct {
    struct pic inside[2];
    struct area dirty[2];
    struct pic chrome;
    u32 key;
    bool drawing;                        /* a canvas was handed out */
} win[WINDOWS];
static ink_canvas canvas;
static u64 atlas_used;                   /* bytes of the atlas handed out */

static struct pic drag;
static u32 drag_number;

static void grow(struct area *a, i32 x, i32 y, i32 w, i32 h)
{
    if (w <= 0 || h <= 0)
        return;
    if (a->x0 >= a->x1) {
        *a = (struct area){ x, y, x + w, y + h };
        return;
    }
    if (x < a->x0) a->x0 = x;
    if (y < a->y0) a->y0 = y;
    if (x + w > a->x1) a->x1 = x + w;
    if (y + h > a->y1) a->y1 = y + h;
}

static void drop(struct pic *p)
{
    if (p->id > 0)
        foundry_drop(p->id);
    *p = (struct pic){ 0 };
}

/* A picture of a share, made if it isn't already; false if it can't be. */
static bool make(struct pic *p, int share, u32 offset, u32 w, u32 h, u32 format, u32 use)
{
    if (p->id > 0 && p->share == share && p->offset == offset && p->w == w && p->h == h)
        return true;
    drop(p);
    int id = foundry_new_picture(share, offset, w, h, w * 4, format, use);
    if (id <= 0) {
        if (!failed)
            printf(C_GREY "  [windowserver] GPU picture %u x %u: %s" C_RESET "\n", w, h,
                   gs_error_text(id));
        failed = true;
        return false;
    }
    *p = (struct pic){ id, share, offset, w, h };
    return true;
}

static void forget_share(struct gs_share_info *s, int *pic)
{
    if (*pic > 0)
        foundry_drop(*pic);
    *pic = 0;
    if (s->number > 0)
        gs_share_drop(s->number);
    *s = (struct gs_share_info){ 0 };
}

void wsgpu_stop(void)
{
    for (int i = 0; i < WINDOWS; i++)
        wsgpu_forget(i);
    drop(&drag);
    forget_share(&target_s, &target);
    forget_share(&overlay_s, &overlay);
    overlay_rows = 0;
    forget_share(&backdrop_s, &backdrop);
    forget_share(&peek_s, &peek_pic);
    peek_width = peek_height = peek_key = 0;
    int none = 0;
    forget_share(&atlas_s, &none);       /* its pictures are the chromes, dropped above */
    atlas_used = 0;
    backdrop_up = false;
    ready = false;
}

static bool screen_picture(struct gs_share_info *s, int *pic, u64 bytes, u32 format, u32 use)
{
    if (gs_share_make(bytes, s) < 0) {
        *s = (struct gs_share_info){ 0 };
        return false;
    }
    *pic = foundry_new_picture(s->number, 0, scr.width, scr.height, stride * 4, format, use);
    return *pic > 0;
}

bool wsgpu_start(const struct gs_screen_info *screen)
{
    if (ready && screen->width == scr.width && screen->height == scr.height)
        return true;
    wsgpu_stop();
    failed = false;
    if (foundry_start() != GS_OK)
        return false;
    scr = *screen;
    stride = scr.width;
    u64 bytes = (u64)scr.width * scr.height * 4;
    if (!screen_picture(&target_s, &target, bytes, GS_GPU_BGRX, GS_GPU_DRAW_INTO | GS_GPU_DRAW_FROM)) {
        wsgpu_stop();
        return false;
    }
    /* The atlas: room for every window's frame and glow. Two screens'
     * worth: with one, a few big windows overfill it and it starts again
     * every frame, which makes dragging jerky (tried 8 Dec 2026). */
    u64 atlas = bytes * 2 > GS_SHARE_MAX ? GS_SHARE_MAX : bytes * 2;
    if (gs_share_make(atlas, &atlas_s) < 0) {
        atlas_s = (struct gs_share_info){ 0 };
        wsgpu_stop();
        return false;
    }
    ready = true;                        /* the overlay comes when it's first drawn */
    return true;
}

bool wsgpu_failed(void)
{
    return failed;
}

void wsgpu_changed(int i, i32 x, i32 y, i32 w, i32 h)
{
    if (i < 0 || i >= WINDOWS)
        return;
    for (int k = 0; k < 2; k++)
        if (win[i].inside[k].id > 0)
            grow(&win[i].dirty[k], x, y, w, h);
}

void wsgpu_forget(int i)
{
    if (i < 0 || i >= WINDOWS)
        return;
    for (int k = 0; k < 2; k++) {
        drop(&win[i].inside[k]);
        win[i].dirty[k] = (struct area){ 0 };
    }
    drop(&win[i].chrome);
    win[i].key = 0;
}

void wsgpu_forget_picture(int i, int k)
{
    if (i < 0 || i >= WINDOWS || k < 0 || k > 1)
        return;
    drop(&win[i].inside[k]);
    win[i].dirty[k] = (struct area){ 0 };
}

/* ---- A frame ---- */

void wsgpu_begin(const u32 *dots, u32 version, u32 colour)
{
    foundry_frame(target);
    struct gs_rect all = { 0, 0, scr.width, scr.height };
    if (!dots) {
        if (wsgpu_backdrop_kept(version))
            foundry_picture(backdrop, NULL, &all, 1.0f);
        else
            foundry_fill(&all, colour | 0xff000000u);
        return;
    }
    if (!backdrop_up || version != backdrop_version) {
        if (!backdrop_s.number &&
            !screen_picture(&backdrop_s, &backdrop, (u64)scr.width * scr.height * 4, GS_GPU_BGRX,
                            GS_GPU_DRAW_FROM)) {
            failed = true;
            return;
        }
        memcpy((void *)backdrop_s.address, dots, (u64)scr.width * scr.height * 4);
        foundry_upload(backdrop, NULL);
        backdrop_version = version;
        backdrop_up = true;
    }
    foundry_picture(backdrop, NULL, &all, 1.0f);
}

bool wsgpu_backdrop_kept(u32 version)
{
    return backdrop_up && version == backdrop_version;
}

void wsgpu_inside(int i, int k, int share, u32 pw, u32 ph, const struct gs_rect *to,
                  u32 top_radius, u32 bottom_radius, bool premultiplied, u32 panel)
{
    if (i < 0 || i >= WINDOWS || k < 0 || k > 1 || !pw || !ph)
        return;
    struct pic *p = &win[i].inside[k];
    bool fresh = p->id <= 0 || p->share != share || p->w != pw || p->h != ph;
    if (!make(p, share, 0, pw, ph, premultiplied ? GS_GPU_BGRA : GS_GPU_BGRX, GS_GPU_DRAW_FROM))
        return;
    struct area *d = &win[i].dirty[k];
    if (fresh) {
        foundry_upload(p->id, NULL);
    } else if (d->x0 < d->x1) {
        i32 x0 = d->x0 < 0 ? 0 : d->x0, y0 = d->y0 < 0 ? 0 : d->y0;
        if (x0 < d->x1 && y0 < d->y1) {
            struct gs_rect r = { (u32)x0, (u32)y0, (u32)(d->x1 - x0), (u32)(d->y1 - y0) };
            foundry_upload(p->id, &r);   /* the kernel keeps it inside the picture */
        }
    }
    *d = (struct area){ 0 };

    /* While a resize catches up the picture may be smaller than the
     * inside: the window's colour shows round it. */
    u32 w = pw < to->width ? pw : to->width, h = ph < to->height ? ph : to->height;
    if (w < to->width || h < to->height)
        foundry_fill(to, panel | 0xff000000u);
    struct gs_rect from = { 0, 0, w, h }, at = { to->x, to->y, w, h };
    if (premultiplied)
        foundry_premultiplied(true);
    foundry_picture_rounded(p->id, &from, &at, 1.0f, top_radius,
                            h == to->height ? bottom_radius : 0);
    if (premultiplied)
        foundry_premultiplied(false);
}

ink_canvas *wsgpu_chrome(int i, u32 key, const struct gs_rect *area)
{
    if (i < 0 || i >= WINDOWS || !area->width || !area->height)
        return NULL;
    struct pic *c = &win[i].chrome;
    if (c->id > 0 && win[i].key == key && c->w == area->width && c->h == area->height)
        return NULL;                     /* kept */
    u64 bytes = (u64)area->width * area->height * 4;
    if (c->id <= 0 || c->w != area->width || c->h != area->height) {
        /* A new place in the atlas; when it's full, start it again (the
         * others are drawn again as they come). */
        drop(c);
        if (atlas_used + bytes > atlas_s.bytes) {
            for (int j = 0; j < WINDOWS; j++)
                drop(&win[j].chrome);
            atlas_used = 0;
            if (bytes > atlas_s.bytes) {
                failed = true;
                return NULL;
            }
        }
        if (!make(c, atlas_s.number, (u32)atlas_used, area->width, area->height, GS_GPU_BGRA,
                  GS_GPU_DRAW_FROM))
            return NULL;
        atlas_used += (bytes + 63) & ~63ull;
    }
    u32 *dots = (u32 *)(atlas_s.address + c->offset);
    memset(dots, 0, bytes);
    ink_canvas_init(&canvas, dots, (int)area->width, (int)area->height, (int)area->width, (int)scr.scale);
    win[i].key = key;
    win[i].drawing = true;
    return &canvas;
}

void wsgpu_chrome_drawn(int i)
{
    if (i < 0 || i >= WINDOWS || !win[i].drawing)
        return;
    win[i].drawing = false;
    foundry_upload(win[i].chrome.id, NULL);
}

/* The area is passed each time, so a moved window needs nothing drawn again. */
void wsgpu_chrome_draw(int i, const struct gs_rect *area)
{
    if (i < 0 || i >= WINDOWS || win[i].chrome.id <= 0)
        return;
    foundry_premultiplied(true);
    foundry_picture(win[i].chrome.id, NULL, area, 1.0f);
    foundry_premultiplied(false);
}

/* The overlay made `rows` tall, keeping what's drawn in the rows both
 * have. False if it can't be: the old one stays. */
static bool overlay_rows_to(u32 rows)
{
    struct gs_share_info s;
    if (gs_share_make((u64)stride * rows * 4, &s) < 0)
        return false;
    int pic = foundry_new_picture(s.number, 0, scr.width, rows, stride * 4, GS_GPU_BGRA,
                                  GS_GPU_DRAW_FROM);
    if (pic <= 0) {
        forget_share(&s, &pic);
        return false;
    }
    u32 keep = rows < overlay_rows ? rows : overlay_rows;
    if (keep)
        memcpy((void *)s.address, (const void *)overlay_s.address, (u64)stride * keep * 4);
    forget_share(&overlay_s, &overlay);
    overlay_s = s;
    overlay = pic;
    overlay_rows = rows;
    foundry_upload(overlay, NULL);
    return true;
}

u64 wsgpu_overlay_rest(u32 rows, u64 now)
{
    if (!ready || !rows) {
        overlay_used_at = now;
        return GS_FOREVER;
    }
    if (overlay_rows <= rows)
        return GS_FOREVER;
    if (now - overlay_used_at >= OVERLAY_REST_MS) {
        overlay_rows_to(rows);           /* if it can't, it stays as it is */
        return GS_FOREVER;
    }
    return overlay_used_at + OVERLAY_REST_MS - now;
}

ink_canvas *wsgpu_overlay(const struct gs_rect *area)
{
    if (area->y + area->height > overlay_rows && !overlay_rows_to(scr.height)) {
        failed = true;                   /* drawn with the CPU instead */
        overlay_area = (struct gs_rect){ 0 };
        static u32 none;
        ink_canvas_init(&canvas, &none, 0, 0, 0, (int)scr.scale);
        return &canvas;
    }
    overlay_area = *area;
    u32 *dots = (u32 *)overlay_s.address + (u64)area->y * stride + area->x;
    for (u32 y = 0; y < area->height; y++)
        memset(dots + (u64)y * stride, 0, (u64)area->width * 4);
    ink_canvas_init(&canvas, dots, (int)area->width, (int)area->height, (int)stride, (int)scr.scale);
    return &canvas;
}

void wsgpu_overlay_drawn(void)
{
    if (overlay_area.width && overlay_area.height)
        foundry_upload(overlay, &overlay_area);
    overlay_area = (struct gs_rect){ 0 };
}

void wsgpu_drag(u32 number, int share, u32 offset, u32 w, u32 h, i32 x, i32 y)
{
    if (share <= 0 || !w || !h) {
        drop(&drag);
        return;
    }
    if (number != drag_number)
        drop(&drag);                     /* a new drag, even if its share's number is the same */
    bool fresh = drag.id <= 0;
    if (!make(&drag, share, offset, w, h, GS_GPU_BGRA, GS_GPU_DRAW_FROM))
        return;
    drag_number = number;
    if (fresh)
        foundry_upload(drag.id, NULL);
    struct gs_rect to = { (u32)x, (u32)y, w, h };      /* may hang off the screen */
    foundry_premultiplied(true);
    foundry_picture(drag.id, NULL, &to, 1.0f);
    foundry_premultiplied(false);
}

void wsgpu_overlay_draw(void)
{
    if (!overlay_rows)
        return;
    struct gs_rect all = { 0, 0, scr.width, overlay_rows };
    foundry_premultiplied(true);
    foundry_picture(overlay, NULL, &all, 1.0f);
    foundry_premultiplied(false);
}

ink_canvas *wsgpu_peek(u32 width, u32 height, u32 key)
{
    if (!peek_pic || width != peek_width || height != peek_height) {
        forget_share(&peek_s, &peek_pic);
        peek_key = 0;
        if (gs_share_make((u64)width * height * 4, &peek_s) < 0) {
            peek_s = (struct gs_share_info){ 0 };
            failed = true;
            return NULL;
        }
        peek_pic = foundry_new_picture(peek_s.number, 0, width, height, width * 4,
                                       GS_GPU_BGRA, GS_GPU_DRAW_FROM);
        if (peek_pic <= 0) {
            peek_pic = 0;
            failed = true;
            return NULL;
        }
        peek_width = width;
        peek_height = height;
    }
    if (peek_key == key)
        return NULL;
    peek_key = key;
    memset((void *)peek_s.address, 0, (u64)width * height * 4);
    ink_canvas_init(&canvas, (u32 *)peek_s.address, (int)width, (int)height,
                    (int)width, (int)scr.scale);
    return &canvas;
}

void wsgpu_peek_drawn(void)
{
    if (peek_pic > 0)
        foundry_upload(peek_pic, NULL);
}

void wsgpu_peek_draw(u32 offset)
{
    if (peek_pic <= 0 || offset >= peek_height)
        return;
    struct gs_rect from = { 0, offset, peek_width, peek_height - offset };
    struct gs_rect to = { 0, 0, peek_width, peek_height - offset };
    foundry_premultiplied(true);
    foundry_picture(peek_pic, &from, &to, 1.0f);
    foundry_premultiplied(false);
}

bool wsgpu_end(const struct gs_rect *show)
{
    if (foundry_frame_done() != GS_OK)
        failed = true;
    if (failed)
        return false;
    return gs_gpu_show(target, show) == GS_OK;
}
