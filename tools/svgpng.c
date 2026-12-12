/* svgpng: draw SVG files with GS/OS's own Ink, on Linux or a Mac, and
 * save them as PNG. For testing Ink's SVG reader and for previewing art.
 *
 *     svgpng [-w WIDTH] [-h HEIGHT] [-b RRGGBB] [-e L,T,R,B] [-s SCALE] file.svg out.png
 *
 * The picture is fitted into WIDTH by HEIGHT (default: its own size, at
 * 1 dot a unit) as GS/OS fits it, over a background colour (default
 * white). A file GS/OS refuses prints the reason and exits 1. With -e,
 * it's stretched to fill WIDTH by HEIGHT instead, its edges L, T, R and
 * B units in keeping their size (ink_draw_picture_stretched). With -s,
 * the canvas has SCALE dots a point (2, as on a Mac's screen); WIDTH and
 * HEIGHT are still dots. With -v --NAME=RRGGBB (as many as needed), the
 * picture's var(--NAME) is that colour (the system's --accent and the
 * like); with -l, its light set is used. With -p NAME (and -t STATE), just
 * that theme piece is drawn, into the whole WIDTH by HEIGHT
 * (ink_draw_piece); with -g too, only as wide as whole tiles fit; with -k,
 * kept as dots first and those stretched (ink_keep_piece). With -r DEG
 * and -a X,Y (points; default the middle), the piece is drawn at its own
 * size, its pivot at X,Y, turned DEG clockwise (ink_draw_piece_turned).
 * With -i, the piece's hot spot, pivot and data-turn are printed. With
 * -T NAME (and -t STATE), that text sample's style is printed.
 *
 * Built from userland/ink (ink.c, svg.c, font.c, fontcheck.c, look.c)
 * with the real headers; only the file calls GS/OS would make are stood
 * in for, below. */
#include "gs.h"
#include "ink.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

/* svg.c's ink_open_picture reads through GS/OS; svgpng reads the picture
 * itself and uses ink_picture_from_memory. The one file Ink reads is a
 * font, for <text>: GS/OS's /<drive>/System/Fonts/<name> is read here
 * from build/fonts/<name>.ttf, or $SVGPNG_FONTS/<name>.ttf. */
#include "../userland/ink/ink_files.h"
const char ink_out_of_memory[] = "couldn't be read: out of memory";  /* as files.c */
int gs_volume(struct gs_volume_info *info)
{
    memset(info, 0, sizeof *info);
    memcpy(info->name, "Main Drive", 11);
    return GS_OK;
}

