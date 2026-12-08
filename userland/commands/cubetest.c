/* cubetest: TEST ONLY, not kept. GPU step 6 (3D), docs/gpu-spec.md.
 *   cubetest        draw a 3D scene with Foundry, read it back, check dots
 *
 * Into a 256 x 256 picture: a dark sky (2D), then in 3D a cube in front
 * of the camera (red front, green back), a small yellow cube up and to
 * the right, a blue wall behind drawn last (the depth test must keep it
 * behind), a textured square bottom left (an Ink checkerboard, a kept
 * picture), then a red mark top left in 2D again. Then 200 spinning cubes,
 * timed, and making and dropping depth pictures and meshes, for leaks.
 *
 * Its package.info (read by the Makefile):
 *   description = Test: draw in 3D with Foundry
 */

#include "gs.h"
#include "ink.h"
#include "foundry.h"
#include "math.h"

#define W 256
#define H 256

static int failures;

static void check(const u32 *dots, u32 x, u32 y, u32 want, const char *what)
{
    u32 got = dots[y * W + x] & 0xffffff;
    bool ok = true;
    for (int s = 0; s < 24; s += 8) {
        int d = (int)((got >> s) & 0xff) - (int)((want >> s) & 0xff);
        if (d < -3 || d > 3)
            ok = false;
    }
    if (!ok)
        failures++;
    printf("  %-26s at %3u,%3u: %06x (want %06x) %s\n", what, x, y, got, want, ok ? "ok" : "WRONG");
}

/* A cube 2 metres across: six faces, each its own colour, anticlockwise
 * seen from outside. */
