/* Rex Rocket on Linux, for the test harness and the level checker.
 *
 * The real game is #included whole, against the real GS/OS headers, so
 * the tools always test the code that ships, and Ink is built in as it
 * is on GS/OS. Only the calls into GS/OS and the Toolbox are stood in
 * for, below: files come from folders on this machine (levels, pictures,
 * the font), sound goes nowhere, and held keys come from rr_keys. The window and menu calls are only used by the
 * game's main(), which the tools never run. */
#define main rexrocket_main
#include "rexrocket.c"
#undef main

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const char *rr_levels = "disk/rexrocket";   /* where 1.txt to 4.txt are */
static const char *rr_pictures = "disk/rexrocket/sprites";
static const char *rr_fonts = "build/fonts";       /* Ada.64.ttf, made by make */
static bool rr_keys[256];                           /* held keys, by USB number */
static FILE *rr_file;                               /* the one open file */
static u64 rr_clock;

/* ---- Stand-ins for GS/OS ---- */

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

int gs_volume(struct gs_volume_info *info)
{
    memset(info, 0, sizeof *info);
    strlcpy(info->name, "Main Drive", sizeof info->name);
    return GS_OK;
}

/* Where a GS/OS path is on this machine: ".../Rex Rocket/Levels/1.txt" is
 * rr_levels/1.txt; ".../Pictures/x.svg", rr_pictures/x.svg;
 * ".../System/Fonts/Ada.64", rr_fonts/Ada.64.ttf. */
static void rr_path(const char *path, char *real, usize size)
{
    const char *name = strrchr(path, '/');
    name = name ? name + 1 : path;
    if (strstr(path, "/Pictures/star-"))          /* the opening's big pictures */
        snprintf(real, size, "disk/rexrocket/pictures/%s", name + 5);
    else if (strstr(path, "/Pictures/poster-"))   /* the shop's, the same pictures */
        snprintf(real, size, "disk/rexrocket/pictures/%s", !strcmp(name, "poster-bands.svg") ? "stickers.svg" : name + 7);
    else if (strstr(path, "/Pictures/"))
        snprintf(real, size, "%s/%s", rr_pictures, name);
    else if (strstr(path, "/System/Fonts/"))
        snprintf(real, size, "%s/%s.ttf", rr_fonts, name);
    else
        snprintf(real, size, "%s/%s", rr_levels, name);
}

int gs_open(const char *path, int mode, const char *type)
{
    (void)mode, (void)type;
    char real[512];
    rr_path(path, real, sizeof real);
    if (rr_file)
        return -1;
    rr_file = fopen(real, "rb");
    return rr_file ? 3 : -1;
}
int gs_info(const char *path, struct gs_file_info *info)
{
    char real[512];
    struct stat st;
    rr_path(path, real, sizeof real);
    memset(info, 0, sizeof *info);
    if (stat(real, &st) != 0)
        return -1;
    info->size = (u64)st.st_size;
    return GS_OK;
}
i64 gs_read(int fd, void *buf, u64 len) { return fd == 3 && rr_file ? (i64)fread(buf, 1, len, rr_file) : -1; }
int gs_close(int fd)
{
    if (fd == 3 && rr_file) {
        fclose(rr_file);
        rr_file = NULL;
    }
    return 0;
}
int gs_random(void *buf, u64 len)
{
    for (u64 i = 0; i < len; i++)
        ((u8 *)buf)[i] = (u8)rand();
    return GS_OK;
}
u64 gs_uptime(void) { return rr_clock; }
int gs_sound_chip(const u8 (*pairs)[2], int count, bool set_only) { (void)pairs, (void)count, (void)set_only; return 0; }
int gs_sound_chip_memory(u32 at, const u8 *bytes, int n) { (void)at, (void)bytes, (void)n; return 0; }
int gs_sound_chip_volume(int volume) { (void)volume; return 0; }
int gs_sound_quiet(void) { return 0; }
int gs_play_song(const char *path, bool loop) { (void)path, (void)loop; return 0; }
int gs_song_pause(bool paused) { (void)paused; return 0; }
int gs_song_stop(void) { return 0; }
int gs_display_size(struct gs_screen_info *info) { (void)info; abort(); }

/* ---- Stand-ins for the Toolbox ---- */

