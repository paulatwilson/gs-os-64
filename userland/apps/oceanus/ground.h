/* Oceanus: the ground, drawn smooth (7 Dec 2026, from the sample sheet in
 * build/oceanus-art/ground.png).
 *
 * Each kind of ground has a field: about 1 in the middle of its tiles and
 * 0 in the middle of other tiles, blended smoothly between, and part
 * blurred so steps along a diagonal become one slope. Its edge is where the
 * field is a half, nudged by noise so shorelines wander, and softened by a
 * dot so they're never jagged. The tiles still decide where things can be
 * built: an edge never moves more than a few points from the tile's side.
 * Mountains get a height, lit from the top left like the buildings, and
 * cast a soft shadow to the bottom right. River channels are sunk into the
 * ice. Everything is worked out from the map, so nothing new is saved.
 *
 * Working a dot out is slow, so each tile is drawn once at the size in use
 * and kept, like the buildings (ground_draw, at the end). Scrolling draws
 * only the tiles that come into view; a new zoom draws them all again.
 * In spare time after each frame, the tiles in a ring round the view are
 * drawn ahead (ground_ahead), so scrolling mostly finds them kept. */

/* ---- Noise: one smooth 256 by 256 picture, tiled ---- */

enum { GN = 256 };
static u8 gd_noise[GN * GN];
static float gd_sin[256];
static float gd_mtn[MW * MH];              /* mountains, blurred wide: higher in the middle of a range */
static u8 gd_blur[TERRAINS][MW * MH];      /* each kind, blurred over its neighbours: 0 to 255 */
static u8 gd_kinds[(MW + 1) * (MH + 1)];   /* the kinds near each gap between tile middles, one bit each */
static int gd_map = -1;                    /* the map (map_made) these are for */
static u8 gd_pad[MW * MH];                 /* 1 where a building stands: it gets a level pad */

static int gd_at(int x, int y)
{
    x = x < 0 ? 0 : x >= MW ? MW - 1 : x;   /* the edge of the map carries on */
    y = y < 0 ? 0 : y >= MH ? MH - 1 : y;
    return map[y * MW + x];
}

static void gd_init(void)
{
    for (int y = 0; y < GN; y++)
        for (int x = 0; x < GN; x++) {
            float v = 0, amp = .62f, tot = 0;
            for (int o = 0; o < 3; o++, amp *= .5f) {
                int cell = 16 >> o, n = GN / cell;
                float fx = (float)x / (float)cell, fy = (float)y / (float)cell;
                int x0 = (int)fx, y0 = (int)fy;
                float u = smooth(fx - (float)x0), w = smooth(fy - (float)y0);
                float a = hf(x0 % n, y0 % n, 500 + o), b = hf((x0 + 1) % n, y0 % n, 500 + o);
                float c = hf(x0 % n, (y0 + 1) % n, 500 + o), d = hf((x0 + 1) % n, (y0 + 1) % n, 500 + o);
                v += (a + (b - a) * u + (c - a) * w + (a - b - c + d) * u * w) * amp;
                tot += amp;
            }
            gd_noise[y * GN + x] = (u8)(v / tot * 255);
        }
    for (int i = 0; i < 256; i++)
        gd_sin[i] = sinf((float)i * 6.2831853f / 256);
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++) {
            float s = 0, n = 0;
            for (int j = -2; j <= 2; j++)
                for (int i = -2; i <= 2; i++) {
                    float k = (float)(3 - (i < 0 ? -i : i)) * (float)(3 - (j < 0 ? -j : j));
                    s += k * (float)(gd_at(x + i, y + j) == MTN);
                    n += k;
                }
            gd_mtn[y * MW + x] = s / n;
            for (int t = 0; t < TERRAINS; t++) {
                int b = 0;
                for (int j = -1; j <= 1; j++)
                    for (int i = -1; i <= 1; i++)
                        b += (gd_at(x + i, y + j) == t) * (2 - (i != 0)) * (2 - (j != 0));
                gd_blur[t][y * MW + x] = (u8)(b * 255 / 16);
            }
        }
    for (int y = 0; y <= MH; y++)
        for (int x = 0; x <= MW; x++) {
            int m = 0;
            for (int j = -3; j <= 2; j++)     /* wide enough for the shadow and the banks */
                for (int i = -3; i <= 2; i++)
                    m |= 1 << gd_at(x + i, y + j);
            gd_kinds[y * (MW + 1) + x] = (u8)m;
        }
}