static void cube(foundry_corner *c, u32 *t, const u32 colours[6])
{
    static const float n[6][3] = { { 0, 0, 1 }, { 0, 0, -1 }, { 1, 0, 0 }, { -1, 0, 0 },
                                   { 0, 1, 0 }, { 0, -1, 0 } };
    for (int f = 0; f < 6; f++) {
        /* Two axes across the face, so that a x b = n. */
        float a[3], b[3];
        const float *nn = n[f];
        float up[3] = { 0, 1, 0 };
        if (nn[1] != 0)
            up[0] = 0, up[1] = 0, up[2] = -nn[1];   /* top and bottom: across is x */
        a[0] = up[1] * nn[2] - up[2] * nn[1];       /* a = up x n (to the right) */
        a[1] = up[2] * nn[0] - up[0] * nn[2];
        a[2] = up[0] * nn[1] - up[1] * nn[0];
        b[0] = nn[1] * a[2] - nn[2] * a[1];         /* b = n x a (up) */
        b[1] = nn[2] * a[0] - nn[0] * a[2];
        b[2] = nn[0] * a[1] - nn[1] * a[0];
        for (int k = 0; k < 4; k++) {
            float sa = (k == 1 || k == 2) ? 1 : -1, sb = k >= 2 ? 1 : -1;
            foundry_corner *p = &c[f * 4 + k];
            p->x = nn[0] + sa * a[0] + sb * b[0];
            p->y = nn[1] + sa * a[1] + sb * b[1];
            p->z = nn[2] + sa * a[2] + sb * b[2];
            p->nx = nn[0], p->ny = nn[1], p->nz = nn[2];
            p->u = sa > 0 ? 1 : 0;
            p->v = sb > 0 ? 0 : 1;
            p->colour = colours[f];
        }
        u32 base = (u32)f * 4;
        u32 tri[6] = { base, base + 1, base + 2, base, base + 2, base + 3 };
        memcpy(&t[f * 6], tri, sizeof(tri));
    }
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    int r = foundry_start();
    if (r) {
        printf("No GPU for Foundry: %s\n", gs_error_text(r));
        return 1;
    }
    struct gs_share_info s;
    r = gs_share_make(W * H * 4, &s);
    if (r < 0) {
        printf("share: %s\n", gs_error_text(r));
        return 1;
    }
    u32 *dots = (u32 *)s.address;
    int target = foundry_new_picture(s.number, 0, W, H, W * 4, GS_GPU_BGRX,
                                     GS_GPU_DRAW_FROM | GS_GPU_DRAW_INTO);
    int depth = foundry_new_depth(W, H);
    printf("pictures: target %d, depth %d\n", target, depth);
    if (target <= 0 || depth <= 0)
        return 1;

    foundry_corner c[24];
    u32 t[36];
    static const u32 big_colours[6] = { 0xffff0000, 0xff00ff00, 0xff808080, 0xff808080,
                                        0xff808080, 0xff808080 };
    static const u32 yellow[6] = { 0xffffff00, 0xffffff00, 0xffffff00, 0xffffff00, 0xffffff00,
                                   0xffffff00 };
    static const u32 white[6] = { 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff,
                                  0xffffffff };
    foundry_mesh red_cube, yellow_cube, white_cube, wall;
    cube(c, t, big_colours);
    r = foundry_new_mesh(c, 24, t, 12, &red_cube);
    cube(c, t, yellow);
    if (!r) r = foundry_new_mesh(c, 24, t, 12, &yellow_cube);
    cube(c, t, white);
    if (!r) r = foundry_new_mesh(c, 24, t, 12, &white_cube);
    /* The wall: one square facing the camera, two triangles, no list. */
    foundry_corner q[6];
    static const float wq[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };
    for (int i = 0; i < 6; i++)
        q[i] = (foundry_corner){ wq[i][0] * 5, wq[i][1] * 5, 0, 0, 0, 1, 0, 0, 0xff0000ff };
    if (!r) r = foundry_new_mesh(q, 6, NULL, 0, &wall);
    if (r) {
        printf("mesh: %s\n", gs_error_text(r));
        return 1;
    }

    /* A 16 x 16 checkerboard texture, drawn with Ink, kept. */
    foundry_kept k;
    u32 row, *kd = foundry_keep(16, 16, &k, &row);
    if (!kd) {
        printf("keep: no room\n");
        return 1;
    }
    for (u32 y = 0; y < 16; y++)
        for (u32 x = 0; x < 16; x++)
            kd[y * row + x] = ((x / 8) ^ (y / 8)) ? 0xff000000 : 0xffffffff;
    foundry_kept_done(&k);

    /* The scene: camera 6 m south of the middle, looking north. The sun
     * is behind the camera, so faces towards it are lit fully; no light
     * from everywhere, no haze, so a face's colour comes out as it is. */
    u64 t0 = gs_uptime();
    foundry_frame(target);
    struct gs_rect all = { 0, 0, W, H };
    foundry_fill(&all, 0xff101018);
    foundry_3d(depth, &all);
    foundry_camera(0, 0, 6, 0, 0, 3.14159265f / 3, 0.5f, 100, 1.0f);
    float towards_sun[3] = { 0, 0, 1 };
    foundry_light(towards_sun, 0xffffff, 0x000000, 0x000000, 0);
    foundry_place p;
    foundry_place_at(&p, 0, 0, 0, 0, 0, 1);
    foundry_draw_mesh(&red_cube, &p, NULL);
    foundry_place_at(&p, 2.2f, 2.2f, 0, 0, 0, 0.3f);
    foundry_draw_mesh(&yellow_cube, &p, NULL);
    foundry_place_at(&p, -2.2f, -2.2f, 0, 0, 0, 0.6f);
    foundry_draw_mesh(&white_cube, &p, &k);           /* the checkerboard on it */
    foundry_place_at(&p, 0, 0, -3, 0, 0, 1);
    foundry_draw_mesh(&wall, &p, NULL);               /* behind, drawn last */
    foundry_2d();
    struct gs_rect mark = { 0, 0, 8, 8 };
    foundry_fill(&mark, 0xffff0000);
    r = foundry_frame_done();
    u64 t1 = gs_uptime();
    if (r) {
        printf("frame: %s\n", gs_error_text(r));
        return 1;
    }
    for (int i = 0; i < W * H; i++)
        dots[i] = 0;
    if ((r = foundry_download(target, NULL))) {
        printf("download: %s\n", gs_error_text(r));
        return 1;
    }
    printf("drawn and read back in %u ms:\n", (u32)(t1 - t0));
    /* The front face (z = 1) is 5 m away; 60 degrees up and down: half
     * the height is 5 * tan 30 = 2.89 m, so 1 m is 44 dots. */
    check(dots, 128, 128, 0xff0000, "cube front, red (middle)");
    check(dots, 128 + 40, 128 - 40, 0xff0000, "cube front, near its corner");
    check(dots, 128, 20, 0x0000ff, "wall behind (above)");
    check(dots, 2, 128, 0x101018, "sky (left edge)");
    check(dots, 2, 2, 0xff0000, "2D mark after 3D");
    /* The yellow cube's front: (2.2, 2.2, 0.3), 5.7 m away: 39 dots a metre,
     * so about 86 right and 86 up of the middle. */
    check(dots, 128 + 86, 128 - 86, 0xffff00, "yellow cube, up right");
    /* The checkerboard cube's front: (-2.2, -2.2, 0.6), 5.4 m: 41 a metre,
     * 0.6 m half wide = 24 dots. Its top-left quarter is white. */
    check(dots, 128 - 90 - 12, 128 + 90 - 12, 0xffffff, "texture, top left white");
    check(dots, 128 - 90 + 12, 128 + 90 - 12, 0x000000, "texture, top right black");

    /* Speed: 200 spinning cubes, 20 frames. */
    u64 t2 = gs_uptime();
    for (int f = 0; f < 20; f++) {
        foundry_frame(target);
        foundry_fill(&all, 0xff101018);
        foundry_3d(depth, &all);
        foundry_camera(0, 0, 12, 0, 0, 1.0f, 0.5f, 100, 1.0f);
        float sun2[3] = { 0.4f, 0.8f, 0.6f };
        foundry_light(sun2, 0xffe0c0, 0x303040, 0x806040, 20);
        for (int i = 0; i < 200; i++) {
            foundry_place_at(&p, (float)(i % 20) - 9.5f, (float)(i / 20) - 4.5f, -(float)(i % 7),
                             f * 0.1f + i, f * 0.07f + i * 0.3f, 0.35f);
            foundry_draw_mesh(&red_cube, &p, NULL);
        }
        foundry_2d();
        foundry_frame_done();
    }
    u64 t3 = gs_uptime();
    printf("200 cubes: %u ms a frame\n", (u32)((t3 - t2) / 20));

    /* Leaks: depth pictures made and dropped. */
    for (int i = 0; i < 20; i++) {
        int d = foundry_new_depth(W, H);
        if (d <= 0) {
            printf("depth %d: %s\n", i, gs_error_text(d));
            failures++;
            break;
        }
        foundry_drop_depth(d);
    }
    foundry_drop_depth(depth);
    foundry_drop(target);
    printf(failures ? "cubetest: %d WRONG\n" : "cubetest: all right\n", failures);
    return failures ? 1 : 0;
}
