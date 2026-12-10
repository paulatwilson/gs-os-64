/* themetest: TEST ONLY, never on the real disk (tools/themespeed/gpu.sh
 * puts it on a throwaway one). The theme speed test inside GS/OS, on
 * the GPU (docs/theme-speed-test.md).
 *
 * A window's title bar, drawn on the GPU three ways, in the four title
 * bar styles (Retro, Soft, Keys, Bare):
 *
 *   code    Retro only: as draw_frame draws it today (windowserver.c)
 *   svg     from SVG pieces, through Ink's GPU engine every frame
 *   cached  the same pieces drawn into kept pictures once per scale,
 *           then drawn by the GPU (the middle stretched)
 *
 * GS/OS's clock counts whole milliseconds, so most times are for 100
 * title bars in one frame. Lines start "TT" so the runner can find them;
 * the last is "TT END".
 *
 * The SVG pieces come from themes.h, made by make_svgs.py. */

#include "gs.h"
#include "ink.h"
#include "foundry.h"
#include "themes.h"

#define TW 2400                    /* the target, in dots */
#define TH 1600
#define BARS 100

#define TITLE_H     28.0f
#define CORNER      8.0f
#define BOX         14.0f
#define BOX_IN      12.0f
#define BOX_TOP     8.0f
#define BOX_GAP     6.0f
#define TITLE_SIZE  12.0f
#define STRIPES_IN  34.0f
#define TITLE_BAR   INK_HEX(0x383848)
#define DIM_BOX     INK_HEX(0x6a6a80)
#define WHITE       INK_HEX(0xffffff)
#define GREY_TEXT   INK_HEX(0x8a8a96)
enum { HELD_NONE, HELD_CLOSE, HELD_FULL, HELD_ZOOM };

enum { P_LEFT, P_RIGHT, P_PLAIN, P_STRIPES,
       P_CLOSE, P_CLOSE_DOWN, P_CLOSE_BACK, P_FULL, P_FULL_DOWN, P_FULL_BACK,
       P_ZOOM, P_ZOOM_DOWN, P_ZOOM_BACK, PIECES };

struct style {
    const char *name;
    float slot, dx, dy, w, h;          /* each box: its slot in the bar, and its picture from the slot */
    bool striped;
    const char *const *svg;
    ink_picture *pic[PIECES];
    foundry_kept kept[PIECES];         /* the tiles kept one point wide */
    bool have_kept;
};
static struct style styles[] = {
    { "Retro", 14, -1, 7, 16, 16, true, retro_svg, {0}, {{0}}, false },
    { "Soft", 14, -1, 7, 16, 16, false, soft_svg, {0}, {{0}}, false },
    { "Keys", 20, 0, 6, 20, 16, false, keys_svg, {0}, {{0}}, false },
    { "Bare", 14, 0, 7, 14, 14, false, bare_svg, {0}, {{0}}, false },
};
#define STYLES 4

static ink_font *font;
static const char *title = "Untitled Document";
static int target;
static u32 *dots;
static const struct gs_rect whole_target = { 0, 0, TW, TH };

static float whole(float v) { return (float)(int)(v + 0.5f); }

static float piece_w(const struct style *st, int p) { return p <= P_RIGHT ? 8 : p <= P_STRIPES ? 32 : st->w; }
static float piece_h(const struct style *st, int p) { return p <= P_STRIPES ? TITLE_H : st->h; }

/* ---- Where things go: as draw_frame works it out ---- */
struct layout { float tx, tw, left_end, right_start, right_end; };
static struct layout lay_out(const struct style *st, float x, float fw)
{
    struct layout l;
    l.tw = font ? ink_text_width(font, TITLE_SIZE, title) : 0;
    if (l.tw > fw - 2 * STRIPES_IN - 20)
        l.tw = 0;
    l.tx = whole(x + (fw - l.tw) / 2);
    float right_in = STRIPES_IN + st->slot + BOX_GAP;
    l.left_end = l.tw > 0 ? l.tx - 10 : x + fw - right_in;
    l.right_start = l.tw > 0 ? l.tx + l.tw + 10 : l.left_end;
    l.right_end = x + fw - right_in;
    return l;
}

static void words(ink_canvas *c, struct layout *l, float y, bool front)
{
    if (l->tw > 0)
        ink_text(c, font, TITLE_SIZE, l->tx, y + 19, title, front ? WHITE : GREY_TEXT);
}

