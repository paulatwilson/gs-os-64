/* Oceanus: drawing. Everything is in game points (the screen is 640 by
 * 400 of them). A point is D by D dots: the window's zoom times the
 * screen's own scale. The pixel letters are drawn straight into the
 * canvas's dots, which is far quicker than a shape at a time; the
 * buildings are drawn smooth by Ink (smooth.h), and so are the soft lamp
 * glows at night. The ground is worked out a dot at a time and kept
 * (ground.h). Colours are from docs/designs/oceanus.html. */

enum { SW = 640, SH = 400, T = 16 };   /* the title's size, and the least the game is */
enum { VX = 0, VY = 12 };

/* The game's size in points (layout): SW by SH, or bigger when the window
 * is a shape whole steps can't fill, such as full screen. The map view
 * takes the room; the panel and status bar stay the same size. */
static int GW = SW, GH = SH;
static int VW = 544, VH = 368, PX = 544, SY = 380;   /* map view, panel, status bar */

/* ---- Dots ---- */

static u32 *dots;
static int dots_w, dots_h, dots_stride, D = 1, ox, oy;

/* Fit the game to w by h dots: D in whole steps, as big as SW by SH
 * allows, then the game's size in points to fill what's left (up to
 * twice SW by SH). True if the size changed. The title stays SW by SH,
 * in the middle (title_origin). */
static bool layout(int w, int h)
{
    D = w / SW < h / SH ? w / SW : h / SH;
    if (D < 1)
        D = 1;
    int gw = w / D, gh = h / D;
    gw = gw < SW ? SW : gw > SW * 2 ? SW * 2 : gw;
    gh = gh < SH ? SH : gh > SH * 2 ? SH * 2 : gh;
    ox = (w - gw * D) / 2;
    oy = (h - gh * D) / 2;
    if (ox < 0) ox = 0;
    if (oy < 0) oy = 0;
    if (gw == GW && gh == GH)
        return false;
    GW = gw;
    GH = gh;
    VW = GW - (SW - 544);
    VH = GH - (SH - 368);
    PX = VW;
    SY = GH - (SH - 380);
    return true;
}
static void title_origin(int w, int h)
{
    ox = (w - SW * D) / 2;
    oy = (h - SH * D) / 2;
    if (ox < 0) ox = 0;
    if (oy < 0) oy = 0;
}
static int cx0, cy0, cx1 = 1 << 30, cy1 = 1 << 30;   /* clip, in dots */

/* Clip to a box in points, at the D, ox and oy in use when it's called:
 * the zoomed map view sets its own and clips in those. */
static void clip(int x0, int y0, int x1, int y1)
{
    cx0 = ox + x0 * D; cy0 = oy + y0 * D; cx1 = ox + x1 * D; cy1 = oy + y1 * D;
}
static void noclip(void) { clip(0, 0, GW, GH); }

/* With no dots (the panels drawn by the GPU: oceanus.c, "the panels on
 * the GPU"), fill hands each box, in dots and clipped, to fill_gpu, and
 * words says when a line of letters is done. */
static void (*fill_gpu)(int x0, int y0, int x1, int y1, u32 c);
static void (*words_done)(void);

/* s (straight alpha) over d (premultiplied, as Ink keeps dots). On solid
 * dots that's the usual mix; on a see-through layer (the GPU's, in
 * oceanus.c) the dot keeps how see-through it is. */
static inline u32 mix(u32 d, u32 s)
{
    u32 a = s >> 24;
    if (a == 255)
        return s;
    if (!a)
        return d;
    u32 ia = 255 - a, out = (a + (d >> 24) * ia / 255) << 24;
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
    if (!dots) {
        if (fill_gpu)
            fill_gpu(dx0, dy0, dx1, dy1, c);
        return;
    }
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
    if (!dots && words_done)
        words_done();                    /* each line of letters is one shape */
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
    if (!dots && words_done)
        words_done();
    return x;
}
static int words_width(const char *s, int size) { return (int)strlen(s) * 6 * size - size; }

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
/* Each kind's colour on the whole-map view. The ground itself is drawn in ground.h. */
static const u32 mini_colour[TERRAINS] = {0x7f8a96, 0x3d2c22, 0x0b1115, 0x4b4640, 0x8b96a1, 0xa7b1bb, 0x66717c};

/* ---- Buildings ---- */

static float dist(float x, float y) { return sqrtf(x * x + y * y); }

/* Saves keep these numbers: add new kinds at the end. Phase 2 (industry)
 * added the pyrolyser to the shed. */
enum { HULL, DOME, MINE, MELTER, SPLITTER, GREEN, BURNER, WIND, REACTOR, SCRUBBER, PUMP, TANK, PAD, TUNNEL,
       PYRO, HARVEST, PLASTICS, AMMONIA, WORKSHOP, SILO, SHED, KINDS };
