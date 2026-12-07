/* Oceanus: a colony on Titan. Our own game, in the spirit of SimCity.
 *
 * The ship Oceanus lands twelve colonists on Titan's ice. Turn ice into
 * water and air, grow food, make power, and keep growing: there's no end.
 * docs/titan-spec.md is the design; docs/designs/oceanus.html is the
 * look, and its mock-up is the reference for the rates. This is phase 1:
 * Titan only.
 *
 * Built on the Toolbox (a painted window, its menus, dialogs and alerts),
 * drawn with Ink and straight into the canvas's dots, with sound through
 * Music Shop. Colonies are saved in Home/Settings/Oceanus, one file each;
 * the game saves by itself each Titan day and on quitting.
 *
 * Play: click a building in the panel, then press on the map (the ghost
 * follows the pointer) and let go to build. Drag a tunnel to lay a line.
 * Drag the map to look round, or use the arrows. Right-click removes a
 * building (half its parts back). Click a building to see how it's doing.
 * Space pauses, 1 to 3 set the speed, Tab shows the whole map. */
#include "gs.h"
#include "ink.h"
#include "math.h"
#include "settings.h"
#include "toolbox.h"
#include "oceanus/art.h"
#include "oceanus/world.h"
#include "oceanus/audio.h"

enum scene { TITLE, PLAY };
static enum scene scene = TITLE;
static tb_window *window;
static int zoom = 1, canvas_scale = 1;
static u32 ms;                             /* real time, for animation */
static u32 title_ms;
static bool music = true, show_map, background;

/* The camera: the map point at the view's top left. */
static int cam_x, cam_y;
static void clamp_cam(void)
{
    if (cam_x > MW * T - VW) cam_x = MW * T - VW;
    if (cam_y > MH * T - VH) cam_y = MH * T - VH;
    if (cam_x < 0) cam_x = 0;
    if (cam_y < 0) cam_y = 0;
}
static void look_at(int tx, int ty)
{
    cam_x = tx * T + T / 2 - VW / 2;
    cam_y = ty * T + T / 2 - VH / 2;
    clamp_cam();
}

/* What the pointer is doing. */
enum { NONE, PAN, PLACE, LAY, MAP };
static int tool = -1;                      /* the kind being built, or -1 */
static int chosen = -1;                    /* the building shown in the panel, or -1 */
static struct {
    int mode, x, y, cam_x, cam_y, tx, ty;
    bool moved;
} press;

/* ---- Small helpers ---- */

static void fmt_rate(char *out, usize size, float v)
{
    int h = (int)(v * 100 + (v < 0 ? -.5f : .5f));
    int a = h < 0 ? -h : h;
    if (a % 100 == 0)
        snprintf(out, size, "%s%d", h < 0 ? "-" : "+", a / 100);
    else
        snprintf(out, size, "%s%d.%02d", h < 0 ? "-" : "+", a / 100, a % 100);
}
static bool in_view(int x, int y) { return x >= VX && x < VX + VW && y >= VY && y < VY + VH; }
static void tile_at(int x, int y, int *tx, int *ty)
{
    *tx = (x - VX + cam_x) / T;
    *ty = (y - VY + cam_y) / T;
}
static int building_at(int tx, int ty)
{
    return tx < 0 || ty < 0 || tx >= MW || ty >= MH ? -1 : occ[ty * MW + tx];
}

/* How dark the night is: 0 at noon, up to .45 in the middle of the dark. */
static float darkness(void)
{
    double ph = C.t / DAY_SECONDS - floor(C.t / DAY_SECONDS);
    float light = .5f + .5f * cosf((float)(ph * 2 * M_PI));
    float k = (.55f - light) / .35f;
    k = k < 0 ? 0 : k > 1 ? 1 : k;
    return .45f * k * k * (3 - 2 * k);
}

/* ---- Saving and the colonies list ---- */

static void remember_last(void)
{
    gs_settings *s = gs_settings_open("Oceanus");
    if (!s)
        return;
    gs_settings_set_text(s, "last colony", C.name);
    gs_settings_set_on(s, "music", music);
    gs_settings_save(s);
    gs_settings_close(s);
}

static void save_now(bool say)
{
    if (scene != PLAY)
        return;
    if (save_colony()) {
        remember_last();
        if (say) {
            char m[64];
            snprintf(m, sizeof m, "%s SAVED", C.name);
            tell(m, false);
            FX(saved);
        }
    } else if (say) {
        tb_alert(TB_STOP, "The colony couldn't be saved in Home/Settings/Oceanus.", "OK");
    }
}

static void start_play(int hx, int hy)
{
    scene = PLAY;
    tool = chosen = -1;
    show_map = false;
    look_at(hx + 1, hy + 1);
    silence();
    JINGLE(landed);
}

static void begin_new(const char *name)
{
    u32 seed;
    gs_random(&seed, sizeof seed);
    seed &= 0x3fffffff;                     /* the design pack's seeds are whole numbers too */
    int hx, hy;
    new_colony(seed, name, &hx, &hy);
    start_play(hx, hy);
    save_now(false);
}

static bool begin_load(const char *name)
{
    if (!load_colony(name))
        return false;
    int hx = 64, hy = 64;
    for (int n = 0; n < C.nb; n++)
        if (C.b[n].kind == HULL) {
            hx = C.b[n].x;
            hy = C.b[n].y;
        }
    start_play(hx, hy);
    char m[64];
    snprintf(m, sizeof m, "WELCOME BACK TO %s", C.name);
    tell(m, false);
    remember_last();
    return true;
}

