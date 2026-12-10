/* Oceanus: the mines underground (GPU step 6, bit 4 part 4).
 *
 * Decided (Paul, 8 Dec 2026): the drone flies down a mine's shaft; at
 * the bottom, one joined network links every mine; rough ice walls with
 * steel ribs and lamps; tunnels wind gently from mine to mine, with a
 * chamber at the foot of each shaft; rails, and ice carts rolling along
 * them.
 *
 * How (my choices, docs/gpu-spec.md, "Build record"):
 * - The plan (fm_plan): each mine's chamber is FS_MINE_DEPTH below its
 *   pad. Mines are joined by the shortest tree that links them all, plus
 *   a short extra link where one is close, so there are loops. Each link
 *   is a line of points 4 m apart, bending sideways and dipping a little.
 *   A mine with no link gets a short gallery to a working face.
 * - The walls (fm_walls): a hollow shape (tunnels, chambers, the foot of
 *   each shaft) is made a field: below 0 is air. Bumps of noise make it
 *   rough ice. "Surface nets" turns it into triangles, in chunks of 24
 *   cells of 0.8 m, so tunnels and chambers join with no holes to cut.
 *   Every chunk works out the cells on its edges the same way, so there
 *   are no cracks between chunks. Faces look inwards.
 * - The rest (fm_details): ribs, lamps, rails and sleepers, ice piles,
 *   from fly_shapes.h's builder. The shaft itself is part of the mine's
 *   own mesh (fs_mine).
 * - Meshes are kept under FM_MESH_BYTES each (one 4 MB pool), and the
 *   tunnels to FM_MAX_LEN metres in all, shortest links first. */

#define FM_TUBE_R 3.0f                     /* a tunnel's radius (metres) */
#define FM_FLOOR 2.0f                      /* its floor, below its middle */
#define FM_ROOM_R 7.0f                     /* a chamber's radius */
#define FM_ROOM_H 5.0f                     /* and height */
#define FM_CELL 0.8f                       /* the walls' grain */
#define FM_MAX_LEN 2500.0f                 /* tunnels in all, at most */
#define FM_MESH_BYTES 3500000u
#define FM_GAP .5f                         /* how near the drone may come to a wall (its bumps aside) */
#define FM_LOW 1.2f                        /* the drone's lowest, above the floor */
enum { FM_N = 24, FM_MINES = 64, FM_PATHS = 160, FM_PTS = 1400, FM_MESHES = 16, FM_LAMPS = 400, FM_PRIMS = 1700 };

struct fm_mine { float x, z, floor; };     /* the shaft's middle; the chamber's floor */
struct fm_path { int a, b, p0, n; float len; };   /* points fm_pt[p0..p0+n-1]; b < 0: a working face */
struct fm_prim { u8 type; float a[3], b[3]; float lo[3], hi[3]; };
enum { FM_TUBE, FM_ROOM, FM_STUB };

static struct fm_mine fm_mine[FM_MINES];
static struct fm_path fm_path[FM_PATHS];
static float fm_pt[FM_PTS][3];             /* tunnels' middles */
static struct fm_prim fm_prim[FM_PRIMS];
static int fm_nmines, fm_npaths, fm_npts, fm_nprims;
static struct { foundry_mesh m; float lo[3], hi[3]; } fm_mesh[FM_MESHES];
static int fm_nmesh;
static foundry_lamp fm_lamp[FM_LAMPS];
static int fm_nlamps;

static float fm_clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float fm_n3(float x, float y, float z) { return (gd_n(x, y) + gd_n(y + 31, z) + gd_n(z + 57, x + 13)) * (1 / 3.0f); }

/* A small steady random number, 0 to 1. */
static float fm_rand(u32 *s)
{
    *s = *s * 1664525u + 1013904223u;
    return (float)(*s >> 8) * (1 / 16777216.0f);
}

/* ---- The plan ---- */

static void fm_add_prim(int type, const float a[3], const float b[3])
{
    if (fm_nprims == FM_PRIMS)
        return;
    struct fm_prim *p = &fm_prim[fm_nprims++];
    p->type = (u8)type;
    for (int i = 0; i < 3; i++) {
        p->a[i] = a[i];
        p->b[i] = b[i];
    }
    float r = type == FM_ROOM ? FM_ROOM_R : FM_TUBE_R;
    for (int i = 0; i < 3; i++) {
        float lo = a[i] < b[i] ? a[i] : b[i], hi = a[i] > b[i] ? a[i] : b[i];
        p->lo[i] = lo - r - 1;
        p->hi[i] = hi + r + 1;
    }
    if (type == FM_ROOM) {
        p->lo[1] = a[1] - 1;
        p->hi[1] = a[1] + FM_ROOM_H + 2;
    }
}

