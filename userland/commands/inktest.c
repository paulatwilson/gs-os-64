/* inktest: TEST ONLY, not kept. GPU step 7 (docs/gpu-spec.md): Ink's
 * GPU engine.
 *   inktest [svg]    draw a scene with Ink in memory and with the GPU,
 *                    and compare every dot
 *
 * The scene has every kind of Ink drawing: rectangles at fractions of a
 * dot, see-through ones, rounded rectangles, circles, lines, cut-outs,
 * fills within a shape, gradients, words in two sizes, an SVG picture
 * (if given) and a shape wider than a sheet (drawn in pieces), with
 * Foundry fills in between. It's drawn at scale 1 and 2, twice each on
 * the GPU (the second time from kept shapes), then timed.
 *
 * Its package.info (read by the Makefile):
 *   description = Test: Ink's GPU engine
 */

#include "gs.h"
#include "ink.h"
#include "foundry.h"

#define W 1280
#define H 480

static ink_font *font;
static ink_picture *svg;
static int failures;

/* The scene, in points. `gpu`: Foundry fills too (Ink rectangles on the
 * CPU, which come out the same). */
static void scene(ink_canvas *c, bool gpu, int frame)
{
    ink_fill(c, INK_RGB(24, 26, 32));
    ink_rect(c, 10.3f, 10.6f, 100.5f, 40.2f, INK_RGB(220, 40, 40));
    ink_rect(c, 50.5f, 20.25f, 80, 60, 0x80ffffffu);
    ink_round_rect(c, 130, 10, 150, 80, 12, INK_RGB(30, 120, 220));
    ink_round_rect(c, 140.5f, 30.5f, 100, 40, 8, 0x60ffd000u);
    ink_circle(c, 330.4f, 50.7f, 35.2f, INK_RGB(60, 200, 90));
    ink_circle(c, 380.2f, 20.6f, 3, INK_RGB(255, 255, 255));
    ink_circle(c, 390, 60, 20, 0x80ff00ffu);

    /* A Foundry fill between Ink's drawing. */
    struct gs_rect r = { 420 * (u32)c->scale, 10 * (u32)c->scale, 40 * (u32)c->scale,
                         30 * (u32)c->scale };
    if (gpu)
        foundry_fill(&r, 0xffe0e0e0);
    else
        ink_rect(c, 420, 10, 40, 30, 0xffe0e0e0);

    /* Lines. */
    ink_path *p = ink_new_path(), *out = ink_new_path(), *q = ink_new_path();
    ink_move_to(p, 480, 20);
    ink_line_to(p, 520, 80);
    ink_quad_to(p, 560, 0, 600, 70);
    ink_stroke(out, p, 3, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
    ink_fill_path(c, out, INK_RGB(250, 200, 60));

    /* A cut-out: a rectangle with a circle taken out. */
    ink_clear_path(p);
    ink_add_rect(p, 10, 100, 120, 80);
    ink_clear_path(q);
    ink_add_circle(q, 70, 140, 30);
    ink_fill_cut(c, p, q, INK_RGB(200, 120, 255));

    /* Within: a bar inside a rounded track. */
    ink_clear_path(p);
    ink_add_round_rect(p, 150, 120, 200, 24, 12);
    ink_fill_path(c, p, INK_RGB(60, 60, 70));
    ink_clear_path(q);
    ink_add_rect(q, 150, 110, 130.3f + frame, 50);
    ink_fill_within(c, q, p, INK_RGB(90, 220, 255));

    /* Gradients. */
    ink_gradient g = { 0 };
    g.spread = INK_SPREAD_PAD;
    g.a = 200; g.d = 1; g.e = 380; g.f = 100;
    g.stops = 3;
    g.offset[0] = 0; g.colour[0] = INK_RGB(255, 0, 0);
    g.offset[1] = 0.5f; g.colour[1] = 0x80ffff00u;
    g.offset[2] = 1; g.colour[2] = INK_RGB(0, 80, 255);
    ink_clear_path(p);
    ink_add_round_rect(p, 380, 100, 200, 60, 16);
    ink_fill_gradient(c, p, NULL, 0, &g, 1);
    g.radial = true;
    g.a = 40; g.b = 0; g.c = 0; g.d = 40; g.e = 640; g.f = 140; g.fx = 0.3f; g.fy = -0.2f;
    ink_clear_path(p);
    ink_add_circle(p, 640, 140, 40);
    ink_fill_gradient(c, p, NULL, 0, &g, 0.8f);

    /* Words. */
    if (font) {
        ink_text(c, font, 14, 10.25f, 220.5f, "The quick brown fox jumps over the lazy dog 0123456789", INK_RGB(240, 240, 240));
        ink_text(c, font, 30, 12, 260, "Rex Rocket: SCORE 002200", INK_RGB(255, 200, 40));
        char score[32];
        snprintf(score, sizeof(score), "frame %d", frame);
        ink_text(c, font, 18, 500.5f, 250, score, 0xc0ffffffu);
    }
    if (svg)
        ink_draw_picture(c, svg, 700, 20, 120, 120, 1);

    /* Wider than a sheet (at scale 2: 1200 dots). */
    ink_clear_path(p);
    ink_add_round_rect(p, 10, 280 / (c->scale > 1 ? 2.0f : 1.0f), 600, 30, 15);
    ink_fill_path(c, p, 0xa0306090u);

    /* A lot of small shapes. */
    for (int i = 0; i < 60; i++)
        ink_circle(c, 20.0f + i * 10.3f, 330, 4, INK_RGB(100 + i * 2, 80, 200 - i * 2));

    ink_dispose_path(p);
    ink_dispose_path(out);
    ink_dispose_path(q);
}

static void compare(const u32 *cpu, const u32 *gpu, const char *what)
{
    int worst = 0, wx = 0, wy = 0, over = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            u32 a = cpu[y * W + x], b = gpu[y * W + x];
            int most = 0;
            for (int s = 0; s < 24; s += 8) {
                int d = (int)((a >> s) & 0xff) - (int)((b >> s) & 0xff);
                if (d < 0) d = -d;
                if (d > most) most = d;
            }
            if (most > 2)
                over++;
            if (most > worst) {
                worst = most;
                wx = x;
                wy = y;
            }
        }
    printf("  %-26s %d dots more than 2 apart; most apart %d at %d,%d (CPU %06x, GPU %06x)\n",
           what, over, worst, wx, wy, cpu[wy * W + wx] & 0xffffff, gpu[wy * W + wx] & 0xffffff);
    if (over > 40)
        failures++;
}

