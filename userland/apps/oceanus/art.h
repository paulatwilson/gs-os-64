/* Oceanus: drawing. Everything is pixel art in game points (the screen is
 * 640 by 400 of them). A point is D by D dots: the window's zoom times the
 * screen's own scale. The terrain and sprites are drawn straight into the
 * canvas's dots, which is far quicker than a shape at a time; Ink draws
 * the soft lamp glows at night. Colours are from docs/designs/oceanus.html. */

enum { SW = 640, SH = 400, T = 16 };
enum { VX = 0, VY = 12, VW = 544, VH = 368, PX = 544, SY = 380 };   /* map view, panel, status bar */

/* ---- Dots ---- */

static u32 *dots;
static int dots_w, dots_h, dots_stride, D = 1, ox, oy;
static int cx0, cy0, cx1 = 1 << 30, cy1 = 1 << 30;   /* clip, in dots */

/* Clip to a box in points, at the D, ox and oy in use when it's called:
 * the zoomed map view sets its own and clips in those. */
static void clip(int x0, int y0, int x1, int y1)
{
    cx0 = ox + x0 * D; cy0 = oy + y0 * D; cx1 = ox + x1 * D; cy1 = oy + y1 * D;
}
static void noclip(void) { clip(0, 0, SW, SH); }

static inline u32 mix(u32 d, u32 s)
{
    u32 a = s >> 24;
    if (a == 255)
        return s;
    if (!a)
        return d;
    u32 ia = 255 - a, out = 0xff000000u;
    for (int sh = 0; sh < 24; sh += 8)
        out |= ((((s >> sh) & 255) * a + ((d >> sh) & 255) * ia) / 255) << sh;
    return out;
}

static void fill(int x, int y, int w, int h, u32 c)
{
    if (w <= 0 || h <= 0 || !(c >> 24))
        return;
    int dx0 = ox + x * D, dy0 = oy + y * D, dx1 = dx0 + w * D, dy1 = dy0 + h * D;
    if (dx0 < cx0) dx0 = cx0;
    if (dy0 < cy0) dy0 = cy0;
    if (dx1 > cx1) dx1 = cx1;
    if (dy1 > cy1) dy1 = cy1;
    if (dx0 < 0) dx0 = 0;
    if (dy0 < 0) dy0 = 0;
    if (dx1 > dots_w) dx1 = dots_w;
    if (dy1 > dots_h) dy1 = dots_h;
    if (dx0 >= dx1 || dy0 >= dy1)
        return;
    for (int r = dy0; r < dy1; r++) {
        u32 *p = dots + (usize)r * dots_stride;
        if ((c >> 24) == 255)
            for (int k = dx0; k < dx1; k++)
                p[k] = c;
        else
            for (int k = dx0; k < dx1; k++)
                p[k] = mix(p[k], c);
    }
}
#define RGB(h) (0xff000000u | (u32)(h))
#define RGBA(h, a) ((u32)(a) << 24 | (u32)(h))

/* A sprite: ARGB pixels, alpha 0 is see-through. */
struct sprite {
    int w, h;
    u32 *px;
};

static void blit(const struct sprite *s, int x, int y)
{
    for (int j = 0; j < s->h; j++)
        for (int i = 0; i < s->w; i++) {
            u32 c = s->px[j * s->w + i];
            if (c >> 24)
                fill(x + i, y + j, 1, 1, c);
        }
}
/* The same, shrunk to fit a box (the build panel's icons): every n-th pixel. */
static void blit_small(const struct sprite *s, int x, int y, int size)
{
    int big = s->w > s->h ? s->w : s->h;
    for (int j = 0; j < size; j++)
        for (int i = 0; i < size; i++) {
            int si = i * big / size, sj = j * big / size;
            if (si >= s->w || sj >= s->h)
                continue;
            u32 c = s->px[sj * s->w + si];
            if (c >> 24)
                fill(x + i, y + j, 1, 1, c | 0xff000000u);
        }
}

