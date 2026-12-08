/* Oceanus: the fly-through (phase 4; GPU step 6, docs/gpu-handover.md).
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
 * Keys (for now, to ask Paul): W or Up ahead, S or Down back, A or Left
 * and D or Right turn, E up, Q down, Shift faster; F or Esc: back to the
 * map. */

#include "keyboard.h"

enum { FLY_STEPS = 2, FLY_N = MW * FLY_STEPS + 1 };   /* corners along each side */
#define FLY_TILE 10.0f                                /* metres a tile */

static bool fly_on;                        /* the drone is flying */
static bool fly_can;                       /* the last frame was drawn by the GPU */
static float fly_x, fly_y, fly_z, fly_yaw, fly_pitch = -0.2f;
static int fly_map = -1;                   /* the map (map_made) the mesh is for */
static foundry_mesh fly_ground;
static float *fly_h;                       /* the ground's height at each corner */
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
    float hill = gd_height(wx, wz);                        /* about 0 on the plains, 1.6 on peaks */
    float near_mtn = gd_clamp(gd_field_at(&a, MTN) * 2);
    float h = hill * (4 + 28 * near_mtn);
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

/* Build the ground's mesh for this map (about 66,000 corners). */
static bool fly_make_ground(void)
{
    if (fly_map == map_made && fly_ground.pool)
        return true;
    if (gd_map != map_made)
        ground_pads();                     /* ground.h's fields for this map */
    foundry_forget_meshes();
    fly_ground = (foundry_mesh){ 0 };
    u32 corners = FLY_N * FLY_N, cells = (FLY_N - 1) * (FLY_N - 1);
    foundry_corner *c = malloc(corners * sizeof(foundry_corner));
    u32 *tri = malloc(cells * 6 * sizeof(u32));
    if (!fly_h)
        fly_h = malloc(corners * sizeof(float));
    if (!c || !tri || !fly_h) {
        free(c);
        free(tri);
        return false;
    }
    float step = FLY_TILE / FLY_STEPS;
    for (int j = 0; j < FLY_N; j++)
        for (int i = 0; i < FLY_N; i++)
            fly_h[j * FLY_N + i] = fly_height_at(i * step, j * step);
    for (int j = 0; j < FLY_N; j++)
        for (int i = 0; i < FLY_N; i++) {
            float x = i * step, z = j * step;
            /* The normal, from the heights either side. */
            int i0 = i > 0 ? i - 1 : i, i1 = i < FLY_N - 1 ? i + 1 : i;
            int j0 = j > 0 ? j - 1 : j, j1 = j < FLY_N - 1 ? j + 1 : j;
            float dx = (fly_h[j * FLY_N + i1] - fly_h[j * FLY_N + i0]) / ((i1 - i0) * step);
            float dz = (fly_h[j1 * FLY_N + i] - fly_h[j0 * FLY_N + i]) / ((j1 - j0) * step);
            float len = sqrtf(dx * dx + 1 + dz * dz);
            /* The colour: each kind's, weighted by how much of it is here. */
            float wx = x / FLY_TILE * T, wz = z / FLY_TILE * T;
            struct gd_where a = gd_place(wx, wz);
            float r = 0, g = 0, b = 0, sum = 0;
            for (int t = 0; t < TERRAINS; t++) {
                float f = gd_field_at(&a, t);
                f = f * f * f;
                r += f * (fly_colour[t] >> 16 & 0xff);
                g += f * (fly_colour[t] >> 8 & 0xff);
                b += f * (fly_colour[t] & 0xff);
                sum += f;
            }
            float k = (sum > 0 ? 1 / sum : 0) * (.94f + gd_n(wx * .7f, wz * .7f) * .12f);
            u32 cr = (u32)(gd_clamp(r * k / 255) * 255), cg = (u32)(gd_clamp(g * k / 255) * 255);
            u32 cb = (u32)(gd_clamp(b * k / 255) * 255);
            c[j * FLY_N + i] = (foundry_corner){
                x, fly_h[j * FLY_N + i], z, -dx / len, 1 / len, -dz / len, 0, 0,
                0xff000000u | cr << 16 | cg << 8 | cb,
            };
        }
    /* Two triangles a square, anticlockwise seen from above. */
    u32 n = 0;
    for (u32 j = 0; j < FLY_N - 1; j++)
        for (u32 i = 0; i < FLY_N - 1; i++) {
            u32 p = j * FLY_N + i;             /* north-west corner; z grows south */
            tri[n++] = p; tri[n++] = p + FLY_N; tri[n++] = p + 1;
            tri[n++] = p + 1; tri[n++] = p + FLY_N; tri[n++] = p + FLY_N + 1;
        }
    int err = foundry_new_mesh(c, corners, tri, cells * 2, &fly_ground);
    free(c);
    free(tri);
    if (err)
        return false;
    fly_map = map_made;
    return true;
}

/* Start over the hull, looking north. */
static void fly_start(void)
{
    if (!fly_can) {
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
    fly_x += sinf(fly_yaw) * ahead;
    fly_z -= cosf(fly_yaw) * ahead;
    if (tb_key_held(U_E)) fly_y += climb;
    if (tb_key_held(U_Q)) fly_y -= climb;
    /* Stay over the map, above the ground and below the haze's top. */
    float lo = 0, hi_x = MW * FLY_TILE, hi_z = MH * FLY_TILE;
    fly_x = fly_x < lo ? lo : fly_x > hi_x ? hi_x : fly_x;
    fly_z = fly_z < lo ? lo : fly_z > hi_z ? hi_z : fly_z;
    float floor_y = fly_ground_at(fly_x, fly_z) + 3;
    fly_y = fly_y < floor_y ? floor_y : fly_y > 400 ? 400 : fly_y;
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
    float day = 1 - darkness() * 1.8f;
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
    foundry_camera(fly_x, fly_y, fly_z, fly_yaw, fly_pitch, 1.05f, 1, 3000,
                   (float)area.width / (float)area.height);
    float towards_sun[3] = { -0.5f, 0.6f, -0.4f };
    u32 sun = 0xff000000u | (u32)(0xc8 * day) << 16 | (u32)(0xa8 * day) << 8 | (u32)(0x80 * day);
    u32 sky_light = 0xff000000u | (u32)(0x58 * day + 8) << 16 | (u32)(0x48 * day + 8) << 8 |
                    (u32)(0x3a * day + 12);
    foundry_light(towards_sun, sun & 0xffffff, sky_light & 0xffffff, haze & 0xffffff, 220);
    foundry_place p;
    foundry_place_at(&p, 0, 0, 0, 0, 0, 1);
    foundry_draw_mesh(&fly_ground, &p, NULL);
    foundry_2d();
}
