/* Oceanus: the fly-through's buildings, from plain shapes (GPU step 6, bit 4).
 *
 * Paul, 8 Dec 2026: simple shapes. Each kind is built from boxes, tubes,
 * cones, balls and roofs, in the 2D art's main colours (smooth.h), lit
 * and hazed like the ground. One mesh a kind, drawn once for each
 * building (fly.h).
 *
 * Shapes are made in the 2D art's points: 16 a tile, so a point is
 * 0.625 m, and the plan matches smooth.h's drawings. x east, y up, z
 * south; the origin is the footprint's north-west corner, on its pad.
 * Heights are in points too (a metre is 1.6). Most buildings go 3
 * points below their pad, so they never float on a slope. */

#define FS_PT 0.625f                       /* metres a point */

static struct {
    foundry_corner *c;
    u32 n, room;
    float top;                             /* the highest point, in points */
    float x0, z0, x1, z1;                  /* what stands above the pad, seen from above (shadows) */
    bool bad;                              /* out of memory */
    u32 alpha;                             /* ff: lit; lower glows (foundry.h); fs_glow */
} fs;

/* What comes next glows: 0 not at all, 255 fully (shows its own colour). */
static void fs_glow(int g) { fs.alpha = (u32)(255 - g); }

static void fs_begin(void)
{
    fs.n = 0;
    fs.top = 0;
    fs.alpha = 255;
    fs.x0 = fs.z0 = 1e9f;
    fs.x1 = fs.z1 = -1e9f;
    fs.bad = false;
}

static void fs_corner(const float p[3], const float n[3], u32 col)
{
    if (fs.n == fs.room) {
        u32 room = fs.room ? fs.room * 2 : 1024;
        foundry_corner *c = realloc(fs.c, room * sizeof(foundry_corner));
        if (!c) {
            fs.bad = true;
            return;
        }
        fs.c = c;
        fs.room = room;
    }
    if (p[1] > fs.top)
        fs.top = p[1];
    if (p[1] > .5f) {
        fs.x0 = p[0] < fs.x0 ? p[0] : fs.x0; fs.x1 = p[0] > fs.x1 ? p[0] : fs.x1;
        fs.z0 = p[2] < fs.z0 ? p[2] : fs.z0; fs.z1 = p[2] > fs.z1 ? p[2] : fs.z1;
    }
    fs.c[fs.n++] = (foundry_corner){ p[0] * FS_PT, p[1] * FS_PT, p[2] * FS_PT, n[0], n[1], n[2], 0, 0,
                                     fs.alpha << 24 | (col & 0xffffff) };
}

static void fs_sub(float o[3], const float a[3], const float b[3])
{
    o[0] = a[0] - b[0]; o[1] = a[1] - b[1]; o[2] = a[2] - b[2];
}
static void fs_cross(float o[3], const float a[3], const float b[3])
{
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}
static float fs_dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void fs_unit(float v[3])
{
    float l = sqrtf(fs_dot(v, v));
    if (l > 0) { v[0] /= l; v[1] /= l; v[2] /= l; }
}

/* A triangle, its corners facing na, nb, nc. It's turned to face the
 * way they point, so callers needn't mind the order. */
static void fs_tri(const float a[3], const float b[3], const float c[3], const float na[3], const float nb[3],
                   const float nc[3], u32 col)
{
    float e1[3], e2[3], f[3], s[3] = { na[0] + nb[0] + nc[0], na[1] + nb[1] + nc[1], na[2] + nb[2] + nc[2] };
    fs_sub(e1, b, a);
    fs_sub(e2, c, a);
    fs_cross(f, e1, e2);
    bool flip = fs_dot(f, s) < 0;
    fs_corner(a, na, col);
    fs_corner(flip ? c : b, flip ? nc : nb, col);
    fs_corner(flip ? b : c, flip ? nb : nc, col);
}

/* A flat four-cornered face (a, b, c, d round its edge), facing n. */
static void fs_quad(const float a[3], const float b[3], const float c[3], const float d[3], const float n[3], u32 col)
{
    fs_tri(a, b, c, n, n, n, col);
    fs_tri(a, c, d, n, n, n, col);
}