static bool name_ok(const char *s)
{
    if (!s[0] || strlen(s) > 24)
        return false;
    for (; *s; s++)
        if (*s == '/' || *s == ':' || (u8)*s < ' ')
            return false;
    return true;
}

static bool colony_exists(const char *name)
{
    char path[400];
    struct gs_file_info info;
    return colony_path(name, path, sizeof path) && gs_info(path, &info) == GS_OK;
}

static void ask_new(void)
{
    static tb_window *d;
    static tb_control *field;
    if (!d) {
        d = tb_new_dialog("New Colony", 3, 40);
        if (!d)
            return;
        tb_new_label(d, 0, 0, 40, "Name the new colony:");
        field = tb_new_field(d, 1, 0, 40, "");
        tb_new_button(d, TB_BUTTON_ROW, 0, "Cancel", 0);
        tb_new_button(d, TB_BUTTON_ROW, 0, "Land", TB_BUTTON_DEFAULT);
    }
    char name[32];
    static const char *const suggestions[] = {"Kraken Base", "First Light", "Ligeia Station", "Selk Landing",
                                              "Shangri-La", "Ontario Camp"};
    u32 r;
    gs_random(&r, sizeof r);
    strlcpy(name, suggestions[r % 6], sizeof name);
    tb_set_text(field, name);
    tb_focus(field);
    for (;;) {
        if (tb_run_dialog(d) != 1)
            return;
        tb_get_text(field, name, sizeof name);
        if (!name_ok(name)) {
            tb_alert(TB_CAUTION, "A colony's name needs 1 to 24 letters, without / or :.", "OK");
            continue;
        }
        if (colony_exists(name) &&
            tb_alert(TB_CAUTION, "A colony with that name is saved already. Replace it with a new one?",
                     "Cancel|Replace") != 1)
            continue;
        break;
    }
    save_now(false);
    begin_new(name);
    remember_last();
}

static void ask_open(void)
{
    static tb_window *d;
    static tb_control *list;
    static char names[32][32];
    int n = list_colonies(names, 32);
    if (!n) {
        tb_alert(TB_NOTE, "There are no saved colonies yet.", "OK");
        return;
    }
    if (!d) {
        d = tb_new_dialog("Open Colony", 10, 40);
        if (!d)
            return;
        list = tb_new_list(d, 0, 0, 10, 40, NULL, NULL);
        tb_new_button(d, TB_BUTTON_ROW, 0, "Cancel", 0);
        tb_new_button(d, TB_BUTTON_ROW, 0, "Open", TB_BUTTON_DEFAULT);
    }
    tb_list_set_count(list, n);
    for (int i = 0; i < n; i++)
        tb_list_set_row(list, i, names[i]);
    tb_set_value(list, 0);
    tb_focus(list);
    if (tb_run_dialog(d) != 1)
        return;
    int pick = tb_get_value(list);
    if (pick < 0 || pick >= n)
        return;
    save_now(false);
    if (!begin_load(names[pick]))
        tb_alert(TB_STOP, "That colony's file couldn't be read. It may be damaged.", "OK");
}

/* From the title: carry on with the last colony, or land a new one. */
static void begin(void)
{
    char last[32] = "";
    gs_settings *s = gs_settings_open("Oceanus");
    if (s) {
        gs_settings_text(s, "last colony", last, sizeof last, "");
        gs_settings_close(s);
    }
    if (last[0] && begin_load(last))
        return;
    char name[32] = "First Light";
    for (int i = 2; colony_exists(name) && i < 100; i++)
        snprintf(name, sizeof name, "First Light %d", i);
    begin_new(name);
    remember_last();
}

/* ---- Drawing ---- */

static u32 pal32[PALETTE];

static void draw_terrain(void)
{
    for (int py = 0; py < VH; py++) {
        const u8 *src = terr + (usize)(cam_y + py) * MW * T + cam_x;
        for (int r = 0; r < D; r++) {
            int row = oy + (VY + py) * D + r;
            if (row >= dots_h)
                return;
            u32 *p = dots + (usize)row * dots_stride + ox + VX * D;
            for (int px = 0; px < VW; px++) {
                u32 c = pal32[src[px]];
                for (int k = 0; k < D; k++)
                    *p++ = c;
            }
        }
    }
}

/* A soft lamp glow, drawn by Ink: its points are dots / scale. */
static ink_canvas *paint_canvas;
static void glow(int x, int y, float r, u32 colour, float alpha)
{
    if (alpha <= 0)
        return;
    u32 a = (u32)(alpha * 255);
    ink_circle(paint_canvas, (float)(ox + x * D) / (float)canvas_scale, (float)(oy + y * D) / (float)canvas_scale,
               r * (float)D / (float)canvas_scale, (a << 24) | colour);
}