/* The noise at a point, 0 to 1, smoothly between its dots. */
static inline float gd_n(float x, float y)
{
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - (float)xi, fy = y - (float)yi;
    int x0 = xi & (GN - 1), y0 = yi & (GN - 1), x1 = (x0 + 1) & (GN - 1), y1 = (y0 + 1) & (GN - 1);
    float a = gd_noise[y0 * GN + x0], b = gd_noise[y0 * GN + x1], c = gd_noise[y1 * GN + x0], d = gd_noise[y1 * GN + x1];
    return (a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy) * (1 / 255.0f);
}

/* ---- Fields ---- */

/* Where (wx, wy) falls between the middles of four tiles. */
struct gd_where { int x0, y0; float u, v; };
static inline struct gd_where gd_place(float wx, float wy)
{
    float fx = wx / T - .5f, fy = wy / T - .5f;
    struct gd_where a;
    a.x0 = (int)floorf(fx);
    a.y0 = (int)floorf(fy);
    a.u = smooth(fx - (float)a.x0);
    a.v = smooth(fy - (float)a.y0);
    return a;
}
static inline float gd_lerp4(const struct gd_where *a, float p, float q, float r, float s)
{
    return p + (q - p) * a->u + (r - p) * a->v + (p - q - r + s) * a->u * a->v;
}
static inline float gd_blurred(int t, int x, int y)
{
    x = x < 0 ? 0 : x >= MW ? MW - 1 : x;
    y = y < 0 ? 0 : y >= MH ? MH - 1 : y;
    return gd_blur[t][y * MW + x] * (1 / 255.0f);
}
/* Half the tiles as they are, half blurred. */
static float gd_field_at(const struct gd_where *a, int t)
{
    int x = a->x0, y = a->y0;
    float sharp = gd_lerp4(a, gd_at(x, y) == t, gd_at(x + 1, y) == t, gd_at(x, y + 1) == t, gd_at(x + 1, y + 1) == t);
    float soft = gd_lerp4(a, gd_blurred(t, x, y), gd_blurred(t, x + 1, y), gd_blurred(t, x, y + 1),
                          gd_blurred(t, x + 1, y + 1));
    return sharp * .45f + soft * .55f;
}
static float gd_field(float wx, float wy, int t)
{
    struct gd_where a = gd_place(wx, wy);
    return gd_field_at(&a, t);
}
static float gd_height(float wx, float wy)
{
    struct gd_where a = gd_place(wx, wy);
    int x = a.x0, y = a.y0;
#define M(x, y) ((x) < 0 || (y) < 0 || (x) >= MW || (y) >= MH ? 1.0f : gd_mtn[(y) * MW + (x)])
    float h = gd_lerp4(&a, M(x, y), M(x + 1, y), M(x, y + 1), M(x + 1, y + 1));
#undef M
    float ridge = 1 - fabsf(gd_n(wx * .8f + 33, wy * .8f + 71) * 2 - 1);
    return h * .9f + gd_field_at(&a, MTN) * .5f + ridge * .22f + (gd_n(wx * 2.6f + 91, wy * 2.6f) - .5f) * .07f + (gd_n(wx * 5.2f + 3, wy * 5.2f + 9) - .5f) * .035f;
}