/* ---- Letters: our own 5 by 7 pixel letters (the same as Ratbags') ---- */

static const char *const glyph[128] = {
    [32] = "...................................",
    [65] = ".###.#...##...#######...##...##...#",
    [66] = "####.#...##...#####.#...##...#####.",
    [67] = ".###.#...##....#....#....#...#.###.",
    [68] = "####.#...##...##...##...##...#####.",
    [69] = "######....#....####.#....#....#####",
    [70] = "######....#....####.#....#....#....",
    [71] = ".###.#...##....#.####...##...#.####",
    [72] = "#...##...##...#######...##...##...#",
    [73] = ".###...#....#....#....#....#...###.",
    [74] = "..###...#....#....#....#.#..#..##..",
    [75] = "#...##..#.#.#..##...#.#..#..#.#...#",
    [76] = "#....#....#....#....#....#....#####",
    [77] = "#...###.###.#.##.#.##...##...##...#",
    [78] = "#...##...###..##.#.##..###...##...#",
    [79] = ".###.#...##...##...##...##...#.###.",
    [80] = "####.#...##...#####.#....#....#....",
    [81] = ".###.#...##...##...##.#.##..#..##.#",
    [82] = "####.#...##...#####.#.#..#..#.#...#",
    [83] = ".###.#...##.....###.....##...#.###.",
    [84] = "#####..#....#....#....#....#....#..",
    [85] = "#...##...##...##...##...##...#.###.",
    [86] = "#...##...##...##...##...#.#.#...#..",
    [87] = "#...##...##...##.#.##.#.###.###...#",
    [88] = "#...##...#.#.#...#...#.#.#...##...#",
    [89] = "#...##...#.#.#...#....#....#....#..",
    [90] = "#####....#...#...#...#...#....#####",
    [48] = ".###.#...##..###.#.###..##...#.###.",
    [49] = "..#...##....#....#....#....#...###.",
    [50] = ".###.#...#....#...#...#...#...#####",
    [51] = "#####...#...#.....#.....##...#.###.",
    [52] = "...#...##..#.#.#..#.#####...#....#.",
    [53] = "######....####.....#....##...#.###.",
    [54] = "..##..#...#....####.#...##...#.###.",
    [55] = "#####....#...#...#...#....#....#...",
    [56] = ".###.#...##...#.###.#...##...#.###.",
    [57] = ".###.#...##...#.####....#...#..##..",
    [46] = "................................#..",
    [44] = "...........................#...#...",
    [33] = "..#....#....#....#....#.........#..",
    [63] = ".###.#...#....#...#...#.........#..",
    [45] = "...............#####...............",
    [58] = ".......#...................#.......",
    [47] = "....#...#....#...#...#....#...#....",
    [39] = "..#....#...#.......................",
    [37] = "##..###.#....#...#...#....#.###..##",
    [43] = ".......#....#..#####..#....#.......",
    [62] = "#.....#.....#.....#...#...#...#....",   /* > */
    [124] = "..#....#....#....#....#....#....#..",  /* | */
    [40] = "...#...#...#....#....#.....#.....#.",   /* ( */
    [41] = ".#.....#.....#....#....#...#...#...",   /* ) */
    [61] = "..........#####.....#####..........",   /* = */
};

static int words(int x, int y, const char *s, int size, u32 c)
{
    for (; *s; s++) {
        unsigned ch = (u8)*s;
        if (ch >= 'a' && ch <= 'z')
            ch -= 32;
        const char *g = ch < 128 ? glyph[ch] : NULL;
        if (!g)
            g = glyph['?'];
        for (int i = 0; i < 35; i++)
            if (g[i] == '#')
                fill(x + i % 5 * size, y + i / 5 * size, size, size, c);
        x += 6 * size;
    }
    return x;
}
static int words_width(const char *s, int size) { return (int)strlen(s) * 6 * size - size; }
static void centred(int y, const char *s, int size, u32 c)
{
    words((SW - words_width(s, size)) / 2, y, s, size, c);
}

