/* about: About GS/OS 64, from the badge menu (Paul, 8 Dec 2026).
 *
 * Login starts it, as the person and on the desktop. Scout waves beside
 * the version, the computer's memory, disk and screen, and who wrote
 * GS/OS 64 and under what licence. Licences... shows System/Licences.txt
 * (NOTICES.md, LICENSE.md and the full texts of the Apache and LGPL
 * licences, put together by the Makefile): the notices of the code
 * GS/OS 64 includes from elsewhere. OK, Return or Esc closes it.
 *
 * Scout is System/Pictures/Scout.svg (disk/about/scout.svg), the wave
 * from the videos without the raised arm and glove: those are drawn here,
 * swinging from the shoulder.
 *
 * The version is "major.minor.build stage", such as 0.2.103 alpha. The
 * major and minor numbers and the stage are set by hand in VERSION, at
 * the top of the source; the build is the number of commits, counted by
 * the Makefile into gs_version.h. */

#include "toolbox.h"
#include "names.h"
#include <string.h>
#include "ink.h"
#include "gs_version.h"
#include <math.h>

#define BACK      INK_HEX(0x2c2c38)        /* as the Toolbox's windows */
#define TEXT      INK_HEX(0xe6e6ee)
#define SOFT_TEXT INK_HEX(0xc8c8d4)
#define HEADING   INK_HEX(0x8a8a96)
#define EDGE      INK_HEX(0x4a4a5c)
#define INK_LINE  INK_HEX(0x29283b)        /* Scout's outline */
#define LIMB      INK_HEX(0xc4c8d2)
#define GLOVE     INK_HEX(0xfbfaf4)
#define CREASE    INK_HEX(0xc9c6bb)
#define CONTROL   INK_HEX(0x383848)        /* the Toolbox's buttons */
#define BLUE      INK_HEX(0x009ddc)

/* The buttons, drawn here: a painter's window shows no Toolbox controls.
 * Licences... and OK (the default: Return), along the bottom on the right. */
enum { BUTTON_LICENCES, BUTTON_OK, BUTTONS };
static const char *const button_name[BUTTONS] = { "Licences...", "OK" };
static float button_x[BUTTONS], button_w[BUTTONS], button_y;
static int pressed = -1;                   /* held down on, till let go */
#define BUTTON_H 22.0f

static ink_font *font;
static ink_picture *scout;
static ink_path *line, *outline;
static u64 started;
static char root[300];
static char info[5][2][64];                /* label, value */
static int info_count;
static bool copyright_sign;

/* Scout's own units (the SVG's 120 by 140) to points. */
#define SCOUT_X 18.0f
#define SCOUT_Y 22.0f
#define SCOUT_K 1.2f
static float sx(float x) { return SCOUT_X + x * SCOUT_K; }
static float sy(float y) { return SCOUT_Y + y * SCOUT_K; }