/* A tunnel from point A to B (their middles), bending and dipping. */
static void fm_add_path(int a, int b, const float pa[3], const float pb[3], u32 seed, bool bend)
{
    if (fm_npaths == FM_PATHS)
        return;
    float dx = pb[0] - pa[0], dz = pb[2] - pa[2], len = sqrtf(dx * dx + dz * dz);
    int n = (int)(len / 4) + 2;
    if (len < 1 || fm_npts + n > FM_PTS)
        return;
    float sx = -dz / len, sz = dx / len;   /* sideways */
    float a1 = 0, a2 = 0, dip = 0;
    if (bend) {
        a1 = fm_clampf((fm_rand(&seed) * 2 - 1) * .14f * len, -18, 18);
        a2 = fm_clampf((fm_rand(&seed) * 2 - 1) * .06f * len, -7, 7);
        dip = fm_rand(&seed) * 1.5f;
    }
    struct fm_path *p = &fm_path[fm_npaths++];
    *p = (struct fm_path){ a, b, fm_npts, n, 0 };
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)(n - 1), off = a1 * sinf(3.1415927f * t) + a2 * sinf(6.2831853f * t);
        float *q = fm_pt[fm_npts++];
        q[0] = fm_clampf(pa[0] + dx * t + sx * off, 5, MW * FLY_TILE - 5);
        q[1] = pa[1] + (pb[1] - pa[1]) * t - dip * sinf(3.1415927f * t);
        q[2] = fm_clampf(pa[2] + dz * t + sz * off, 5, MH * FLY_TILE - 5);
        if (i) {
            float *o = q - 3;
            p->len += sqrtf((q[0] - o[0]) * (q[0] - o[0]) + (q[1] - o[1]) * (q[1] - o[1]) + (q[2] - o[2]) * (q[2] - o[2]));
            fm_add_prim(FM_TUBE, o, q);
        }
    }
}

static float fm_dist(int i, int j)
{
    float dx = fm_mine[i].x - fm_mine[j].x, dz = fm_mine[i].z - fm_mine[j].z;
    return sqrtf(dx * dx + dz * dz);
}

static void fm_plan(void)
{
    fm_nmines = fm_npaths = fm_npts = fm_nprims = 0;
    for (int i = 0; i < C.nb && fm_nmines < FM_MINES; i++)
        if (C.b[i].kind == MINE) {
            const struct building *b = &C.b[i];
            fm_mine[fm_nmines++] = (struct fm_mine){ b->x * FLY_TILE + 5, b->y * FLY_TILE + 5,
                                                     fly_level[b->y * MW + b->x] - FS_MINE_DEPTH };
        }
    int n = fm_nmines;
    /* The links: the shortest tree (Prim's), then a few short extras. */
    static int la[FM_PATHS], lb[FM_PATHS];
    static float ll[FM_PATHS];
    static bool in[FM_MINES];
    static float best[FM_MINES];
    static int from[FM_MINES], degree[FM_MINES];
    int links = 0;
    for (int i = 0; i < n; i++) {
        in[i] = i == 0;
        best[i] = i ? fm_dist(0, i) : 0;
        from[i] = 0;
        degree[i] = 0;
    }
    for (int k = 1; k < n; k++) {
        int pick = -1;
        for (int i = 0; i < n; i++)
            if (!in[i] && (pick < 0 || best[i] < best[pick]))
                pick = i;
        in[pick] = true;
        la[links] = from[pick]; lb[links] = pick; ll[links++] = best[pick];
        for (int i = 0; i < n; i++)
            if (!in[i] && fm_dist(pick, i) < best[i]) {
                best[i] = fm_dist(pick, i);
                from[i] = pick;
            }
    }
    int tree = links;
    for (int i = 0; i < n && links < FM_PATHS / 2; i++) {
        int near = -1;                     /* its nearest mine it isn't joined to */
        for (int j = 0; j < n; j++) {
            if (j == i)
                continue;
            bool joined = false;
            for (int l = 0; l < links; l++)
                joined |= (la[l] == i && lb[l] == j) || (la[l] == j && lb[l] == i);
            if (!joined && (near < 0 || fm_dist(i, j) < fm_dist(i, near)))
                near = j;
        }
        float shortest = 1e9f;
        for (int l = 0; l < tree; l++)
            if (la[l] == i || lb[l] == i)
                shortest = ll[l] < shortest ? ll[l] : shortest;
        if (near >= 0 && fm_dist(i, near) < 250 && fm_dist(i, near) < shortest * 1.6f) {
            la[links] = i; lb[links] = near; ll[links++] = fm_dist(i, near);
        }
    }
    /* Shortest first, the tree before the extras, up to FM_MAX_LEN. */
    float total = 0;
    for (int pass = 0; pass < 2; pass++)
        for (;;) {
            int pick = -1;
            for (int l = pass ? tree : 0; l < (pass ? links : tree); l++)
                if (ll[l] >= 0 && (pick < 0 || ll[l] < ll[pick]))
                    pick = l;
            if (pick < 0)
                break;
            float d = ll[pick];
            ll[pick] = -1;
            if (total + d > FM_MAX_LEN)
                continue;
            total += d;
            int a = la[pick], b = lb[pick];
            float pa[3] = { fm_mine[a].x, fm_mine[a].floor + FM_FLOOR, fm_mine[a].z };
            float pb[3] = { fm_mine[b].x, fm_mine[b].floor + FM_FLOOR, fm_mine[b].z };
            fm_add_path(a, b, pa, pb, (u32)(a * 7919 + b * 104729) ^ C.seed, true);
            degree[a]++;
            degree[b]++;
        }
    /* A mine with no link: a gallery to a working face. */
    for (int i = 0; i < n; i++)
        if (!degree[i]) {
            u32 s = (u32)(fm_mine[i].x * 31 + fm_mine[i].z * 17) ^ C.seed;
            float t = fm_rand(&s) * 6.2831853f;
            float pa[3] = { fm_mine[i].x, fm_mine[i].floor + FM_FLOOR, fm_mine[i].z };
            float pb[3] = { pa[0] + sinf(t) * 30, pa[1] - .6f, pa[2] - cosf(t) * 30 };
            fm_add_path(i, -1, pa, pb, s, true);
        }
    for (int i = 0; i < n; i++) {
        float c[3] = { fm_mine[i].x, fm_mine[i].floor, fm_mine[i].z };
        fm_add_prim(FM_ROOM, c, c);
        float s0[3] = { c[0], c[1], c[2] }, s1[3] = { c[0], c[1] + FM_ROOM_H + 4.5f, c[2] };
        fm_add_prim(FM_STUB, s0, s1);  /* the shaft's foot */
    }
}

