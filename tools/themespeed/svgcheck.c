/* svgcheck: TEST ONLY, never on the real disk (tools/themespeed/gpu.sh
 * puts it on a throwaway one). Ink's newer SVG parts, inside GS/OS:
 * text, blur filters, even-odd fills, dashes, stretching, and two of the
 * project's own pictures.
 *
 * Each picture is drawn at 2 dots a point, 400 points wide (a stretched
 * one at its own size), by the CPU and then by the GPU (Ink's engine);
 * the two are compared dot by dot. The CPU's picture is saved in the home
 * folder as svgcheck-NAME.ppm, so the Mac can compare it with its own.
 * Lines start "SC"; the last is "SC END".
 *
 * The pictures come from checks.h, made by make_checks.py. */

#include "gs.h"
#include <stdio.h>
#include "ink.h"
#include "foundry.h"
#include "checks.h"

#define TW 1000                    /* the GPU's picture, in dots */
#define TH 1400
#define SCALE 2

static int target;
static u32 *gpu_dots, *cpu;

static void draw(ink_canvas *c, const ink_picture *pic, int i, float w, float h)
{
    ink_fill(c, INK_HEX(0xffffff));
    if (checks[i].w > 0)
        ink_draw_picture_stretched(c, pic, 0, 0, w, h, checks[i].edge[0], checks[i].edge[1], checks[i].edge[2],
                                   checks[i].edge[3], 1);
    else
        ink_draw_picture(c, pic, 0, 0, w, h, 1);
}

static void save(const char *name, int w, int h)
{
    char home[256], path[400];
    if (gs_get_home(home, sizeof(home)) < 0)
        return;
    snprintf(path, sizeof(path), "%s/svgcheck-%s.ppm", home, name);
    FILE *f = fopen(path, "wb");
    if (!f) {
        printf("SC %s: couldn't save %s\n", name, path);
        return;
    }
    char head[64];
    int n = snprintf(head, sizeof(head), "P6\n%d %d\n255\n", w, h);
    fwrite(head, 1, (size_t)n, f);
    static u8 row[TW * 3];
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            u32 v = cpu[y * w + x];
            row[x * 3] = (u8)(v >> 16), row[x * 3 + 1] = (u8)(v >> 8), row[x * 3 + 2] = (u8)v;
        }
        fwrite(row, 1, (size_t)w * 3, f);
    }
    fclose(f);
    printf("SC %s: saved %s\n", name, path);
}

int main(void)
{
    int r = foundry_start();
    if (r)
        printf("SC No GPU for Foundry (%s): the CPU only\n", gs_error_text(r));
    struct gs_share_info s;
    bool gpu = !r && gs_share_make((usize)TW * TH * 4, &s) >= 0;
    if (gpu) {
        gpu_dots = (u32 *)s.address;
        target = foundry_new_picture(s.number, 0, TW, TH, TW * 4, GS_GPU_BGRX, GS_GPU_DRAW_FROM | GS_GPU_DRAW_INTO);
        gpu = target > 0;
    }
    cpu = malloc((usize)TW * TH * 4);
    if (!cpu) {
        printf("SC no memory\nSC END\n");
        return 1;
    }
    for (int i = 0; i < (int)(sizeof(checks) / sizeof(checks[0])); i++) {
        const char *name = checks[i].name, *why = NULL;
        /* Reading it, 20 times over. */
        u64 t0 = gs_uptime();
        ink_picture *pic = NULL;
        for (int k = 0; k < 20; k++) {
            ink_dispose_picture(pic);
            pic = ink_picture_from_memory(checks[i].svg, checks[i].length, &why);
            if (!pic)
                break;
        }
        u64 parse = gs_uptime() - t0;
        if (!pic) {
            printf("SC %s: refused: %s\n", name, why ? why : "?");
            continue;
        }
        /* Its size: 400 points wide, as tall as its shape says (svgpng's
         * sum, so the Mac's picture is the same size). */
        float pw, ph, w, h;
        ink_picture_size(pic, &pw, &ph);
        int dw, dh;
        if (checks[i].w > 0) {
            dw = (int)(checks[i].w * SCALE), dh = (int)(checks[i].h * SCALE);
        } else {
            dw = 400 * SCALE;
            dh = (int)(dw * ph / pw + 0.5f);
        }
        if (dh > TH || dw > TW) {
            printf("SC %s: too big for the test\n", name);
            ink_dispose_picture(pic);
            continue;
        }
        w = (float)dw / SCALE, h = (float)dh / SCALE;

        /* The CPU, 5 times over. */
        ink_canvas c;
        ink_canvas_init(&c, cpu, dw, dh, dw, SCALE);
        t0 = gs_uptime();
        for (int k = 0; k < 5; k++)
            draw(&c, pic, i, w, h);
        u64 cpu_ms = gs_uptime() - t0;
        if (c.out_of_memory)
            printf("SC %s: the CPU ran out of memory drawing it\n", name);
        printf("SC %s: %dx%d dots; read %u us; CPU draw %u.%u ms\n", name, dw, dh,
               (u32)(parse * 1000 / 20), (u32)(cpu_ms / 5), (u32)(cpu_ms * 10 / 5 % 10));
        save(name, dw, dh);

        /* The GPU: drawn, fetched, compared. */
        if (gpu) {
            u64 l0 = gs_uptime();
            foundry_frame(target);
            ink_canvas g;
            foundry_ink_canvas(&g, SCALE);
            draw(&g, pic, i, w, h);
            u64 listed = gs_uptime() - l0;
            foundry_frame_done();
            u64 all = gs_uptime() - l0;
            memset(gpu_dots, 0, (usize)TW * TH * 4);
            foundry_download(target, NULL);
            int worst = 0, over = 0;
            for (int y = 0; y < dh; y++)
                for (int x = 0; x < dw; x++) {
                    u32 a = cpu[y * dw + x], b = gpu_dots[y * TW + x];
                    int most = 0;
                    for (int sh = 0; sh < 24; sh += 8) {
                        int d = (int)((a >> sh) & 0xff) - (int)((b >> sh) & 0xff);
                        if (d < 0) d = -d;
                        if (d > most) most = d;
                    }
                    if (most > 2) over++;
                    if (most > worst) worst = most;
                }
            printf("SC %s: GPU listed %u ms, drawn %u ms; GPU and CPU: %d of %d dots more than 2 apart, most %d\n",
                   name, (u32)listed, (u32)all, over, dw * dh, worst);
        }
        ink_dispose_picture(pic);
    }
    if (gpu)
        foundry_drop(target);
    printf("SC END\n");
    return 0;
}