static void fs_box(float x0, float y0, float z0, float x1, float y1, float z1, u32 col)
{
    float p[8][3];
    for (int i = 0; i < 8; i++) {
        p[i][0] = i & 1 ? x1 : x0;
        p[i][1] = i & 2 ? y1 : y0;
        p[i][2] = i & 4 ? z1 : z0;
    }
    static const float n[6][3] = { {-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1} };
    static const u8 f[6][4] = { {0, 2, 6, 4}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 1, 3, 2}, {4, 5, 7, 6} };
    for (int i = 0; i < 6; i++)
        fs_quad(p[f[i][0]], p[f[i][1]], p[f[i][2]], p[f[i][3]], n[i], col);
}

/* A round tube from a (radius r0) to b (radius r1): a cylinder, or a cone
 * when one radius is 0. caps: close its ends. */
static void fs_tube(const float a[3], const float b[3], float r0, float r1, int segs, bool caps, u32 col)
{
    float d[3];
    fs_sub(d, b, a);
    float len = sqrtf(fs_dot(d, d));
    if (len <= 0)
        return;
    fs_unit(d);
    float up[3] = { 0, 1, 0 };
    if (fabsf(d[1]) > .9f) { up[0] = 1; up[1] = 0; }
    float u[3], v[3];
    fs_cross(u, up, d);
    fs_unit(u);
    fs_cross(v, d, u);
    float slope = (r0 - r1) / len;
    float back[3] = { -d[0], -d[1], -d[2] };
    for (int k = 0; k < segs; k++) {
        float p0[2][3], p1[2][3], n[2][3];
        for (int e = 0; e < 2; e++) {
            float t = 6.2831853f * (float)(k + e) / (float)segs, cs = cosf(t), sn = sinf(t);
            for (int i = 0; i < 3; i++) {
                float rad = u[i] * cs + v[i] * sn;
                p0[e][i] = a[i] + rad * r0;
                p1[e][i] = b[i] + rad * r1;
                n[e][i] = rad + d[i] * slope;
            }
            fs_unit(n[e]);
        }
        if (r0 > 0)
            fs_tri(p0[0], p0[1], p1[1], n[0], n[1], n[1], col);
        if (r1 > 0)
            fs_tri(p0[0], p1[1], p1[0], n[0], n[1], n[0], col);
        if (caps && r0 > 0)
            fs_tri(a, p0[0], p0[1], back, back, back, col);
        if (caps && r1 > 0)
            fs_tri(b, p1[0], p1[1], d, d, d, col);
    }
}

static void fs_beam(float x0, float y0, float z0, float x1, float y1, float z1, float r, u32 col)
{
    float a[3] = { x0, y0, z0 }, b[3] = { x1, y1, z1 };
    fs_tube(a, b, r, r, 6, true, col);
}

/* An upright tube or cone, centre (x, z), from y0 (radius r0) to y1 (r1). */
static void fs_post(float x, float z, float y0, float y1, float r0, float r1, int segs, u32 col)
{
    float a[3] = { x, y0, z }, b[3] = { x, y1, z };
    fs_tube(a, b, r0, r1, segs, true, col);
}

/* A ball, radius r, `sy` times as tall; half: only its top half. */
static void fs_ball(float x, float y, float z, float r, float sy, bool half, u32 col)
{
    enum { SEGS = 16 };
    int rings = half ? 4 : 8;
    for (int j = 0; j < rings; j++)
        for (int k = 0; k < SEGS; k++) {
            float p[4][3], n[4][3];
            for (int c = 0; c < 4; c++) {
                float th = 3.1415927f * (float)(j + (c >> 1)) / 8, ph = 6.2831853f * (float)(k + (c & 1)) / SEGS;
                float ux = sinf(th) * cosf(ph), uy = cosf(th), uz = sinf(th) * sinf(ph);
                p[c][0] = x + ux * r; p[c][1] = y + uy * r * sy; p[c][2] = z + uz * r;
                n[c][0] = ux; n[c][1] = uy / sy; n[c][2] = uz;
                fs_unit(n[c]);
            }
            if (j > 0)
                fs_tri(p[0], p[1], p[3], n[0], n[1], n[3], col);
            if (j < 7)
                fs_tri(p[0], p[3], p[2], n[0], n[3], n[2], col);
        }
}

/* A pitched roof over x0..x1, z0..z1, from y0 to its ridge at y1; the
 * ridge runs east to west (along_x) or north to south. */