bool tb_key_held(int usb) { return usb >= 0 && usb < 256 && rr_keys[usb]; }
bool tb_start(void) { abort(); }
void tb_end(void) { abort(); }
bool tb_has(int feature) { (void)feature; abort(); }
bool tb_next_event(tb_event *e, u64 timeout_ms) { (void)e, (void)timeout_ms; abort(); }
int tb_set_timer(u64 ms, bool repeat) { (void)ms, (void)repeat; abort(); }
bool tb_want_frames(tb_window *w, bool on) { (void)w, (void)on; abort(); }
tb_window *tb_new_window(const char *title, int rows, int columns, int flags) { (void)title, (void)rows, (void)columns, (void)flags; abort(); }
void tb_set_painter(tb_window *w, void (*p)(struct ink_canvas *)) { (void)w, (void)p; abort(); }
void tb_redraw_window(tb_window *w) { (void)w; abort(); }
bool tb_window_background(const tb_window *w) { (void)w; abort(); }
void tb_set_key_bar(tb_window *w, const char *keys) { (void)w, (void)keys; abort(); }
tb_menu *tb_new_menu(const char *title) { (void)title; abort(); }
int tb_add_item(tb_menu *m, const char *text, int shortcut, int flags) { (void)m, (void)text, (void)shortcut, (void)flags; abort(); }
void tb_add_separator(tb_menu *m) { (void)m; abort(); }
void tb_set_item(tb_menu *m, int item, int flags) { (void)m, (void)item, (void)flags; abort(); }
int tb_get_item(tb_menu *m, int item) { (void)m, (void)item; abort(); }
void tb_set_menu_bar(tb_window *w, tb_menu **menus, int count) { (void)w, (void)menus, (void)count; abort(); }
/* The GPU painter (paint_gpu) never runs here: the tools draw with paint. */
bool tb_set_gpu_painter(tb_window *w, void (*p)(const struct tb_gpu_frame *f)) { (void)w, (void)p; abort(); }
tb_layer *tb_new_layer(tb_window *w, int flags) { (void)w, (void)flags; abort(); }
void tb_dispose_layer(tb_layer *l) { (void)l; abort(); }
struct ink_canvas *tb_layer_canvas(tb_layer *l) { (void)l; abort(); }
void tb_layer_changed(tb_layer *l, i32 x, i32 y, i32 width, i32 height) { (void)l, (void)x, (void)y, (void)width, (void)height; abort(); }
void tb_draw_layer(tb_layer *l, float opacity) { (void)l, (void)opacity; abort(); }
int gs_share_make(u64 bytes, struct gs_share_info *info) { (void)bytes, (void)info; abort(); }
int gs_share_drop(int share) { (void)share; abort(); }
int foundry_new_picture(int share, u32 offset, u32 width, u32 height, u32 row_bytes, u32 format, u32 use)
{ (void)share, (void)offset, (void)width, (void)height, (void)row_bytes, (void)format, (void)use; abort(); }
void foundry_drop(int picture) { (void)picture; abort(); }
int foundry_upload(int picture, const struct gs_rect *area) { (void)picture, (void)area; abort(); }
void foundry_fill(const struct gs_rect *to, u32 colour) { (void)to, (void)colour; abort(); }
void foundry_picture(int picture, const struct gs_rect *from, const struct gs_rect *to, float opacity)
{ (void)picture, (void)from, (void)to, (void)opacity; abort(); }
void foundry_premultiplied(bool on) { (void)on; abort(); }
void foundry_clip(const struct gs_rect *area) { (void)area; abort(); }
u32 *foundry_keep(u32 width, u32 height, foundry_kept *k, u32 *row) { (void)width, (void)height, (void)k, (void)row; abort(); }
int foundry_kept_done(const foundry_kept *k) { (void)k; abort(); }
void foundry_draw_kept(const foundry_kept *k, const struct gs_rect *to, float opacity) { (void)k, (void)to, (void)opacity; abort(); }
void foundry_forget_kept(void) { abort(); }

/* ---- Shared by the tools ---- */

/* Read the pictures and the font, as main() does. */
static void rr_init(void)
{
    static bool done;
    if (done)
        return;
    done = true;
    srand(1);
    pictures_ok = load_pictures();
    if (!pictures_ok)
        fprintf(stderr, "pictures: %s: %s\n", bad_file, bad_line);
}

