/* gputest: TEST ONLY, not kept. Step 1 of docs/gpu-spec.md.
 *   gputest     draw four rectangles with the GPU, read them back, check
 *
 * An ordinary program (not a system one), so it also shows apps may use
 * the GPU. It writes virgl's commands itself; Foundry will do this later.
 *
 * Its package.info (read by the Makefile):
 *   description = Test: draw with the GPU
 */

#include "gs.h"

#define W 256
#define H 256

/* virgl's language (virglrenderer's virgl_protocol.h and virgl_hw.h) */
#define CCMD_BLIT           16
#define CMD0(cmd, obj, len) ((cmd) | ((obj) << 8) | ((len) << 16))
#define VIRGL_BGRX          2
#define PIPE_MASK_RGBA      0xf

static u32 list[256];
static int n;

/* Copy dot (sx, 0) of the palette, stretched, into a rectangle. */
static void blit(int palette, int target, u32 sx, u32 x, u32 y, u32 w, u32 h)
{
    list[n++] = CMD0(CCMD_BLIT, 0, 21);
    list[n++] = PIPE_MASK_RGBA;             /* all of the colour; nearest dot, no scissor */
    list[n++] = 0;
    list[n++] = 0;
    list[n++] = (u32)target;                /* to */
    list[n++] = 0;                          /* level */
    list[n++] = VIRGL_BGRX;
    list[n++] = x; list[n++] = y; list[n++] = 0;
    list[n++] = w; list[n++] = h; list[n++] = 1;
    list[n++] = (u32)palette;               /* from */
    list[n++] = 0;
    list[n++] = VIRGL_BGRX;
    list[n++] = sx; list[n++] = 0; list[n++] = 0;
    list[n++] = 1; list[n++] = 1; list[n++] = 1;
}

static int failures;