/* ---- The field: below 0 is air ---- */

static float fm_field(const float p[3], const int *list, int count)
{
    float bump = (fm_n3(p[0] * .45f, p[1] * .45f, p[2] * .45f) - .5f) * .9f +
                 (fm_n3(p[0] * 1.4f + 7, p[1] * 1.4f, p[2] * 1.4f) - .5f) * .3f;
    float rough = (gd_n(p[0] * 2.3f, p[2] * 2.3f) - .5f) * .08f;
    float f = 9;
    for (int i = 0; i < count; i++) {
        const struct fm_prim *q = &fm_prim[list[i]];
        float g;
        if (q->type == FM_TUBE) {
            float d[3] = { q->b[0] - q->a[0], q->b[1] - q->a[1], q->b[2] - q->a[2] };
            float w[3] = { p[0] - q->a[0], p[1] - q->a[1], p[2] - q->a[2] };
            float t = fm_clampf(fs_dot(w, d) / fs_dot(d, d), 0, 1);
            float e[3] = { w[0] - d[0] * t, w[1] - d[1] * t, w[2] - d[2] * t };
            float wall = sqrtf(fs_dot(e, e)) - FM_TUBE_R + bump;
            float floor_y = q->a[1] + d[1] * t - FM_FLOOR;
            float flo = floor_y - p[1] + rough;
            g = wall > flo ? wall : flo;
        } else if (q->type == FM_ROOM) {
            float dx = p[0] - q->a[0], dy = (p[1] - q->a[1] - .5f) * (FM_ROOM_R / FM_ROOM_H), dz = p[2] - q->a[2];
            float wall = sqrtf(dx * dx + dy * dy + dz * dz) - FM_ROOM_R + bump;
            float flo = q->a[1] - p[1] + rough;
            g = wall > flo ? wall : flo;
        } else {
            float dx = p[0] - q->a[0], dz = p[2] - q->a[2];
            float wall = sqrtf(dx * dx + dz * dz) - (FS_SHAFT_R + .2f) + bump * .5f;
            float lo = q->a[1] - p[1], hi = p[1] - q->b[1];
            g = wall > lo ? wall : lo;
            g = g > hi ? g : hi;
        }
        f = g < f ? g : f;
    }
    return f;
}

/* ---- Building the meshes ---- */

static foundry_corner *fm_c;               /* the walls, while building */
static u32 *fm_t;
static u32 fm_nc, fm_nt, fm_roomc, fm_roomt;

static bool fm_flush_walls(void)
{
    if (!fm_nt)
        return true;
    if (fm_nmesh == FM_MESHES)
        return false;
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    for (u32 i = 0; i < fm_nc; i++) {
        const float *v = &fm_c[i].x;
        for (int k = 0; k < 3; k++) {
            lo[k] = v[k] < lo[k] ? v[k] : lo[k];
            hi[k] = v[k] > hi[k] ? v[k] : hi[k];
        }
    }
    if (foundry_new_mesh(fm_c, fm_nc, fm_t, fm_nt, &fm_mesh[fm_nmesh].m))
        return false;
    memcpy(fm_mesh[fm_nmesh].lo, lo, sizeof lo);
    memcpy(fm_mesh[fm_nmesh].hi, hi, sizeof hi);
    fm_nmesh++;
    fm_nc = fm_nt = 0;
    return true;
}

static bool fm_flush_details(void)
{
    if (!fs.n)
        return !fs.bad;
    if (fs.bad || fm_nmesh == FM_MESHES)
        return false;
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    for (u32 i = 0; i < fs.n; i++) {
        const float *v = &fs.c[i].x;
        for (int k = 0; k < 3; k++) {
            lo[k] = v[k] < lo[k] ? v[k] : lo[k];
            hi[k] = v[k] > hi[k] ? v[k] : hi[k];
        }
    }
    if (foundry_new_mesh(fs.c, fs.n, NULL, 0, &fm_mesh[fm_nmesh].m))
        return false;
    memcpy(fm_mesh[fm_nmesh].lo, lo, sizeof lo);
    memcpy(fm_mesh[fm_nmesh].hi, hi, sizeof hi);
    fm_nmesh++;
    fs_begin();
    return true;
}

static bool fm_grow(u32 corners, u32 tris)
{
    if (fm_nc + corners > fm_roomc) {
        u32 room = (fm_nc + corners) * 2;
        foundry_corner *c = realloc(fm_c, room * sizeof *c);
        if (!c)
            return false;
        fm_c = c;
        fm_roomc = room;
    }
    if (fm_nt + tris > fm_roomt) {
        u32 room = (fm_nt + tris) * 2;
        u32 *t = realloc(fm_t, room * 3 * sizeof *t);
        if (!t)
            return false;
        fm_t = t;
        fm_roomt = room;
    }
    return true;
}