static void fs_roof(float x0, float z0, float x1, float z1, float y0, float y1, bool along_x, u32 col)
{
    if (along_x) {
        float zm = (z0 + z1) / 2;
        float a[3] = { x0, y0, z0 }, b[3] = { x1, y0, z0 }, c[3] = { x1, y1, zm }, d[3] = { x0, y1, zm };
        float e[3] = { x0, y0, z1 }, f[3] = { x1, y0, z1 };
        float nn[3] = { 0, zm - z0, -(y1 - y0) }, ns[3] = { 0, zm - z0, y1 - y0 };
        float nw[3] = { -1, 0, 0 }, ne[3] = { 1, 0, 0 };
        fs_unit(nn); fs_unit(ns);
        fs_quad(a, b, c, d, nn, col);
        fs_quad(e, f, c, d, ns, col);
        fs_tri(a, e, d, nw, nw, nw, col);
        fs_tri(b, f, c, ne, ne, ne, col);
    } else {
        float xm = (x0 + x1) / 2;
        float a[3] = { x0, y0, z0 }, b[3] = { x0, y0, z1 }, c[3] = { xm, y1, z1 }, d[3] = { xm, y1, z0 };
        float e[3] = { x1, y0, z0 }, f[3] = { x1, y0, z1 };
        float nw[3] = { -(y1 - y0), xm - x0, 0 }, ne[3] = { y1 - y0, xm - x0, 0 };
        float nn[3] = { 0, 0, -1 }, ns[3] = { 0, 0, 1 };
        fs_unit(nw); fs_unit(ne);
        fs_quad(a, b, c, d, nw, col);
        fs_quad(e, f, c, d, ne, col);
        fs_tri(a, e, d, nn, nn, nn, col);
        fs_tri(b, f, c, ns, ns, ns, col);
    }
}

/* The metal deck most small buildings stand on (sm_plate). */
static void fs_deck(float w, float h)
{
    fs_box(.5f, -3, .5f, w - .5f, .8f, h - .5f, 0x6a717b);
}

/* ---- Each kind (smooth.h draws the same ones from above) ---- */

static void fs_hull(void)
{
    float y = 13.5f;                                 /* the body's middle */
    static const float leg[4][4] = {{13, 12, 6.5f, 4}, {35, 12, 41.5f, 4}, {13, 20, 6.5f, 28}, {35, 20, 41.5f, 28}};
    for (int i = 0; i < 4; i++) {
        fs_beam(leg[i][0], 9, leg[i][1], leg[i][2], .8f, leg[i][3], .7f, 0x5a616b);
        fs_post(leg[i][2], leg[i][3], -2, .8f, 2.2f, 2.2f, 10, 0x6a717b);
    }
    float a[3] = { 12, y, 16 }, b[3] = { 36.5f, y, 16 };
    fs_tube(a, b, 7.5f, 7.5f, 20, false, 0xe6e0d0);
    fs_ball(12, y, 16, 7.5f, 1, false, 0xe6e0d0);
    fs_ball(36.5f, y, 16, 7.5f, 1, false, 0xe6e0d0);
    float b0[3] = { 19.5f, y, 16 }, b1[3] = { 24, y, 16 };
    fs_tube(b0, b1, 7.8f, 7.8f, 20, true, 0xf5821f);   /* the orange band */
    float e0[3] = { 6, y, 16 }, e1[3] = { 1, y, 16 };
    fs_tube(e0, e1, 4.5f, 7, 16, true, 0x3a3f46);      /* the engine bell */
    fs_glow(255);
    for (int i = 0; i < 3; i++) {                      /* windows, both sides, lit inside */
        float wx = 26.5f + (float)i * 4.2f;
        fs_box(wx, y + .4f, 22.9f, wx + 2.8f, y + 3.2f, 23.8f, 0xffc45a);
        fs_box(wx, y + .4f, 8.2f, wx + 2.8f, y + 3.2f, 9.1f, 0xffc45a);
    }
    fs_glow(0);
    float d0[3] = { 43.4f, y, 16 }, d1[3] = { 44.8f, y, 16 };
    fs_tube(d0, d1, 3.2f, 3.2f, 12, true, 0x4a4f57);   /* the docking port */
}

static void fs_dome(void)
{
    fs_post(16, 16, -3, 1.6f, 15.4f, 15.4f, 24, 0x6a717b);          /* the rim */
    fs_ball(16, 1.6f, 16, 13.4f, .85f, true, 0x6fa6bb);            /* the glass */
    fs_glow(255);
    fs_ball(16, 1.6f + 13.4f * .85f + .6f, 16, 1.6f, 1, false, 0xffc45a);   /* the lamp */
    fs_glow(0);
}

/* An ice mine: an open shaft (bit 4 part 4: the drone flies down it into
 * the mines, fly_mines.h) under a head frame. The shaft is the same for
 * every mine (its chamber is always FS_MINE_DEPTH below the pad), so it's
 * part of the kind's mesh; the ground has a hole under it (fly_grid). */