/* ---- Numbers for the look: the same hash as the design pack ---- */

static u32 hsh(int x, int y, int k)
{
    u32 n = (u32)x * 374761393u ^ (u32)y * 668265263u ^ (u32)(k + 1) * 1442695041u;
    n = (n ^ (n >> 13)) * 1274126177u;
    n ^= n >> 16;
    return n;
}
static float hf(int x, int y, int k) { return (float)hsh(x, y, k) / 4294967296.0f; }

/* ---- Terrain ---- */

enum { ICE, DUNE, LAKE, SHORE, CRATER, MTN, CHAN, TERRAINS };
static const char *const terrain_name[] = {"ICE BEDROCK", "DUNE SAND", "METHANE LAKE", "SHORE", "CRATER FLOOR",
                                           "MOUNTAIN", "RIVER CHANNEL"};
/* The terrain's colours, by number: the terrain picture keeps one byte a point. */
enum { P_ICE, P_ICE_L, P_ICE_D, P_CRACK, P_CRATER, P_CRATER_L, P_CHAN, P_CHAN_D, P_CHAN_L, P_DUNE, P_DUNE_C,
       P_DUNE_S, P_LAKE, P_LAKE_B, P_SHORE, P_SHORE_L, P_SHORE_D, P_WET, P_MTN, P_MTN_HI, P_MTN_M, P_MTN_D,
       P_ROCK, PALETTE };
static const u32 palette[PALETTE] = {
    0x7f8a96, 0x97a2ad, 0x6c7783, 0x5f6a76, 0x8b96a1, 0x9aa5b0, 0x66717c, 0x5a646f, 0x727d88, 0x3d2c22, 0x56402f,
    0x2c1f18, 0x0b1115, 0x111b21, 0x4b4640, 0x5d5750, 0x3a3631, 0x2a2a28, 0x6a7480, 0xa7b1bb, 0x8a949e, 0x55606b,
    0x4b5460};
static const u32 mini_colour[TERRAINS] = {0x7f8a96, 0x3d2c22, 0x0b1115, 0x4b4640, 0x8b96a1, 0xa7b1bb, 0x66717c};

/* ---- Buildings' pictures ---- */

static u32 *sp;            /* the sprite being drawn */
static int spw, sph;
static void s_rect(int x, int y, int w, int h, u32 c)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            if (i >= 0 && j >= 0 && i < spw && j < sph)
                sp[j * spw + i] = (c >> 24) == 255 || !(sp[j * spw + i] >> 24) ? c : mix(sp[j * spw + i], c);
}
/* Shadows go on empty ground: kept see-through-ish rather than mixed with nothing. */
static void s_shadow(int x, int y, int w, int h)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            if (i >= 0 && j >= 0 && i < spw && j < sph && !(sp[j * spw + i] >> 24))
                sp[j * spw + i] = RGBA(0, 0x4c);
}
static void s_disc(int cx, int cy, int r, u32 c)
{
    for (int yy = -r; yy < r; yy++) {
        float m = (float)yy + 0.5f;
        int hw = (int)(sqrtf((float)(r * r) - m * m > 0 ? (float)(r * r) - m * m : 0) + 0.5f);
        s_rect(cx - hw, cy + yy, hw * 2, 1, c);
    }
}
static void s_plate(int w, int h)
{
    s_rect(1, 1, w - 2, h - 2, RGB(0x4a4f57));
    s_rect(1, 1, w - 2, 1, RGB(0x6a717b));
    s_rect(1, 1, 1, h - 2, RGB(0x6a717b));
    s_rect(1, h - 2, w - 2, 1, RGB(0x2f343a));
    s_rect(w - 2, 1, 1, h - 2, RGB(0x2f343a));
}
static float dist(float x, float y) { return sqrtf(x * x + y * y); }