/* Whether a triangle is the top of a shaft's foot (the shaft itself is
 * in the mine's mesh): dropped. */
static bool fm_shaft_cap(const float c[3])
{
    for (int i = 0; i < fm_nmines; i++) {
        float dx = c[0] - fm_mine[i].x, dz = c[2] - fm_mine[i].z;
        if (c[1] > fm_mine[i].floor + FM_ROOM_H + 2 && dx * dx + dz * dz < 3.9f * 3.9f)
            return true;
    }
    return false;
}

/* One chunk of walls: cells (cx, cy, cz) * FM_N up to FM_N more. */
enum { FM_S = FM_N + 3, FM_V = FM_N + 2 };
static bool fm_chunk(int cx, int cy, int cz, float *s, int *vid, int *list)
{
    float o[3] = { (float)(cx * FM_N) * FM_CELL, (float)(cy * FM_N) * FM_CELL, (float)(cz * FM_N) * FM_CELL };
    float lo[3], hi[3];
    for (int k = 0; k < 3; k++) {
        lo[k] = o[k] - FM_CELL - 3;
        hi[k] = o[k] + (FM_N + 1) * FM_CELL + 3;
    }
    int count = 0;
    for (int i = 0; i < fm_nprims; i++) {
        const struct fm_prim *q = &fm_prim[i];
        if (q->lo[0] < hi[0] && q->hi[0] > lo[0] && q->lo[1] < hi[1] && q->hi[1] > lo[1] &&
            q->lo[2] < hi[2] && q->hi[2] > lo[2])
            list[count++] = i;
    }
    if (!count)
        return true;
    int air = 0;
    for (int k = 0; k < FM_S; k++)
        for (int j = 0; j < FM_S; j++)
            for (int i = 0; i < FM_S; i++) {
                /* samples at whole cells, counted from the world's origin, so neighbours agree */
                float p[3] = { (float)(cx * FM_N + i - 1) * FM_CELL, (float)(cy * FM_N + j - 1) * FM_CELL,
                               (float)(cz * FM_N + k - 1) * FM_CELL };
                float f = fm_field(p, list, count);
                s[(k * FM_S + j) * FM_S + i] = f;
                air += f < 0;
            }
    if (!air || air == FM_S * FM_S * FM_S)
        return true;
#define S(i, j, k) s[(((k) + 1) * FM_S + (j) + 1) * FM_S + (i) + 1]
#define VID(i, j, k) vid[(((k) + 1) * FM_V + (j) + 1) * FM_V + (i) + 1]
    /* A corner in each cell the wall passes through: the mean of where it crosses the cell's edges. */
    if (!fm_grow(FM_V * FM_V * FM_V, 0))
        return false;
    static const u8 edge[12][2] = { {0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7},
                                    {0, 4}, {1, 5}, {2, 6}, {3, 7} };
    for (int k = -1; k <= FM_N; k++)
        for (int j = -1; j <= FM_N; j++)
            for (int i = -1; i <= FM_N; i++) {
                float v[8];
                int inside = 0;
                for (int c = 0; c < 8; c++) {
                    v[c] = S(i + (c & 1), j + (c >> 1 & 1), k + (c >> 2));
                    inside += v[c] < 0;
                }
                VID(i, j, k) = -1;
                if (!inside || inside == 8)
                    continue;
                float sum[3] = { 0, 0, 0 };
                int m = 0;
                for (int e = 0; e < 12; e++) {
                    float a = v[edge[e][0]], b = v[edge[e][1]];
                    if ((a < 0) == (b < 0))
                        continue;
                    float t = a / (a - b);
                    int ca = edge[e][0], cb = edge[e][1];
                    sum[0] += (float)(ca & 1) + (float)((cb & 1) - (ca & 1)) * t;
                    sum[1] += (float)(ca >> 1 & 1) + (float)((cb >> 1 & 1) - (ca >> 1 & 1)) * t;
                    sum[2] += (float)(ca >> 2) + (float)((cb >> 2) - (ca >> 2)) * t;
                    m++;
                }
                float g[3] = { (v[1] + v[3] + v[5] + v[7]) - (v[0] + v[2] + v[4] + v[6]),
                               (v[2] + v[3] + v[6] + v[7]) - (v[0] + v[1] + v[4] + v[5]),
                               (v[4] + v[5] + v[6] + v[7]) - (v[0] + v[1] + v[2] + v[3]) };
                float n[3] = { -g[0], -g[1], -g[2] };   /* towards the air */
                fs_unit(n);
                float p[3] = { (float)(cx * FM_N + i) * FM_CELL + sum[0] / (float)m * FM_CELL,
                               (float)(cy * FM_N + j) * FM_CELL + sum[1] / (float)m * FM_CELL,
                               (float)(cz * FM_N + k) * FM_CELL + sum[2] / (float)m * FM_CELL };
                /* Ice: bluish walls, the floor darker where it's trodden. */
                float shade = .78f + .34f * fm_n3(p[0] * .3f, p[1] * .9f, p[2] * .3f);
                u32 col = fs_shade(FS_ICE, shade);
                if (n[1] > .7f)
                    col = fs_shade(0x6a7480, shade);
                VID(i, j, k) = (int)fm_nc;
                fm_c[fm_nc++] = (foundry_corner){ p[0], p[1], p[2], n[0], n[1], n[2], 0, 0, 0xff000000u | col };
            }
    /* Two triangles for each edge the wall crosses that this chunk owns. */
    if (!fm_grow(0, (u32)FM_N * FM_N * FM_N * 6))
        return false;
    for (int k = 0; k < FM_N; k++)
        for (int j = 0; j < FM_N; j++)
            for (int i = 0; i < FM_N; i++) {
                bool a = S(i, j, k) < 0;
                for (int ax = 0; ax < 3; ax++) {
                    bool b = S(i + (ax == 0), j + (ax == 1), k + (ax == 2)) < 0;
                    if (a == b)
                        continue;
                    int q[4];
                    if (ax == 0) {
                        q[0] = VID(i, j - 1, k - 1); q[1] = VID(i, j, k - 1); q[2] = VID(i, j, k); q[3] = VID(i, j - 1, k);
                    } else if (ax == 1) {
                        q[0] = VID(i - 1, j, k - 1); q[1] = VID(i, j, k - 1); q[2] = VID(i, j, k); q[3] = VID(i - 1, j, k);
                    } else {
                        q[0] = VID(i - 1, j - 1, k); q[1] = VID(i, j - 1, k); q[2] = VID(i, j, k); q[3] = VID(i - 1, j, k);
                    }
                    if (q[0] < 0 || q[1] < 0 || q[2] < 0 || q[3] < 0)
                        continue;
                    for (int t = 0; t < 2; t++) {
                        int x = q[0], y = q[1 + t], z = q[2 + t];
                        const float *pa = &fm_c[x].x, *pb = &fm_c[y].x, *pc = &fm_c[z].x;
                        float mid[3] = { (pa[0] + pb[0] + pc[0]) / 3, (pa[1] + pb[1] + pc[1]) / 3, (pa[2] + pb[2] + pc[2]) / 3 };
                        if (fm_shaft_cap(mid))
                            continue;
                        float e1[3], e2[3], f[3];
                        fs_sub(e1, pb, pa);
                        fs_sub(e2, pc, pa);
                        fs_cross(f, e1, e2);
                        float sn[3] = { fm_c[x].nx + fm_c[y].nx + fm_c[z].nx, fm_c[x].ny + fm_c[y].ny + fm_c[z].ny,
                                        fm_c[x].nz + fm_c[y].nz + fm_c[z].nz };
                        bool flip = fs_dot(f, sn) < 0;
                        fm_t[fm_nt * 3] = (u32)x;
                        fm_t[fm_nt * 3 + 1] = (u32)(flip ? z : y);
                        fm_t[fm_nt * 3 + 2] = (u32)(flip ? y : z);
                        fm_nt++;
                    }
                }
            }
#undef S
#undef VID
    return true;
}