static void draw_building(const struct building *b, int px, int py, bool night)
{
    if (b->kind == TUNNEL) {
        int x = b->x, y = b->y;
        draw_tunnel(px, py, building_at(x, y - 1) >= 0, building_at(x, y + 1) >= 0, building_at(x - 1, y) >= 0,
                    building_at(x + 1, y) >= 0, night);
    } else {
        blit(&sprites[b->kind], px, py);
    }
    switch (b->kind) {
    case BURNER:
        if (b->on) {
            int f = (int)(ms / 80 % 3);
            int r = f ? 2 : 3;
            for (int j = -r; j < r; j++)
                fill(px + 8 - r, py + 8 + j, r * 2, 1, RGB(0xf5821f));
            fill(px + 7, py + 7, 2, 2, RGB(0xfdb827));
        }
        break;
    case REACTOR: {
        int p = b->on ? 2 + (int)(1.5f + 1.5f * sinf((float)ms / 330.0f)) : 1;
        fill(px + 16 - p, py + 16 - p, p * 2, p * 2, RGB(b->on ? 0x6cd6ff : 0x5f6b78));
        fill(px + 15, py + 15, 2, 2, RGB(b->on ? 0xe8fbff : 0x8a929c));
        break;
    }
    case WIND: {
        float a = b->on ? (float)ms / 420.0f : 0;
        for (int i = 0; i < 3; i++) {
            float g = a + (float)i * 2.094f;
            for (int r = 2; r < 8; r++)
                fill(px + 8 + (int)floorf(cosf(g) * (float)r + .5f), py + 8 + (int)floorf(sinf(g) * (float)r + .5f),
                     1, 1, RGB(0xe8eef2));
        }
        fill(px + 7, py + 7, 2, 2, RGB(0x5f6b78));
        break;
    }
    }
    /* Trouble: red, not linked; yellow, nothing to work with; orange, short of power. */
    if (b->why != OK && b->kind != TUNNEL && (ms / 500) % 2) {
        u32 c = b->why == UNLINKED ? 0xe03a3e : b->why == NO_INPUT ? 0xfdb827 : 0xf5821f;
        int w = kinds[b->kind].w * T;
        fill(px + w - 6, py, 6, 6, RGB(0x120d0a));
        fill(px + w - 5, py + 1, 4, 4, RGB(c));
    }
}

static void outline(int x, int y, int w, int h, u32 c)
{
    fill(x, y, w, 1, c);
    fill(x, y + h - 1, w, 1, c);
    fill(x, y, 1, h, c);
    fill(x + w - 1, y, 1, h, c);
}

static struct { int x, y, v, s; } haze[70];

static void draw_map_view(void)
{
    clip(VX, VY, VX + VW, VY + VH);
    draw_terrain();
    int tx0 = cam_x / T, ty0 = cam_y / T;
    for (int y = ty0; y <= ty0 + VH / T + 1 && y < MH; y++)
        for (int x = tx0; x <= tx0 + VW / T + 1 && x < MW; x++)
            if (map[y * MW + x] == LAKE && hsh(x, y, (int)(ms / 666)) < 0x0f5c28f5u)
                fill(VX + x * T - cam_x + (int)(hf(x, y, 7) * 10), VY + y * T - cam_y + (int)(hf(x, y, 8) * 14), 4,
                     1, RGB(0x2c4250));
    float dk = darkness();
    bool night = dk > .2f;
    for (int n = 0; n < C.nb; n++) {
        const struct building *b = &C.b[n];
        const struct kind *d = &kinds[b->kind];
        int px = VX + b->x * T - cam_x, py = VY + b->y * T - cam_y;
        if (px + d->w * T < VX || py + d->h * T < VY || px >= VX + VW || py >= VY + VH)
            continue;
        draw_building(b, px, py, night);
    }
    if (chosen >= 0 && chosen < C.nb) {
        const struct building *b = &C.b[chosen];
        const struct kind *d = &kinds[b->kind];
        outline(VX + b->x * T - cam_x - 1, VY + b->y * T - cam_y - 1, d->w * T + 2, d->h * T + 2, RGB(0xffffff));
    }
    if (dk > 0) {
        fill(VX, VY, VW, VH, RGBA(0x0e0600, (u32)(dk * 255)));
        for (int n = 0; n < C.nb; n++) {
            const struct building *b = &C.b[n];
            const struct kind *d = &kinds[b->kind];
            /* Lamps where people live and work: amber windows, the
             * greenhouse's pink grow-lights, the reactor's blue, the flame. */
            u32 colour = b->kind == HULL || b->kind == DOME ? 0xffaa3c : b->kind == GREEN ? 0xd060c0
                       : b->kind == REACTOR ? 0x6cd6ff : b->kind == BURNER ? 0xf5821f : 0;
            if (!colour || !b->on)
                continue;
            int px = VX + b->x * T - cam_x + d->w * 8, py = VY + b->y * T - cam_y + d->h * 8;
            if (px < -40 || py < -40 || px > VX + VW + 40 || py > VY + VH + 40)
                continue;
            float r = (float)(d->w > d->h ? d->w : d->h) * 11;
            glow(px, py, r, colour, dk * .12f);
            glow(px, py, r * .7f, colour, dk * .14f);
            glow(px, py, r * .4f, colour, dk * .18f);
        }
    }
    for (int i = 0; i < 70; i++)
        fill(VX + haze[i].x / 16, VY + haze[i].y / 16, haze[i].s, haze[i].s, RGBA(0xe0904a, 0x8c));
    if (tool >= 0 && (press.mode == PLACE || press.mode == LAY)) {
        const struct kind *d = &kinds[tool];
        int px = VX + press.tx * T - cam_x, py = VY + press.ty * T - cam_y;
        bool ok = can_place(tool, press.tx, press.ty) && C.res[R_PARTS] >= (float)d->cost;
        const struct sprite *s = &sprites[tool];
        for (int j = 0; j < s->h; j++)
            for (int i = 0; i < s->w; i++) {
                u32 c = s->px[j * s->w + i];
                if (c >> 24)
                    fill(px + i, py + j, 1, 1, (c & 0xffffff) | 0x99000000u);
            }
        outline(px, py, d->w * T, d->h * T, RGB(ok ? 0x61bb46 : 0xe03a3e));
    }
    noclip();
}