/* Saves keep these numbers: add new kinds at the end. Phase 2 (industry)
 * added the pyrolyser to the shed. */
enum { HULL, DOME, MINE, MELTER, SPLITTER, GREEN, BURNER, WIND, REACTOR, SCRUBBER, PUMP, TANK, PAD, TUNNEL,
       PYRO, HARVEST, PLASTICS, AMMONIA, WORKSHOP, SILO, SHED, KINDS };
static struct sprite sprites[KINDS];

static void draw_kind(int k)
{
    switch (k) {
    case HULL:
        s_shadow(8, 27, 38, 3);
        for (int i = 0; i < 4; i++) {
            int x = i % 2 ? 38 : 6, y = i < 2 ? 3 : 26;
            s_rect(x, y, 4, 3, RGB(0x3a3f46));
            s_rect(x + 1, y + 1, 2, 1, RGB(0x6a717b));
        }
        s_rect(8, 6, 1, 4, RGB(0x6a717b)); s_rect(40, 6, 1, 4, RGB(0x6a717b));
        s_rect(8, 22, 1, 4, RGB(0x6a717b)); s_rect(40, 22, 1, 4, RGB(0x6a717b));
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 48; x++) {
                int sx = x < 10 ? 10 : x > 40 ? 40 : x;
                if (dist((float)(x - sx), (float)(y - 16)) > 7.5f)
                    continue;
                u32 c = y <= 11 ? 0xece6d6 : y >= 21 ? 0x9e978a : 0xcfc8b8;
                if (x < 5)
                    c = 0x7d776c;
                else if (x >= 20 && x <= 23)
                    c = y <= 11 ? 0xffb066 : y >= 21 ? 0xc45f10 : 0xf5821f;
                else if ((y == 14 || y == 15) && (x == 27 || x == 28 || x == 31 || x == 32 || x == 35 || x == 36))
                    c = 0xfdb827;
                s_rect(x, y, 1, 1, RGB(c));
            }
        s_rect(44, 12, 3, 3, RGB(0x3a3f46));
        s_rect(44, 17, 3, 3, RGB(0x3a3f46));
        break;
    case DOME:
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                float dx = (float)x - 15.5f, dy = (float)y - 15.5f, d = dist(dx, dy);
                u32 c;
                if (d > 15.5f) {
                    if (d < 16.6f && dx + dy > 4)
                        s_shadow(x, y, 1, 1);
                    continue;
                }
                if (d > 13.5f) c = dx + dy < 0 ? 0x6a717b : 0x40464e;
                else if (d < 4.5f) c = d < 2.5f ? 0xffe0a0 : 0xffb84a;
                else if (dx + dy < -12 && d < 12.5f) c = 0xa8d2e0;
                else if ((x - 3) % 6 == 0 || (y - 3) % 6 == 0) c = 0x3f6878;
                else c = dx + dy > 9 ? 0x4c7a8c : 0x679bb0;
                s_rect(x, y, 1, 1, RGB(c));
            }
        break;
    case GREEN:
        s_shadow(2, 2, 30, 30);
        s_rect(1, 1, 30, 30, RGB(0x3a3f46));
        s_rect(3, 3, 26, 26, RGB(0xa04a8e));
        for (int r = 0; r < 5; r++) {
            s_rect(4, 5 + r * 5, 24, 2, RGB(0x61bb46));
            s_rect(4, 7 + r * 5, 24, 1, RGB(0x3f7f2e));
        }
        for (int x = 3; x < 29; x += 7)
            s_rect(x, 3, 1, 26, RGB(0xd9a6d0));
        s_rect(3, 3, 26, 1, RGB(0xe9c4e2));
        s_rect(1, 30, 30, 1, RGB(0x22262b));
        break;
    case MINE:
        s_disc(8, 8, 6, RGB(0x3a3f46));
        s_disc(8, 8, 4, RGB(0x1c2024));
        s_rect(1, 7, 14, 2, RGB(0xfdb827)); s_rect(1, 8, 14, 1, RGB(0xc98a12));
        s_rect(7, 1, 2, 14, RGB(0xfdb827)); s_rect(8, 1, 1, 14, RGB(0xc98a12));
        s_rect(2, 2, 2, 2, RGB(0xc9d3dc)); s_rect(12, 12, 2, 2, RGB(0xc9d3dc)); s_rect(13, 3, 1, 1, RGB(0xc9d3dc));
        break;
    case MELTER:
        s_plate(16, 16);
        s_disc(7, 8, 5, RGB(0x2f7f9e)); s_disc(6, 7, 2, RGB(0x6cc0dc));
        s_rect(12, 2, 2, 12, RGB(0xc4502a)); s_rect(12, 2, 1, 12, RGB(0xe07a4a));
        break;
    case SPLITTER:
        s_plate(16, 16);
        s_disc(5, 7, 3, RGB(0xe8e8e8)); s_rect(3, 5, 1, 1, RGB(0xffffff));
        s_disc(11, 7, 3, RGB(0x7cc3e8));
        s_rect(3, 12, 10, 1, RGB(0x2f343a)); s_rect(7, 11, 2, 3, RGB(0xfdb827));
        break;
    case SCRUBBER:
        s_plate(16, 16);
        for (int y = 5; y < 14; y += 2)
            s_rect(3, y, 10, 1, RGB(0x2a2e33));
        s_rect(2, 2, 12, 2, RGB(0xf5821f));
        break;
    case PUMP:
        s_rect(1, 4, 14, 8, RGB(0x5f6b78)); s_rect(1, 4, 14, 1, RGB(0x8a929c));
        s_rect(0, 7, 16, 2, RGB(0xf5821f)); s_rect(0, 7, 16, 1, RGB(0xffb066));
        s_disc(5, 8, 2, RGB(0x3a3f46)); s_rect(10, 5, 4, 6, RGB(0xc9d3dc));
        break;
    case BURNER:
        s_rect(1, 1, 14, 14, RGB(0x3a3f46)); s_rect(1, 1, 14, 1, RGB(0x5a616b));
        for (int i = 0; i < 4; i++)
            s_rect(1 + i * 4, 14, 2, 1, RGB(0xfdb827));
        s_disc(8, 8, 5, RGB(0x22262b)); s_disc(8, 8, 3, RGB(0x4a2a18));
        break;
    case WIND:
        s_disc(9, 9, 3, RGBA(0, 0x4c));
        s_disc(8, 8, 3, RGB(0x8a929c)); s_disc(8, 8, 2, RGB(0xc9d3dc));
        break;
    case REACTOR:
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                u32 c;
                if (x < 3 || y < 3 || x > 28 || y > 28)
                    c = ((x + y) >> 2) % 2 ? 0xfdb827 : 0x1c1c24;
                else {
                    float dx = (float)x - 15.5f, dy = (float)y - 15.5f;
                    if (dist(dx, dy) < 9.5f)
                        c = dx + dy < -6 ? 0xeef2f5 : dx + dy > 6 ? 0x9aa3ad : 0xc9d3dc;
                    else
                        c = hf(x, y, 3) < 0.12f ? 0x7a7f86 : 0x8a8f96;
                }
                s_rect(x, y, 1, 1, RGB(c));
            }
        break;
    case TANK:
        s_disc(9, 9, 7, RGBA(0, 0x4c));
        s_disc(8, 8, 7, RGB(0x5f6b78)); s_disc(8, 8, 6, RGB(0x9aa3ad));
        s_disc(7, 7, 3, RGB(0xc9d3dc)); s_disc(8, 8, 1, RGB(0x5f6b78));
        break;
    case PAD:
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                float dx = (float)x - 15.5f, dy = (float)y - 15.5f, d = dist(dx, dy);
                if (d > 15)
                    continue;
                u32 c = 0x2a2e33;
                if (d > 13.5f)
                    c = 0x3a3f46;
                else if (d > 10.5f && d < 12 && ((int)((atan2(dy, dx) + M_PI) * 4 / M_PI)) % 2 == 0)
                    c = 0xfdb827;
                s_rect(x, y, 1, 1, RGB(c));
            }
        s_rect(11, 10, 2, 12, RGB(0xfdb827)); s_rect(19, 10, 2, 12, RGB(0xfdb827)); s_rect(11, 15, 10, 2, RGB(0xfdb827));
        break;
    case TUNNEL:
        s_rect(5, 0, 6, 16, RGB(0x9aa3ad)); s_rect(0, 5, 16, 6, RGB(0x9aa3ad));
        s_rect(7, 7, 2, 2, RGB(0xfdb827));
        break;
    case PYRO:                                 /* a hot retort, with soot piled by it */
        s_plate(16, 16);
        s_disc(7, 7, 5, RGB(0x22262b)); s_disc(7, 7, 3, RGB(0x8a3a12)); s_disc(7, 7, 1, RGB(0xf5821f));
        s_rect(11, 10, 4, 4, RGB(0x1a1512)); s_rect(12, 9, 2, 1, RGB(0x1a1512)); s_rect(11, 10, 1, 1, RGB(0x3a2c22));
        s_rect(2, 13, 7, 1, RGB(0xc9d3dc));
        break;
    case HARVEST:                              /* a tracked scoop for the dune grains */
        s_shadow(3, 4, 13, 12);
        s_rect(2, 3, 12, 2, RGB(0x2a2e33)); s_rect(2, 11, 12, 2, RGB(0x2a2e33));
        for (int x = 2; x < 14; x += 2) {
            s_rect(x, 3, 1, 2, RGB(0x4a4f57)); s_rect(x, 11, 1, 2, RGB(0x4a4f57));
        }
        s_rect(3, 5, 10, 6, RGB(0xfdb827)); s_rect(3, 5, 10, 1, RGB(0xffd27a)); s_rect(3, 10, 10, 1, RGB(0xc98a12));
        s_rect(8, 6, 3, 3, RGB(0x6cc0dc));
        s_rect(13, 4, 2, 8, RGB(0x8a929c)); s_rect(14, 5, 1, 6, RGB(0x5f6b78));
        break;
    case PLASTICS:                             /* methane in, ethylene tanks, white pellets out */
        s_shadow(2, 2, 30, 30);
        s_plate(32, 32);
        s_disc(9, 9, 6, RGB(0xc9d3dc)); s_disc(8, 8, 3, RGB(0xeef2f5));
        s_disc(9, 23, 6, RGB(0xc9d3dc)); s_disc(8, 22, 3, RGB(0xeef2f5));
        s_rect(15, 8, 4, 2, RGB(0xf5821f)); s_rect(15, 22, 4, 2, RGB(0xf5821f));
        s_rect(18, 4, 11, 24, RGB(0x3a3f46)); s_rect(18, 4, 11, 1, RGB(0x6a717b));
        for (int i = 0; i < 12; i++)
            s_rect(20 + (int)(hf(i, 1, 5) * 7), 7 + (int)(hf(i, 2, 5) * 18), 2, 2, RGB(0xf4f1e8));
        break;
    case AMMONIA:                              /* tall reactor columns and a cold box */
        s_shadow(2, 2, 30, 30);
        s_plate(32, 32);
        for (int i = 0; i < 3; i++) {
            int x = 5 + i * 8;
            s_rect(x, 4, 6, 18, RGB(0x6cc0dc)); s_rect(x, 4, 2, 18, RGB(0xa8d2e0)); s_rect(x + 5, 4, 1, 18, RGB(0x3f6878));
            s_rect(x, 6 + i * 3, 6, 1, RGB(0x2f7f9e));
        }
        s_rect(4, 24, 24, 5, RGB(0x2a2e33)); s_rect(5, 25, 22, 3, RGB(0x61bb46)); s_rect(5, 25, 22, 1, RGB(0x8fd47a));
        break;
    case WORKSHOP:                             /* a saw-tooth roof over the bench, its big door orange */
        s_shadow(2, 2, 30, 30);
        s_rect(1, 1, 30, 30, RGB(0x5f6b78));
        for (int i = 0; i < 4; i++) {
            s_rect(2, 2 + i * 7, 28, 4, RGB(0x8a929c)); s_rect(2, 2 + i * 7, 28, 1, RGB(0xc9d3dc));
            s_rect(2, 6 + i * 7, 28, 2, RGB(0xa8d2e0));
        }
        s_rect(11, 24, 10, 7, RGB(0xf5821f)); s_rect(11, 24, 10, 1, RGB(0xffb066));
        for (int x = 12; x < 21; x += 2)
            s_rect(x, 26, 1, 5, RGB(0xc45f10));
        break;
    case SILO:                                 /* a round silo for solids */
        s_disc(9, 9, 7, RGBA(0, 0x4c));
        s_disc(8, 8, 7, RGB(0x8a6a3a)); s_disc(8, 8, 6, RGB(0xc9a66b));
        s_disc(8, 8, 4, RGB(0xa8854a)); s_disc(8, 8, 2, RGB(0x6a5030)); s_rect(5, 4, 2, 1, RGB(0xe8cf9a));
        break;
    case SHED:                                 /* a long low shed for parts */
        s_shadow(2, 3, 14, 12);
        s_rect(1, 2, 14, 12, RGB(0x963d97)); s_rect(1, 2, 14, 1, RGB(0xc070c0));
        for (int x = 2; x < 15; x += 3)
            s_rect(x, 3, 1, 11, RGB(0x6a2a6a));
        s_rect(5, 10, 6, 4, RGB(0x2a2e33)); s_rect(5, 10, 6, 1, RGB(0xfdb827));
        break;
    }
}