#define FS_SHAFT_R 2.6f                    /* the shaft's inside (metres) */
#define FS_MINE_DEPTH 24.0f                /* its chamber's floor below the pad (metres) */
#define FS_SHAFT_END (6.5f - FS_MINE_DEPTH)   /* where the shaft opens into the chamber's roof */
#define FS_ICE 0x8fa4b8                    /* ice walls underground */
static u32 fs_shade(u32 c, float k)
{
    u32 o = 0;
    for (int sh = 0; sh < 24; sh += 8) {
        float v = (float)((c >> sh) & 0xff) * k;
        o |= (u32)(v > 255 ? 255 : v) << sh;
    }
    return o;
}
static void fs_mine(void)
{
    enum { SEGS = 32 };
    float r = FS_SHAFT_R / FS_PT, half = 7.7f, top = .9f;
    /* The collar: a deck with a round hole, and its sides. */
    for (int k = 0; k < SEGS; k++) {
        float p[2][3], q[2][3], up[3] = { 0, 1, 0 };
        for (int e = 0; e < 2; e++) {
            float t = 6.2831853f * (float)(k + e) / SEGS, cs = cosf(t), sn = sinf(t);
            float m = fabsf(cs) > fabsf(sn) ? fabsf(cs) : fabsf(sn);
            p[e][0] = 8 + cs * r; p[e][1] = top; p[e][2] = 8 + sn * r;
            q[e][0] = 8 + cs / m * half; q[e][1] = top; q[e][2] = 8 + sn / m * half;
        }
        fs_quad(p[0], p[1], q[1], q[0], up, 0x3a3f46);
    }
    static const float side[4][3] = { {-1, 0, 0}, {1, 0, 0}, {0, 0, -1}, {0, 0, 1} };
    for (int s = 0; s < 4; s++) {
        float a = side[s][0] + side[s][2], lo = 8 - half, hi = 8 + half, w = 8 + a * half;
        float p0[3], p1[3], p2[3], p3[3];
        bool x = side[s][0] != 0;
        p0[0] = x ? w : lo; p0[1] = -3; p0[2] = x ? lo : w;
        p1[0] = x ? w : hi; p1[1] = -3; p1[2] = x ? hi : w;
        p2[0] = p1[0]; p2[1] = top; p2[2] = p1[2];
        p3[0] = p0[0]; p3[1] = top; p3[2] = p0[2];
        fs_quad(p0, p1, p2, p3, side[s], 0x3a3f46);
    }
    float l0[3] = { 8, top, 8 }, l1[3] = { 8, top + .7f, 8 };
    fs_tube(l0, l1, r + .2f, r + .2f, SEGS, false, 0x5a616b);      /* a lip round the hole */
    /* The shaft: rough ice facing in, steel at the top, ribs every 3 m. */
    int rings = (int)((top * FS_PT - FS_SHAFT_END) / 1.0f);
    float step = (top - FS_SHAFT_END / FS_PT) / (float)rings;
    for (int j = 0; j < rings; j++)
        for (int k = 0; k < 16; k++) {
            float p[4][3], n[4][3];
            for (int c = 0; c < 4; c++) {
                int kk = (k + (c & 1)) % 16;
                float t = 6.2831853f * (float)kk / 16, y = top - step * (float)(j + (c >> 1));
                float rr = y > -3 ? r : r - .45f * gd_n((float)kk * 1.3f + 40, y * .5f + 9) / FS_PT;
                p[c][0] = 8 + cosf(t) * rr; p[c][1] = y; p[c][2] = 8 + sinf(t) * rr;
                n[c][0] = -cosf(t); n[c][1] = 0; n[c][2] = -sinf(t);
            }
            float y = top - step * (float)j;
            u32 col = y > -3 ? 0x5a616b : fs_shade(FS_ICE, .8f + .3f * gd_n(k * 1.7f, y * .3f));
            fs_tri(p[0], p[1], p[3], n[0], n[1], n[3], col);
            fs_tri(p[0], p[3], p[2], n[0], n[3], n[2], col);
        }
    for (float y = -4.8f; y > FS_SHAFT_END / FS_PT + 2; y -= 3 / FS_PT)   /* ribs */
        for (int k = 0; k < 8; k++) {
            float t0 = 6.2831853f * k / 8, t1 = 6.2831853f * (k + 1) / 8, rr = r - .5f / FS_PT;
            float a[3] = { 8 + cosf(t0) * rr, y, 8 + sinf(t0) * rr }, b[3] = { 8 + cosf(t1) * rr, y, 8 + sinf(t1) * rr };
            fs_tube(a, b, .2f, .2f, 4, false, 0x5a616b);
        }
    fs_glow(255);                                                  /* a lamp halfway down */
    fs_box(8 - .3f, -19.4f, 8 + r - 1.1f, 8 + .3f, -18.8f, 8 + r - .5f, 0xfff0c0);
    fs_glow(0);
    static const float foot[4][2] = {{8, 1.5f}, {8, 14.5f}, {1.5f, 8}, {14.5f, 8}};
    for (int i = 0; i < 4; i++)                                    /* the head frame */
        fs_beam(foot[i][0], .9f, foot[i][1], 8, 11, 8, .6f, 0xc98a12);
    fs_box(6.6f, 10.4f, 6.6f, 9.4f, 12.2f, 9.4f, 0xfdc84a);
    fs_glow(255);
    fs_ball(8, 12.9f, 8, .8f, 1, false, 0xfff0c0);                 /* its lamp */
    fs_glow(0);
    fs_ball(2.6f, 1.3f, 2.8f, 1.3f, 1, false, 0xdde5ec);           /* ice brought up */
    fs_ball(13, 1.1f, 13.2f, 1.1f, 1, false, 0xdde5ec);
    fs_ball(13.2f, .8f, 3, .8f, 1, false, 0xdde5ec);
}