static int fm_floordiv(float v, float size) { return (int)floorf(v / size); }

/* Shell sort (no qsort in libgs). */
static void fm_sort(i64 *k, u32 n)
{
    for (u32 gap = n / 2; gap; gap = gap == 2 ? 1 : gap * 5 / 11)
        for (u32 i = gap; i < n; i++) {
            i64 v = k[i];
            u32 j = i;
            for (; j >= gap && k[j - gap] > v; j -= gap)
                k[j] = k[j - gap];
            k[j] = v;
        }
}

static bool fm_walls(void)
{
    /* Which chunks the hollows touch. */
    float size = FM_N * FM_CELL;
    i64 *keys = NULL;
    u32 nk = 0, room = 0;
    for (int i = 0; i < fm_nprims; i++) {
        const struct fm_prim *q = &fm_prim[i];
        int c0[3], c1[3];
        for (int k = 0; k < 3; k++) {
            c0[k] = fm_floordiv(q->lo[k] - FM_CELL, size);
            c1[k] = fm_floordiv(q->hi[k] + FM_CELL, size);
        }
        for (int z = c0[2]; z <= c1[2]; z++)
            for (int y = c0[1]; y <= c1[1]; y++)
                for (int x = c0[0]; x <= c1[0]; x++) {
                    if (nk == room) {
                        room = room ? room * 2 : 1024;
                        i64 *k2 = realloc(keys, room * sizeof *k2);
                        if (!k2) {
                            free(keys);
                            return false;
                        }
                        keys = k2;
                    }
                    keys[nk++] = ((i64)(x + 4096) << 40) | ((i64)(y + 4096) << 20) | (i64)(z + 4096);
                }
    }
    fm_sort(keys, nk);
    float *s = malloc(FM_S * FM_S * FM_S * sizeof(float));
    int *vid = malloc(FM_V * FM_V * FM_V * sizeof(int));
    int *list = malloc(FM_PRIMS * sizeof(int));
    bool ok = s && vid && list;
    for (u32 i = 0; i < nk && ok; i++) {
        if (i && keys[i] == keys[i - 1])
            continue;
        int x = (int)(keys[i] >> 40) - 4096, y = (int)(keys[i] >> 20 & 0xfffff) - 4096, z = (int)(keys[i] & 0xfffff) - 4096;
        ok = fm_chunk(x, y, z, s, vid, list);
        if (ok && (u64)fm_nc * sizeof(foundry_corner) + (u64)fm_nt * 12 > FM_MESH_BYTES)
            ok = fm_flush_walls();
    }
    ok = ok && fm_flush_walls();
    free(keys);
    free(s);
    free(vid);
    free(list);
    free(fm_c);
    free(fm_t);
    fm_c = NULL;
    fm_t = NULL;
    fm_roomc = fm_roomt = 0;
    return ok;
}

