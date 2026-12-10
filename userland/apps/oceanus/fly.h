/* Oceanus: the fly-through (phase 4; GPU step 6, docs/gpu-spec.md, "Build record").
 *
 * A drone flies over the colony in 3D, in first person, where the map
 * view was. The panels stay round it. It's the test bed for Doom.
 *
 * Only with the GPU (Paul, 8 Dec 2026: A): with no GPU, or the window
 * server drawing with the CPU, F does nothing but say so.
 *
 * The ground (bit 3): one mesh from the map, two corners a tile (a tile
 * is 10 metres). Its heights and kinds come from ground.h's fields, so
 * shores and slopes are where the 2D map has them. Each kind has its own
 * plain colour (Paul, 8 Dec 2026: A); the light and the haze do the rest.
 * World axes: x east, y up, z south; map tile (tx, ty) covers x from
 * tx * 10 to tx * 10 + 10 and z from ty * 10 to ty * 10 + 10.
 *
 * Buildings (bit 4; Paul, 8 Dec 2026: simple shapes): fly_shapes.h makes
 * one mesh a kind, drawn once a building. Each stands on a level pad
 * pressed into the ground mesh (fly_make_pads), as on the 2D map; the
 * ground and buildings are made again when the colony changes. Tunnels:
 * a hub, and an arm to each neighbour, tilted to meet halfway. Turbines'
 * blades turn. The drone can't fly through a building: it stops at the
 * wall, and rides over the top.
 *
 * Keys (for now, to ask Paul): W or Up ahead, S or Down back, A or Left
 * and D or Right turn, E up, Q down, Shift faster; F or Esc: back to the
 * map. Dragging with the mouse turns and tilts the view (fly_mouse_moved). */

#include "keyboard.h"
#include "fly_shapes.h"

enum { FLY_STEPS = 2, FLY_N = MW * FLY_STEPS + 1 };   /* corners along each side */
#define FLY_TILE 10.0f                                /* metres a tile */

static bool fly_on;                        /* the drone is flying */
static float fly_x, fly_y, fly_z, fly_yaw, fly_pitch = -0.2f;
static int fly_map = -1;                   /* the map (map_made) the mesh is for */
static foundry_mesh fly_ground, fly_patch;   /* the whole map, coarse; round the colony, fine */
static int fly_patch_steps;                /* the fine patch's corners a tile */
static float *fly_h;                       /* the ground's height at each corner */
static u32 fly_built;                      /* the buildings (fly_colony_key) the ground's pads are for */
static float *fly_level;                   /* each tile's pad height (where a building stands) */
static foundry_mesh fly_kind[KINDS], fly_arm, fly_blades, fly_cart;   /* the buildings (fly_shapes.h), a mine cart */
static float fly_top[KINDS];               /* how tall each kind is (metres) */
static int fly_depth;                      /* the depth picture, and its size */
static u32 fly_dw, fly_dh;

/* Each kind's colour, plain (the 2D map's main colours). */
static const u32 fly_colour[TERRAINS] = {
    [ICE] = 0x7f8a96, [DUNE] = 0x4a382a, [LAKE] = 0x1a262e, [SHORE] = 0x4f4a43,
    [CRATER] = 0x939ea9, [MTN] = 0x8d97a1, [CHAN] = 0x616c77,
};
/* And how far each sits below or above the ice (metres). */
static const float fly_rise[TERRAINS] = {
    [ICE] = 0, [DUNE] = 1.5f, [LAKE] = -5, [SHORE] = -1.2f, [CRATER] = -2.5f, [MTN] = 0, [CHAN] = -3.5f,
};
#define FLY_LAKE_LEVEL (-3.0f)

/* The ground's height at a spot (metres east and south). */
static float fly_height_at(float x, float z)
{
    float wx = x / FLY_TILE * T, wz = z / FLY_TILE * T;   /* in the map's own dots */
    struct gd_where a = gd_place(wx, wz);
    /* Mountains (Paul, 8 Dec 2026: A, softened): from ground.h's wide blur
     * of mountain tiles, so their sides slope instead of standing as cliffs,
     * with ridges and gullies on top. The plains keep gd_height's bumps. */
    int x0 = a.x0, y0 = a.y0;
#define M(x, y) ((x) < 0 || (y) < 0 || (x) >= MW || (y) >= MH ? 1.0f : gd_mtn[(y) * MW + (x)])
    float m = gd_lerp4(&a, M(x0, y0), M(x0 + 1, y0), M(x0, y0 + 1), M(x0 + 1, y0 + 1));
#undef M
    m = gd_clamp((m - .12f) / .88f);
    float soft = m * m * (3 - 2 * m);
    float ridge = 1 - fabsf(gd_n(wx * .8f + 33, wz * .8f + 71) * 2 - 1);
    float h = gd_height(wx, wz) * 4 * (1 - soft) + soft * (34 + ridge * 14 + (gd_n(wx * 2.6f + 91, wz * 2.6f) - .5f) * 6);
    float lake = 0;
    for (int t = 0; t < TERRAINS; t++) {
        float f = gd_field_at(&a, t);
        h += f * fly_rise[t];
        if (t == LAKE)
            lake = f;
    }
    float flat = gd_clamp((lake - .4f) * 5);               /* lakes lie flat */
    return h + (FLY_LAKE_LEVEL - h) * flat;
}