static inline float gd_clamp(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
/* How much of a dot is inside an edge at field value `edge`; `soft` widens it. */
static inline float gd_cover(float f, float edge, float soft) { return gd_clamp((f - edge) / soft + .5f); }

/* ---- Colours ---- */

struct gd_rgb { float r, g, b; };
static inline struct gd_rgb gd_hex(u32 h)
{
    return (struct gd_rgb){(float)(h >> 16 & 255), (float)(h >> 8 & 255), (float)(h & 255)};
}
static inline struct gd_rgb gd_mix(struct gd_rgb a, struct gd_rgb b, float k)
{
    return (struct gd_rgb){a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k};
}
static inline struct gd_rgb gd_scale(struct gd_rgb a, float k) { return (struct gd_rgb){a.r * k, a.g * k, a.b * k}; }

/* Pebbles, one now and then in each 4 point square: crisp, lit from the
 * top left with a little shadow to the bottom right, so the ground has
 * edges as sharp as the buildings on it. `dens` is how many squares have one. */
static struct gd_rgb gd_pebbles(struct gd_rgb c, float wx, float wy, float dpp, float size, float dens)
{
    const float cs = 4;
    int ix = (int)floorf(wx / cs), iy = (int)floorf(wy / cs);
    u32 h = hsh(ix, iy, 77);
    if ((float)(h & 255) >= dens * 256)
        return c;
    float r = size * (.4f + (float)((h >> 8) & 255) * (.7f / 255));
    float room = cs - r * 3.2f;
    float px = (float)ix * cs + r * 1.6f + (float)((h >> 16) & 255) * (room / 255);
    float py = (float)iy * cs + r * 1.6f + (float)(h >> 24) * (room / 255);
    float dx = wx - px, dy = wy - py, aa = 1 / dpp;
    float sx = dx - r * .4f, sy = dy - r * .45f;
    float shadow = gd_clamp((r * 1.05f - sqrtf(sx * sx + sy * sy)) / aa + .5f);
    c = gd_scale(c, 1 - shadow * .3f);
    float cov = gd_clamp((r - sqrtf(dx * dx + dy * dy)) / aa + .5f);
    if (cov > 0) {
        float lit = gd_clamp(.5f - (dx + dy) / (r * 2.4f));
        c = gd_mix(c, gd_scale(c, .8f + lit * .5f), cov);
    }
    return c;
}

/* How high each kind of ground is next to a building's pad: above it
 * (sand, gravel: the pad is cut in) or below it (craters, channels: the
 * pad is built up). Ice is a touch below, so pads there are low slabs. */
static const float gd_rise[TERRAINS] = {[ICE] = -.35f, [DUNE] = 1, [LAKE] = 0, [SHORE] = .6f, [CRATER] = -.7f,
                                        [MTN] = 1, [CHAN] = -1};
static const u32 gd_pad_colour[TERRAINS] = {[ICE] = 0x8b96a1, [DUNE] = 0x4d3a2c, [LAKE] = 0x55504a,
                                            [SHORE] = 0x58534c, [CRATER] = 0x97a2ac, [MTN] = 0x8b96a1,
                                            [CHAN] = 0x7a8590};
static inline float gd_pad_at(int x, int y)
{
    return x < 0 || y < 0 || x >= MW || y >= MH ? 0 : gd_pad[y * MW + x];
}
/* 1 on a pad, falling to 0 a tile away: its edge is a little outside the building. */
static float gd_pad_field(float wx, float wy)
{
    struct gd_where a = gd_place(wx, wy);
    return gd_lerp4(&a, gd_pad_at(a.x0, a.y0), gd_pad_at(a.x0 + 1, a.y0), gd_pad_at(a.x0, a.y0 + 1),
                    gd_pad_at(a.x0 + 1, a.y0 + 1));
}
/* A level pad: smooth and flat, with a step round it, shadowed or lit by
 * which way it faces and whether the ground is above or below. */
static struct gd_rgb gd_pads(struct gd_rgb c, const struct gd_where *a, float wx, float wy, float dpp, float grain)
{
    int x = a->x0, y = a->y0;
    if (!(gd_pad_at(x, y) + gd_pad_at(x + 1, y) + gd_pad_at(x, y + 1) + gd_pad_at(x + 1, y + 1)))
        return c;
    float p = gd_pad_field(wx, wy), dot = 1.0f / (T * dpp) * 1.6f;
    float inside = gd_cover(p, .3f, dot);
    if (inside <= 0)
        return c;
    /* the ground's height and the pad's colour, blended from the four tiles round */
    int k0 = gd_at(x, y), k1 = gd_at(x + 1, y), k2 = gd_at(x, y + 1), k3 = gd_at(x + 1, y + 1);
    float rise = gd_lerp4(a, gd_rise[k0], gd_rise[k1], gd_rise[k2], gd_rise[k3]);
    struct gd_rgb q0 = gd_hex(gd_pad_colour[k0]), q1 = gd_hex(gd_pad_colour[k1]);
    struct gd_rgb q2 = gd_hex(gd_pad_colour[k2]), q3 = gd_hex(gd_pad_colour[k3]);
    struct gd_rgb flat = {gd_lerp4(a, q0.r, q1.r, q2.r, q3.r), gd_lerp4(a, q0.g, q1.g, q2.g, q3.g),
                          gd_lerp4(a, q0.b, q1.b, q2.b, q3.b)};
    flat = gd_scale(flat, .97f + grain * .06f);
    /* the step: a band a point or so wide inside the edge */
    float wall = inside * (1 - gd_cover(p, .43f, dot));
    float e = 1.5f, toward = gd_clamp((gd_pad_field(wx + e, wy + e) - gd_pad_field(wx - e, wy - e)) * 3) -
                            gd_clamp((gd_pad_field(wx - e, wy - e) - gd_pad_field(wx + e, wy + e)) * 3);
    /* toward > 0: the pad's top left side. Cut in, that wall faces away
     * from the light; built up, it faces it. */
    float light = -toward * rise;
    struct gd_rgb step = gd_scale(flat, 1 + light * .38f);
    struct gd_rgb k = gd_mix(flat, step, wall / (inside > 0 ? inside : 1));
    /* a crisp seam where the pad meets the ground */
    k = gd_scale(k, 1 - gd_clamp(1 - fabsf(p - .3f) / (dot * .9f)) * .25f);
    return gd_mix(c, k, inside);
}

/* The colour of the ground at world point (wx, wy); dpp is dots a point. */
static u32 gd_colour(float wx, float wy, float dpp)
{
    struct gd_where a = gd_place(wx, wy);
    int gx = a.x0 + 1 < 0 ? 0 : a.x0 + 1 > MW ? MW : a.x0 + 1, gy = a.y0 + 1 < 0 ? 0 : a.y0 + 1 > MH ? MH : a.y0 + 1;
    int kinds_here = gd_kinds[gy * (MW + 1) + gx];
    float dot = 1.0f / (T * dpp) * 1.6f;          /* a dot and a bit, in field units */
    float n1 = gd_n(wx * .3f, wy * .3f), n2 = gd_n(wx * 1.3f + 37, wy * 1.3f + 11);
    float wob = (gd_n(wx * .45f + 140, wy * .45f + 60) - .5f) * .3f;

    /* ice bedrock: soft blotches, grain, and now and then a fine crack */
    float grain = gd_n(wx * 3.1f + 17, wy * 3.1f + 5) - .5f;
    float peb = .24f, pebsize = 1.0f;              /* pebbles: how many, how big */
    struct gd_rgb c = gd_scale(gd_hex(0x7f8a96), .96f + n1 * .07f + (n2 - .5f) * .05f + grain * .09f);
    {
        float on = gd_clamp((gd_n(wx * .1f + 7, wy * .1f + 210) - .7f) * 6);
        if (on > 0) {
            float crack = fabsf(gd_n(wx * .4f + 300, wy * .4f + 80) - .5f) * T * 1.2f;
            c = gd_mix(c, gd_hex(0x58636f), gd_clamp(1.3f - crack * dpp * 1.2f) * on * .6f);
        }
    }
    if (kinds_here == 1 << ICE)
        goto pebbles;

    /* crater floors: paler, smooth, darker at the foot of the rim */
    if (kinds_here & 1 << CRATER) {
        float fc = gd_field_at(&a, CRATER);
        if (fc > 0) {
            struct gd_rgb k = gd_scale(gd_hex(0x939ea9), .96f + n1 * .08f);
            k = gd_scale(k, .8f + .2f * gd_clamp(fc * 1.7f - .35f));
            float cov = gd_cover(fc, .45f + wob * .5f, dot + .03f);
            c = gd_mix(c, k, cov);
            peb += cov * .1f;
        }
    }

    /* river channels: sunk into the ice, the far bank lit, streaks along them */
    if (kinds_here & 1 << CHAN) {
        float fch = gd_field_at(&a, CHAN);
        if (fch > 0) {
            float e = 2.5f, slope = (gd_field(wx - e, wy - e, CHAN) - gd_field(wx + e, wy + e, CHAN)) * 1.6f;
            float st = gd_n(wx * .9f + 50, wy * .18f);
            struct gd_rgb k = gd_scale(gd_hex(0x616c77), .86f + st * .2f);
            float bank = gd_clamp(1 - fabsf(fch - .5f) * 5);
            k = gd_scale(k, 1 + slope * bank * .45f);
            c = gd_mix(c, k, gd_cover(fch, .42f + wob * .5f, dot + .02f));
        }
    }

    /* dune sand: ripples lit on one side, thinning out at the edge */
    if (kinds_here & 1 << DUNE) {
        float fd = gd_field_at(&a, DUNE);
        if (fd > 0) {
            float ph = wx * .25f + wy * .69f + gd_n(wx * .25f, wy * .25f + 400) * 11.0f;
            /* a long lit slope up to a sharp crest, then a short dark one */
            float f = ph * .2f - floorf(ph * .2f), lit = f < .78f ? f / .78f : 0;
            float crest = gd_clamp(1 - fabsf(f - .78f) * 1.25f * dpp * 4);   /* a dot or so wide */
            struct gd_rgb k = gd_mix(gd_hex(0x2c2018), gd_hex(0x5e4634), lit * lit);
            k = gd_mix(k, gd_hex(0x75583f), crest * .6f);
            k = gd_scale(k, .92f + n2 * .1f + grain * .12f);
            float cov = gd_cover(fd, .4f + wob, dot + .02f);
            c = gd_mix(c, k, cov);
            peb -= cov * .3f;
        }
    }

    /* shore and lake */
    if (kinds_here & (1 << LAKE | 1 << SHORE)) {
        float fl = gd_field_at(&a, LAKE), fs = gd_field_at(&a, SHORE);
        if (fs > 0 || fl > 0) {   /* dark gravel, wet and darker by the lake */
            float g = gd_n(wx * 2.4f + 9, wy * 2.4f + 3);
            struct gd_rgb k = gd_scale(gd_hex(0x4f4a43), .8f + g * .4f);
            k = gd_mix(k, gd_hex(0x2b2b29), gd_clamp((fl - .2f) * 3.2f));
            float cov = gd_cover(fs + fl, .45f + wob * .4f, dot + .04f);
            c = gd_mix(c, k, cov);
            peb += cov * .35f;
            pebsize -= cov * .35f;
        }
        if (fl > 0) {   /* black methane, a little lighter in the shallows, long faint ripples */
            float edge = .5f + wob * .3f;
            struct gd_rgb k = gd_mix(gd_hex(0x1d2b33), gd_hex(0x070c0f), gd_clamp((fl - edge) * 3.5f));
            float rip = gd_n(wx * .22f + 20, wy * 1.5f + 70);
            k = gd_mix(k, gd_hex(0x2c4250), gd_clamp(1 - fabsf(rip - .5f) * 38) * .35f);
            float cov = gd_cover(fl, edge, dot);
            c = gd_mix(c, k, cov);
            c = gd_mix(c, gd_hex(0x71838c), gd_clamp(1 - fabsf(fl - edge) / (dot * 1.2f)) * .3f);
            peb *= 1 - cov;
        }
    }

    /* mountains: a height, lit from the top left; a soft shadow to the bottom right */
    if (kinds_here & 1 << MTN) {
        float fm = gd_field_at(&a, MTN), edge = .5f + wob * .4f;
        float sh = gd_field(wx - 5, wy - 6, MTN) - fm;       /* shadow cast from the top left */
        c = gd_scale(c, 1 - gd_clamp((sh - .05f) * 2.2f) * .42f);
        c = gd_scale(c, 1 - gd_clamp((fm - (edge - .25f)) * 3.5f) * .2f);
        if (fm > edge - dot) {
            float h = gd_height(wx, wy), e = .7f;
            float dx = gd_height(wx + e, wy) - gd_height(wx - e, wy), dy = gd_height(wx, wy + e) - gd_height(wx, wy - e);
            float nx = -dx * 7, ny = -dy * 7, l = sqrtf(nx * nx + ny * ny + 1);
            float lit = gd_clamp((nx * -.58f + ny * -.62f + .52f) / l);
            struct gd_rgb k = gd_mix(gd_hex(0x3c4550), gd_hex(0xbfc9d2), lit);
            k = gd_mix(k, gd_hex(0xdfe6ec), gd_clamp((h - 1.05f) * 2.5f) * lit * .7f);   /* frost on the tops */
            k = gd_scale(k, .92f + (n2 - .5f) * .14f + grain * .1f);
            float cov = gd_cover(fm, edge, dot + .015f);
            c = gd_mix(c, k, cov);
            peb *= 1 - cov;
        }
    }
pebbles:
    if (peb > 0)
        c = gd_pebbles(c, wx, wy, dpp, pebsize, peb);
    c = gd_pads(c, &a, wx, wy, dpp, grain);
    return 0xff000000u | (u32)(gd_clamp(c.r / 255) * 255) << 16 | (u32)(gd_clamp(c.g / 255) * 255) << 8 |
           (u32)(gd_clamp(c.b / 255) * 255);
}

/* ---- Kept tiles ---- */

static int gd_dpp;                 /* the dots a point the kept tiles are drawn at */
static u32 *gd_pool;               /* gd_slots tiles, each T * gd_dpp dots square */
static int gd_slots, gd_hand;
static short gd_slot_of[MW * MH];  /* each tile's slot, or -1 */
static int *gd_tile_in;            /* each slot's tile, or -1 */
static u32 *gd_used, gd_frame;     /* the frame each slot was last drawn in */

static void gd_forget(void)
{
    for (int i = 0; i < MW * MH; i++)
        gd_slot_of[i] = -1;
    for (int i = 0; i < gd_slots; i++) {
        gd_tile_in[i] = -1;
        gd_used[i] = 0;
    }
}

/* Room for `slots` tiles at dpp dots a point; false if there's no memory. */
static bool gd_room(int dpp, int slots)
{
    free(gd_pool);
    free(gd_tile_in);
    free(gd_used);
    usize side = (usize)T * (usize)dpp;
    gd_pool = malloc(side * side * 4 * (usize)slots);
    gd_tile_in = malloc(sizeof *gd_tile_in * (usize)slots);
    gd_used = malloc(sizeof *gd_used * (usize)slots);
    gd_slots = gd_pool && gd_tile_in && gd_used ? slots : 0;
    gd_dpp = dpp;
    gd_hand = 0;
    gd_forget();
    return gd_slots > 0;
}

/* Drawing ahead: the tiles in view at the last frame, and how many
 * tiles round them are kept ready (ground_view, ground_ahead). */
static int gd_vx0, gd_vy0, gd_vx1, gd_vy1, gd_ring;

/* True if tile t is in view or in the ring round it. */
static bool gd_near(int t)
{
    if (t < 0 || !gd_ring)
        return false;
    int x = t % MW, y = t / MW;
    return x >= gd_vx0 - gd_ring && x <= gd_vx1 + gd_ring && y >= gd_vy0 - gd_ring && y <= gd_vy1 + gd_ring;
}

/* A slot for a new tile: first one whose tile is free or far from the
 * view (there is one: ground_view makes room for more than the view and
 * ring hold), else the next not drawn this frame, as before drawing
 * ahead (there's always one, as there's room for more than the view). */
static int gd_pick(void)
{
    for (int n = 0; n < gd_slots; n++) {
        int s = gd_hand;
        gd_hand = (gd_hand + 1) % gd_slots;
        if (gd_used[s] != gd_frame && !gd_near(gd_tile_in[s]))
            return s;
    }
    while (gd_used[gd_hand] == gd_frame)
        gd_hand = (gd_hand + 1) % gd_slots;
    int s = gd_hand;
    gd_hand = (gd_hand + 1) % gd_slots;
    return s;
}

/* Tile (tx, ty)'s picture, drawn now if it isn't kept. */
static const u32 *gd_tile(int tx, int ty)
{
    int t = ty * MW + tx, s = gd_slot_of[t];
    usize side = (usize)T * (usize)gd_dpp;
    if (s < 0) {
        s = gd_pick();
        if (gd_tile_in[s] >= 0)
            gd_slot_of[gd_tile_in[s]] = -1;
        gd_tile_in[s] = t;
        gd_slot_of[t] = (short)s;
        u32 *p = gd_pool + side * side * (usize)s;
        float step = 1.0f / (float)gd_dpp, x0 = (float)(tx * T) + step * .5f, y0 = (float)(ty * T) + step * .5f;
        for (usize j = 0; j < side; j++)
            for (usize i = 0; i < side; i++)
                *p++ = gd_colour(x0 + (float)i * step, y0 + (float)j * step, (float)gd_dpp);
    }
    gd_used[s] = gd_frame;
    return gd_pool + side * side * (usize)s;
}

/* Buildings come and go: their tiles and the ones round them need new
 * pads. True if any did (the ground looks different). */
static bool ground_pads(void)
{
    if (gd_map != map_made) {           /* a new map: everything from the start */
        gd_init();
        gd_map = map_made;
        gd_forget();
    }
    bool changed = false;
    for (int i = 0; i < MW * MH; i++) {
        u8 want = occ[i] >= 0;
        if (gd_pad[i] == want)
            continue;
        changed = true;
        gd_pad[i] = want;
        for (int j = -1; j <= 1; j++)
            for (int k = -1; k <= 1; k++) {
                int x = i % MW + k, y = i / MW + j;
                if (x < 0 || y < 0 || x >= MW || y >= MH || gd_slot_of[y * MW + x] < 0)
                    continue;
                gd_tile_in[gd_slot_of[y * MW + x]] = -1;
                gd_slot_of[y * MW + x] = -1;
            }
    }
    return changed;
}

/* The view this frame: the map from (cam_x, cam_y), vw by vh map points,
 * at the D in use, with `ring` tiles round it kept ready by ground_ahead.
 * Room is sized for the biggest the view can be, wherever it is, so
 * moving never makes room again (that would draw every tile at once). */
static void ground_view(int cam_x, int cam_y, int vw, int vh, int ring)
{
    gd_vx0 = cam_x / T;
    gd_vy0 = cam_y / T;
    gd_vx1 = (cam_x + vw - 1) / T;
    gd_vy1 = (cam_y + vh - 1) / T;
    int w = vw / T + 2 + 2 * ring, h = vh / T + 2 + 2 * ring;
    int keep = (w < MW ? w : MW) * (h < MH ? h : MH);
    if (D != gd_dpp || gd_slots <= keep) {
        gd_ring = 0;                    /* not while there's no room for it */
        if (!gd_room(D, keep + keep / 4 + 16))
            gd_room(D, keep + 16);
    }
    gd_ring = gd_slots > keep ? ring : 0;
}

/* Spare time after a frame: draw the tiles in the ring round the view
 * that aren't kept, nearest the view first, until `ms` milliseconds have
 * gone (the last tile may go a little over). They look the same as tiles
 * drawn when they come into view: only when they're drawn changes. True
 * if there are more to draw. */
static bool ground_ahead(u64 ms)
{
    if (!gd_ring || !gd_slots || gd_map != map_made)
        return false;
    u64 start = gs_uptime();
    for (int d = 1; d <= gd_ring; d++) {
        int x0 = gd_vx0 - d, y0 = gd_vy0 - d, x1 = gd_vx1 + d, y1 = gd_vy1 + d;
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                if (y != y0 && y != y1 && x == x0 + 1)
                    x = x1;             /* only the ring d tiles out */
                if (x < 0 || y < 0 || x >= MW || y >= MH || gd_slot_of[y * MW + x] >= 0)
                    continue;
                if (gs_uptime() - start >= ms)
                    return true;
                gd_tile(x, y);
            }
    }
    return false;
}

