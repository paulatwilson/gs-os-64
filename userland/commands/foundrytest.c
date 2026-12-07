/* foundrytest: TEST ONLY, not kept. Step 2 of docs/gpu-spec.md.
 *   foundrytest     draw with Foundry, read the picture back, check dots
 *
 * Draws into a 256 x 256 picture: a grey fill, a 16 x 16 sprite made with
 * Ink stretched 8 times (left half solid red, right half see-through
 * blue), a solid green picture at half opacity, a see-through white fill,
 * and a red mark in the top-left corner (to check which way up it is).
 * Then rounded corners (step 3) and premultiplied pictures.
 *
 * Its package.info (read by the Makefile):
 *   description = Test: draw with Foundry
 */

#include "gs.h"
#include "ink.h"
#include "foundry.h"

#define W 256
#define H 256
#define S 16                         /* the sprite */

static int failures;

static int channel(u32 c, int shift) { return (int)((c >> shift) & 0xff); }

static void check(const u32 *dots, u32 x, u32 y, u32 want, const char *what)
{
    u32 got = dots[y * W + x] & 0xffffff;
    bool ok = true;
    for (int s = 0; s < 24; s += 8) {
        int d = channel(got, s) - channel(want, s);
        if (d < -2 || d > 2)
            ok = false;
    }
    if (!ok)
        failures++;
    printf("  %-22s at %3u,%3u: %06x (want %06x) %s\n", what, x, y, got, want, ok ? "ok" : "WRONG");
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;

    int r = foundry_start();
    if (r) {
        printf("No GPU for Foundry: %s\n", gs_error_text(r));
        return 1;
    }

    /* One share: the target, the sprite, one green dot, then one
     * half see-through green dot, premultiplied. */
    u32 sprite_at = W * H * 4, green_at = sprite_at + S * S * 4, pre_at = green_at + 4;
    struct gs_share_info s;
    r = gs_share_make(pre_at + 4, &s);
    if (r < 0) {
        printf("share: %s\n", gs_error_text(r));
        return 1;
    }
    u32 *dots = (u32 *)s.address;
    u32 *sprite = (u32 *)(s.address + sprite_at);
    *(u32 *)(s.address + green_at) = 0xff00ff00;
    *(u32 *)(s.address + pre_at) = 0x80008000;

    /* The sprite, drawn with Ink. Ink mixes a see-through colour into
     * what's there, so the see-through half is drawn solid and then made
     * half see-through dot by dot. */
    ink_canvas c;
    ink_canvas_init(&c, sprite, S, S, S, 1);
    ink_fill(&c, INK_RGB(0, 0, 255));
    ink_rect(&c, 0, 0, S / 2, S, INK_RGB(255, 0, 0));
    for (int y = 0; y < S; y++)
        for (int x = S / 2; x < S; x++)
            sprite[y * S + x] = (sprite[y * S + x] & 0xffffff) | 0x80000000;

    int target = foundry_new_picture(s.number, 0, W, H, W * 4, GS_GPU_BGRX,
                                     GS_GPU_DRAW_FROM | GS_GPU_DRAW_INTO);
    int spr = foundry_new_picture(s.number, sprite_at, S, S, S * 4, GS_GPU_BGRA, GS_GPU_DRAW_FROM);
    int green = foundry_new_picture(s.number, green_at, 1, 1, 4, GS_GPU_BGRX, GS_GPU_DRAW_FROM);
    int pre = foundry_new_picture(s.number, pre_at, 1, 1, 4, GS_GPU_BGRA, GS_GPU_DRAW_FROM);
    printf("pictures: target %d, sprite %d, green %d, premultiplied %d\n", target, spr, green, pre);
    if (target < 0 || spr < 0 || green < 0 || pre < 0)
        return 1;
    if ((r = foundry_upload(spr, NULL)) || (r = foundry_upload(green, NULL)) ||
        (r = foundry_upload(pre, NULL))) {
        printf("upload: %s\n", gs_error_text(r));
        return 1;
    }

    u64 t0 = gs_uptime();
    foundry_frame(target);
    struct gs_rect all = { 0, 0, W, H };
    foundry_fill(&all, 0xff808080);                         /* grey */
    struct gs_rect big = { 32, 32, S * 8, S * 8 };
    foundry_picture(spr, NULL, &big, 1.0f);                 /* sprite, 8 times as big */
    struct gs_rect g = { 176, 176, 64, 64 };
    foundry_picture(green, NULL, &g, 0.5f);                 /* green, half see-through */
    struct gs_rect wf = { 0, 200, 40, 40 };
    foundry_fill(&wf, 0x80ffffff);                          /* white, half see-through */
    struct gs_rect mark = { 0, 0, 8, 8 };
    foundry_fill(&mark, 0xffff0000);                        /* red, top-left */
    r = foundry_frame_done();
    u64 t1 = gs_uptime();
    if (r) {
        printf("frame: %s\n", gs_error_text(r));
        return 1;
    }

    for (int i = 0; i < W * H; i++)
        dots[i] = 0;                     /* so the dots below can only have come from the GPU */
    if ((r = foundry_download(target, NULL))) {
        printf("download: %s\n", gs_error_text(r));
        return 1;
    }
    printf("drawn and read back in %u ms:\n", (u32)(t1 - t0));
    check(dots, 2, 2, 0xff0000, "red mark (top-left)");
    check(dots, 2, 250, 0x808080, "grey (bottom-left)");
    check(dots, 200, 100, 0x808080, "grey (right)");
    check(dots, 40, 40, 0xff0000, "sprite red");
    check(dots, 95, 150, 0xff0000, "sprite red, last column");
    check(dots, 96, 150, 0x4040bf, "sprite blue, see-through");
    check(dots, 150, 40, 0x4040bf, "sprite blue, far side");
    check(dots, 31, 40, 0x808080, "grey left of sprite");
    check(dots, 160, 40, 0x808080, "grey right of sprite");
    check(dots, 200, 200, 0x40bf40, "green at half");
    check(dots, 20, 220, 0xbfbfbf, "white at half");

    /* Again, with smooth stretching: the edge inside the sprite blends. */
    foundry_smooth(true);
    foundry_frame(target);
    foundry_picture(spr, NULL, &big, 1.0f);
    foundry_frame_done();
    foundry_download(target, NULL);
    u32 edge = dots[150 * W + 95] & 0xffffff;
    /* Blended: some red and some blue, not one or the other. */
    bool blended = channel(edge, 16) > 0x20 && channel(edge, 16) < 0xf0 && channel(edge, 0) > 0x20;
    printf("  smooth: the sprite's middle edge is %06x (%s)\n", edge,
           blended ? "blended, ok" : "not blended, WRONG");
    if (!blended)
        failures++;

    /* Rounded corners: green into 64,64 128 x 128, top corners 32, bottom
     * square. Then premultiplied: the half green dot, solid and at half,
     * and a half white fill. */
    foundry_smooth(false);
    foundry_frame(target);
    foundry_fill(&all, 0xff808080);
    struct gs_rect rr = { 64, 64, 128, 128 };
    foundry_picture_rounded(green, NULL, &rr, 1.0f, 32, 0);
    foundry_premultiplied(true);
    struct gs_rect p1 = { 0, 0, 32, 32 }, p2 = { 0, 32, 32, 32 }, p3 = { 224, 0, 32, 32 };
    foundry_picture(pre, NULL, &p1, 1.0f);
    foundry_picture(pre, NULL, &p2, 0.5f);
    foundry_fill(&p3, 0x80ffffff);
    foundry_premultiplied(false);
    foundry_frame_done();
    foundry_download(target, NULL);
    check(dots, 64, 64, 0x808080, "rounded: top corner");
    check(dots, 191, 64, 0x808080, "rounded: other top");
    check(dots, 128, 64, 0x00ff00, "rounded: top edge");
    check(dots, 128, 128, 0x00ff00, "rounded: middle");
    check(dots, 64, 191, 0x00ff00, "rounded: square corner");
    check(dots, 191, 191, 0x00ff00, "rounded: other square");
    check(dots, 63, 128, 0x808080, "rounded: just outside");
    u32 arc = dots[73 * W + 73] & 0xffffff;
    bool soft = channel(arc, 16) > 0x08 && channel(arc, 16) < 0x78 && channel(arc, 8) > 0x88;
    printf("  rounded: the edge at 73,73 is %06x (%s)\n", arc, soft ? "smooth, ok" : "WRONG");
    if (!soft)
        failures++;
    check(dots, 16, 16, 0x40c040, "premultiplied");
    check(dots, 16, 48, 0x60a060, "premultiplied at half");
    check(dots, 240, 16, 0xc0c0c0, "premultiplied fill");

    /* Speed: a frame of 200 sprites. */
    foundry_smooth(false);
    u64 t2 = gs_uptime();
    foundry_frame(target);
    foundry_fill(&all, 0xff000000);
    for (int i = 0; i < 200; i++) {
        struct gs_rect at = { (u32)(i * 37) % (W - 32), (u32)(i * 53) % (H - 32), 32, 32 };
        foundry_picture(spr, NULL, &at, 1.0f);
    }
    foundry_frame_done();
    printf("200 sprites: %u ms\n", (u32)(gs_uptime() - t2));

    foundry_drop(pre);
    foundry_drop(green);
    foundry_drop(spr);
    foundry_drop(target);
    printf(failures ? "FAILED: %d wrong\n" : "All dots right.\n", failures);
    return failures ? 1 : 0;
}