/* ---- code: draw_frame's title bar, copied ---- */
static void ring(ink_canvas *c, float x, float y, float w, float h, float r, float width, ink_colour colour)
{
    ink_path *outer = ink_new_path(), *inner = ink_new_path();
    if (outer && inner) {
        ink_add_round_rect(outer, x, y, w, h, r);
        ink_add_round_rect(inner, x + width, y + width, w - 2 * width, h - 2 * width, r > width ? r - width : 0);
        ink_fill_cut(c, outer, inner, colour);
    }
    ink_dispose_path(outer);
    ink_dispose_path(inner);
}

static void top_round_rect(ink_canvas *c, float x, float y, float w, float h, float r, ink_colour col)
{
    ink_rect(c, x + r, y, w - 2 * r, r, col);
    ink_rect(c, x, y + r, w, h - r, col);
    ink_round_rect(c, x, y, 2 * r, 2 * r, r, col);
    ink_round_rect(c, x + w - 2 * r, y, 2 * r, 2 * r, r, col);
}

static ink_colour tint(ink_colour a, ink_colour b)
{
    u32 r = (((a >> 16) & 0xff) + 3 * ((b >> 16) & 0xff)) / 4;
    u32 g = (((a >> 8) & 0xff) + 3 * ((b >> 8) & 0xff)) / 4;
    u32 bl = ((a & 0xff) + 3 * (b & 0xff)) / 4;
    return INK_RGB(r, g, bl);
}

static void draw_code(struct style *st, ink_canvas *c, float x, float y, float fw, bool front, int held)
{
    top_round_rect(c, x, y, fw, TITLE_H, CORNER, TITLE_BAR);
    struct layout l = lay_out(st, x, fw);
    words(c, &l, y, front);
    if (front) {
        for (int i = 0; i < 6; i++) {
            float sy = y + 6 + i * 3.5f;
            if (l.left_end > x + STRIPES_IN)
                ink_rect(c, x + STRIPES_IN, sy, l.left_end - (x + STRIPES_IN), 1.5f, ink_rainbow[i]);
            if (l.right_end > l.right_start)
                ink_rect(c, l.right_start, sy, l.right_end - l.right_start, 1.5f, ink_rainbow[i]);
        }
    }
    float cx = x + BOX_IN, zx = x + fw - BOX_IN - BOX, fx = zx - BOX_GAP - BOX, by = y + BOX_TOP;
    ink_colour red = front ? ink_rainbow[3] : DIM_BOX, green = front ? ink_rainbow[0] : DIM_BOX;
    ink_colour blue = front ? ink_rainbow[5] : DIM_BOX;
    if (front) {
        ink_colour rf = tint(red, TITLE_BAR), bf = tint(blue, TITLE_BAR), gf = tint(green, TITLE_BAR);
        if (held == HELD_CLOSE) rf = tint(red, tint(red, rf));
        if (held == HELD_FULL)  bf = tint(blue, tint(blue, bf));
        if (held == HELD_ZOOM)  gf = tint(green, tint(green, gf));
        ink_round_rect(c, cx, by, BOX, BOX, 1, rf);
        ink_round_rect(c, fx, by, BOX, BOX, 1, bf);
        ink_round_rect(c, zx, by, BOX, BOX, 1, gf);
    }
    ring(c, cx - 0.75f, by - 0.75f, BOX + 1.5f, BOX + 1.5f, 1.5f, 1.5f, red);
    ring(c, fx - 0.75f, by - 0.75f, BOX + 1.5f, BOX + 1.5f, 1.5f, 1.5f, blue);
    ink_round_rect(c, fx + 3, by + 3, BOX - 6, BOX - 6, 0.5f, blue);
    ring(c, zx - 0.75f, by - 0.75f, BOX + 1.5f, BOX + 1.5f, 1.5f, 1.5f, green);
    ring(c, zx - 0.75f, by - 0.75f, 8 + 1.5f, 8 + 1.5f, 1.5f, 1.5f, green);
}

/* ---- svg: the pieces through Ink every time ---- */
static int box_piece(int base, bool front, int held, int which)
{
    if (!front)
        return base + 2;
    return held == which ? base + 1 : base;
}