/* The top of whatever stands at a spot, if a building does: else -1000. */
static float fly_building_top(float x, float z)
{
    int tx = (int)(x / FLY_TILE), tz = (int)(z / FLY_TILE);
    if (!fly_level || tx < 0 || tz < 0 || tx >= MW || tz >= MH || occ[tz * MW + tx] < 0)
        return -1000;
    int kind = C.b[occ[tz * MW + tx]].kind;
    float sx = x - tx * FLY_TILE - 5, sz = z - tz * FLY_TILE - 5;
    if (kind == MINE && sx * sx + sz * sz < 1.9f * 1.9f)
        return -1000;                      /* down the shaft (fly_mines.h) */
    return fly_level[tz * MW + tx] + fly_top[kind];
}

/* Where the drone may be: the ground's height there, from the mesh. */
static float fly_ground_at(float x, float z)
{
    float fx = x / FLY_TILE * FLY_STEPS, fz = z / FLY_TILE * FLY_STEPS;
    int ix = (int)fx, iz = (int)fz;
    if (!fly_h || ix < 0 || iz < 0 || ix >= FLY_N - 1 || iz >= FLY_N - 1)
        return 0;
    float u = fx - ix, v = fz - iz;
    const float *r0 = &fly_h[iz * FLY_N + ix], *r1 = r0 + FLY_N;
    return (r0[0] * (1 - u) + r0[1] * u) * (1 - v) + (r1[0] * (1 - u) + r1[1] * u) * v;
}

/* Which buildings stand where: when it changes, the pads are made again. */
static u32 fly_colony_key(void)
{
    u32 h = 2166136261u ^ (u32)C.nb;
    for (int i = 0; i < C.nb; i++)
        h = (h ^ (u32)(C.b[i].kind | C.b[i].x << 8 | C.b[i].y << 16)) * 16777619u;
    return h;
}

/* Each building's pad: level, at the ground's mean height round it (its
 * footprint and a tile more each way, so neighbours' pads are close and
 * tunnels meet). Like the 2D map's pads (ground.h, gd_pads). */
static void fly_make_pads(void)
{
    for (int i = 0; i < C.nb; i++) {
        const struct building *b = &C.b[i];
        const struct kind *d = &kinds[b->kind];
        int i0 = (b->x - 1) * FLY_STEPS, i1 = (b->x + d->w + 1) * FLY_STEPS;
        int j0 = (b->y - 1) * FLY_STEPS, j1 = (b->y + d->h + 1) * FLY_STEPS;
        float sum = 0;
        int n = 0;
        for (int j = j0 < 0 ? 0 : j0; j <= j1 && j < FLY_N; j++)
            for (int k = i0 < 0 ? 0 : i0; k <= i1 && k < FLY_N; k++) {
                sum += fly_h[j * FLY_N + k];
                n++;
            }
        float level = n ? sum / (float)n : 0;
        for (int y = b->y; y < b->y + d->h && y < MH; y++)
            for (int x = b->x; x < b->x + d->w && x < MW; x++)
                fly_level[y * MW + x] = level;
    }
}

/* The pad height at corner (i, j) of a grid with `steps` corners a tile
 * (counted from the map's north-west), from the tiles it touches; false
 * off pads. */
static bool fly_pad_corner(int i, int j, int steps, float *h)
{
    int tx0 = i % steps ? i / steps : i / steps - 1, tx1 = i / steps;
    int ty0 = j % steps ? j / steps : j / steps - 1, ty1 = j / steps;
    float sum = 0;
    int n = 0;
    for (int y = ty0; y <= ty1; y++)
        for (int x = tx0; x <= tx1; x++)
            if (x >= 0 && y >= 0 && x < MW && y < MH && occ[y * MW + x] >= 0) {
                sum += fly_level[y * MW + x];
                n++;
            }
    if (n)
        *h = sum / (float)n;
    return n > 0;
}

/* The buildings' meshes: one a kind, a tunnel's arm, a turbine's blades. */
static float fly_box[KINDS][4];            /* what stands above each kind's pad (metres, x0 z0 x1 z1) */
static bool fly_make_buildings(void)
{
    for (int k = -3; k < KINDS; k++) {
        fs_begin();
        if (k == -3) fs_cart();
        else if (k == -2) fs_arm();
        else if (k == -1) fs_blades();
        else fs_kind(k);
        foundry_mesh *m = k == -3 ? &fly_cart : k == -2 ? &fly_arm : k == -1 ? &fly_blades : &fly_kind[k];
        *m = (foundry_mesh){ 0 };
        if (fs.bad || (fs.n && foundry_new_mesh(fs.c, fs.n, NULL, 0, m)))
            return false;
        if (k >= 0) {
            fly_top[k] = fs.top * FS_PT;
            fly_box[k][0] = fs.x0 * FS_PT; fly_box[k][1] = fs.z0 * FS_PT;
            fly_box[k][2] = fs.x1 * FS_PT; fly_box[k][3] = fs.z1 * FS_PT;
        }
    }
    free(fs.c);                            /* only needed while building */
    fs.c = NULL;
    fs.room = 0;
    return true;
}