/* A tunnel joins up with whatever is next to it. */
static void draw_tunnel(int px, int py, bool u, bool d, bool l, bool r, bool night)
{
    u32 base = RGB(0x9aa3ad), edge = RGB(0x5f6b78), lit = RGB(0xc9d3dc);
    fill(px + 5, py + 5, 6, 6, base);
    if (u) fill(px + 5, py, 6, 5, base);
    if (d) fill(px + 5, py + 11, 6, 5, base);
    if (l) fill(px, py + 5, 5, 6, base);
    if (r) fill(px + 11, py + 5, 5, 6, base);
    /* the walls: light on the top and left, dark on the bottom and right */
    fill(px + 4, py + (u ? 0 : 5), 1, (u ? 5 : 0) + 6 + (d ? 5 : 0), l ? 0 : lit);
    fill(px + 11, py + (u ? 0 : 5), 1, (u ? 5 : 0) + 6 + (d ? 5 : 0), r ? 0 : edge);
    fill(px + (l ? 0 : 5), py + 4, (l ? 5 : 0) + 6 + (r ? 5 : 0), 1, u ? 0 : lit);
    fill(px + (l ? 0 : 5), py + 11, (l ? 5 : 0) + 6 + (r ? 5 : 0), 1, d ? 0 : edge);
    if (u && l) fill(px + 4, py + 4, 1, 1, base);
    fill(px + 7, py + 7, 2, 2, RGB(night ? 0xffd27a : 0xfdb827));
}

static void make_sprites(const int (*size)[2])
{
    for (int k = 0; k < KINDS; k++) {
        struct sprite *s = &sprites[k];
        s->w = size[k][0] * T;
        s->h = size[k][1] * T;
        s->px = calloc((usize)s->w * s->h, sizeof(u32));
        if (!s->px)
            continue;
        sp = s->px;
        spw = s->w;
        sph = s->h;
        draw_kind(k);
    }
}