/* Start level n, as the title screen does. False if the file is bad. */
static bool rr_start(int n)
{
    rr_init();
    score = 0;
    level = n;
    paused = false;
    kit = (struct kit){0, -1, CHARGE, 0, 0};
    start_level();
    return scene != BAD_FILE;
}

/* Paint the game at `zoom` and save it as a PNG (stored, not packed: no
 * library needed). */
static u32 rr_crc_table[256];
static u32 rr_crc(u32 c, const u8 *p, usize n)
{
    if (!rr_crc_table[1])
        for (u32 i = 0; i < 256; i++) {
            u32 v = i;
            for (int k = 0; k < 8; k++)
                v = v & 1 ? 0xedb88320 ^ (v >> 1) : v >> 1;
            rr_crc_table[i] = v;
        }
    c = ~c;
    while (n--)
        c = rr_crc_table[(c ^ *p++) & 0xff] ^ (c >> 8);
    return ~c;
}
static void rr_put32(u8 *p, u32 v) { p[0] = (u8)(v >> 24), p[1] = (u8)(v >> 16), p[2] = (u8)(v >> 8), p[3] = (u8)v; }
static void rr_chunk(FILE *f, const char *type, const u8 *data, u32 n)
{
    u8 head[8];
    rr_put32(head, n);
    memcpy(head + 4, type, 4);
    fwrite(head, 1, 8, f);
    if (n)
        fwrite(data, 1, n, f);
    u32 c = rr_crc(rr_crc(0, (const u8 *)type, 4), data, n);
    rr_put32(head, c);
    fwrite(head, 1, 4, f);
}
static bool rr_write_png(const char *path, u32 *px, int w, int h);

/* Paint the game into a w by h canvas, as the window does. */
static bool rr_save_png(const char *path, int w, int h)
{
    u32 *px = malloc((usize)w * (usize)h * 4);
    ink_canvas c = {px, w, h, w, 1, 0, 0, 0, 0};
    paint(&c);
    return rr_write_png(path, px, w, h);
}

/* Save pixels as a PNG, and free them. */
static bool rr_write_png(const char *path, u32 *px, int w, int h)
{
    usize row = (usize)w * 3 + 1, raw_n = row * (usize)h;
    u8 *raw = malloc(raw_n);
    for (int y = 0; y < h; y++) {
        u8 *r = raw + row * (usize)y;
        *r++ = 0;
        for (int x = 0; x < w; x++) {
            u32 v = px[y * w + x];
            *r++ = (u8)(v >> 16), *r++ = (u8)(v >> 8), *r++ = (u8)v;
        }
    }
    free(px);
    /* zlib: stored blocks of up to 65535 bytes, then the Adler-32. */
    usize blocks = (raw_n + 65534) / 65535, z_n = 2 + raw_n + blocks * 5 + 4;
    u8 *z = malloc(z_n), *q = z;
    *q++ = 0x78, *q++ = 0x01;
    u32 a = 1, b = 0;
    for (usize off = 0; off < raw_n; off += 65535) {
        usize n = raw_n - off < 65535 ? raw_n - off : 65535;
        *q++ = off + n == raw_n;
        *q++ = (u8)n, *q++ = (u8)(n >> 8), *q++ = (u8)~n, *q++ = (u8)(~n >> 8);
        memcpy(q, raw + off, n);
        q += n;
    }
    for (usize i = 0; i < raw_n; i++) {
        a = (a + raw[i]) % 65521;
        b = (b + a) % 65521;
    }
    rr_put32(q, (b << 16) | a);
    free(raw);
    FILE *f = fopen(path, "wb");
    if (!f) {
        free(z);
        return false;
    }
    static const u8 sig[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    u8 ihdr[13] = {0};
    rr_put32(ihdr, (u32)w);
    rr_put32(ihdr + 4, (u32)h);
    ihdr[8] = 8, ihdr[9] = 2;
    fwrite(sig, 1, 8, f);
    rr_chunk(f, "IHDR", ihdr, 13);
    rr_chunk(f, "IDAT", z, (u32)z_n);
    rr_chunk(f, "IEND", NULL, 0);
    free(z);
    return fclose(f) == 0;
}
