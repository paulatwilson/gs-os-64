/* inktime: how long GS/OS's own Ink takes to read and to draw SVG files,
 * on Linux or a Mac. For weighing Little Foxcroft's art.
 *
 *     inktime DOTS file.svg ...
 *
 * Each picture is drawn DOTS dots a unit of its own size (a room, 384 by
 * 192, at 4 is 1536 by 768: a big window on a Mac). Prints the file's
 * size, the time to read it and the best of three times to draw it.
 * Built as svgpng is: see tools/foxcroft/try-art.sh. */
#include "gs.h"
#include "ink.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../../userland/ink/ink_files.h"
const char ink_out_of_memory[] = "couldn't be read: out of memory";
int gs_volume(struct gs_volume_info *info)
{
    memset(info, 0, sizeof *info);
    memcpy(info->name, "Main Drive", 11);
    return GS_OK;
}
const char *ink_read_file(const char *path, u64 max, u8 **data, u64 *length)
{
    (void)path, (void)max, (void)data, (void)length;
    return "isn't there";                   /* no fonts: the art has no text */
}
void strlcpy(char *dst, const char *src, usize size)
{
    if (!size)
        return;
    usize n = strlen(src);
    if (n >= size)
        n = size - 1;
    memcpy(dst, src, n);
    dst[n] = 0;
}
static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1e6;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        printf("inktime DOTS file.svg ...\n");
        return 2;
    }
    float dots = strtof(argv[1], NULL);
    double all_read = 0, all_draw = 0;
    long all_bytes = 0;
    int bad = 0;
    printf("%8s %8s %8s  %s\n", "KB", "read ms", "draw ms", "file");
    for (int i = 2; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb");
        if (!f) {
            printf("%s: isn't there\n", argv[i]);
            bad++;
            continue;
        }
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        char *data = malloc((size_t)n + 1);
        if (fread(data, 1, (size_t)n, f) != (size_t)n)
            n = 0;
        fclose(f);
        const char *why = NULL;
        double t0 = now();
        ink_picture *pic = ink_picture_from_memory(data, (u64)n, &why);
        double read = now() - t0;
        if (!pic) {
            printf("%s: %s\n", argv[i], why ? why : "refused");
            bad++;
            free(data);
            continue;
        }
        float pw, ph;
        ink_picture_size(pic, &pw, &ph);
        int w = (int)(pw * dots + .5f), h = (int)(ph * dots + .5f);
        u32 *px = calloc((size_t)w * (size_t)h, 4);
        double best = 1e9;
        for (int k = 0; k < 3; k++) {
            memset(px, 0, (size_t)w * (size_t)h * 4);
            ink_canvas c;
            ink_canvas_init(&c, px, w, h, w, 1);
            t0 = now();
            ink_draw_picture(&c, pic, 0, 0, (float)w, (float)h, 1);
            double t = now() - t0;
            if (t < best)
                best = t;
        }
        printf("%8.1f %8.2f %8.2f  %s (%d by %d)\n", (double)n / 1024.0, read, best, argv[i], w, h);
        all_read += read, all_draw += best, all_bytes += n;
        free(px);
        free(data);
    }
    printf("%8.1f %8.2f %8.2f  all %d\n", (double)all_bytes / 1024.0, all_read, all_draw, argc - 2 - bad);
    return bad ? 1 : 0;
}