/* A plain colour for the ground at (x, z): each kind's, weighted by how
 * much of it is here; pads in ground.h's pad colours. fine: grain too. */
static void fly_ground_colour(float x, float z, bool pad, bool fine, float rgb[3])
{
    float wx = x / FLY_TILE * T, wz = z / FLY_TILE * T;
    struct gd_where a = gd_place(wx, wz);
    const u32 *colour = pad ? gd_pad_colour : fly_colour;
    float r = 0, g = 0, b = 0, sum = 0;
    for (int t = 0; t < TERRAINS; t++) {
        float f = gd_field_at(&a, t);
        f = f * f * f;
        r += f * (colour[t] >> 16 & 0xff);
        g += f * (colour[t] >> 8 & 0xff);
        b += f * (colour[t] & 0xff);
        sum += f;
    }
    float k = (sum > 0 ? 1 / sum : 0) * (.94f + gd_n(wx * .7f, wz * .7f) * .12f) / 255;
    if (fine)
        k *= .93f + gd_n(wx * 3.1f + 17, wz * 3.1f + 5) * .14f;
    rgb[0] = r * k; rgb[1] = g * k; rgb[2] = b * k;
}

/* Shadows (Paul, 8 Dec 2026: A): each building darkens the ground under
 * it and round its foot, and casts a soft shadow away from the sun (which
 * stays in the north-west). Baked into the fine patch's colours. */
#define FLY_SHADOW_X .83f                  /* metres the shadow falls east, and south, */
#define FLY_SHADOW_Z .67f                  /* a metre of height (towards_sun in fly_paint) */
static float fly_rect_gap(float x, float z, float x0, float z0, float x1, float z1)
{
    float dx = x < x0 ? x0 - x : x > x1 ? x - x1 : 0, dz = z < z0 ? z0 - z : z > z1 ? z - z1 : 0;
    return sqrtf(dx * dx + dz * dz);
}
static float fly_ease(float t) { t = gd_clamp(t); return t * t * (3 - 2 * t); }
/* Darken `shade` (the patch's corners, from (ox, oz), `step` apart) for
 * one box standing `h` metres. */
static void fly_cast(float *shade, int nx, int nz, float ox, float oz, float step,
                     float x0, float z0, float x1, float z1, float h)
{
    float sx = h * .7f * FLY_SHADOW_X, sz = h * .7f * FLY_SHADOW_Z, soft = 1.2f + h * .12f;
    int i0 = (int)((x0 - 4 - ox) / step), i1 = (int)((x1 + sx + soft + 4 - ox) / step) + 1;
    int j0 = (int)((z0 - 4 - oz) / step), j1 = (int)((z1 + sz + soft + 4 - oz) / step) + 1;
    for (int j = j0 < 0 ? 0 : j0; j <= j1 && j < nz; j++)
        for (int i = i0 < 0 ? 0 : i0; i <= i1 && i < nx; i++) {
            float x = ox + i * step, z = oz + j * step, d = 1e9f;
            for (int t = 0; t <= 6; t++) {
                float g = fly_rect_gap(x, z, x0 + sx * t / 6, z0 + sz * t / 6, x1 + sx * t / 6, z1 + sz * t / 6);
                d = g < d ? g : d;
            }
            float sun = .42f * (1 - fly_ease(d / soft));
            float foot = .3f * (1 - fly_ease(fly_rect_gap(x, z, x0, z0, x1, z1) / 2.5f));
            float k = (1 - sun) * (1 - foot);
            float *s = &shade[j * nx + i];
            *s = k < *s ? k : *s;
        }
}
static void fly_shadows(float *shade, int nx, int nz, float ox, float oz, float step)
{
    for (int i = 0; i < C.nb; i++) {
        const struct building *b = &C.b[i];
        const float *bx = fly_box[b->kind];
        float x = b->x * FLY_TILE, z = b->y * FLY_TILE, h = fly_top[b->kind];
        if (bx[0] < bx[2])
            fly_cast(shade, nx, nz, ox, oz, step, x + bx[0], z + bx[1], x + bx[2], z + bx[3], h);
        if (b->kind != TUNNEL)
            continue;
        static const int step4[4][2] = { {0, -1}, {1, 0}, {0, 1}, {-1, 0} };
        float r = 3.1f * FS_PT, cx = x + 5, cz = z + 5, top = (FS_TUBE_Y + 3.1f) * FS_PT;
        for (int s = 0; s < 4; s++)                /* its arms */
            if (building_at(b->x + step4[s][0], b->y + step4[s][1]) >= 0) {
                float ex = cx + step4[s][0] * 5, ez = cz + step4[s][1] * 5;
                fly_cast(shade, nx, nz, ox, oz, step, (cx < ex ? cx : ex) - r, (cz < ez ? cz : ez) - r,
                         (cx > ex ? cx : ex) + r, (cz > ez ? cz : ez) + r, top);
            }
    }
}

