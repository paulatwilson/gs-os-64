/* Oceanus: drawing. Everything is in game points (the screen is 640 by
 * 400 of them). A point is D by D dots: the window's zoom times the
 * screen's own scale. The terrain and the pixel letters are drawn straight
 * into the canvas's dots, which is far quicker than a shape at a time; the
 * buildings are drawn smooth by Ink (smooth.h), and so are the soft lamp
 * glows at night. Colours are from docs/designs/oceanus.html. */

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

/* ---- Buildings ---- */

static float dist(float x, float y) { return sqrtf(x * x + y * y); }

/* Saves keep these numbers: add new kinds at the end. Phase 2 (industry)
 * added the pyrolyser to the shed. */
enum { HULL, DOME, MINE, MELTER, SPLITTER, GREEN, BURNER, WIND, REACTOR, SCRUBBER, PUMP, TANK, PAD, TUNNEL,
       PYRO, HARVEST, PLASTICS, AMMONIA, WORKSHOP, SILO, SHED, KINDS };