const char *ink_read_file(const char *path, u64 max, u8 **data, u64 *length)
{
    const char *name = strrchr(path, '/'), *folder = getenv("SVGPNG_FONTS");
    char real[1024];
    snprintf(real, sizeof real, "%s/%s.ttf", folder ? folder : "build/fonts", name ? name + 1 : path);
    FILE *f = fopen(real, "rb");
    if (!f)
        return "isn't there";
    static u8 buf[16 << 20];
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    if (n > max)
        return "is too big";
    *data = malloc(n ? n : 1);
    if (!*data)
        return "couldn't be read: out of memory";
    memcpy(*data, buf, n);
    *length = n;
    return NULL;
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

static void put32(unsigned char *p, unsigned v) { p[0] = v >> 24, p[1] = v >> 16, p[2] = v >> 8, p[3] = v; }
static void chunk(FILE *f, const char *type, const unsigned char *data, unsigned n)
{
    unsigned char b[4];
    put32(b, n);
    fwrite(b, 1, 4, f);
    fwrite(type, 1, 4, f);
    if (n)
        fwrite(data, 1, n, f);
    unsigned long c = crc32(crc32(0, (const unsigned char *)type, 4), data, n);
    put32(b, (unsigned)c);
    fwrite(b, 1, 4, f);
}

int main(int argc, char **argv)
{
    int w = 0, h = 0;
    unsigned bg = 0xffffff;
    float edge[4] = { 0 };
    bool stretch = false;
    int scale = 1;
    int i = 1;
    static ink_named_colour given[16];
    static char given_names[16][64];
    ink_picture_settings settings = { given, 0, false };
    const char *piece_name = NULL, *piece_state = NULL, *sample_name = NULL;
    bool whole = false, kept = false, turned = false, info = false;
    float degrees = 0, ax = -1, ay = -1;
    for (; i + 1 < argc && argv[i][0] == '-'; i += 2) {
        if (!strcmp(argv[i], "-w")) w = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "-h")) h = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "-b")) bg = (unsigned)strtoul(argv[i + 1], NULL, 16);
        else if (!strcmp(argv[i], "-l")) { settings.light = true; i--; }
        else if (!strcmp(argv[i], "-g")) { whole = true; i--; }
        else if (!strcmp(argv[i], "-k")) { kept = true; i--; }
        else if (!strcmp(argv[i], "-i")) { info = true; i--; }
        else if (!strcmp(argv[i], "-r")) { turned = true; degrees = strtof(argv[i + 1], NULL); }
        else if (!strcmp(argv[i], "-a")) {
            char *e = argv[i + 1];
            ax = strtof(e, &e);
            ay = *e == ',' ? strtof(e + 1, NULL) : ax;
            turned = true;
        }
        else if (!strcmp(argv[i], "-p")) piece_name = argv[i + 1];
        else if (!strcmp(argv[i], "-t")) piece_state = argv[i + 1];
        else if (!strcmp(argv[i], "-T")) sample_name = argv[i + 1];
        else if (!strcmp(argv[i], "-v") && settings.ncolours < 16) {
            char *eq = strchr(argv[i + 1], '=');
            if (!eq || eq - argv[i + 1] >= 64)
                break;
            int k = settings.ncolours++;
            memcpy(given_names[k], argv[i + 1], (size_t)(eq - argv[i + 1]));
            given_names[k][eq - argv[i + 1]] = 0;
            given[k].name = given_names[k];
            given[k].colour = INK_HEX(strtoul(eq + 1, NULL, 16));
        }
        else if (!strcmp(argv[i], "-s")) scale = atoi(argv[i + 1]) > 1 ? atoi(argv[i + 1]) : 1;
        else if (!strcmp(argv[i], "-e")) {
            char *e = argv[i + 1];
            for (int k = 0; k < 4; k++) {
                edge[k] = strtof(e, &e);
                if (*e == ',')
                    e++;
            }
            stretch = true;
        }
        else break;
    }
    if (argc - i != 2) {
        printf("usage: svgpng [-w WIDTH] [-h HEIGHT] [-b RRGGBB] [-e L,T,R,B] [-s SCALE] [-v --NAME=RRGGBB] [-l] [-p PIECE [-t STATE] [-g] [-k] [-r DEG] [-a X,Y] [-i]] [-T SAMPLE [-t STATE]] file.svg out.png\n");
        return 2;
    }
    FILE *f = fopen(argv[i], "rb");
    if (!f) {
        printf("%s: couldn't be read\n", argv[i]);   /* not perror: GS/OS's stdio.h has none */
        return 2;
    }
    static char data[2 << 20];
    size_t n = fread(data, 1, sizeof data, f);
    fclose(f);
    const char *why = NULL;
    ink_picture *pic = ink_picture_from_memory_with(data, n, &settings, &why);
    if (!pic) {
        printf("%s: %s\n", argv[i], why ? why : "can't be read");
        return 1;
    }
    float pw, ph;
    ink_picture_size(pic, &pw, &ph);
    if (!w && !h) w = (int)(pw + 0.5f), h = (int)(ph + 0.5f);
    else if (!h) h = (int)(w * ph / pw + 0.5f);
    else if (!w) w = (int)(h * pw / ph + 0.5f);
    u32 *px = malloc((size_t)w * h * 4);
    ink_canvas c;
    ink_canvas_init(&c, px, w, h, w, scale);
    ink_fill(&c, INK_HEX(bg));
    float pw_box = (float)w / scale, ph_box = (float)h / scale;
    if (sample_name) {
        ink_text_style ts;
        if (!ink_find_text_sample(pic, sample_name, piece_state, &ts)) {
            printf("%s: has no text sample %s\n", argv[i], sample_name);
            return 1;
        }
        printf("%s %g %08x %g%s\n", ts.font, ts.size, (unsigned)ts.colour, ts.spacing, ts.upper ? " upper" : "");
    }
    if (piece_name) {
        int k = ink_find_piece(pic, piece_name, piece_state, scale);
        if (k < 0) {
            printf("%s: has no piece %s\n", argv[i], piece_name);
            return 1;
        }
        if (whole)
            pw_box = ink_piece_whole_tiles(pic, k, pw_box);
        if (info) {
            float x, y, a, b;
            if (ink_piece_point(pic, k, false, &x, &y)) printf("hot %g %g\n", x, y);
            if (ink_piece_point(pic, k, true, &x, &y)) printf("pivot %g %g\n", x, y);
            if (ink_piece_turn(pic, k, &a, &b)) printf("turn %g %g\n", a, b);
        }
        if (turned) {
            ink_draw_piece_turned(&c, pic, k, ax >= 0 ? ax : pw_box / 2, ay >= 0 ? ay : ph_box / 2, degrees, 1);
        } else if (kept) {
            ink_kept_piece *kp = ink_keep_piece(pic, k, scale, 1);
            ink_draw_kept_piece(&c, kp, 0, 0, pw_box, ph_box, 1);
            ink_dispose_kept_piece(kp);
        } else {
            ink_draw_piece(&c, pic, k, 0, 0, pw_box, ph_box, 1);
        }
    } else if (stretch)
        ink_draw_picture_stretched(&c, pic, 0, 0, pw_box, ph_box, edge[0], edge[1], edge[2], edge[3], 1);
    else
        ink_draw_picture(&c, pic, 0, 0, pw_box, ph_box, 1);
    ink_dispose_picture(pic);

    size_t row = (size_t)w * 3 + 1;
    unsigned char *raw = malloc(row * h);
    for (int y = 0; y < h; y++) {
        unsigned char *r = raw + row * y;
        *r++ = 0;
        for (int x = 0; x < w; x++) {
            u32 v = px[y * w + x];
            *r++ = v >> 16, *r++ = v >> 8, *r++ = v;
        }
    }
    uLongf zn = compressBound(row * h);
    unsigned char *z = malloc(zn);
    compress2(z, &zn, raw, row * h, 6);
    FILE *o = fopen(argv[i + 1], "wb");
    if (!o) {
        printf("%s: couldn't be written\n", argv[i + 1]);
        return 2;
    }
    static const unsigned char sig[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    unsigned char ihdr[13] = {0};
    put32(ihdr, w);
    put32(ihdr + 4, h);
    ihdr[8] = 8, ihdr[9] = 2;
    fwrite(sig, 1, 8, o);
    chunk(o, "IHDR", ihdr, 13);
    chunk(o, "IDAT", z, (unsigned)zn);
    chunk(o, "IEND", NULL, 0);
    fclose(o);
    free(px), free(raw), free(z);
    return 0;
}