/* Whether a square of ground (x, z, `size` metres) touches a mine's
 * shaft: left out, so the drone can fly down it (fly_mines.h). */
static bool fly_shaft_hole(float x, float z, float size)
{
    int tx = (int)((x + size / 2) / FLY_TILE), tz = (int)((z + size / 2) / FLY_TILE);
    if (tx < 0 || tz < 0 || tx >= MW || tz >= MH || occ[tz * MW + tx] < 0 || C.b[occ[tz * MW + tx]].kind != MINE)
        return false;
    float cx = tx * FLY_TILE + 5, cz = tz * FLY_TILE + 5;
    float dx = cx < x ? x - cx : cx > x + size ? cx - x - size : 0;
    float dz = cz < z ? z - cz : cz > z + size ? cz - z - size : 0;
    return dx * dx + dz * dz < (FS_SHAFT_R + .1f) * (FS_SHAFT_R + .1f);
}

/* A grid of ground over tiles tx0..tx1 by tz0..tz1, `steps` corners a
 * tile. The coarse grid (fine false) covers the map from fly_h, leaving
 * out the fine patch's tiles (hole). The fine patch has crisp pads, grain
 * and shadows; its edge follows the coarse grid's heights, so no cracks. */
static int fly_grid(int tx0, int tz0, int tx1, int tz1, int steps, bool fine, const int *hole, foundry_mesh *m)
{
    int nx = (tx1 - tx0) * steps + 1, nz = (tz1 - tz0) * steps + 1;
    u32 corners = (u32)(nx * nz);
    float step = FLY_TILE / steps, ox = tx0 * FLY_TILE, oz = tz0 * FLY_TILE;
    foundry_corner *c = malloc(corners * sizeof(foundry_corner));
    u32 *tri = malloc((u32)(nx - 1) * (u32)(nz - 1) * 6 * sizeof(u32));
    float *h = fine ? malloc(corners * sizeof(float)) : fly_h;
    float *shade = fine ? malloc(corners * sizeof(float)) : NULL;
    int err = GS_ERR_NO_MEMORY;
    if (!c || !tri || !h || (fine && !shade))
        goto out;
    if (fine) {
        for (int j = 0; j < nz; j++)
            for (int i = 0; i < nx; i++) {
                float x = ox + i * step, z = oz + j * step, ph;
                bool edge = i == 0 || j == 0 || i == nx - 1 || j == nz - 1;
                h[j * nx + i] = edge ? fly_ground_at(x, z) : fly_height_at(x, z);
                if (!edge && fly_pad_corner(tx0 * steps + i, tz0 * steps + j, steps, &ph))
                    h[j * nx + i] = ph;
                shade[j * nx + i] = 1;
            }
        fly_shadows(shade, nx, nz, ox, oz, step);
    }
    for (int j = 0; j < nz; j++)
        for (int i = 0; i < nx; i++) {
            float x = ox + i * step, z = oz + j * step;
            int i0 = i > 0 ? i - 1 : i, i1 = i < nx - 1 ? i + 1 : i;   /* the normal, from */
            int j0 = j > 0 ? j - 1 : j, j1 = j < nz - 1 ? j + 1 : j;   /* the heights either side */
            float dx = (h[j * nx + i1] - h[j * nx + i0]) / ((i1 - i0) * step);
            float dz = (h[j1 * nx + i] - h[j0 * nx + i]) / ((j1 - j0) * step);
            float len = sqrtf(dx * dx + 1 + dz * dz), ph, rgb[3];
            fly_ground_colour(x, z, fly_pad_corner(tx0 * steps + i, tz0 * steps + j, steps, &ph), fine, rgb);
            float k = shade ? shade[j * nx + i] : 1;
            u32 cr = (u32)(gd_clamp(rgb[0] * k) * 255), cg = (u32)(gd_clamp(rgb[1] * k) * 255);
            u32 cb = (u32)(gd_clamp(rgb[2] * k) * 255);
            c[j * nx + i] = (foundry_corner){ x, h[j * nx + i], z, -dx / len, 1 / len, -dz / len, 0, 0,
                                              0xff000000u | cr << 16 | cg << 8 | cb };
        }
    /* Two triangles a square, anticlockwise seen from above. */
    u32 n = 0;
    for (int j = 0; j < nz - 1; j++)
        for (int i = 0; i < nx - 1; i++) {
            int tx = tx0 + i / steps, tz = tz0 + j / steps;
            if (hole && tx >= hole[0] && tz >= hole[1] && tx < hole[2] && tz < hole[3])
                continue;                          /* the fine patch is there */
            if (fine && fly_shaft_hole(ox + i * step, oz + j * step, step))
                continue;                          /* a mine's shaft */
            u32 p = (u32)(j * nx + i);             /* north-west corner; z grows south */
            tri[n++] = p; tri[n++] = p + (u32)nx; tri[n++] = p + 1;
            tri[n++] = p + 1; tri[n++] = p + (u32)nx; tri[n++] = p + (u32)nx + 1;
        }
    err = n ? foundry_new_mesh(c, corners, tri, n / 3, m) : GS_OK;
out:
    free(c);
    free(tri);
    if (fine) {
        free(h);
        free(shade);
    }
    return err;
}