static void draw_top(void)
{
    fill(0, 0, SW, VY, RGB(0x2a1e16));
    fill(0, VY - 1, SW, 1, RGB(0x0a0705));
    int x = words(6, 3, C.name, 1, RGB(0xefe6d8));
    char s[64];
    int day = (int)(C.t / DAY_SECONDS) + 1;
    double ph = C.t / DAY_SECONDS - floor(C.t / DAY_SECONDS);
    bool dark = ph > .25 && ph < .75;
    snprintf(s, sizeof s, "TITAN DAY %d - %s", day, dark ? "DARK" : "LIGHT");
    words(SW - 6 - words_width(s, 1), 3, s, 1, RGB(dark ? 0x6cc0dc : 0xfdb827));
    if (note_ms > 0) {
        u32 c = note_warn ? ((ms / 250) % 2 ? 0xe03a3e : 0xff8a8a) : 0xf5821f;
        words(x + 18, 3, note, 1, RGB(c));
    } else if (C.speed == 0)
        words(x + 18, 3, "PAUSED - SPACE TO CARRY ON", 1, RGB(0xa8998a));
}

static void draw_panel(void)
{
    fill(PX, VY, SW - PX, SY - VY, RGB(0x1a1512));
    fill(PX, VY, 1, SY - VY, RGB(0x3a2c22));
    words(PX + 8, VY + 6, "BUILD", 1, RGB(0xf5821f));
    char s[48];
    for (int i = 0; i < BUILDS; i++) {
        int k = build_list[i], y = VY + 18 + i * 22;
        const struct kind *d = &kinds[k];
        if (tool == k) {
            fill(PX + 2, y, SW - PX - 4, 21, RGB(0x3a2414));
            outline(PX + 2, y, SW - PX - 4, 21, RGB(0xf5821f));
        }
        fill(PX + 4, y + 2, 2, 17, RGB(group_colour[d->group]));
        fill(PX + 8, y + 2, 17, 17, RGB(0x7f8a96));
        blit_small(&sprites[k], PX + 9, y + 3, 15);
        words(PX + 28, y + 3, d->name, 1, RGB(C.res[R_PARTS] >= (float)d->cost ? 0xefe6d8 : 0x6a5c50));
        snprintf(s, sizeof s, "%d PARTS", d->cost);
        words(PX + 28, y + 12, s, 1, RGB(0xa8998a));
    }
    /* Below the list: the building chosen, or the one about to be built. */
    int y = VY + 18 + BUILDS * 22 + 4;
    fill(PX + 4, y - 3, SW - PX - 8, 1, RGB(0x3a2c22));
    const struct kind *d = NULL;
    const char *state = NULL;
    u32 state_colour = 0;
    if (tool >= 0)
        d = &kinds[tool];
    else if (chosen >= 0 && chosen < C.nb) {
        const struct building *b = &C.b[chosen];
        d = &kinds[b->kind];
        static const char *const why[] = {"WORKING", "NOT LINKED", "NO SUPPLY", "LOW POWER"};
        static const u32 why_colour[] = {0x61bb46, 0xe03a3e, 0xfdb827, 0xf5821f};
        state = b->kind == TUNNEL || b->kind == PAD || b->kind == TANK ? (b->linked ? "LINKED" : "NOT LINKED")
                                                                        : why[b->why];
        state_colour = state[0] == 'N' && state[1] == 'O' ? why_colour[1] : why_colour[0];
        if (b->kind != TUNNEL && b->kind != PAD && b->kind != TANK)
            state_colour = why_colour[b->why];
    }
    if (!d) {
        words(PX + 8, y, "CLICK A", 1, RGB(0xa8998a));
        words(PX + 8, y + 9, "BUILDING", 1, RGB(0xa8998a));
        words(PX + 8, y + 18, "TO SEE IT", 1, RGB(0xa8998a));
        return;
    }
    int line = 0;
    if (state) {
        words(PX + 8, y, d->name, 1, RGB(0xefe6d8));
        words(PX + 8, y + 9, state, 1, RGB(state_colour));
        line = 2;
    }
    if (d->power) {
        fmt_rate(s, 12, d->power);
        char t[32];
        snprintf(t, sizeof t, "POWER %s", s);
        words(PX + 8, y + line++ * 9, t, 1, RGB(d->power > 0 ? 0x61bb46 : 0xff8a8a));
    }
    for (int k = 0; k < R_PARTS && line < 6; k++)
        if (d->fx[k]) {
            fmt_rate(s, 12, d->fx[k]);
            char t[32];
            snprintf(t, sizeof t, "%s %s", res_name[k], s);
            words(PX + 8, y + line++ * 9, t, 1, RGB(d->fx[k] > 0 ? 0x61bb46 : 0xff8a8a));
        }
    if (d->beds && line < 6) {
        snprintf(s, sizeof s, "BEDS %d", d->beds);
        words(PX + 8, y + line++ * 9, s, 1, RGB(0x6cc0dc));
    }
    if (d->store && line < 6) {
        snprintf(s, sizeof s, "STORE +%d", d->store);
        words(PX + 8, y + line++ * 9, s, 1, RGB(0x6cc0dc));
    }
    if (d->shore && line < 6)
        words(PX + 8, y + line++ * 9, "SHORE ONLY", 1, RGB(0xfdb827));
}

static const char *const speed_glyph[SPEEDS] = {"||", ">", ">>", ">>>"};
static int speed_box_x(int i) { return SW - 4 - (SPEEDS - i) * 24; }

