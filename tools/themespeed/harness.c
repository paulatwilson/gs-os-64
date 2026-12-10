/* Theme speed test: one window's title bar drawn three ways, timed.
 *
 *   code    as draw_frame draws it today (windowserver.c), copied here
 *   svg     from SVG pieces, drawn from their shapes every frame
 *   cached  from the same SVG pieces, turned into dots once per scale,
 *           then copied (as Rex Rocket keeps its art per size)
 *
 *     harness SVG-FOLDER FONT.ttf [PICTURES-FOLDER]
 *
 * Built from userland/ink with the real headers, as tools/svgpng.c is.
 * A test only: nothing here ships. */
#include "gs.h"
#include "ink.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

double ts_now_ms(void);
long ts_heap(void);

#include "../../userland/ink/ink_files.h"
const char *ink_read_file(const char *path, u64 max, u8 **data, u64 *length)
{
    (void)path, (void)max, (void)data, (void)length;
    abort();
}
const char ink_out_of_memory[] = "couldn't be read: out of memory";
int gs_volume(struct gs_volume_info *info)     /* (svg.c's fonts: not used here) */
{
    memset(info, 0, sizeof *info);
    return GS_ERR_NOT_FOUND;
}
void strlcpy(char *dst, const char *src, usize size)
{
    if (!size)
        return;
    usize n = strlen(src);
    if (n >= size)
        n = size - 1;
    memcpy(dst, src, n);
    dst[n] = 0;
}

/* ---- draw_frame's numbers, at text size 1 (wz = 1) ---- */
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

static ink_font *font;
static const char *title = "Untitled Document";

static float whole(float v) { return (float)(int)(v + 0.5f); }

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

/* Each style's boxes: the slot each takes in the bar (as BOX does for
 * Retro), and where its picture sits from the slot's top left. */
struct style_shape { const char *name; float slot, dx, dy, w, h; };
static const struct style_shape shapes[] = {
    { "retro", 14, -1, 7, 16, 16 }, { "soft", 14, -1, 7, 16, 16 },
    { "keys", 20, 0, 6, 20, 16 },   { "bare", 14, 0, 7, 14, 14 },
};
static const struct style_shape *shape = &shapes[0];

/* Where the title and stripes go: as draw_frame works it out. */
struct layout { float tx, tw, left_end, right_start, right_end; };
static struct layout lay_out(float x, float fw)
{
    struct layout l;
    l.tw = ink_text_width(font, TITLE_SIZE, title);
    if (l.tw > fw - 2 * STRIPES_IN - 20)
        l.tw = 0;
    l.tx = whole(x + (fw - l.tw) / 2);
    float right_in = STRIPES_IN + shape->slot + BOX_GAP;
    l.left_end = l.tw > 0 ? l.tx - 10 : x + fw - right_in;
    l.right_start = l.tw > 0 ? l.tx + l.tw + 10 : l.left_end;
    l.right_end = x + fw - right_in;
    return l;
}

/* ---- a: the title bar as draw_frame draws it (a window that resizes,
 * not full screen, no info or key bar) ---- */