#include "fly_mines.h"

/* Build the ground for this map: a coarse mesh (two corners a tile) over
 * it all, and a fine patch round the colony (up to eight a tile), with a
 * level pad under each building; and the buildings' meshes. */
static bool fly_make_ground(void)
{
    u32 key = fly_colony_key();
    if (fly_map == map_made && fly_built == key && fly_ground.pool)
        return true;
    ground_pads();                         /* ground.h's fields for this map */
    foundry_forget_meshes();
    fly_ground = fly_patch = (foundry_mesh){ 0 };
    fly_map = -1;
    if (!fly_level)
        fly_level = calloc(MW * MH, sizeof(float));
    if (!fly_h)
        fly_h = malloc(FLY_N * FLY_N * sizeof(float));
    if (!fly_h || !fly_level)
        return false;
    float step = FLY_TILE / FLY_STEPS;
    for (int j = 0; j < FLY_N; j++)
        for (int i = 0; i < FLY_N; i++)
            fly_h[j * FLY_N + i] = fly_height_at(i * step, j * step);
    fly_make_pads();
    for (int j = 0; j < FLY_N; j++)
        for (int i = 0; i < FLY_N; i++)
            fly_pad_corner(i, j, FLY_STEPS, &fly_h[j * FLY_N + i]);
    if (!fly_make_buildings())             /* first: the shadows need their sizes */
        return false;
    /* The patch: the colony and three tiles round it, as fine as fits in
     * one of Foundry's 4 MB pools. */
    int hole[4] = { MW, MH, 0, 0 };
    for (int i = 0; i < C.nb; i++) {
        const struct building *b = &C.b[i];
        hole[0] = b->x < hole[0] ? b->x : hole[0];
        hole[1] = b->y < hole[1] ? b->y : hole[1];
        hole[2] = b->x + kinds[b->kind].w > hole[2] ? b->x + kinds[b->kind].w : hole[2];
        hole[3] = b->y + kinds[b->kind].h > hole[3] ? b->y + kinds[b->kind].h : hole[3];
    }
    bool patch = hole[0] < hole[2];
    if (patch) {
        hole[0] = hole[0] < 3 ? 0 : hole[0] - 3;
        hole[1] = hole[1] < 3 ? 0 : hole[1] - 3;
        hole[2] = hole[2] + 3 > MW ? MW : hole[2] + 3;
        hole[3] = hole[3] + 3 > MH ? MH : hole[3] + 3;
        int steps = 8;
        for (; steps > FLY_STEPS; steps /= 2) {
            u64 nx = (u64)(hole[2] - hole[0]) * steps + 1, nz = (u64)(hole[3] - hole[1]) * steps + 1;
            if (nx * nz * sizeof(foundry_corner) + (nx - 1) * (nz - 1) * 24 < 3900000)
                break;
        }
        fly_patch_steps = steps;
        if (fly_grid(hole[0], hole[1], hole[2], hole[3], steps, true, NULL, &fly_patch))
            return false;
    }
    if (fly_grid(0, 0, MW, MH, FLY_STEPS, false, patch ? hole : NULL, &fly_ground))
        return false;
    fly_make_mines();                      /* after the ground (it takes the biggest pools); none if no room */
    fly_map = map_made;
    fly_built = key;
    return true;
}