static void fs_melter(void)
{
    fs_deck(16, 16);
    fs_post(7, 7.6f, .8f, 5, 5, 5, 16, 0x8a929c);                  /* the tank */
    fs_ball(7, 5, 7.6f, 4.8f, .6f, true, 0x3f9ec0);                /* its water, under glass */
    fs_glow(110);
    fs_box(11.2f, .8f, 2.6f, 14, 7, 13.4f, 0xc4502a);              /* the heater, warm */
    fs_glow(0);
    fs_beam(11.2f, 2.4f, 12, 9.5f, 2.4f, 11, .6f, 0x8a929c);
}

static void fs_splitter(void)
{
    fs_deck(16, 16);
    fs_box(3, .8f, 11, 13, 2.4f, 13.6f, 0x3a3f46);                 /* the cell */
    fs_box(6.6f, .8f, 10.4f, 9.4f, 3.2f, 14.2f, 0xe0a830);
    fs_beam(5, .8f, 6.4f, 5, 3, 6.4f, .5f, 0x8a929c);
    fs_beam(11, .8f, 6.4f, 11, 3, 6.4f, .5f, 0x8a929c);
    fs_ball(5, 5.4f, 6.4f, 3.2f, 1, false, 0xe0e4e8);              /* oxygen */
    fs_ball(11, 5.4f, 6.4f, 3.2f, 1, false, 0x7cc3e8);             /* hydrogen */
}

static void fs_green(void)
{
    fs_box(1, -3, 1, 31, .6f, 31, 0x4a4f57);                       /* the frame */
    fs_glow(130);
    fs_box(3, .6f, 3, 29, 6, 29, 0xa04a8e);                        /* glass, lit by the grow lamps */
    fs_roof(3, 3, 16, 29, 6, 10, false, 0xb862a6);                 /* two glass roofs */
    fs_roof(16, 3, 29, 29, 6, 10, false, 0xb862a6);
    fs_glow(0);
}

static void fs_burner(void)
{
    fs_box(1, -3, 1, 15, 6, 15, 0x4a4f57);
    fs_box(1, .6f, 14.9f, 15, 1.6f, 15.3f, 0xfdb827);              /* hazard marks */
    fs_post(8, 7.6f, 6, 9, 5, 5, 16, 0x6a717b);                    /* the firebox */
    fs_glow(255);
    fs_post(8, 7.6f, 9, 9.1f, 4.4f, 4.4f, 16, 0xff7a2a);           /* the fire */
    fs_glow(0);
}

static void fs_wind(void)
{
    fs_ball(8, 0, 8, 3.4f, 1, true, 0x6a717b);                     /* the footing */
    fs_post(8, 8, -2, 26, 1.2f, .7f, 10, 0x9aa3ad);                /* the tower */
    fs_box(5.6f, 25.6f, 7.2f, 10, 27.4f, 8.8f, 0xc9d3dc);          /* the nacelle */
}
/* The blades, round the hub (the origin), turning in the y-z plane. */
#define FS_HUB_X 5.0f
#define FS_HUB_Y 26.5f
static void fs_blades(void)
{
    fs_ball(-.4f, 0, 0, 1, 1, false, 0xc9d3dc);
    for (int i = 0; i < 3; i++) {
        float t = (float)i * 2.0943951f, a[3] = { 0, 0, 0 }, b[3] = { 0, cosf(t) * 11, sinf(t) * 11 };
        fs_tube(a, b, .7f, .25f, 4, true, 0xe8ecef);
    }
}