static void tile_svg(struct style *st, ink_canvas *c, int p, float a, float b, float y)
{
    float w = piece_w(st, p), d = (float)c->scale;
    a = whole(a * d) / d, b = whole(b * d) / d;     /* on whole dots, or the joins show */
    if (b - a < w)
        return;
    for (float x = a; x < b; x += w)
        ink_draw_picture(c, st->pic[p], x + w > b ? b - w : x, y, w, TITLE_H, 1);
}

struct boxes { float cx, fx, zx, dy; };
static struct boxes place_boxes(const struct style *st, float x, float y, float fw)
{
    struct boxes b;
    b.cx = x + BOX_IN + st->dx;
    float zx = x + fw - BOX_IN - st->slot;
    b.zx = zx + st->dx;
    b.fx = zx - BOX_GAP - st->slot + st->dx;
    b.dy = y + st->dy;
    return b;
}

static void draw_svg(struct style *st, ink_canvas *c, float x, float y, float fw, bool front, int held)
{
    ink_draw_picture(c, st->pic[P_LEFT], x, y, 8, TITLE_H, 1);
    ink_draw_picture(c, st->pic[P_RIGHT], x + fw - 8, y, 8, TITLE_H, 1);
    tile_svg(st, c, P_PLAIN, x + 8, x + fw - 8, y);
    struct layout l = lay_out(st, x, fw);
    if (front && st->striped) {
        if (l.left_end > x + STRIPES_IN)
            tile_svg(st, c, P_STRIPES, x + STRIPES_IN, l.left_end, y);
        if (l.right_end > l.right_start)
            tile_svg(st, c, P_STRIPES, l.right_start, l.right_end, y);
    }
    words(c, &l, y, front);
    struct boxes b = place_boxes(st, x, y, fw);
    ink_draw_picture(c, st->pic[box_piece(P_CLOSE, front, held, HELD_CLOSE)], b.cx, b.dy, st->w, st->h, 1);
    ink_draw_picture(c, st->pic[box_piece(P_FULL, front, held, HELD_FULL)], b.fx, b.dy, st->w, st->h, 1);
    ink_draw_picture(c, st->pic[box_piece(P_ZOOM, front, held, HELD_ZOOM)], b.zx, b.dy, st->w, st->h, 1);
}

/* ---- cached: the pieces as kept pictures, made once per scale ---- */
static u64 kept_bytes;

static bool make_kept(struct style *st, u32 scale)
{
    for (int p = 0; p < PIECES; p++) {
        bool tile = p == P_PLAIN || p == P_STRIPES;
        u32 w = tile ? scale : (u32)(piece_w(st, p) * scale), h = (u32)(piece_h(st, p) * scale), row;
        u32 *at = foundry_keep(w, h, &st->kept[p], &row);
        if (!at)
            return false;
        ink_canvas c;
        ink_canvas_init(&c, at, (int)w, (int)h, (int)row, (int)scale);
        /* A tile is the same all along: keep one point of it, from its middle. */
        ink_draw_picture(&c, st->pic[p], tile ? -16 : 0, 0, piece_w(st, p), piece_h(st, p), 1);
        if (foundry_kept_done(&st->kept[p]))
            return false;
        kept_bytes += (u64)w * h * 4;
    }
    st->have_kept = true;
    return true;
}

static void kept_at(const foundry_kept *k, float x, float y, float w, float h, u32 s)
{
    if (w <= 0)
        return;
    struct gs_rect r = { (u32)(i32)(x * s), (u32)(i32)(y * s), (u32)(w * s + 0.5f), (u32)(h * s + 0.5f) };
    foundry_draw_kept(k, &r, 1.0f);
}

static void draw_cached(struct style *st, ink_canvas *c, float x, float y, float fw, bool front, int held)
{
    u32 s = (u32)c->scale;
    struct layout l = lay_out(st, x, fw);
    foundry_premultiplied(true);
    kept_at(&st->kept[P_LEFT], x, y, 8, TITLE_H, s);
    kept_at(&st->kept[P_RIGHT], x + fw - 8, y, 8, TITLE_H, s);
    kept_at(&st->kept[P_PLAIN], x + 8, y, fw - 16, TITLE_H, s);
    if (front && st->striped) {
        float a = whole(x + STRIPES_IN), b = whole(l.left_end);
        kept_at(&st->kept[P_STRIPES], a, y, b - a, TITLE_H, s);
        a = whole(l.right_start), b = whole(l.right_end);
        kept_at(&st->kept[P_STRIPES], a, y, b - a, TITLE_H, s);
    }
    struct boxes b = place_boxes(st, x, y, fw);
    kept_at(&st->kept[box_piece(P_CLOSE, front, held, HELD_CLOSE)], b.cx, b.dy, st->w, st->h, s);
    kept_at(&st->kept[box_piece(P_FULL, front, held, HELD_FULL)], b.fx, b.dy, st->w, st->h, s);
    kept_at(&st->kept[box_piece(P_ZOOM, front, held, HELD_ZOOM)], b.zx, b.dy, st->w, st->h, s);
    foundry_premultiplied(false);
    words(c, &l, y, front);
}