/* fly_shapes.h's builder works in points; these take metres. */
static void fm_beam(const float a[3], const float b[3], float r, u32 col)
{
    float pa[3] = { a[0] / FS_PT, a[1] / FS_PT, a[2] / FS_PT }, pb[3] = { b[0] / FS_PT, b[1] / FS_PT, b[2] / FS_PT };
    fs_tube(pa, pb, r / FS_PT, r / FS_PT, 4, false, col);
}
static void fm_box(const float c[3], float hx, float hy, float hz, u32 col)
{
    fs_box((c[0] - hx) / FS_PT, (c[1] - hy) / FS_PT, (c[2] - hz) / FS_PT,
           (c[0] + hx) / FS_PT, (c[1] + hy) / FS_PT, (c[2] + hz) / FS_PT, col);
}
static void fm_add_lamp(const float p[3], float reach, u32 colour)
{
    if (fm_nlamps < FM_LAMPS)
        fm_lamp[fm_nlamps++] = (foundry_lamp){ p[0], p[1], p[2], reach, colour };
}

/* Along a path, a spot `along` metres from its start: its middle, and
 * which way it goes (dir, length 1). */
static void fm_along(const struct fm_path *p, float along, float at[3], float dir[3])
{
    for (int i = 1; i < p->n; i++) {
        const float *a = fm_pt[p->p0 + i - 1], *b = fm_pt[p->p0 + i];
        float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, l = sqrtf(fs_dot(d, d));
        if (along <= l || i == p->n - 1) {
            float t = l > 0 ? fm_clampf(along / l, 0, 1) : 0;
            for (int k = 0; k < 3; k++) {
                at[k] = a[k] + d[k] * t;
                dir[k] = l > 0 ? d[k] / l : 0;
            }
            return;
        }
        along -= l;
    }
}