static void draw_code(ink_canvas *c, float fw, bool front, int held)
{
    float x = 0, y = 0;
    top_round_rect(c, x, y, fw, TITLE_H, CORNER, TITLE_BAR);
    struct layout l = lay_out(x, fw);
    if (l.tw > 0)
        ink_text(c, font, TITLE_SIZE, l.tx, y + 19, title, front ? WHITE : GREY_TEXT);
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

/* ---- the SVG pieces ---- */
enum { P_LEFT, P_RIGHT, P_PLAIN, P_STRIPES,
       P_CLOSE, P_CLOSE_DOWN, P_CLOSE_BACK, P_FULL, P_FULL_DOWN, P_FULL_BACK,
       P_ZOOM, P_ZOOM_DOWN, P_ZOOM_BACK, PIECES };
static const char *piece_file[PIECES] = {
    "bar-left", "bar-right", "bar-plain", "bar-stripes",
    "close-normal", "close-pressed", "close-back", "full-normal", "full-pressed", "full-back",
    "zoom-normal", "zoom-pressed", "zoom-back",
};
static float piece_w[PIECES] = { 8, 8, 32, 32 };
static float piece_h[PIECES] = { 28, 28, 28, 28 };
static bool striped = true;

static void use_style(int k)
{
    shape = &shapes[k];
    striped = k == 0;
    for (int i = P_CLOSE; i < PIECES; i++)
        piece_w[i] = shape->w, piece_h[i] = shape->h;
}
static ink_picture *pic[PIECES];
static long svg_bytes;

/* The files, read into memory, then parsed (timed apart: reading
 * depends on the disk). */
static char file_data[PIECES][8192];
static size_t file_len[PIECES];

static bool read_files(const char *folder)
{
    svg_bytes = 0;
    for (int i = 0; i < PIECES; i++) {
        char path[512];
        snprintf(path, sizeof(path), "%s/%s.svg", folder, piece_file[i]);
        FILE *f = fopen(path, "rb");
        if (!f) {
            printf("can't open %s\n", path);
            return false;
        }
        file_len[i] = fread(file_data[i], 1, sizeof file_data[i], f);
        fclose(f);
        svg_bytes += (long)file_len[i];
    }
    return true;
}

static bool parse_pieces(void)
{
    for (int i = 0; i < PIECES; i++) {
        const char *why = NULL;
        pic[i] = ink_picture_from_memory(file_data[i], file_len[i], &why);
        if (!pic[i]) {
            printf("%s: %s\n", piece_file[i], why ? why : "can't be read");
            return false;
        }
    }
    return true;
}

static void free_pieces(void)
{
    for (int i = 0; i < PIECES; i++)
        ink_dispose_picture(pic[i]), pic[i] = NULL;
}

static int box_piece(int base, bool front, int held, int which)
{
    if (!front)
        return base + 2;
    return held == which ? base + 1 : base;
}

/* A piece along [a, b), copies end to end, the last one pulled back to
 * end at b. */
static void tile_svg(ink_canvas *c, int p, float a, float b)
{
    float w = piece_w[p], d = (float)c->scale;
    a = whole(a * d) / d, b = whole(b * d) / d;     /* on whole dots, or the joins show */
    if (b - a < w)
        return;
    for (float x = a; x < b; x += w)
        ink_draw_picture(c, pic[p], x + w > b ? b - w : x, 0, w, TITLE_H, 1);
}

/* ---- b: from the SVG pieces, drawn from their shapes every time ---- */
static void draw_svg(ink_canvas *c, float fw, bool front, int held)
{
    float x = 0, y = 0;
    ink_draw_picture(c, pic[P_LEFT], x, y, 8, TITLE_H, 1);
    ink_draw_picture(c, pic[P_RIGHT], x + fw - 8, y, 8, TITLE_H, 1);
    tile_svg(c, P_PLAIN, x + 8, x + fw - 8);
    struct layout l = lay_out(x, fw);
    if (front && striped) {
        if (l.left_end > x + STRIPES_IN)
            tile_svg(c, P_STRIPES, x + STRIPES_IN, l.left_end);
        if (l.right_end > l.right_start)
            tile_svg(c, P_STRIPES, l.right_start, l.right_end);
    }
    if (l.tw > 0)
        ink_text(c, font, TITLE_SIZE, l.tx, y + 19, title, front ? WHITE : GREY_TEXT);
    float sl = shape->slot, cx = x + BOX_IN, zx = x + fw - BOX_IN - sl, fx = zx - BOX_GAP - sl;
    float dx = shape->dx, dy = y + shape->dy, bw = shape->w, bh = shape->h;
    ink_draw_picture(c, pic[box_piece(P_CLOSE, front, held, HELD_CLOSE)], cx + dx, dy, bw, bh, 1);
    ink_draw_picture(c, pic[box_piece(P_FULL, front, held, HELD_FULL)], fx + dx, dy, bw, bh, 1);
    ink_draw_picture(c, pic[box_piece(P_ZOOM, front, held, HELD_ZOOM)], zx + dx, dy, bw, bh, 1);
}

/* ---- c: the pieces as dots, made once per scale ---- */
struct dots { u32 *px; int w, h; };
static struct dots cache[PIECES];
static long cache_bytes;

static void make_cache(int scale)
{
    cache_bytes = 0;
    for (int i = 0; i < PIECES; i++) {
        struct dots *d = &cache[i];
        d->w = (int)(piece_w[i] * scale), d->h = (int)(piece_h[i] * scale);
        d->px = calloc((size_t)d->w * d->h, 4);
        ink_canvas c;
        ink_canvas_init(&c, d->px, d->w, d->h, d->w, scale);
        ink_draw_picture(&c, pic[i], 0, 0, piece_w[i], piece_h[i], 1);
        cache_bytes += (long)d->w * d->h * 4;
    }
}

static void free_cache(void)
{
    for (int i = 0; i < PIECES; i++)
        free(cache[i].px), cache[i].px = NULL;
}

/* Lay premultiplied dots over the canvas's. */
static void blit(ink_canvas *c, const struct dots *d, int x, int y)
{
    for (int j = 0; j < d->h; j++) {
        int yy = y + j;
        if (yy < 0 || yy >= c->height)
            continue;
        u32 *to = c->pixels + (size_t)yy * c->stride;
        const u32 *from = d->px + (size_t)j * d->w;
        for (int i = 0; i < d->w; i++) {
            int xx = x + i;
            if (xx < 0 || xx >= c->width)
                continue;
            u32 s = from[i], a = s >> 24;
            if (a == 255) {
                to[xx] = s;
            } else if (a) {
                u32 t = to[xx], k = 255 - a, out = 0;
                for (int sh = 0; sh < 32; sh += 8) {
                    u32 v = ((s >> sh) & 0xff) + (((t >> sh) & 0xff) * k + 127) / 255;
                    out |= (v > 255 ? 255 : v) << sh;
                }
                to[xx] = out;
            }
        }
    }
}

/* A piece that's the same all the way along: its middle column, spread
 * from a to b (dots). */
static void spread(ink_canvas *c, const struct dots *d, int a, int b)
{
    if (b <= a)
        return;
    int mid = d->w / 2;
    for (int j = 0; j < d->h && j < c->height; j++) {
        u32 v = d->px[(size_t)j * d->w + mid];
        u32 *to = c->pixels + (size_t)j * c->stride;
        for (int x = a; x < b; x++)
            to[x] = v;
    }
}

static void draw_cached(ink_canvas *c, float fw, bool front, int held)
{
    int s = c->scale;
    float x = 0, y = 0;
    spread(c, &cache[P_PLAIN], (int)((x + 8) * s), (int)((x + fw - 8) * s));
    blit(c, &cache[P_LEFT], 0, 0);
    blit(c, &cache[P_RIGHT], (int)((x + fw - 8) * s), 0);
    struct layout l = lay_out(x, fw);
    if (front && striped) {
        if (l.left_end > x + STRIPES_IN)
            spread(c, &cache[P_STRIPES], (int)((x + STRIPES_IN) * s), (int)(l.left_end * s));
        if (l.right_end > l.right_start)
            spread(c, &cache[P_STRIPES], (int)(l.right_start * s), (int)(l.right_end * s));
    }
    if (l.tw > 0)
        ink_text(c, font, TITLE_SIZE, l.tx, y + 19, title, front ? WHITE : GREY_TEXT);
    float sl = shape->slot, cx = x + BOX_IN, zx = x + fw - BOX_IN - sl, fx = zx - BOX_GAP - sl;
    float dx = shape->dx, dy = y + shape->dy;
    blit(c, &cache[box_piece(P_CLOSE, front, held, HELD_CLOSE)], (int)((cx + dx) * s), (int)(dy * s));
    blit(c, &cache[box_piece(P_FULL, front, held, HELD_FULL)], (int)((fx + dx) * s), (int)(dy * s));
    blit(c, &cache[box_piece(P_ZOOM, front, held, HELD_ZOOM)], (int)((zx + dx) * s), (int)(dy * s));
}

/* ---- timing ---- */
#define MAX_W 1200
static u32 *pixels;

typedef void (*drawer)(ink_canvas *, float, bool, int);

static void one(drawer d, int scale, float fw, bool front, int held)
{
    ink_canvas c;
    int w = (int)(fw * scale), h = (int)(TITLE_H * scale);
    memset(pixels, 0, (size_t)w * h * 4);
    ink_canvas_init(&c, pixels, w, h, w, scale);
    d(&c, fw, front, held);
}

static int by_value(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

static double median(double *v, int n)
{
    qsort(v, (size_t)n, sizeof *v, by_value);
    return v[n / 2];
}

/* One frame: the middle of many tries, in microseconds. */
static double time_one(drawer d, int scale, bool front, int held)
{
    enum { TRIES = 400 };
    static double t[TRIES];
    for (int i = 0; i < 20; i++)
        one(d, scale, 640, front, held);
    for (int i = 0; i < TRIES; i++) {
        double a = ts_now_ms();
        one(d, scale, 640, front, held);
        t[i] = (ts_now_ms() - a) * 1000;
    }
    return median(t, TRIES);
}

/* A live resize: 100 frames from 400 to 1192 points wide. Milliseconds. */
static double time_resize(drawer d, int scale)
{
    enum { TRIES = 15 };
    double t[TRIES];
    for (int k = 0; k < TRIES; k++) {
        double a = ts_now_ms();
        for (int i = 0; i < 100; i++)
            one(d, scale, 400 + 8 * i, true, HELD_NONE);
        t[k] = ts_now_ms() - a;
    }
    return median(t, TRIES);
}

/* Read all 13 files, then parse them: the middle of many tries, in
 * microseconds. */
static double time_read(const char *folder)
{
    enum { TRIES = 100 };
    static double t[TRIES];
    for (int k = 0; k < TRIES; k++) {
        double a = ts_now_ms();
        read_files(folder);
        t[k] = (ts_now_ms() - a) * 1000;
    }
    return median(t, TRIES);
}

static double time_parse(void)
{
    enum { TRIES = 200 };
    static double t[TRIES];
    for (int k = 0; k < TRIES; k++) {
        double a = ts_now_ms();
        parse_pieces();
        t[k] = (ts_now_ms() - a) * 1000;
        free_pieces();
    }
    return median(t, TRIES);
}

static double time_cache(int scale)
{
    enum { TRIES = 100 };
    static double t[TRIES];
    for (int k = 0; k < TRIES; k++) {
        double a = ts_now_ms();
        make_cache(scale);
        t[k] = (ts_now_ms() - a) * 1000;
        free_cache();
    }
    return median(t, TRIES);
}

/* ---- pictures, to check the three look the same ---- */
static void put32(unsigned char *p, unsigned v) { p[0] = v >> 24, p[1] = v >> 16, p[2] = v >> 8, p[3] = v; }
static void chunk(FILE *f, const char *type, const unsigned char *data, unsigned n)
{
    unsigned char b[4];
    put32(b, n);
    fwrite(b, 1, 4, f);
    fwrite(type, 1, 4, f);
    if (n)
        fwrite(data, 1, n, f);
    put32(b, (unsigned)crc32(crc32(0, (const unsigned char *)type, 4), data, n));
    fwrite(b, 1, 4, f);
}

static void save(const char *folder, const char *name, int w, int h)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.png", folder, name);
    size_t row = (size_t)w * 3 + 1;
    unsigned char *raw = malloc(row * h);
    for (int y = 0; y < h; y++) {
        unsigned char *r = raw + row * y;
        *r++ = 0;
        for (int x = 0; x < w; x++) {
            u32 v = pixels[y * w + x], a = v >> 24, k = 255 - a;   /* over the desktop's dark grey */
            *r++ = ((v >> 16) & 0xff) + 0x10 * k / 255;
            *r++ = ((v >> 8) & 0xff) + 0x10 * k / 255;
            *r++ = (v & 0xff) + 0x16 * k / 255;
        }
    }
    uLongf zn = compressBound(row * h);
    unsigned char *z = malloc(zn);
    compress2(z, &zn, raw, row * h, 6);
    FILE *o = fopen(path, "wb");
    if (!o)
        return;
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, o);
    unsigned char ih[13];
    put32(ih, w), put32(ih + 4, h);
    ih[8] = 8, ih[9] = 2, ih[10] = ih[11] = ih[12] = 0;
    chunk(o, "IHDR", ih, 13);
    chunk(o, "IDAT", z, (unsigned)zn);
    chunk(o, "IEND", NULL, 0);
    fclose(o);
    free(raw), free(z);
}