static void draw_status(void)
{
    fill(0, SY, SW, SH - SY, RGB(0x120d0a));
    fill(0, SY, SW, 1, RGB(0x3a2c22));
    float p = C.supply - C.demand;
    char v[24];
    int x = 6;
    struct { const char *label; u32 colour; } seg[8];
    char vals[8][24];
    snprintf(vals[0], 24, "%s%d", p >= 0 ? "+" : "-", (int)(p < 0 ? -p + .5f : p + .5f));
    seg[0].label = "PWR"; seg[0].colour = p < 0 ? 0xe03a3e : 0xfdb827;
    static const u32 low[] = {0xefe6d8, 0x6cc0dc, 0xc9d3dc, 0xf5821f, 0x61bb46};
    for (int k = 0; k < R_PARTS; k++) {
        snprintf(vals[k + 1], 24, "%d", (int)C.res[k]);
        seg[k + 1].label = res_name[k];
        seg[k + 1].colour = (k == R_AIR || k == R_WATER || k == R_FOOD) && C.res[k] < 40 ? 0xe03a3e : low[k];
    }
    snprintf(vals[6], 24, "%d", (int)C.res[R_PARTS]);
    seg[6].label = "PARTS"; seg[6].colour = 0xefe6d8;
    snprintf(vals[7], 24, "%d/%d", C.pop, C.beds);
    seg[7].label = "POP"; seg[7].colour = 0xefe6d8;
    for (int i = 0; i < 8; i++) {
        x = words(x, SY + 7, seg[i].label, 1, RGB(0xa8998a)) + 4;
        x = words(x, SY + 7, vals[i], 1, RGB(seg[i].colour)) + 10;
    }
    (void)v;
    for (int i = 0; i < SPEEDS; i++) {
        int bx = speed_box_x(i);
        bool on = C.speed == i;
        fill(bx, SY + 3, 22, 14, RGB(on ? 0xf5821f : 0x261c15));
        words(bx + 11 - words_width(speed_glyph[i], 1) / 2, SY + 7, speed_glyph[i], 1, RGB(on ? 0x1a1512 : 0xefe6d8));
    }
}

/* The whole map, two points a tile, over the middle of the view. */
enum { MAP_X = VX + (VW - MW * 2) / 2, MAP_Y = VY + (VH - MH * 2) / 2 };
static void draw_whole_map(void)
{
    fill(MAP_X - 4, MAP_Y - 14, MW * 2 + 8, MH * 2 + 18, RGB(0x120d0a));
    outline(MAP_X - 4, MAP_Y - 14, MW * 2 + 8, MH * 2 + 18, RGB(0x3a2c22));
    words(MAP_X, MAP_Y - 10, "TITAN - CLICK TO GO THERE", 1, RGB(0xf5821f));
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++)
            fill(MAP_X + x * 2, MAP_Y + y * 2, 2, 2, RGB(mini_colour[map[y * MW + x]]));
    for (int n = 0; n < C.nb; n++) {
        const struct building *b = &C.b[n];
        const struct kind *d = &kinds[b->kind];
        fill(MAP_X + b->x * 2, MAP_Y + b->y * 2, d->w * 2, d->h * 2, RGB(b->kind == HULL ? 0xfdb827 : 0xf5821f));
    }
    outline(MAP_X + cam_x / 8, MAP_Y + cam_y / 8, VW / 8, VH / 8, RGB(0xffffff));
}

/* ---- The title: the Oceanus lands while the story types itself out ---- */

static const char *const story[] = {
    "2187. FUSION POWER NEEDS HELIUM-3.",
    "EARTH HAS ALMOST NONE. SATURN'S AIR IS FULL OF IT.",
    "TITAN IS THE ONLY PLACE OUT HERE PEOPLE CAN LIVE.",
    "SIX YEARS OUT FROM EARTH, THE OCEANUS IS LANDING.",
    "TWELVE COLONISTS. ONE JOB:",
    "BUILD A HOME, THEN REACH FOR SATURN'S SKY.",
};