/* ---- timing ---- */
typedef void (*drawer)(struct style *, ink_canvas *, float, float, float, bool, int);

/* One frame of 100 title bars, stacked 25 high and overlapping. `grow`:
 * each a little wider than the one before (400 to 1192 points), as a
 * resize; else all 640 wide. Times in ms: the CPU listing them, and all. */
static void hundred(drawer d, struct style *st, u32 scale, bool grow, bool front, int held,
                    u64 *listed, u64 *all)
{
    u64 t0 = gs_uptime();
    foundry_frame(target);
    ink_canvas c;
    foundry_ink_canvas(&c, scale);
    foundry_fill(&whole_target, 0xff101016);
    for (int i = 0; i < BARS; i++)
        d(st, &c, 0, (float)(i % 25) * 30, grow ? 400.0f + 8 * i : 640, front, held);
    u64 t1 = gs_uptime();
    foundry_frame_done();
    *listed = t1 - t0;
    *all = gs_uptime() - t0;
}

/* A live resize: 100 frames, one title bar each, a little wider each. */
static u64 resize(drawer d, struct style *st, u32 scale)
{
    u64 t0 = gs_uptime();
    for (int i = 0; i < BARS; i++) {
        foundry_frame(target);
        ink_canvas c;
        foundry_ink_canvas(&c, scale);
        foundry_fill(&whole_target, 0xff101016);
        d(st, &c, 0, 0, 400.0f + 8 * i, true, HELD_NONE);
        foundry_frame_done();
    }
    return gs_uptime() - t0;
}

static void time_way(const char *way, drawer d, struct style *st, u32 scale)
{
    u64 l_first, a_first, l_again, a_again, l, a, l_held, l_back;
    foundry_forget_ink();               /* nothing kept: as a new width is */
    hundred(d, st, scale, true, true, HELD_NONE, &l_first, &a_first);
    hundred(d, st, scale, true, true, HELD_NONE, &l_again, &a_again);
    hundred(d, st, scale, false, true, HELD_NONE, &l, &a);
    hundred(d, st, scale, false, true, HELD_NONE, &l, &a);
    hundred(d, st, scale, false, true, HELD_CLOSE, &l_held, &a);
    hundred(d, st, scale, false, true, HELD_CLOSE, &l_held, &a);
    hundred(d, st, scale, false, false, HELD_NONE, &l_back, &a);
    hundred(d, st, scale, false, false, HELD_NONE, &l_back, &a);
    foundry_forget_ink();
    u64 rs = resize(d, st, scale);
    printf("TT %s %ux %s: 100 new widths listed %u ms (all %u); again %u ms (all %u); "
           "640 front %u ms, held %u ms, back %u ms; resize 100 frames %u ms\n",
           st->name, scale, way, (u32)l_first, (u32)a_first, (u32)l_again, (u32)a_again,
           (u32)l, (u32)l_held, (u32)l_back, (u32)rs);
}

/* ---- the same? ---- */
static u32 *other;
static void one(drawer d, struct style *st, u32 scale)
{
    foundry_frame(target);
    ink_canvas c;
    foundry_ink_canvas(&c, scale);
    foundry_fill(&whole_target, 0xff101016);
    d(st, &c, 0, 0, 640, true, HELD_NONE);
    foundry_frame_done();
    memset(dots, 0, (usize)TW * TH * 4);
    foundry_download(target, NULL);
}

static void compare(const char *what, u32 scale)
{
    int worst = 0, over = 0;
    u32 w = 640 * scale, h = (u32)TITLE_H * scale;
    for (u32 y = 0; y < h; y++)
        for (u32 x = 0; x < w; x++) {
            u32 a = other[y * TW + x], b = dots[y * TW + x];
            int most = 0;
            for (int s = 0; s < 24; s += 8) {
                int d = (int)((a >> s) & 0xff) - (int)((b >> s) & 0xff);
                if (d < 0) d = -d;
                if (d > most) most = d;
            }
            if (most > 2) over++;
            if (most > worst) worst = most;
        }
    printf("TT same %ux %s: %d dots more than 2 apart from code, most apart %d\n", scale, what, over, worst);
}