/* Start over the hull, looking north. */
static void fly_start(void)
{
    if (!tb_window_on_gpu(window)) {
        tell("THE FLY-THROUGH NEEDS THE GPU", true);
        return;
    }
    float tx = MW / 2, ty = MH / 2;
    for (int i = 0; i < C.nb; i++)
        if (C.b[i].kind == HULL) {
            tx = C.b[i].x + 1.5f;
            ty = C.b[i].y + 1;
            break;
        }
    fly_x = tx * FLY_TILE;
    fly_z = (ty + 6) * FLY_TILE;               /* a little south, so the hull is ahead */
    fly_y = fly_height_at(fly_x, fly_z) + 25;
    fly_yaw = 0;
    fly_pitch = -0.25f;
#ifdef FLY_TEST_MINE
    #define fly_iabs(v) ((v) < 0 ? -(v) : (v))
                                           /* TEST ONLY (build/gpu3d/run-mines.sh): over the first mine, */
    int m0 = -1, m1 = -1;                  /* looking down its shaft, facing the nearest other mine */
    for (int i = 0; i < C.nb; i++)
        if (C.b[i].kind == MINE) {
            if (m0 < 0)
                m0 = i;
            else if (m1 < 0 || fly_iabs(C.b[i].x - C.b[m0].x) + fly_iabs(C.b[i].y - C.b[m0].y) <
                                   fly_iabs(C.b[m1].x - C.b[m0].x) + fly_iabs(C.b[m1].y - C.b[m0].y))
                m1 = i;
        }
    if (m0 >= 0) {
        fly_x = C.b[m0].x * FLY_TILE + 5;
        fly_z = C.b[m0].y * FLY_TILE + 5;
        fly_y = fly_height_at(fly_x, fly_z) + 6;
        fly_pitch = -1.25f;
        if (m1 >= 0)
            fly_yaw = atan2f((float)(C.b[m1].x - C.b[m0].x), (float)(C.b[m0].y - C.b[m1].y));
    }
#endif
    fly_on = true;
}

/* A key while flying: true if it's the drone's. */
static bool fly_key(int k)
{
    if (k == 'f') {
        if (fly_on)
            fly_on = false;
        else if (scene == PLAY && !show_map)
            fly_start();
        return true;
    }
    if (!fly_on)
        return false;
    switch (k) {
    case GS_KEY_ESCAPE:
        fly_on = false;
        return true;
    case GS_KEY_LEFT: case GS_KEY_RIGHT: case GS_KEY_UP: case GS_KEY_DOWN:
    case 'w': case 'a': case 's': case 'd': case 'q': case 'e': case '+': case '=': case '-': case '_':
    case GS_KEY_TAB:
        return true;                           /* held keys move the drone (fly_tick) */
    }
    return false;
}

/* Mouse look (Paul, 8 Dec 2026: B): dragging in the view turns and tilts
 * it, as in first-person games: drag right to look right, up to look up.
 * The Toolbox sends moves only while a button is held. In game dots. */
static bool fly_dragging;
static int fly_drag_x, fly_drag_y;
#define FLY_LOOK 0.005f                        /* radians a dot: the view's width is about half a turn */
#define FLY_PITCH_MAX 1.3f                     /* nearly straight up or down */

static void fly_mouse_down(int x, int y)
{
    fly_dragging = true;
    fly_drag_x = x;
    fly_drag_y = y;
}

/* A drag: true if it's the drone's. */
static bool fly_mouse_moved(int x, int y)
{
    if (!fly_dragging)
        return false;
    if (!fly_on) {
        fly_dragging = false;
        return false;
    }
    fly_yaw += (x - fly_drag_x) * FLY_LOOK;
    fly_pitch -= (y - fly_drag_y) * FLY_LOOK;
    fly_pitch = fly_pitch < -FLY_PITCH_MAX ? -FLY_PITCH_MAX : fly_pitch > FLY_PITCH_MAX ? FLY_PITCH_MAX : fly_pitch;
    fly_drag_x = x;
    fly_drag_y = y;
    return true;
}

static void fly_mouse_up(void) { fly_dragging = false; }

static bool fly_held(int a, int b) { return tb_key_held(a) || tb_key_held(b); }

/* Move the drone by the keys held, `dt` ms. */
static void fly_tick(int dt)
{
    if (!fly_on)
        return;
    enum { U_A = 0x04, U_D = 0x07, U_E = 0x08, U_Q = 0x14, U_S = 0x16, U_W = 0x1a };
    float s = dt / 1000.0f;
    if (s > .1f)
        s = .1f;                               /* a pause doesn't make it jump */
    float fast = fly_held(GS_USB_LEFT_SHIFT, GS_USB_RIGHT_SHIFT) ? 3 : 1;
    float turn = 1.6f * s, speed = 30 * fast * s, climb = 15 * fast * s;
    if (fly_held(GS_USB_LEFT_ARROW, U_A)) fly_yaw -= turn;
    if (fly_held(GS_USB_RIGHT_ARROW, U_D)) fly_yaw += turn;
    float ahead = 0;
    if (fly_held(GS_USB_UP_ARROW, U_W)) ahead += speed;
    if (fly_held(GS_USB_DOWN_ARROW, U_S)) ahead -= speed;
    float nx = fly_x + sinf(fly_yaw) * ahead, nz = fly_z - cosf(fly_yaw) * ahead, clear = fly_y - 1.5f;
    float ny = fly_y + (tb_key_held(U_E) ? climb : 0) - (tb_key_held(U_Q) ? climb : 0);
    /* In the mines, or going down a shaft (fly_mines.h): only where
     * they're hollow, or back out in the open air; sliding along walls. */
    if (fly_in_mines(fly_x, fly_y, fly_z) || fly_in_mines(nx, ny, nz)) {
        float to[3] = { nx, ny, nz };
        bool open = ny >= fly_ground_at(nx, nz) + 3 && ny > fly_building_top(nx, nz) + 1.5f && ny <= 400;
        if (open || fly_mines_slide(to)) {   /* back out in the air, or on (sliding along a wall) */
            fly_x = to[0];
            fly_y = to[1];
            fly_z = to[2];
        }
        return;
    }
    /* Buildings stop the drone (sliding along their walls); climb over them. */
    if (fly_building_top(nx, nz) < clear) { fly_x = nx; fly_z = nz; }
    else if (fly_building_top(nx, fly_z) < clear) fly_x = nx;
    else if (fly_building_top(fly_x, nz) < clear) fly_z = nz;
    if (tb_key_held(U_E)) fly_y += climb;
    if (tb_key_held(U_Q)) fly_y -= climb;
    float roof = fly_building_top(fly_x, fly_z) + 1.5f;
    if (fly_y < roof)
        fly_y = roof;
    /* Stay over the map, above the ground and below the haze's top. */
    float lo = 0, hi_x = MW * FLY_TILE, hi_z = MH * FLY_TILE;
    fly_x = fly_x < lo ? lo : fly_x > hi_x ? hi_x : fly_x;
    fly_z = fly_z < lo ? lo : fly_z > hi_z ? hi_z : fly_z;
    float floor_y = fly_ground_at(fly_x, fly_z) + 3;
    fly_y = fly_y < floor_y ? floor_y : fly_y > 400 ? 400 : fly_y;
}