static void draw_title(void)
{
    static const u32 sky[] = {0x2a1408, 0x3b1f0e, 0x4f2a12, 0x653515, 0x7a4318,
                              0x90501e, 0xa55d24, 0xb8682a, 0xc8752f, 0xd98a3c};
    float t = (float)title_ms / 1000.0f;
    for (int i = 0; i < 10; i++)
        fill(0, i * 26, SW, 26, RGB(sky[i]));
    for (int i = 0; i < 6; i++)
        fill(0, 40 + i * 34 + (int)(sinf(t * .2f + (float)i) * 3), SW, 2, RGBA(0xffbe78, 0x12));
    fill(0, 260, SW, 140, RGB(0x6f7a86));
    for (int x = 0; x < SW; x++) {
        int h = 6 + (int)floorf(sinf((float)x / 37) * 5 + sinf((float)x / 11 + 1) * 2 + .5f);
        fill(x, 260 - h, 1, h, RGB(0x2c1f18));
        fill(x, 260 - h, 1, 1, RGB(0x4a3424));
    }
    fill(40, 262, 180, 3, RGB(0x0b1115));
    fill(60, 265, 120, 2, RGB(0x0b1115));
    for (int i = 0; i < 60; i++)
        fill((int)(hf(i, 9, 0) * SW), 262 + (int)(hf(i, 8, 0) * 138), 2, 1, RGB(hf(i, 7, 0) < .5f ? 0x97a2ad : 0x5f6a76));
    float p = t / 6 < 1 ? t / 6 : 1, e = 1 - (1 - p) * (1 - p);
    int sy = (int)(-30 + e * 300), sx = SW / 2 + 20;
    if (p < 1) {
        int f = (int)(t * 15) % 2;
        for (int i = 0; i < 10 + f * 4; i++) {
            int w = 6 - i / 2;
            fill(sx - 6 + (i % 3) * 4 - (i > 8 ? 2 : 0), sy + 8 + i * 2, w < 1 ? 1 : w, 2, RGB(i < 4 ? 0xfdb827 : 0xf5821f));
        }
        if (p > .8f)
            for (int i = 0; i < 20; i++)
                fill(sx - 30 + (int)(hf(i, (int)(t * 8), 0) * 60), 272 + (int)(hf(i, 5, 0) * 8), 2, 1, RGB(0xc9d3dc));
    } else {
        fill(sx - 16, sy + 8, 4, 3, RGB(0x3a3f46));
        fill(sx + 12, sy + 8, 4, 3, RGB(0x3a3f46));
    }
    fill(sx - 18, sy - 6, 36, 14, RGB(0xcfc8b8));
    for (int k = -1; k <= 1; k += 2)
        for (int yy = -7; yy < 7; yy++) {
            float m = (float)yy + .5f;
            int hw = (int)(sqrtf(49 - m * m) + .5f);
            fill(sx + k * 18 - hw, sy + 1 + yy, hw * 2, 1, RGB(0xcfc8b8));
        }
    fill(sx - 22, sy - 6, 44, 3, RGB(0xece6d6));
    fill(sx - 22, sy + 5, 44, 3, RGB(0x9e978a));
    fill(sx - 6, sy - 7, 4, 15, RGB(0xf5821f));
    for (int i = 0; i < 4; i++)
        fill(sx + 2 + i * 4, sy - 1, 2, 2, RGB(p >= 1 && (title_ms / 500) % 2 ? 0xffe0a0 : 0xfdb827));
    int tx = (SW - words_width("OCEANUS", 6)) / 2;
    words(tx + 3, 33, "OCEANUS", 6, RGB(0x2a1608));
    words(tx, 30, "OCEANUS", 6, RGB(0xfdb827));
    centred(84, "A COLONY ON TITAN", 2, RGB(0x2a1608));
    fill(14, 284, SW - 28, 104, RGBA(0x120d0a, 0xb8));
    float shown = (t - .6f) / 1.1f;
    for (int i = 0; i < 6; i++) {
        if (shown < (float)i)
            continue;
        char line[64];
        int n = (int)((shown - (float)i) * 48);
        strlcpy(line, story[i], (usize)(n + 1 < (int)sizeof line ? n + 1 : (int)sizeof line));
        words(24, 292 + i * 15, line, 1, RGB(i >= 4 ? 0xfdb827 : 0xefe6d8));
    }
    fill(24, 382, SW - 48, 2, RGB(0x3a2c22));
    fill(24, 382, (int)((float)(SW - 48) * p), 2, RGB(0xf5821f));
    if (p >= 1 && shown > 6.5f && (title_ms / 500) % 2)
        words(SW - 24 - words_width("CLICK OR PRESS SPACE TO BEGIN", 1), 370, "CLICK OR PRESS SPACE TO BEGIN", 1,
              RGB(0xf5821f));
}

static void paint(ink_canvas *c)
{
    paint_canvas = c;
    canvas_scale = c->scale > 0 ? c->scale : 1;
    dots = c->pixels;
    dots_w = c->width;
    dots_h = c->height;
    dots_stride = c->stride;
    D = c->width / SW < c->height / SH ? c->width / SW : c->height / SH;
    if (D < 1)
        D = 1;
    ox = (c->width - SW * D) / 2;
    oy = (c->height - SH * D) / 2;
    if (ox < 0) ox = 0;
    if (oy < 0) oy = 0;
    if (ox || oy)
        ink_fill(c, INK_HEX(0x120d0a));
    noclip();
    if (scene == TITLE) {
        draw_title();
        return;
    }
    if (!terr)
        return;
    draw_map_view();
    draw_top();
    draw_panel();
    draw_status();
    if (show_map)
        draw_whole_map();
}

/* ---- Pointer and keys ---- */

static void to_game(int ex, int ey, int *x, int *y)
{
    *x = (ex * canvas_scale - ox) / D;
    *y = (ey * canvas_scale - oy) / D;
}

static void try_build(int tx, int ty, bool quiet_fail)
{
    int r = place(tool, tx, ty);
    if (r == 0) {
        FX(build);
        return;
    }
    if (quiet_fail)
        return;
    FX(denied);
    tell(r == 2 ? "NOT ENOUGH PARTS" : r == 3 ? "THE COLONY IS FULL" : kinds[tool].shore ? "LAKE PUMPS GO ON A SHORE"
                                                                                       : "IT CAN'T GO THERE",
         true);
}