static void fs_reactor(void)
{
    fs_box(1, -3, 1, 31, .8f, 31, 0x24242c);                       /* the pad */
    fs_box(1, .8f, 1, 31, 1.1f, 3, 0xfdb827);                      /* its hazard edge */
    fs_box(1, .8f, 29, 31, 1.1f, 31, 0xfdb827);
    fs_box(1, .8f, 3, 3, 1.1f, 29, 0xfdb827);
    fs_box(29, .8f, 3, 31, 1.1f, 29, 0xfdb827);
    fs_box(4, .8f, 4, 28, 1.4f, 28, 0x8f959c);                     /* the floor */
    fs_post(16, 16, 1.4f, 4, 9.6f, 9.6f, 24, 0xd6dde3);            /* the containment */
    fs_ball(16, 4, 16, 9.6f, .9f, true, 0xd6dde3);
    fs_ball(16, 4 + 9.6f * .9f + .5f, 16, 2, 1, false, 0x8a929c);
}

static void fs_scrubber(void)
{
    fs_deck(16, 16);
    fs_box(2.4f, .8f, 4.8f, 13.6f, 6, 14, 0x2a2e33);               /* the filter */
    for (int i = 0; i < 4; i++)                                    /* its slats */
        fs_box(3, 1.6f + (float)i * 1.1f, 13.9f, 13, 2.1f + (float)i * 1.1f, 14.3f, 0x8a929c);
    fs_box(2.4f, .8f, 2.2f, 13.6f, 7.6f, 4.8f, 0xe07020);          /* the intake */
}

static void fs_pump(void)
{
    float a[3] = { 0, 1.6f, 8.1f }, b[3] = { 16, 1.6f, 8.1f };
    fs_tube(a, b, 1.3f, 1.3f, 10, true, 0xf5821f);                 /* the pipe, out to the lake */
    fs_box(1.5f, -3, 4, 9.5f, 4, 12, 0x5a616b);                    /* the housing */
    fs_post(5.5f, 8, 4, 5.6f, 2.4f, 2.4f, 12, 0x4a4f57);           /* the motor */
    fs_post(12.3f, 8.1f, 2.6f, 4.4f, .3f, .3f, 6, 0xc9d3dc);       /* the valve wheel */
    fs_post(12.3f, 8.1f, 4.4f, 4.7f, 2.3f, 2.3f, 12, 0xc9d3dc);
}

static void fs_tank(void)
{
    fs_post(8, 8, -3, .4f, 7.5f, 7.5f, 16, 0x6a717b);
    static const float leg[4][2] = {{3, 3}, {13, 3}, {3, 13}, {13, 13}};
    for (int i = 0; i < 4; i++)
        fs_beam(leg[i][0], .4f, leg[i][1], 8 + (leg[i][0] - 8) * .6f, 5, 8 + (leg[i][1] - 8) * .6f, .6f, 0x5a616b);
    fs_ball(8, 8.4f, 8, 7, 1, false, 0x9aa3ad);
    fs_ball(8, 15.4f, 8, 1.5f, 1, false, 0x5f6b78);                /* the valve */
}

static void fs_pad(void)
{
    fs_post(16, 16, -3, .7f, 15, 15, 32, 0x3e434a);
    fs_box(11, .7f, 10, 13, .95f, 22, 0xfdb827);                   /* the H */
    fs_box(19, .7f, 10, 21, .95f, 22, 0xfdb827);
    fs_box(13, .7f, 15, 19, .95f, 17, 0xfdb827);
    for (int i = 0; i < 8; i++) {                                  /* landing lights round the edge */
        float t = (float)i * .7854f + .39f;
        fs_glow(255);
        fs_ball(16 + cosf(t) * 14.2f, .9f, 16 + sinf(t) * 14.2f, .8f, 1, false, 0xffd27a);
        fs_glow(0);
    }
}