int main(void)
{
    int r = foundry_start();
    if (r) {
        printf("TT No GPU for Foundry: %s\nTT END\n", gs_error_text(r));
        return 1;
    }
    struct gs_volume_info vol;
    char path[300], why[120];
    if (gs_volume(&vol) == GS_OK) {
        snprintf(path, sizeof(path), "/%s/System/Fonts/Ada.64", vol.name);
        font = ink_open_font(path, why, sizeof(why));
        if (!font)
            printf("TT No font: %s\n", why);
    }
    struct gs_share_info s;
    if ((r = gs_share_make((usize)TW * TH * 4, &s)) < 0) {
        printf("TT share: %s\nTT END\n", gs_error_text(r));
        return 1;
    }
    dots = (u32 *)s.address;
    other = malloc((usize)TW * TH * 4);
    target = foundry_new_picture(s.number, 0, TW, TH, TW * 4, GS_GPU_BGRX, GS_GPU_DRAW_FROM | GS_GPU_DRAW_INTO);
    if (target <= 0 || !other) {
        printf("TT no room\nTT END\n");
        return 1;
    }

    /* Parsing: all four styles' pieces, many times. */
    struct gs_system_info si;
    gs_system(&si);
    u64 free_before = si.memory_free;
    enum { PARSES = 200 };
    u64 t0 = gs_uptime();
    for (int k = 0; k < PARSES; k++)
        for (int i = 0; i < STYLES; i++)
            for (int p = 0; p < PIECES; p++) {
                const char *bad = NULL;
                ink_picture *pic = ink_picture_from_memory(styles[i].svg[p], strlen(styles[i].svg[p]), &bad);
                if (!pic) {
                    printf("TT %s piece %d: %s\nTT END\n", styles[i].name, p, bad ? bad : "can't be read");
                    return 1;
                }
                if (k == PARSES - 1)
                    styles[i].pic[p] = pic;
                else
                    ink_dispose_picture(pic);
            }
    u64 parse_ms = gs_uptime() - t0;
    gs_system(&si);
    printf("TT parse all 4 styles (52 pieces): %u ms for %d times, so %u us once; memory used about %d KB\n",
           (u32)parse_ms, PARSES, (u32)(parse_ms * 1000 / PARSES), (int)((i64)(free_before - si.memory_free) / 1024));

    for (u32 scale = 1; scale <= 2; scale++) {
        /* The kept pictures, made 20 times over (they go when forgotten). */
        u64 k0 = gs_uptime();
        enum { KEEPS = 20 };
        for (int k = 0; k < KEEPS; k++) {
            foundry_forget_kept();
            kept_bytes = 0;
            for (int i = 0; i < STYLES; i++)
                if (!make_kept(&styles[i], scale))
                    printf("TT no room to keep %s\n", styles[i].name);
        }
        u64 keep_ms = gs_uptime() - k0;
        printf("TT %ux keep all 4 styles: %u us once; %u KB of kept dots\n", scale,
               (u32)(keep_ms * 1000 / KEEPS), (u32)(kept_bytes / 1024));

        /* The same as the code? Retro, 640 wide, at the front. */
        one(draw_code, &styles[0], scale);
        memcpy(other, dots, (usize)TW * TH * 4);
        one(draw_svg, &styles[0], scale);
        compare("svg", scale);
        one(draw_cached, &styles[0], scale);
        compare("cached", scale);

        time_way("code", draw_code, &styles[0], scale);
        for (int i = 0; i < STYLES; i++) {
            time_way("svg", draw_svg, &styles[i], scale);
            time_way("cached", draw_cached, &styles[i], scale);
        }
        /* An empty frame, for the GPU's own wait. */
        u64 e0 = gs_uptime();
        for (int k = 0; k < 20; k++) {
            foundry_frame(target);
            foundry_frame_done();
        }
        printf("TT %ux 20 empty frames: %u ms\n", scale, (u32)(gs_uptime() - e0));
    }
    foundry_drop(target);
    printf("TT END\n");
    return 0;
}