/* Lamps (Paul, 8 Dec 2026: glow and light pools): the 16 nearest the
 * drone light what's round them, the furthest of them fading out so none
 * pops in. Faint by day, full at night. */
static void fly_set_lamps(void)
{
    enum { N = FOUNDRY_LAMPS, NL = (int)(sizeof fs_lamps / sizeof fs_lamps[0]) };
    foundry_lamp best[N + 1];
    float bd[N + 1];
    int n = 0;
    const foundry_lamp *mines;
    int nm = fly_mine_lamps(&mines);
    for (int i = 0; i < C.nb + nm; i++) {
        const struct building *b = i < C.nb ? &C.b[i] : NULL;
        for (int l = 0; l < (b ? NL : 1); l++) {
            if (b && fs_lamps[l].kind != b->kind)
                continue;
            foundry_lamp lamp = b ? (foundry_lamp){ b->x * FLY_TILE + fs_lamps[l].x * FS_PT,
                                                    fly_level[b->y * MW + b->x] + fs_lamps[l].y * FS_PT,
                                                    b->y * FLY_TILE + fs_lamps[l].z * FS_PT,
                                                    fs_lamps[l].reach, fs_lamps[l].colour }
                                  : mines[i - C.nb];
            float dx = lamp.x - fly_x, dy = lamp.y - fly_y, dz = lamp.z - fly_z, d = dx * dx + dy * dy + dz * dz;
            if (d > 400.0f * 400.0f || (n == N + 1 && d >= bd[N]))
                continue;
            int at = n < N + 1 ? n++ : N;          /* keep the nearest N + 1, in order */
            while (at > 0 && bd[at - 1] > d) {
                bd[at] = bd[at - 1];
                best[at] = best[at - 1];
                at--;
            }
            bd[at] = d;
            best[at] = lamp;
        }
    }
    float night = darkness() / .45f, strength = .3f + .7f * night, under = fly_under();
    strength = strength > under ? strength : under;   /* always full underground */
    float far = n > N ? sqrtf(bd[N]) : 1e9f;
    int use = n < N ? n : N;
    for (int i = 0; i < use; i++) {
        float k = strength * gd_clamp((far - sqrtf(bd[i])) / (far * .3f));
        u32 c = best[i].colour, out = 0;
        for (int sh = 0; sh < 24; sh += 8)
            out |= (u32)(((c >> sh) & 0xff) * k) << sh;
        best[i].colour = out;
    }
    foundry_lamps(best, use);
}

/* The buildings near enough and ahead, one draw each (a tunnel: its hub
 * and an arm to each neighbour, tilted to meet halfway between pads). */
static void fly_draw_buildings(void)
{
    float fx = sinf(fly_yaw), fz = -cosf(fly_yaw);
    float spin = (float)(ms % 6000) * (6.2831853f / 6000);   /* turbines: a turn every 6 s */
    foundry_place p;
    for (int i = 0; i < C.nb; i++) {
        const struct building *b = &C.b[i];
        const struct kind *d = &kinds[b->kind];
        float x = b->x * FLY_TILE, z = b->y * FLY_TILE;
        float dx = x + d->w * 5 - fly_x, dz = z + d->h * 5 - fly_z;
        if (dx * dx + dz * dz > 1200.0f * 1200.0f || dx * fx + dz * fz < -30)
            continue;                          /* lost in the haze, or behind */
        float y = fly_level[b->y * MW + b->x];
        foundry_place_at(&p, x, y, z, 0, 0, 1);
        foundry_draw_mesh(&fly_kind[b->kind], &p, NULL);
        if (b->kind == WIND) {
            foundry_place_at(&p, x + FS_HUB_X * FS_PT, y + FS_HUB_Y * FS_PT, z + 8 * FS_PT, 0, spin, 1);
            foundry_draw_mesh(&fly_blades, &p, NULL);
        } else if (b->kind == TUNNEL) {
            static const int step[4][2] = { {0, -1}, {1, 0}, {0, 1}, {-1, 0} };
            for (int s = 0; s < 4; s++) {
                int nx = b->x + step[s][0], ny = b->y + step[s][1];
                if (building_at(nx, ny) < 0)
                    continue;
                float lift = (fly_level[ny * MW + nx] - y) / 2;
                foundry_place_at(&p, x + 5, y + FS_TUBE_Y * FS_PT, z + 5, (float)s * 1.5707963f,
                                 atan2f(lift, 5), 1);
                foundry_draw_mesh(&fly_arm, &p, NULL);
            }
        }
    }
}