/* A tunnel: its hub, on a footing. Its arms are drawn one by one (fs_arm). */
#define FS_TUBE_Y 4.1f
static void fs_tunnel(void)
{
    fs_box(5.5f, -3, 5.5f, 10.5f, .8f, 10.5f, 0x6a717b);
    fs_ball(8, FS_TUBE_Y, 8, 3.6f, 1, false, 0x9aa3ad);
    fs_glow(255);
    fs_ball(8, FS_TUBE_Y + 3.9f, 8, .9f, 1, false, 0xffd27a);       /* its lamp */
    fs_glow(0);
}
/* One arm, from the hub (the origin) north to the tile's edge. */
static void fs_arm(void)
{
    float a[3] = { 0, 0, 0 }, b[3] = { 0, 0, -8.2f };
    fs_tube(a, b, 3.1f, 3.1f, 12, false, 0x9aa3ad);
    float j0[3] = { 0, 0, -5.6f }, j1[3] = { 0, 0, -6.2f };
    fs_tube(j0, j1, 3.35f, 3.35f, 12, true, 0x6a717b);             /* a joint */
}

static void fs_pyro(void)
{
    fs_deck(16, 16);
    fs_post(7, 7, .8f, 7, 5, 5, 16, 0x6a717b);                     /* the retort */
    fs_glow(255);
    fs_post(7, 7, 7, 7.15f, 4.3f, 4.3f, 16, 0xff6a20);             /* the glowing retort */
    fs_glow(0);
    fs_post(12.4f, 11.8f, .8f, 3.2f, 2.8f, 0, 10, 0x2a2018);       /* soot */
    fs_beam(2.6f, 1.6f, 13.2f, 8.4f, 1.6f, 13.2f, .5f, 0xc9d3dc);
}

static void fs_harvest(void)
{
    fs_box(1.8f, -1, 2.6f, 14.2f, 2.2f, 5, 0x2a2e33);              /* the tracks */
    fs_box(1.8f, -1, 11, 14.2f, 2.2f, 13.4f, 0x2a2e33);
    fs_box(2.8f, 1, 4.6f, 12.4f, 5, 11.4f, 0xe0a830);              /* the body */
    fs_glow(120);
    fs_box(7.4f, 5, 5.8f, 10.8f, 8, 9, 0x6cb4cc);                  /* the cab, lit */
    fs_glow(0);
    fs_box(12.6f, .6f, 3.6f, 15, 3.2f, 12.4f, 0x8a929c);           /* the scoop */
}

static void fs_plastics(void)
{
    fs_deck(32, 32);
    for (int i = 0; i < 2; i++) {                                  /* ethylene, in two spheres */
        float z = i ? 23 : 9;
        fs_ball(9, 7.2f, z, 5.8f, 1, false, 0xd6dde3);
        float a[3] = { 13, 4, z }, b[3] = { 19, 4, z };
        fs_tube(a, b, 1.1f, 1.1f, 8, true, 0xf5821f);
    }
    fs_box(18, .8f, 4, 29, 9, 28, 0x4a4f57);                       /* the hopper */
}

static void fs_ammonia(void)
{
    fs_deck(32, 32);
    for (int i = 0; i < 3; i++) {                                  /* three tall columns */
        float x = 8 + (float)i * 8;
        fs_post(x, 13, .8f, 20, 3, 3, 14, 0x6cc0dc);
        fs_ball(x, 20, 13, 3, 1, true, 0x6cc0dc);
        fs_post(x, 13, 6, 6.6f, 3.2f, 3.2f, 14, 0x2f7f9e);
        fs_post(x, 13, 12, 12.6f, 3.2f, 3.2f, 14, 0x2f7f9e);
    }
    fs_box(4, .8f, 24, 28, 4, 29, 0x3a3f46);                       /* the cold box */
    fs_box(5, 4, 25, 27, 4.4f, 28, 0x61bb46);
}

static void fs_workshop(void)
{
    fs_box(1, -3, 1, 31, 7, 31, 0x7a828c);
    for (int i = 0; i < 4; i++) {                                  /* the saw-tooth roof */
        float z0 = 2 + (float)i * 6, z1 = z0 + 6;
        float a[3] = { 2, 7, z0 }, b[3] = { 30, 7, z0 }, c[3] = { 30, 10, z1 }, d[3] = { 2, 10, z1 };
        float e[3] = { 2, 7, z1 }, f[3] = { 30, 7, z1 };
        float up[3] = { 0, 6, -3 }, south[3] = { 0, 0, 1 }, w[3] = { -1, 0, 0 }, east[3] = { 1, 0, 0 };
        fs_unit(up);
        fs_quad(a, b, c, d, up, 0xb0b8c0);
        fs_glow(110);
        fs_quad(e, f, c, d, south, 0x5a9ab4);                      /* its skylight, lit inside */
        fs_glow(0);
        fs_tri(a, e, d, w, w, w, 0x7a828c);
        fs_tri(b, f, c, east, east, east, 0x7a828c);
    }
    fs_box(10.5f, 0, 30.6f, 21.5f, 6, 31.4f, 0xe07020);            /* the big door */
}