static bool fm_details(void)
{
    fs_begin();
    for (int pi = 0; pi < fm_npaths; pi++) {
        const struct fm_path *p = &fm_path[pi];
        /* Ribs every 4 m, out of the chambers; a lamp on every third. */
        int rib = 0;
        for (float s = 4; s < p->len - (p->b >= 0 ? FM_ROOM_R : 1); s += 4, rib++) {
            if (s < FM_ROOM_R)
                continue;
            float at[3], dir[3];
            fm_along(p, s, at, dir);
            float h = sqrtf(dir[0] * dir[0] + dir[2] * dir[2]);
            float side[3] = { -dir[2] / h, 0, dir[0] / h };
            float pt[9][3], rr = FM_TUBE_R - .5f;
            for (int k = 0; k <= 6; k++) {
                float a = (-2.2f + 4.4f * (float)k / 6);
                for (int c = 0; c < 3; c++)
                    pt[k + 1][c] = at[c] + side[c] * sinf(a) * rr;
                pt[k + 1][1] += cosf(a) * rr;
            }
            for (int c = 0; c < 3; c++) {
                pt[0][c] = pt[1][c];
                pt[8][c] = pt[7][c];
            }
            pt[0][1] = pt[8][1] = at[1] - FM_FLOOR - .2f;   /* posts down to the floor */
            for (int k = 0; k < 8; k++)
                fm_beam(pt[k], pt[k + 1], .1f, 0x5a616b);
            if (rib % 3 == 1) {
                float lp[3] = { at[0], at[1] + rr - .2f, at[2] };
                fs_glow(255);
                fm_box(lp, .18f, .08f, .18f, 0xfff0c0);
                fs_glow(0);
                lp[1] -= .4f;
                fm_add_lamp(lp, 11, 0xffd9a0);
            }
        }
        /* Rails, on sleepers every 1.5 m. */
        for (int i = 1; i < p->n; i++) {
            const float *a = fm_pt[p->p0 + i - 1], *b = fm_pt[p->p0 + i];
            float d[3] = { b[0] - a[0], 0, b[2] - a[2] }, h = sqrtf(d[0] * d[0] + d[2] * d[2]);
            if (h <= 0)
                continue;
            float sx = -d[2] / h * .5f, sz = d[0] / h * .5f;
            for (int r = -1; r <= 1; r += 2) {
                float ra[3] = { a[0] + sx * r, a[1] - FM_FLOOR + .14f, a[2] + sz * r };
                float rb[3] = { b[0] + sx * r, b[1] - FM_FLOOR + .14f, b[2] + sz * r };
                fm_beam(ra, rb, .05f, 0x8a929c);
            }
        }
        for (float s = .75f; s < p->len; s += 1.5f) {
            float at[3], dir[3];
            fm_along(p, s, at, dir);
            float h = sqrtf(dir[0] * dir[0] + dir[2] * dir[2]);
            float sx = -dir[2] / h * .75f, sz = dir[0] / h * .75f, fx = dir[0] / h * .12f, fz = dir[2] / h * .12f;
            float y = (at[1] - FM_FLOOR + .06f) / FS_PT, up[3] = { 0, 1, 0 };
            float q0[3] = { (at[0] - sx - fx) / FS_PT, y, (at[2] - sz - fz) / FS_PT };
            float q1[3] = { (at[0] + sx - fx) / FS_PT, y, (at[2] + sz - fz) / FS_PT };
            float q2[3] = { (at[0] + sx + fx) / FS_PT, y, (at[2] + sz + fz) / FS_PT };
            float q3[3] = { (at[0] - sx + fx) / FS_PT, y, (at[2] - sz + fz) / FS_PT };
            fs_quad(q0, q1, q2, q3, up, 0x4a3a2a);
        }
        if (p->b < 0) {                    /* the working face: ice dug out, a lamp */
            float at[3], dir[3];
            fm_along(p, p->len, at, dir);
            fs_ball((at[0] - dir[0] * 1.2f) / FS_PT, (at[1] - FM_FLOOR) / FS_PT, (at[2] - dir[2] * 1.2f) / FS_PT,
                    1.3f / FS_PT, .6f, true, 0xdde5ec);
            float lp[3] = { at[0] - dir[0] * 4, at[1] + 1.6f, at[2] - dir[2] * 4 };
            fs_glow(255);
            fm_box(lp, .18f, .08f, .18f, 0xfff0c0);
            fs_glow(0);
            lp[1] -= .4f;
            fm_add_lamp(lp, 12, 0xffd9a0);
        }
        if ((u64)fs.n * sizeof(foundry_corner) > FM_MESH_BYTES && !fm_flush_details())
            return false;
    }
    /* Each chamber: two lamps on its wall and two heaps of ice, away from its tunnels. */
    for (int i = 0; i < fm_nmines; i++) {
        const struct fm_mine *m = &fm_mine[i];
        float bestt = 0, bestgap = -1;
        for (int c = 0; c < 16; c++) {     /* the direction furthest from every tunnel */
            float t = 6.2831853f * c / 16, gap = 7;
            for (int pi = 0; pi < fm_npaths; pi++) {
                const struct fm_path *p = &fm_path[pi];
                int end = p->a == i ? 1 : p->b == i ? p->n - 2 : -1;
                if (end < 0)
                    continue;
                const float *q = fm_pt[p->p0 + end];
                float u = atan2f(q[2] - m->z, q[0] - m->x), d = u - t;
                d = fabsf(d - 6.2831853f * floorf(d / 6.2831853f + .5f));
                gap = d < gap ? d : gap;
            }
            if (gap > bestgap) {
                bestgap = gap;
                bestt = t;
            }
        }
        for (int h = -1; h <= 1; h += 2) {
            float t = bestt + h * .5f;
            fs_ball((m->x + cosf(t) * 4.2f) / FS_PT, m->floor / FS_PT, (m->z + sinf(t) * 4.2f) / FS_PT,
                    (1.2f + .3f * h) / FS_PT, .6f, true, 0xdde5ec);
            float u = bestt + 3.1415927f + h * 1.3f;
            float lp[3] = { m->x + cosf(u) * 5.6f, m->floor + 3.4f, m->z + sinf(u) * 5.6f };
            fs_glow(255);
            fm_box(lp, .2f, .1f, .2f, 0xfff0c0);
            fs_glow(0);
            float lit[3] = { m->x + cosf(u) * 4.6f, m->floor + 3, m->z + sinf(u) * 4.6f };
            fm_add_lamp(lit, 14, 0xfff0c8);
        }
    }
    bool ok = fm_flush_details();
    free(fs.c);
    fs.c = NULL;
    fs.room = 0;
    return ok;
}

/* Make the mines for this colony (with the ground: fly_make_ground). */
static bool fly_make_mines(void)
{
    fm_nmesh = fm_nlamps = 0;
    fm_plan();
    if (!fm_nmines)
        return true;
    if (!fm_walls() || !fm_details()) {
        fm_nmesh = fm_nmines = fm_npaths = fm_nlamps = 0;   /* no room: no mines */
        return false;
    }
    return true;
}

/* ---- Flying in them ---- */

/* How much room the drone has at p (metres, roughly): above 0 inside a
 * shaft, a chamber or a tunnel, not too near a wall; below 0 outside. */
static float fm_min3(float a, float b, float c) { float m = a < b ? a : b; return m < c ? m : c; }
static float fm_room(float x, float y, float z)
{
    float best = -1e9f;
    for (int i = 0; i < fm_nmines; i++) {
        const struct fm_mine *m = &fm_mine[i];
        float dx = x - m->x, dz = z - m->z, h = sqrtf(dx * dx + dz * dz);
        if (h > 50)
            continue;
        float low = y - m->floor - FM_LOW;
        float sr = FS_SHAFT_R - .45f - FM_GAP;   /* the shaft's bumps go in .45 m */
        float shaft = fm_min3(sr - h, m->floor + FS_MINE_DEPTH + 4 - y, low);
        float rx = FM_ROOM_R - .6f - FM_GAP, ry = FM_ROOM_H - .6f - FM_GAP, dy = (y - m->floor - .5f) * rx / ry;
        float room = fm_min3(rx - sqrtf(h * h + dy * dy), low, 1e9f);
        best = best > shaft ? best : shaft;
        best = best > room ? best : room;
    }
    float r = FM_TUBE_R - .6f - FM_GAP;     /* the walls' bumps go in .6 m at most */
    for (int pi = 0; pi < fm_npaths; pi++) {
        const struct fm_path *p = &fm_path[pi];
        for (int i = 1; i < p->n; i++) {
            const float *a = fm_pt[p->p0 + i - 1], *b = fm_pt[p->p0 + i];
            float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, w[3] = { x - a[0], y - a[1], z - a[2] };
            if (fabsf(w[0]) > 10 || fabsf(w[2]) > 10)
                continue;
            float t = fm_clampf(fs_dot(w, d) / fs_dot(d, d), 0, 1);
            float e[3] = { w[0] - d[0] * t, w[1] - d[1] * t, w[2] - d[2] * t };
            float tube = fm_min3(r - sqrtf(fs_dot(e, e)), y - (a[1] + d[1] * t - FM_FLOOR + FM_LOW), 1e9f);
            best = best > tube ? best : tube;
        }
    }
    return best;
}