static void mouse_down(int x, int y)
{
    press.mode = NONE;
    press.moved = false;
    press.x = x;
    press.y = y;
    if (scene == TITLE) {
        begin();
        return;
    }
    if (show_map) {
        if (x >= MAP_X && y >= MAP_Y && x < MAP_X + MW * 2 && y < MAP_Y + MH * 2)
            look_at((x - MAP_X) / 2, (y - MAP_Y) / 2);
        show_map = false;
        return;
    }
    if (y >= SY) {
        for (int i = 0; i < SPEEDS; i++)
            if (x >= speed_box_x(i) && x < speed_box_x(i) + 22) {
                C.speed = i;
                FX(click);
            }
        return;
    }
    if (x >= PX && y >= VY + 18) {
        int i = (y - VY - 18) / 22;
        if (i >= 0 && i < BUILDS) {
            tool = tool == build_list[i] ? -1 : build_list[i];
            chosen = -1;
            FX(click);
        }
        return;
    }
    if (!in_view(x, y))
        return;
    tile_at(x, y, &press.tx, &press.ty);
    if (tool >= 0) {
        press.mode = tool == TUNNEL ? LAY : PLACE;
        if (tool == TUNNEL)
            try_build(press.tx, press.ty, false);
        return;
    }
    press.mode = PAN;
    press.cam_x = cam_x;
    press.cam_y = cam_y;
}

static void mouse_moved(int x, int y)
{
    if (x - press.x > 3 || press.x - x > 3 || y - press.y > 3 || press.y - y > 3)
        press.moved = true;
    if (press.mode == PAN) {
        cam_x = press.cam_x - (x - press.x);
        cam_y = press.cam_y - (y - press.y);
        clamp_cam();
    } else if (press.mode == PLACE || press.mode == LAY) {
        int tx, ty;
        tile_at(x < VX ? VX : x >= VX + VW ? VX + VW - 1 : x, y < VY ? VY : y >= VY + VH ? VY + VH - 1 : y, &tx, &ty);
        if (press.mode == LAY && (tx != press.tx || ty != press.ty)) {
            /* fill in a straight run, so a quick drag leaves no gaps */
            while (press.tx != tx || press.ty != ty) {
                if (press.tx != tx)
                    press.tx += tx > press.tx ? 1 : -1;
                else
                    press.ty += ty > press.ty ? 1 : -1;
                try_build(press.tx, press.ty, true);
            }
        }
        press.tx = tx;
        press.ty = ty;
    }
}

static void mouse_up(void)
{
    if (press.mode == PLACE)
        try_build(press.tx, press.ty, false);
    else if (press.mode == PAN && !press.moved) {
        int n = building_at(press.tx, press.ty);
        chosen = n;
        if (n >= 0)
            FX(click);
    }
    press.mode = NONE;
}

static void right_click(int x, int y)
{
    if (scene != PLAY || show_map || !in_view(x, y))
        return;
    int tx, ty;
    tile_at(x, y, &tx, &ty);
    int r = demolish(tx, ty);
    if (r == 0) {
        chosen = -1;
        FX(demolish);
    } else if (r == 2) {
        FX(denied);
        tell("THE HULL STAYS", true);
    }
}

static void set_speed(int s)
{
    C.speed = s;
    FX(click);
}

static void key(int k)
{
    if (scene == TITLE) {
        if (k == ' ' || k == GS_KEY_RETURN)
            begin();
        return;
    }
    int step = T * 3;
    switch (k) {
    case GS_KEY_LEFT: case 'a': cam_x -= step; break;
    case GS_KEY_RIGHT: case 'd': cam_x += step; break;
    case GS_KEY_UP: case 'w': cam_y -= step; break;
    case GS_KEY_DOWN: case 's': cam_y += step; break;
    case ' ': set_speed(C.speed ? 0 : 2); break;
    case '1': case '2': case '3': set_speed(k - '0'); break;
    case GS_KEY_TAB: show_map = !show_map; break;
    case GS_KEY_ESCAPE:
        if (show_map) show_map = false;
        else tool = chosen = -1;
        break;
    case 'm':
        music = !music;
        silence();
        remember_last();
        break;
    }
    clamp_cam();
}

/* ---- Time ---- */

static void tick(int dt)
{
    ms += (u32)dt;
    if (scene == TITLE) {
        title_ms += (u32)dt;
        return;
    }
    if (note_ms > 0)
        note_ms -= dt;
    for (int i = 0; i < 70; i++) {
        haze[i].y += haze[i].v * dt / 40;
        if (haze[i].y >= VH * 16) {
            haze[i].y = 0;
            haze[i].x = (int)(hsh(i, (int)ms, 4) % (VW * 16));
        }
    }
    float game = (float)dt / 1000.0f * speed_factor[C.speed];
    int pop = C.pop, was_short = C.short_of;
    while (game > 0) {
        float d = game > .25f ? .25f : game;
        step(d);
        game -= d;
    }
    if (C.pop > pop)
        FX(settler);
    if (C.short_of >= 0 && was_short < 0)
        FX(alarm);
    if (C.t / DAY_SECONDS >= floor(C.saved_day) + 1)
        save_now(false);                       /* each Titan day */
}