static void fs_silo(void)
{
    fs_post(8, 8, -3, 13, 7.1f, 7.1f, 16, 0xa8854a);
    fs_post(8, 8, 13, 17, 7.4f, 0, 16, 0xc9a66b);                  /* the cone roof */
}

static void fs_shed(void)
{
    fs_box(1, -3, 2, 15, 4, 14, 0x6a717b);
    fs_roof(.6f, 1.6f, 15.4f, 14.4f, 4, 6.6f, true, 0x963d97);
    fs_box(5, 0, 13.9f, 11, 3, 14.4f, 0x2a2e33);                   /* the door */
    fs_box(5, 3, 13.9f, 11, 3.4f, 14.5f, 0xfdb827);
}

/* An ice cart for the mines' rails (fly_mines.h): its middle on the
 * floor between the rails, pointing north. */
static void fs_cart(void)
{
    for (int i = 0; i < 4; i++) {                                  /* wheels */
        float x = i & 1 ? .55f : -.85f, z = i & 2 ? .6f : -1.1f;
        fs_box(x, .1f, z, x + .3f, .8f, z + .5f, 0x2a2e33);
    }
    fs_box(-.95f, .5f, -1.5f, .95f, 1.0f, 1.5f, 0x5a616b);         /* the frame */
    fs_box(-.9f, 1.0f, -1.45f, .9f, 2.0f, 1.45f, 0xc98a12);        /* the tub */
    fs_ball(0, 2.0f, 0, 1.0f, .55f, true, 0xdde5ec);               /* its ice */
    fs_glow(255);
    fs_box(-.25f, 1.3f, -1.6f, .25f, 1.7f, -1.45f, 0xfff0c0);      /* a lamp on each end */
    fs_box(-.25f, 1.3f, 1.45f, .25f, 1.7f, 1.6f, 0xff5030);
    fs_glow(0);
}

static void fs_kind(int k)
{
    switch (k) {
    case HULL: fs_hull(); break;
    case DOME: fs_dome(); break;
    case MINE: fs_mine(); break;
    case MELTER: fs_melter(); break;
    case SPLITTER: fs_splitter(); break;
    case GREEN: fs_green(); break;
    case BURNER: fs_burner(); break;
    case WIND: fs_wind(); break;
    case REACTOR: fs_reactor(); break;
    case SCRUBBER: fs_scrubber(); break;
    case PUMP: fs_pump(); break;
    case TANK: fs_tank(); break;
    case PAD: fs_pad(); break;
    case TUNNEL: fs_tunnel(); break;
    case PYRO: fs_pyro(); break;
    case HARVEST: fs_harvest(); break;
    case PLASTICS: fs_plastics(); break;
    case AMMONIA: fs_ammonia(); break;
    case WORKSHOP: fs_workshop(); break;
    case SILO: fs_silo(); break;
    case SHED: fs_shed(); break;
    }
}

/* Lamps: where each kind's lights are (points, as above), how far they
 * reach (metres) and their colour. They light what's round them (fly.h). */
static const struct fs_lamp { u8 kind; float x, y, z, reach; u32 colour; } fs_lamps[] = {
    { HULL, 31, 15, 27, 18, 0xffb84a }, { HULL, 31, 15, 5, 18, 0xffb84a },
    { DOME, 16, 15, 16, 22, 0xffd27a },
    { PAD, 16, 3, 16, 18, 0xfdb827 },
    { TUNNEL, 8, 9.5f, 8, 15, 0xffd27a },
    { GREEN, 16, 8, 16, 16, 0xd877c4 },
    { BURNER, 8, 11, 7.6f, 12, 0xff8a3a },
    { PYRO, 7, 9, 7, 10, 0xff7030 },
    { REACTOR, 16, 4, 16, 16, 0x5ad1ff },
    { MINE, 8, 13, 8, 12, 0xfff0c0 },
    { MINE, 8, -19, 10.5f, 10, 0xffe6b0 },                         /* halfway down its shaft */
    { WORKSHOP, 16, 12, 34, 14, 0xffe0b0 },
};