/* How far apart two drawings are: the biggest difference in any channel. */
static u32 *other;
static int differ(int w, int h)
{
    int worst = 0;
    for (int i = 0; i < w * h; i++)
        for (int s = 0; s < 32; s += 8) {
            int d = (int)((pixels[i] >> s) & 0xff) - (int)((other[i] >> s) & 0xff);
            if (d < 0) d = -d;
            if (d > worst) worst = d;
        }
    return worst;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        printf("usage: harness SVG-FOLDER FONT.ttf [PICTURES-FOLDER]\n");
        return 2;
    }
    const char *folder = argv[1], *shots = argc > 3 ? argv[3] : NULL;
    FILE *f = fopen(argv[2], "rb");
    if (!f) {
        printf("can't open %s\n", argv[2]);
        return 2;
    }
    static char fdata[4 << 20];
    size_t fn = fread(fdata, 1, sizeof fdata, f);
    fclose(f);
    const char *why = NULL;
    font = ink_font_from_memory(fdata, fn, &why);
    if (!font) {
        printf("font: %s\n", why);
        return 2;
    }
    pixels = malloc((size_t)MAX_W * 2 * (size_t)TITLE_H * 2 * 4);
    other = malloc((size_t)MAX_W * 2 * (size_t)TITLE_H * 2 * 4);

    use_style(0);
    char retro[512];
    snprintf(retro, sizeof(retro), "%s/retro", folder);
    folder = retro;
    if (!read_files(folder))
        return 1;
    long before = ts_heap();
    if (!parse_pieces())
        return 1;
    long parsed = ts_heap() - before;
    free_pieces();
    printf("svg files: %d pieces, %ld bytes on disk, %ld bytes once parsed\n", PIECES, svg_bytes, parsed);
    printf("read the files: %.1f us; parse them: %.1f us\n", time_read(folder), time_parse());
    parse_pieces();

    static const char *names[] = { "code", "svg", "cached" };
    drawer ds[] = { draw_code, draw_svg, draw_cached };
    for (int scale = 1; scale <= 2; scale++) {
        printf("\n== scale %dx ==\n", scale);
        printf("make the cache: %.1f us, %ld bytes\n", time_cache(scale), (make_cache(scale), cache_bytes));
        for (int k = 0; k < 3; k++) {
            printf("%-7s one frame: front %.1f us, close held %.1f us, back %.1f us; 100-frame resize %.2f ms\n",
                   names[k], time_one(ds[k], scale, true, HELD_NONE), time_one(ds[k], scale, true, HELD_CLOSE),
                   time_one(ds[k], scale, false, HELD_NONE), time_resize(ds[k], scale));
        }
        /* The same? Each against the code's own drawing. */
        int w = 640 * scale, h = (int)TITLE_H * scale;
        static const struct { bool front; int held; const char *what; } states[] = {
            { true, HELD_NONE, "front" }, { true, HELD_ZOOM, "zoom-held" }, { false, HELD_NONE, "back" } };
        for (int st = 0; st < 3; st++) {
            one(draw_code, scale, 640, states[st].front, states[st].held);
            memcpy(other, pixels, (size_t)w * h * 4);
            char name[64];
            if (shots) {
                snprintf(name, sizeof(name), "%dx-%s-code", scale, states[st].what);
                save(shots, name, w, h);
            }
            for (int k = 1; k < 3; k++) {
                one(ds[k], scale, 640, states[st].front, states[st].held);
                printf("  %s %s: biggest difference from code %d of 255\n", states[st].what, names[k], differ(w, h));
                if (shots) {
                    snprintf(name, sizeof(name), "%dx-%s-%s", scale, states[st].what, names[k]);
                    save(shots, name, w, h);
                }
            }
        }
        free_cache();
    }
    free_pieces();

    /* The other three: SVG and cached only (there's no code for them yet). */
    for (int k = 1; k < 4; k++) {
        char path[512];
        snprintf(path, sizeof(path), "%s/../%s", folder, shapes[k].name);
        use_style(k);
        if (!read_files(path) || !parse_pieces())
            return 1;
        for (int scale = 1; scale <= 2; scale++) {
            make_cache(scale);
            printf("\n%s %dx:\n", shapes[k].name, scale);
            for (int d = 1; d < 3; d++)
                printf("%-7s one frame: front %.1f us, close held %.1f us, back %.1f us; 100-frame resize %.2f ms\n",
                       names[d], time_one(ds[d], scale, true, HELD_NONE), time_one(ds[d], scale, true, HELD_CLOSE),
                       time_one(ds[d], scale, false, HELD_NONE), time_resize(ds[d], scale));
            if (shots)
                for (int st = 0; st < 3; st++) {
                    static const bool fr[] = { true, true, false };
                    static const int hd[] = { HELD_NONE, HELD_ZOOM, HELD_NONE };
                    static const char *what[] = { "front", "zoom-held", "back" };
                    for (int d = 1; d < 3; d++) {
                        one(ds[d], scale, 640, fr[st], hd[st]);
                        char name[64];
                        snprintf(name, sizeof(name), "%s-%dx-%s-%s", shapes[k].name, scale, what[st], names[d]);
                        save(shots, name, 640 * scale, (int)TITLE_H * scale);
                    }
                }
            free_cache();
        }
        free_pieces();
    }
    return 0;
}