/* Between two colours (0xRRGGBB), by k (0: a, 1: b). */
static u32 fly_mix(u32 a, u32 b, float k)
{
    u32 o = 0;
    for (int sh = 0; sh < 24; sh += 8)
        o |= (u32)((float)((a >> sh) & 0xff) * (1 - k) + (float)((b >> sh) & 0xff) * k) << sh;
    return o;
}

/* Draw the view where the map was: sky, then the ground in 3D. */
static void fly_paint(const struct tb_gpu_frame *f)
{
    struct gs_rect area = { (u32)(ox + VX * D), (u32)(oy + VY * D), (u32)(VW * D), (u32)(VH * D) };
    if (fly_dw != f->width || fly_dh != f->height) {
        if (fly_depth > 0)
            foundry_drop_depth(fly_depth);
        fly_depth = foundry_new_depth(f->width, f->height);
        fly_dw = f->width;
        fly_dh = f->height;
    }
    if (fly_depth <= 0 || !fly_make_ground()) {
        foundry_fill(&area, 0xff000000);
        fly_on = false;
        tell("NO ROOM ON THE GPU FOR 3D", true);
        return;
    }
    /* Titan's light: an orange haze, a weak sun, darker at night. */
    float day = 1 - darkness() * 1.1f;        /* night: about half as bright */
    u32 haze = 0xff000000u | (u32)(0xb0 * day) << 16 | (u32)(0x7c * day) << 8 | (u32)(0x48 * day);
    u32 top = 0xff000000u | (u32)(0x5a * day) << 16 | (u32)(0x3a * day) << 8 | (u32)(0x22 * day);
    for (int i = 0; i < 12; i++) {             /* the sky: darker overhead */
        struct gs_rect band = { area.x, area.y + area.height * i / 24, area.width, area.height / 24 + 1 };
        float k = i / 11.0f;
        u32 c = 0xff000000u;
        for (int sh = 0; sh < 24; sh += 8)
            c |= (u32)(((top >> sh) & 0xff) * (1 - k) + ((haze >> sh) & 0xff) * k) << sh;
        foundry_fill(&band, c);
    }
    struct gs_rect low = { area.x, area.y + area.height / 2, area.width, area.height - area.height / 2 };
    foundry_fill(&low, haze);

    foundry_3d(fly_depth, &area);
    bool in_mines = fly_in_mines(fly_x, fly_y, fly_z);
    foundry_camera(fly_x, fly_y, fly_z, fly_yaw, fly_pitch, 1.05f, in_mines ? .2f : 1, 3000,
                   (float)area.width / (float)area.height);
    float towards_sun[3] = { -0.5f, 0.6f, -0.4f };
    u32 sun = 0xff000000u | (u32)(0xc8 * day) << 16 | (u32)(0xa8 * day) << 8 | (u32)(0x80 * day);
    u32 sky_light = 0xff000000u | (u32)(0x58 * day + 8) << 16 | (u32)(0x48 * day + 8) << 8 |
                    (u32)(0x3a * day + 12);
    /* Underground (fly_mines.h): no sun, little light from everywhere, a
     * dark haze close by; blended down a shaft's first 8 m. */
    float under = fly_under();
    u32 lit_sun = fly_mix(sun, 0, under), lit_all = fly_mix(sky_light, 0x0c0e12, under);
    u32 lit_haze = fly_mix(haze, 0x040506, under);
    foundry_light(towards_sun, lit_sun & 0xffffff, lit_all & 0xffffff, lit_haze & 0xffffff, 220 - 185 * under);
    fly_set_lamps();
    foundry_place p;
    foundry_place_at(&p, 0, 0, 0, 0, 0, 1);
    if (under < 1 || fly_near_shaft()) {   /* deep in the tunnels, the surface can't be seen */
        foundry_draw_mesh(&fly_ground, &p, NULL);
        foundry_draw_mesh(&fly_patch, &p, NULL);
        fly_draw_buildings();
    }
    fly_draw_mines();
    foundry_lamps(NULL, 0);
    foundry_2d();
}