/* A curve stroked in Scout's style: the dark outline, then the colour. */
static void limb(ink_canvas *c, float x0, float y0, float cx, float cy, float x1, float y1)
{
    ink_clear_path(line);
    ink_move_to(line, sx(x0), sy(y0));
    ink_quad_to(line, sx(cx), sy(cy), sx(x1), sy(y1));
    ink_clear_path(outline);
    ink_stroke(outline, line, 9 * SCOUT_K, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
    ink_fill_path(c, outline, INK_LINE);
    ink_clear_path(outline);
    ink_stroke(outline, line, 4.5f * SCOUT_K, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
    ink_fill_path(c, outline, LIMB);
}

/* The raised arm and glove, turned `a` radians about the shoulder. */
static void waving_arm(ink_canvas *c, float a)
{
    const float px = 96, py = 62;          /* the shoulder */
    float s = sinf(a), k = cosf(a);
#define TURN(x, y, ox, oy) float ox = px + ((x) - px) * k - ((y) - py) * s, oy = py + ((x) - px) * s + ((y) - py) * k
    TURN(108, 52, cx, cy);
    TURN(110, 36, ex, ey);
    TURN(110, 30, gx, gy);                 /* the glove's middle */
    TURN(117.65f, 25.05f, tx, ty);         /* its thumb */
#undef TURN
    limb(c, px, py, cx, cy, ex, ey);
    ink_circle(c, sx(tx), sy(ty), 5.2f * SCOUT_K, INK_LINE);
    ink_circle(c, sx(gx), sy(gy), 10.5f * SCOUT_K, INK_LINE);
    ink_circle(c, sx(tx), sy(ty), 3.7f * SCOUT_K, GLOVE);
    ink_circle(c, sx(gx), sy(gy), 7.5f * SCOUT_K, GLOVE);
    ink_clear_path(line);                  /* the crease across the palm */
    ink_move_to(line, sx(gx + (-3.6f * k - 2.7f * s)), sy(gy + (-3.6f * s + 2.7f * k)));
    ink_line_to(line, sx(gx + (3.6f * k - 2.7f * s)), sy(gy + (3.6f * s + 2.7f * k)));
    ink_clear_path(outline);
    ink_stroke(outline, line, 2 * SCOUT_K, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
    ink_fill_path(c, outline, CREASE);
}

/* Waves for two seconds in every four: from the elbow out and back. */
static float wave_angle(void)
{
    float t = (float)(gs_uptime() - started) / 1000.0f;
    float in = t - 4.0f * floorf(t / 4.0f);
    if (in > 2.4f)
        return 0;
    float fade = in < 0.3f ? in / 0.3f : in > 2.1f ? (2.4f - in) / 0.3f : 1;
    return -0.45f * sinf(in * 9.0f) * fade;
}

static void words(ink_canvas *c, float size, float x, float y, const char *text, ink_colour colour)
{
    if (font)
        ink_text(c, font, size, x, y, text, colour);
}

static void paint(ink_canvas *c)
{
    ink_fill(c, BACK);
    float w = ink_width(c);

    /* Scout: the arm behind, then the rest. */
    waving_arm(c, wave_angle());
    if (scout)
        ink_draw_picture(c, scout, SCOUT_X, SCOUT_Y, 120 * SCOUT_K, 140 * SCOUT_K, 1);

    /* The name, a rainbow and the version. */
    float x = 196;
    words(c, 30, x, 52, "GS/OS 64", TEXT);
    for (int i = 0; i < 6; i++)
        ink_rect(c, x, 62 + i * 3.0f, w - x - 24, 3, ink_rainbow[i]);
    words(c, 14, x, 104, "Version " GS_VERSION, SOFT_TEXT);

    /* The computer. */
    for (int i = 0; i < info_count; i++) {
        words(c, 11, x, 130 + i * 17.0f, info[i][0], HEADING);
        words(c, 11, x + 84, 130 + i * 17.0f, info[i][1], TEXT);
    }

    /* Who and the licence. */
    float y = 232;
    ink_rect(c, 24, y, w - 48, 1, EDGE);
    words(c, 12, 24, y + 22, "Written by Nibble.", TEXT);
    words(c, 11, 24, y + 40,
          copyright_sign ? "Copyright \xc2\xa9 2026 Nibble." : "Copyright (c) 2026 Nibble.",
          SOFT_TEXT);
    words(c, 11, 24, y + 56, "Free for non-commercial use: PolyForm Noncommercial 1.0.0.", SOFT_TEXT);
    words(c, 11, 24, y + 72, "Includes lwIP, Mbed TLS, libsmb2, NetSurf, curl, dtoa and jsbasic.", HEADING);
    words(c, 11, 24, y + 88, "Beagle, built on NetSurf, is under the GNU GPL version 2.", SOFT_TEXT);

    /* The buttons, right to left from the corner. */
    float right = w - 24;
    button_y = ink_height(c) - 20 - BUTTON_H;
    for (int i = BUTTONS - 1; i >= 0; i--) {
        float tw = font ? ink_text_width(font, 12, button_name[i]) : 40;
        button_w[i] = tw + 32 < 76 ? 76 : tw + 32;
        button_x[i] = right - button_w[i];
        right = button_x[i] - 10;
        bool lit = i == BUTTON_OK || pressed == i;
        ink_round_rect(c, button_x[i], button_y, button_w[i], BUTTON_H, BUTTON_H / 2,
                       pressed == i ? INK_HEX(0x0080b8) : lit ? BLUE : CONTROL);
        words(c, 12, button_x[i] + (button_w[i] - tw) / 2, button_y + 15, button_name[i],
              lit ? INK_HEX(0xffffff) : TEXT);
    }
}

static int button_at(int x, int y)
{
    for (int i = 0; i < BUTTONS; i++)
        if (x >= button_x[i] && x < button_x[i] + button_w[i] && y >= button_y && y < button_y + BUTTON_H)
            return i;
    return -1;
}

static void add_info(const char *label, const char *value)
{
    if (info_count >= 5)
        return;
    strlcpy(info[info_count][0], label, sizeof(info[0][0]));
    strlcpy(info[info_count][1], value, sizeof(info[0][1]));
    info_count++;
}

static void size_text(char *out, usize max, u64 bytes)
{
    if (bytes >= (u64)10 << 30)
        snprintf(out, max, "%lu GB", (unsigned long)(bytes >> 30));
    else
        snprintf(out, max, "%lu MB", (unsigned long)(bytes >> 20));
}

static void gather(void)
{
    char a[32], b[32], s[64];
    struct gs_system_info sys;
    if (gs_system(&sys) == GS_OK) {
        size_text(a, sizeof(a), sys.memory_total);
        size_text(b, sizeof(b), sys.memory_free);
        snprintf(s, sizeof(s), "%s, %s free", a, b);
        add_info("Memory", s);
    }
    struct gs_volume_info vol;
    if (gs_volume(&vol) == GS_OK) {
        size_text(a, sizeof(a), vol.total_bytes);
        size_text(b, sizeof(b), vol.free_bytes);
        snprintf(s, sizeof(s), "%s, %s free", a, b);
        add_info(vol.name, s);
        snprintf(root, sizeof(root), "/%s", vol.name);
    }
    struct gs_screen_info screen;
    if (gs_display_size(&screen) == GS_OK) {
        snprintf(s, sizeof(s), "%u by %u", screen.width, screen.height);
        add_info("Screen", s);
    }
    if (gs_system(&sys) == GS_OK) {
        u64 mins = sys.ticks / 100 / 60;
        if (mins < 60)
            snprintf(s, sizeof(s), "%lu minute%s", (unsigned long)mins, mins == 1 ? "" : "s");
        else
            snprintf(s, sizeof(s), "%lu hour%s %lu min", (unsigned long)(mins / 60), mins / 60 == 1 ? "" : "s",
                     (unsigned long)(mins % 60));
        add_info("Running for", s);
        snprintf(s, sizeof(s), "%u", sys.task_count);
        add_info("Tasks", s);
    }
}

/* Licences...: System/Licences.txt in a window of its own, to read and copy. */
static tb_window *licences;

static void show_licences(void)
{
    if (licences) {
        tb_show_window(licences);
        return;
    }
    char path[400];
    snprintf(path, sizeof(path), "%s/System/Licences.txt", root);
    struct gs_file_info fi;
    char *text = NULL;
    usize len = 0;
    if (gs_info(path, &fi) == GS_OK && fi.size > 0 && fi.size < (16u << 20) && (text = malloc(fi.size + 1))) {
        int fd = gs_open(path, GS_OPEN_READ, NULL);
        if (fd >= 0) {
            i64 n = gs_read(fd, text, fi.size);
            len = n > 0 ? (usize)n : 0;
            gs_close(fd);
        }
    }
    if (!len) {
        free(text);
        tb_alert(TB_CAUTION, "The licences can't be read (System/Licences.txt).", "OK");
        return;
    }
    licences = tb_new_window("Licences", 30, 80, TB_WINDOW_CLOSE);
    if (licences) {
        tb_text *t = tb_new_text(licences, 0, 0, 0, 0, TB_TEXT_READ_ONLY | TB_TEXT_WRAP);
        if (t)
            tb_text_set(t, text, len);
        tb_show_window(licences);
    }
    free(text);
}

/* about --app PACKAGE: About <App Name> from the badge menu (names-spec,
 * "About the app"): the app's description, copyright and licences, the
 * same as Get Info shows. */
static int about_app(const char *app)
{
    if (!tb_start())
        return 1;
    struct gs_app_about a;
    gs_app_about(app, &a);
    char title[96];
    snprintf(title, sizeof(title), "About %s", a.name);
    int err = tb_get_info(title, app);
    tb_end();
    return err ? 1 : 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "--app") == 0)
        return about_app(argv[2]);
    if (!tb_start())
        return 1;
    started = gs_uptime();
    gather();
    char path[400], why[120];
    snprintf(path, sizeof(path), "%s/System/Fonts/Ada.64", root);
    font = ink_open_font(path, why, sizeof(why));
    copyright_sign = font && ink_font_has(font, 0xa9);
    snprintf(path, sizeof(path), "%s/System/Pictures/Scout.svg", root);
    scout = ink_open_picture(path, why, sizeof(why));
    line = ink_new_path();
    outline = ink_new_path();
    if (!line || !outline) {
        tb_end();
        return 1;
    }

    tb_window *w = tb_new_window("About GS/OS 64", 23, 60, TB_WINDOW_CLOSE | TB_WINDOW_FIXED_SIZE);
    if (!w) {
        tb_end();
        return 1;
    }
    tb_set_painter(w, paint);
    tb_show_window(w);
    bool paced = tb_want_frames(w, true);
    if (!paced)
        tb_set_timer(40, true);

    tb_event e;
    while (tb_next_event(&e, TB_FOREVER)) {
        if (e.kind == TB_EVENT_QUIT)
            break;
        if (e.kind == TB_EVENT_CLOSE) {
            if (licences && e.window == licences) {
                tb_close_window(licences);
                licences = NULL;
                continue;
            }
            break;
        }
        if (e.kind == TB_EVENT_MOUSE && e.window == w) {
            int at = button_at(e.x, e.y);
            if (e.how == TB_MOUSE_DOWN)
                pressed = at;
            else if (e.how == TB_MOUSE_UP) {
                int chosen = pressed >= 0 && at == pressed ? pressed : -1;
                pressed = -1;
                if (chosen == BUTTON_OK)
                    break;
                if (chosen == BUTTON_LICENCES)
                    show_licences();
            }
        }
        if (e.kind == TB_EVENT_KEY && e.key == GS_KEY_ESCAPE && licences) {
            tb_close_window(licences);         /* Esc closes Licences first */
            licences = NULL;
            continue;
        }
        if (e.kind == TB_EVENT_KEY && !(licences && e.window == licences)) {
            if (e.key == GS_KEY_ESCAPE || e.key == GS_KEY_RETURN)
                break;
            if (e.key == 'l' || e.key == 'L')
                show_licences();
        }
        if ((e.kind == TB_EVENT_FRAME && e.window == w) || e.kind == TB_EVENT_TIMER)
            tb_redraw_window(w);
    }
    tb_end();
    return 0;
}