int main(void)
{
    if (!tb_start())
        return 1;
    if (!tb_has(TB_FEATURE_PICTURES)) {
        tb_end();
        printf("Oceanus needs the desktop.\n");
        return 1;
    }
    terr = malloc((usize)MW * T * MH * T);
    if (!terr) {
        tb_end();
        printf("Oceanus: not enough memory.\n");
        return 1;
    }
    static int sizes[KINDS][2];
    for (int k = 0; k < KINDS; k++) {
        sizes[k][0] = kinds[k].w;
        sizes[k][1] = kinds[k].h;
    }
    make_sprites((const int (*)[2])sizes);
    for (int i = 0; i < PALETTE; i++)
        pal32[i] = 0xff000000u | palette[i];
    for (int i = 0; i < 70; i++) {
        haze[i].x = (int)(hsh(i, 1, 0) % (VW * 16));
        haze[i].y = (int)(hsh(i, 2, 0) % (VH * 16));
        haze[i].v = 4 + (int)(hsh(i, 3, 0) % 9);
        haze[i].s = hsh(i, 4, 0) % 5 == 0 ? 2 : 1;
    }
    gs_settings *s = gs_settings_open("Oceanus");
    if (s) {
        music = gs_settings_on(s, "music", true);
        gs_settings_close(s);
    }

    struct gs_screen_info screen;
    zoom = gs_display_size(&screen) == GS_OK && screen.scale && screen.width / screen.scale >= 1300 &&
                   screen.height / screen.scale >= 860
               ? 2
               : 1;
    window = tb_new_window("Oceanus", 25 * zoom - 2, 80 * zoom - 4, TB_WINDOW_CLOSE | TB_WINDOW_FIXED_SIZE);
    if (!window) {
        tb_end();
        return 1;
    }
    tb_set_key_bar(window, "Click a building, then the map    Right-click: remove    Space: pause    "
                           "1-3: speed    Tab: map    M: music");
    tb_menu *menus[2];
    tb_menu *game = menus[0] = tb_new_menu("Game");
    tb_menu *speed = menus[1] = tb_new_menu("Speed");
    if (!game || !speed) {
        tb_end();
        return 1;
    }
    int new_item = tb_add_item(game, "New Colony...", 0, 0);
    int open_item = tb_add_item(game, "Open Colony...", 'O', 0);
    int save_item = tb_add_item(game, "Save Colony", 'S', 0);
    tb_add_separator(game);
    int map_item = tb_add_item(game, "Show Whole Map", 0, 0);
    int music_item = tb_add_item(game, "Music", 0, 0);
    tb_add_separator(game);
    int quit_item = tb_add_item(game, "Quit", 'Q', 0);
    int speed_item[SPEEDS];
    static const char *const speed_menu[SPEEDS] = {"Pause", "Slow", "Normal", "Fast"};
    for (int i = 0; i < SPEEDS; i++)
        speed_item[i] = tb_add_item(speed, speed_menu[i], 0, 0);
    tb_set_menu_bar(window, menus, 2);
    tb_set_painter(window, paint);
    audio_init();
    int timer = tb_set_timer(33, true);
    if (!timer) {
        tb_end();
        return 1;
    }
    u64 last = gs_uptime();
    tb_event event;
    while (tb_next_event(&event, TB_FOREVER)) {
        if (event.kind == TB_EVENT_CLOSE || event.kind == TB_EVENT_QUIT)
            break;
        if (event.kind == TB_EVENT_MENU && event.menu == game) {
            if (event.item == quit_item)
                break;
            if (event.item == new_item)
                ask_new();
            if (event.item == open_item)
                ask_open();
            if (event.item == save_item)
                save_now(true);
            if (event.item == map_item && scene == PLAY)
                show_map = !show_map;
            if (event.item == music_item)
                key('m');
            last = gs_uptime();                /* a dialog's time isn't the colony's */
        }
        if (event.kind == TB_EVENT_MENU && event.menu == speed)
            for (int i = 0; i < SPEEDS; i++)
                if (event.item == speed_item[i] && scene == PLAY)
                    set_speed(i);
        if (event.kind == TB_EVENT_KEY)
            key(GS_KEY_BASE(event.key) < 0x100 && GS_KEY_BASE(event.key) >= 'A' && GS_KEY_BASE(event.key) <= 'Z'
                    ? GS_KEY_BASE(event.key) + 32
                    : GS_KEY_BASE(event.key));
        if (event.kind == TB_EVENT_MOUSE) {
            int x, y;
            to_game(event.x, event.y, &x, &y);
            if (event.how == TB_MOUSE_DOWN)
                mouse_down(x, y);
            else if (event.how == TB_MOUSE_MOVED)
                mouse_moved(x, y);
            else
                mouse_up();
        }
        if (event.kind == TB_EVENT_CONTEXT) {
            int x, y;
            to_game(event.x, event.y, &x, &y);
            right_click(x, y);
        }
        int playing = scene == PLAY ? 0 : TB_ITEM_DISABLED;
        if (tb_get_item(game, save_item) != playing)
            tb_set_item(game, save_item, playing);
        if (tb_get_item(game, map_item) != (playing | (show_map ? TB_ITEM_TICKED : 0)))
            tb_set_item(game, map_item, playing | (show_map ? TB_ITEM_TICKED : 0));
        if (tb_get_item(game, music_item) != (music ? TB_ITEM_TICKED : 0))
            tb_set_item(game, music_item, music ? TB_ITEM_TICKED : 0);
        for (int i = 0; i < SPEEDS; i++) {
            int f = playing | (scene == PLAY && C.speed == i ? TB_ITEM_TICKED : 0);
            if (tb_get_item(speed, speed_item[i]) != f)
                tb_set_item(speed, speed_item[i], f);
        }
        if (event.kind != TB_EVENT_TIMER) {
            tb_redraw_window(window);
            continue;
        }
        u64 now = gs_uptime(), delta = now - last;
        last = now;
        if (tb_window_background(window)) {
            if (!background) {
                silence();
                gs_sound_quiet();
                press.mode = NONE;
                background = true;
            }
            continue;                          /* the colony waits while you're away */
        }
        if (background)
            audio_init();
        background = false;
        tick(delta > 250 ? 250 : (int)delta);
        audio_tick(now, music);
        tb_redraw_window(window);
    }
    save_now(false);
    gs_sound_quiet();
    tb_end();
    return 0;
}