int main(int argc, char **argv)
{
    int r = foundry_start();
    if (r) {
        printf("No GPU for Foundry: %s\n", gs_error_text(r));
        return 1;
    }
    struct gs_volume_info vol;
    char path[300], why[120];
    if (gs_volume(&vol) == GS_OK) {
        snprintf(path, sizeof(path), "/%s/System/Fonts/Ada.64", vol.name);
        font = ink_open_font(path, why, sizeof(why));
        if (!font)
            printf("No font: %s\n", why);
    }
    if (argc > 1 && !(svg = ink_open_picture(argv[1], why, sizeof(why))))
        printf("No picture: %s\n", why);

    struct gs_share_info s;
    if ((r = gs_share_make((usize)W * H * 4, &s)) < 0) {
        printf("share: %s\n", gs_error_text(r));
        return 1;
    }
    u32 *dots = (u32 *)s.address;
    u32 *cpu = malloc((usize)W * H * 4);
    int target = foundry_new_picture(s.number, 0, W, H, W * 4, GS_GPU_BGRX,
                                     GS_GPU_DRAW_FROM | GS_GPU_DRAW_INTO);
    if (!cpu || target <= 0) {
        printf("no room\n");
        return 1;
    }

    for (int scale = 1; scale <= 2; scale++) {
        ink_canvas c;
        memset(cpu, 0, (usize)W * H * 4);
        ink_canvas_init(&c, cpu, W, H, W, scale);
        u64 t0 = gs_uptime();
        scene(&c, false, 1);
        u64 t_cpu = gs_uptime() - t0;

        for (int frame = 1; frame <= 2; frame++) {
            u64 t1 = gs_uptime();
            foundry_frame(target);
            ink_canvas g;
            foundry_ink_canvas(&g, (u32)scale);
            scene(&g, true, 1);
            foundry_frame_done();
            u64 t_gpu = gs_uptime() - t1;
            memset(dots, 0, (usize)W * H * 4);
            foundry_download(target, NULL);
            char what[64];
            snprintf(what, sizeof(what), "scale %d, frame %d:", scale, frame);
            compare(cpu, dots, what);
            printf("    CPU %u ms, GPU %u ms (frame %s)\n", (u32)t_cpu, (u32)t_gpu,
                   frame == 1 ? "1: shapes made" : "2: shapes kept");
        }
    }

    /* Room running out: big shapes at a new place within a dot each
     * time, until the engine has let everything go a few times, mid-frame
     * too; then the scene must still be right. */
    {
        u64 t0 = gs_uptime();
        for (int frame = 0; frame < 40; frame++) {
            foundry_frame(target);
            ink_canvas g;
            foundry_ink_canvas(&g, 1);
            for (int i = 0; i < 6; i++)
                ink_circle(&g, 300.0f + i * 100 + frame * 0.37f, 240.0f + frame * 0.11f, 200, 0x40ff8000u + (u32)i);
            foundry_frame_done();
        }
        ink_canvas c, g;
        ink_canvas_init(&c, cpu, W, H, W, 1);
        scene(&c, false, 1);
        foundry_frame(target);
        foundry_ink_canvas(&g, 1);
        for (int i = 0; i < 6; i++)                 /* more than fits, in the same frame as the scene */
            ink_circle(&g, 300.0f + i * 100 + 0.5f, 240.0f, 230, 0x40ff8000u + (u32)i);
        scene(&g, true, 1);
        foundry_frame_done();
        memset(dots, 0, (usize)W * H * 4);
        foundry_download(target, NULL);
        compare(cpu, dots, "after running out of room:");
        printf("    41 frames of big new shapes: %u ms\n", (u32)(gs_uptime() - t0));
    }

    /* Speed: ten frames with one thing changing (the bar and the words
     * "frame n"), as a game's panels do. */
    u64 t = gs_uptime(), listing = 0;
    for (int frame = 0; frame < 10; frame++) {
        u64 l0 = gs_uptime();
        foundry_frame(target);
        ink_canvas g;
        foundry_ink_canvas(&g, 1);
        scene(&g, true, frame);
        listing += gs_uptime() - l0;
        foundry_frame_done();
    }
    printf("10 GPU frames, a little changing each: %u ms (%u ms of it the CPU listing them)\n",
           (u32)(gs_uptime() - t), (u32)listing);
    t = gs_uptime();
    for (int frame = 0; frame < 10; frame++) {
        ink_canvas c;
        ink_canvas_init(&c, cpu, W, H, W, 1);
        scene(&c, false, frame);
    }
    printf("10 CPU frames, the same:              %u ms\n", (u32)(gs_uptime() - t));

    /* Where the time goes. */
    for (int k = 0; k < 3; k++) {
        t = gs_uptime();
        foundry_frame(target);
        foundry_frame_done();
        u64 empty = gs_uptime() - t;
        t = gs_uptime();
        foundry_frame(target);
        for (int i = 0; i < 100; i++) {
            struct gs_rect at = { (u32)(i * 7), 10, 5, 5 };
            foundry_fill(&at, 0xff00ff00);
        }
        foundry_frame_done();
        u64 fills = gs_uptime() - t;
        t = gs_uptime();
        foundry_frame(target);
        ink_canvas g;
        foundry_ink_canvas(&g, 1);
        scene(&g, true, 1);
        u64 listed = gs_uptime() - t;
        foundry_frame_done();
        u64 all = gs_uptime() - t;
        printf("empty frame %u ms, 100 fills %u ms, scene listed in %u ms, sent and drawn %u ms\n",
               (u32)empty, (u32)fills, (u32)listed, (u32)(all - listed));
    }

    foundry_drop(target);
    printf(failures ? "FAILED: %d\n" : "All the same.\n", failures);
    return failures ? 1 : 0;
}