static bool fly_in_mines(float x, float y, float z) { return fm_room(x, y, z) > 0; }

/* A spot near p inside the mines, pushed in from a wall along the way the
 * room grows (so the drone slides along walls): false if none near. */
static bool fly_mines_slide(float p[3])
{
    for (int it = 0; it < 4; it++) {
        float room = fm_room(p[0], p[1], p[2]);
        if (room > 0)
            return true;
        if (room < -1)
            return false;
        const float e = .05f;
        float g[3] = { fm_room(p[0] + e, p[1], p[2]) - fm_room(p[0] - e, p[1], p[2]),
                       fm_room(p[0], p[1] + e, p[2]) - fm_room(p[0], p[1] - e, p[2]),
                       fm_room(p[0], p[1], p[2] + e) - fm_room(p[0], p[1], p[2] - e) };
        float gg = fs_dot(g, g) / (4 * e * e);
        if (gg < 1e-6f)
            return false;
        float k = (-room + .01f) / gg / (2 * e);
        for (int i = 0; i < 3; i++)
            p[i] += g[i] * k;
    }
    return fm_room(p[0], p[1], p[2]) > 0;
}

/* How far underground the drone is: 0 in the open, 1 deep down. */
static float fly_under(void)
{
    return gd_clamp((fly_ground_at(fly_x, fly_z) - fly_y) / 8);
}

/* Whether the drone is near a mine's shaft (the surface shows up it). */
static bool fly_near_shaft(void)
{
    for (int i = 0; i < fm_nmines; i++) {
        float dx = fly_x - fm_mine[i].x, dz = fly_z - fm_mine[i].z;
        if (dx * dx + dz * dz < 14 * 14)
            return true;
    }
    return false;
}

/* The mines' meshes near the drone, and the carts. One cart a tunnel,
 * to and fro along its rails, resting at each end. */
static void fly_draw_mines(void)
{
    if (!fm_nmesh)
        return;
    bool deep = fly_y < fly_ground_at(fly_x, fly_z) - 2;
    if (!deep && !fly_near_shaft())
        return;                            /* hidden under the ground */
    foundry_place p;
    foundry_place_at(&p, 0, 0, 0, 0, 0, 1);
    for (int i = 0; i < fm_nmesh; i++) {
        const float *lo = fm_mesh[i].lo, *hi = fm_mesh[i].hi;
        float dx = fly_x < lo[0] ? lo[0] - fly_x : fly_x > hi[0] ? fly_x - hi[0] : 0;
        float dz = fly_z < lo[2] ? lo[2] - fly_z : fly_z > hi[2] ? fly_z - hi[2] : 0;
        if (dx * dx + dz * dz < 250.0f * 250.0f)
            foundry_draw_mesh(&fm_mesh[i].m, &p, NULL);
    }
    for (int pi = 0; pi < fm_npaths; pi++) {
        const struct fm_path *q = &fm_path[pi];
        float run = q->len - (q->b >= 0 ? 8 : 5) - 3, speed = 3, rest = 4;
#ifdef FLY_TEST_MINE
        speed = 12;                        /* TEST ONLY: carts pass by quickly */
#endif
        if (run < 2)
            continue;
        float cycle = 2 * (run / speed + rest), t = (float)fmod((double)ms / 1000 + pi * 7.3, (double)cycle), s;
        if (t < rest) s = 0;
        else if (t < rest + run / speed) s = (t - rest) * speed;
        else if (t < 2 * rest + run / speed) s = run;
        else s = run - (t - 2 * rest - run / speed) * speed;
        float at[3], dir[3];
        fm_along(q, s + 3, at, dir);
        float dx = at[0] - fly_x, dz = at[2] - fly_z;
        if (dx * dx + dz * dz > 150.0f * 150.0f)
            continue;
        float h = sqrtf(dir[0] * dir[0] + dir[2] * dir[2]);
        foundry_place_at(&p, at[0], at[1] - FM_FLOOR + .05f, at[2], atan2f(dir[0], -dir[2]), atan2f(dir[1], h), 1);
        foundry_draw_mesh(&fly_cart, &p, NULL);
    }
}

/* Mines' lamps for fly_set_lamps. */
static int fly_mine_lamps(const foundry_lamp **out)
{
    *out = fm_lamp;
    return fm_nlamps;
}