/* The ground in the map view: the map from (cam_x, cam_y), vw by vh map
 * points, at the D, ox, oy and clip in use, its top left at (VX, VY). */
static void ground_draw(int cam_x, int cam_y, int vw, int vh)
{
    ground_pads();                      /* first: it sets a new map up */
    int tx0 = cam_x / T, ty0 = cam_y / T, tx1 = (cam_x + vw - 1) / T, ty1 = (cam_y + vh - 1) / T;
    if (tx1 >= MW) tx1 = MW - 1;
    if (ty1 >= MH) ty1 = MH - 1;
    int need = (tx1 - tx0 + 2) * (ty1 - ty0 + 2);
    if ((D != gd_dpp || need > gd_slots) && !gd_room(D, need * 3 / 2) && !gd_room(D, need)) {
        for (int ty = ty0; ty <= ty1; ty++)       /* no memory: plain colours */
            for (int tx = tx0; tx <= tx1; tx++)
                fill(VX + tx * T - cam_x, VY + ty * T - cam_y, T, T, RGB(mini_colour[map[ty * MW + tx]]));
        return;
    }
    gd_frame++;
    int side = T * D, lo_x = cx0 > 0 ? cx0 : 0, lo_y = cy0 > 0 ? cy0 : 0;
    int hi_x = cx1 < dots_w ? cx1 : dots_w, hi_y = cy1 < dots_h ? cy1 : dots_h;
    for (int ty = ty0; ty <= ty1; ty++)
        for (int tx = tx0; tx <= tx1; tx++) {
            int x0 = ox + (VX + tx * T - cam_x) * D, y0 = oy + (VY + ty * T - cam_y) * D;
            int lx = x0 > lo_x ? x0 : lo_x, ly = y0 > lo_y ? y0 : lo_y;
            int hx = x0 + side < hi_x ? x0 + side : hi_x, hy = y0 + side < hi_y ? y0 + side : hi_y;
            if (lx >= hx || ly >= hy)
                continue;
            const u32 *src = gd_tile(tx, ty);
            for (int y = ly; y < hy; y++)
                memcpy(dots + (usize)y * dots_stride + lx, src + (usize)(y - y0) * side + (lx - x0),
                       (usize)(hx - lx) * 4);
        }
}