static void check(const u32 *dots, u32 x, u32 y, u32 want, const char *what)
{
    u32 got = dots[y * W + x] & 0xffffff;
    bool ok = got == want;
    if (!ok)
        failures++;
    printf("  %-6s at %3u,%3u: %06x %s\n", what, x, y, got, ok ? "ok" : "WRONG");
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;

    struct gs_gpu_info info;
    int r = gs_gpu_info(&info);
    if (r) {
        printf("No GPU: %s\n", gs_error_text(r));
        return 1;
    }
    printf("GPU: kind %u (%s), pictures up to %u dots\n", info.kind,
           info.kind == GS_GPU_VIRGL ? "virgl" : "other", info.max_size);
    if (info.kind != GS_GPU_VIRGL) {
        printf("This test only speaks virgl.\n");
        return 1;
    }

    /* One share: the target picture, then a 4-dot palette after it. */
    struct gs_share_info s;
    r = gs_share_make(W * H * 4 + 4096, &s);
    if (r < 0) {
        printf("share: %s\n", gs_error_text(r));
        return 1;
    }
    u32 *dots = (u32 *)s.address;
    u32 *palette = (u32 *)(s.address + W * H * 4);
    for (int i = 0; i < W * H; i++)
        dots[i] = 0x808080;                 /* grey, drawn by the CPU */
    palette[0] = 0xff0000;                  /* red */
    palette[1] = 0x00ff00;                  /* green */
    palette[2] = 0x0000ff;                  /* blue */
    palette[3] = 0xffffff;                  /* white */

    r = gs_gpu_open();
    if (r) {
        printf("open: %s\n", gs_error_text(r));
        return 1;
    }
    struct gs_gpu_picture tp = { s.number, 0, W, H, W * 4, GS_GPU_BGRX,
                                 GS_GPU_DRAW_FROM | GS_GPU_DRAW_INTO };
    struct gs_gpu_picture pp = { s.number, W * H * 4, 4, 1, 16, GS_GPU_BGRX, GS_GPU_DRAW_FROM };
    int target = gs_gpu_picture(&tp);
    int pal = gs_gpu_picture(&pp);
    printf("pictures: target %d, palette %d\n", target, pal);
    if (target < 0 || pal < 0)
        return 1;

    struct gs_rect all = { 0, 0, W, H };
    struct gs_rect four = { 0, 0, 4, 1 };
    if ((r = gs_gpu_upload(target, &all)) || (r = gs_gpu_upload(pal, &four))) {
        printf("upload: %s\n", gs_error_text(r));
        return 1;
    }

    n = 0;
    blit(pal, target, 0, 16, 16, 64, 64);           /* red */
    blit(pal, target, 1, 128, 16, 96, 48);          /* green */
    blit(pal, target, 2, 16, 128, 48, 96);          /* blue */
    blit(pal, target, 3, 100, 100, 100, 100);       /* white, over the others' gap */
    u64 t0 = gs_uptime();
    r = gs_gpu_submit(list, (u32)n * 4, GS_GPU_FINISH);
    if (r) {
        printf("submit: %s\n", gs_error_text(r));
        return 1;
    }

    /* Wipe our memory, so the dots below can only have come back from the GPU. */
    for (int i = 0; i < W * H; i++)
        dots[i] = 0;
    r = gs_gpu_download(target, &all);
    u64 t1 = gs_uptime();
    if (r) {
        printf("download: %s\n", gs_error_text(r));
        return 1;
    }
    printf("drawn and read back in %u ms:\n", (u32)(t1 - t0));
    check(dots, 20, 20, 0xff0000, "red");
    check(dots, 200, 30, 0x00ff00, "green");
    check(dots, 30, 200, 0x0000ff, "blue");
    check(dots, 150, 150, 0xffffff, "white");
    check(dots, 5, 5, 0x808080, "grey");
    check(dots, 250, 250, 0x808080, "grey");

    /* Safety: our lists can't reach another picture (1 is the screen's).
     * The kernel passes the list on; the card refuses it, because picture
     * 1 isn't in our context. The screen's top-left must not turn red. */
    n = 0;
    blit(pal, 1, 0, 0, 0, 64, 64);
    r = gs_gpu_submit(list, (u32)n * 4, GS_GPU_FINISH);
    printf("blit onto the screen's picture: %s\n",
           r ? gs_error_text(r) : "sent; the GPU must refuse it (top-left of the screen stays unchanged)");

    /* After a refused list, virgl stops this program's context: its later
     * drawing does nothing. That's the program's own fault, and hurts no
     * one else (Paul, 7 Dec 2026), so it's reported, not counted. */
    n = 0;
    blit(pal, target, 2, 200, 200, 40, 40);         /* blue */
    for (int i = 0; i < W * H; i++)
        dots[i] = 0;
    if ((r = gs_gpu_submit(list, (u32)n * 4, GS_GPU_FINISH)) || (r = gs_gpu_download(target, &all)))
        printf("drawing after the refusal: %s\n", gs_error_text(r));
    else
        printf("drawing after the refusal: %s\n", (dots[220 * W + 220] & 0xffffff) == 0x0000ff
               ? "still works" : "does nothing (expected: a bad list stops the program's own drawing)");

    /* Pictures we don't hold. */
    printf("drop picture 1: %s\n", gs_error_text(gs_gpu_drop(1)));
    struct gs_gpu_picture bad = tp;
    bad.share = 999999;
    printf("picture from a share we don't hold: %s\n", gs_error_text(gs_gpu_picture(&bad)));
    /* The share has W * H * 4 + 4096 bytes (the palette's page), so the
     * picture must be more than a page too big to go past its end. */
    bad = tp;
    bad.height = H * 2;
    r = gs_gpu_picture(&bad);
    if (r > 0) {
        printf("picture bigger than its share: made (wrong)\n");
        gs_gpu_drop(r);
        failures++;
    } else {
        printf("picture bigger than its share: %s\n", gs_error_text(r));
    }

    gs_gpu_drop(pal);
    gs_gpu_drop(target);
    gs_gpu_info(&info);
    printf("GPU busy since start-up: %lu us\n", info.busy_us);
    printf(failures ? "FAILED: %d wrong\n" : "All dots right.\n", failures);
    return failures ? 1 : 0;
}
