/* Oceanus: the title. Saturn hangs in Titan's orange haze while the
 * Oceanus comes down on its engines and lands; the ship's log types
 * itself out underneath. ("Saturn rise", Paul's choice, 8 Dec 2026.)
 *
 * Everything is drawn smooth by Ink once, at the current size:
 *   the backdrop  sky, Saturn and its rings, hills, the lake, the ice and
 *                 the log's panel: one picture as big as the game
 *   the pieces    the ship, its flame, glows, dust, its shadow, the haze,
 *                 the lake's glints and the logo: one small picture each
 * Each frame only moves, stretches and fades them. With the GPU the
 * backdrop is a kept layer, sent once, and the pieces are kept pictures
 * the GPU draws (sm_on_gpu), so a frame costs only the log's words. With
 * Ink the same pictures are copied onto the dots. All of it is let go
 * when the game starts (title_forget). */

static const char *const story[] = {
    "2187. FUSION POWER NEEDS HELIUM-3.",
    "EARTH HAS ALMOST NONE. SATURN'S AIR IS FULL OF IT.",
    "TITAN IS THE ONLY PLACE OUT HERE PEOPLE CAN LIVE.",
    "SIX YEARS OUT FROM EARTH, THE OCEANUS IS LANDING.",
    "TWELVE COLONISTS. ONE JOB:",
    "BUILD A HOME, THEN REACH FOR SATURN'S SKY.",
};

enum { TI_SHIP, TI_FLAME, TI_FIRE, TI_LAMP, TI_BEACON, TI_DUST, TI_SHADOW, TI_HAZE, TI_GLINT, TI_LOGO,
       TI_PIECES };
static struct smooth ti_bg, ti_piece[TI_PIECES];
static int ti_fine[TI_PIECES];                   /* drawn this many times finer, then shrunk */
static ink_font *ti_font;
static bool ti_font_tried, ti_gpu;               /* ti_gpu: this frame is the GPU's */
static int ti_spill[4];                          /* dots drawn by Ink in a GPU frame: x0, y0, x1, y1 */

/* Where things are, in game points. */
enum { TI_LAND_X = 470, TI_LAND_Y = 302,         /* where the ship's feet touch down */
       TI_SAT_X = 168, TI_SAT_Y = 108, TI_SAT_R = 50,
       TI_LOG_Y = 312 };                         /* the log's panel, to the bottom */
#define TI_DESCENT 7.0f                          /* seconds from the top to touchdown */
#define TI_TILT (-0.24f)                         /* the rings' tilt, radians */
#define TI_SHIP_K 1.5f                           /* the ship's size against its picture */

/* ---- Drawing helpers ---- */

/* Points turned by the rings' tilt round (cx, cy): cs and sn in scope. */
#define TX(x, y) (cx + (x) * cs - (y) * sn)
#define TY(x, y) (cy + (x) * sn + (y) * cs)

/* An ellipse turned by `turn`, drawn backwards for a hole (nonzero fill). */
static void ti_ellipse(ink_path *p, float cx, float cy, float rx, float ry, float turn, bool hole)
{
    const float k = 0.5523f;
    float cs = cosf(turn), sn = sinf(turn), d = hole ? -1.0f : 1.0f;
    for (int q = 0; q <= 4; q++) {
        float a = d * (float)q * (float)M_PI / 2, x = rx * cosf(a), y = ry * sinf(a);
        if (q == 0) {
            ink_move_to(p, TX(x, y), TY(x, y));
            continue;
        }
        float b = a - d * (float)M_PI / 2, px = rx * cosf(b), py = ry * sinf(b);
        float c1x = px - rx * sinf(b) * d * k, c1y = py + ry * cosf(b) * d * k;
        float c2x = x + rx * sinf(a) * d * k, c2y = y - ry * cosf(a) * d * k;
        ink_cubic_to(p, TX(c1x, c1y), TY(c1x, c1y), TX(c2x, c2y), TY(c2x, c2y), TX(x, y), TY(x, y));
    }
    ink_close(p);
}
/* Half the plane, turned with the rings: the far side (top) or the near. */
static void ti_half(ink_path *p, float cx, float cy, float turn, bool near)
{
    float cs = cosf(turn), sn = sinf(turn), y0 = near ? 0 : -300, y1 = near ? 300 : 0;
    ink_move_to(p, TX(-300, y0), TY(-300, y0));
    ink_line_to(p, TX(300, y0), TY(300, y0));
    ink_line_to(p, TX(300, y1), TY(300, y1));
    ink_line_to(p, TX(-300, y1), TY(-300, y1));
    ink_close(p);
}
#undef TX
#undef TY

/* A gradient down the canvas from y0 to y1, through n colours evenly. */
static void ti_down(ink_canvas *c, const ink_path *shape, float y0, float y1, const u32 *cols, int n)
{
    ink_gradient g = sm_lin(0, y0, 0, y1);
    for (int i = 0; i < n; i++)
        sm_stop(&g, (float)i / (float)(n - 1), cols[i]);
    sm_shade(c, shape, NULL, &g);
}

/* A ridge of hills from x0 to x1, its top at `base` less bumps up to
 * `high`, made from waves and the seed `k`; a short ridge's ends slope down. */
static void ti_ridge(ink_canvas *c, float x0, float x1, float base, float high, float wave, int k, const u32 *cols,
                     int n)
{
    float bottom = x1 < SW ? base + 3 : SH;
    ink_clear_path(P);
    ink_move_to(P, x0, bottom);
    for (float x = x0; x <= x1; x += 4) {
        float h = .5f + .3f * sinf(x / wave + (float)k) + .2f * sinf(x / (wave * .37f) + (float)k * 2.1f);
        h += .12f * (hf((int)x / 4, k, 3) - .5f);
        float e = (x1 - x) / 60;
        if (x1 < SW && e < 1)
            h *= e * (2 - e);
        ink_line_to(P, x, base - high * (h < 0 ? 0 : h));
    }
    ink_line_to(P, x1, bottom);
    ink_close(P);
    ti_down(c, P, base - high, base + 8, cols, n);
}

/* ---- The backdrop ---- */

static void ti_saturn_rings(ink_canvas *c, bool near)
{
    ink_clear_path(P);
    ti_ellipse(P, TI_SAT_X, TI_SAT_Y, 120, 27, TI_TILT, false);
    ti_ellipse(P, TI_SAT_X, TI_SAT_Y, 120 * .6f, 27 * .6f, TI_TILT, true);
    ink_clear_path(Q);
    ti_half(Q, TI_SAT_X, TI_SAT_Y, TI_TILT, near);
    ink_gradient g = sm_rad(0, 0, 1, 1, 0, 0);
    float cs = cosf(TI_TILT), sn = sinf(TI_TILT);
    g.a = 120 * cs; g.b = 120 * sn; g.c = -27 * sn; g.d = 27 * cs; g.e = TI_SAT_X; g.f = TI_SAT_Y;
    static const float at[] = { .60f, .63f, .70f, .78f, .84f, .855f, .87f, .95f, .985f, 1 };
    static const u32 col[] = { 0x00c8a878, 0x70b89c70, 0xd0e2cc9c, 0xe8efdcae, 0xd0d8c094, 0x30402818,
                               0xb8cbb487, 0xa8b89c70, 0x60a08860, 0x00a08860 };
    for (int i = 0; i < 10; i++)
        sm_stop(&g, at[i], col[i]);
    const ink_path *w[1] = {Q};
    ink_fill_gradient(c, P, w, 1, &g, near ? 1 : .8f);
}

static void ti_saturn(ink_canvas *c)
{
    /* the haze glows round it */
    sm_glow(c, TI_SAT_X, TI_SAT_Y, TI_SAT_R * 2.4f, 0xffc98a, .16f);
    ti_saturn_rings(c, false);
    ink_clear_path(R);
    sm_oval(R, TI_SAT_X, TI_SAT_Y, TI_SAT_R, TI_SAT_R);
    ink_gradient g = sm_rad(TI_SAT_X, TI_SAT_Y, TI_SAT_R, TI_SAT_R, .35f, -.45f);
    sm_stop(&g, 0, INK_HEX(0xfbe9bf)); sm_stop(&g, .45f, INK_HEX(0xe2c088)); sm_stop(&g, .8f, INK_HEX(0xa87c48));
    sm_stop(&g, 1, INK_HEX(0x5a3c22));
    sm_shade(c, R, NULL, &g);
    /* its bands, tilted with the rings, inside the ball */
    float cs = cosf(TI_TILT), sn = sinf(TI_TILT);
    static const float band_y[] = { -30, -19, -8, 4, 15, 27 };
    static const float band_h[] = { 5, 3, 6, 4, 7, 4 };
    static const u32 band_c[] = { 0x30704020, 0x28fff0d0, 0x38804c26, 0x24fff2d4, 0x30784628, 0x20ffe8c0 };
    for (int i = 0; i < 6; i++) {
        float y0 = band_y[i], y1 = band_y[i] + band_h[i];
        ink_clear_path(P);
        ink_move_to(P, TI_SAT_X - 70 * cs - y0 * sn, TI_SAT_Y - 70 * sn + y0 * cs);
        ink_line_to(P, TI_SAT_X + 70 * cs - y0 * sn, TI_SAT_Y + 70 * sn + y0 * cs);
        ink_line_to(P, TI_SAT_X + 70 * cs - y1 * sn, TI_SAT_Y + 70 * sn + y1 * cs);
        ink_line_to(P, TI_SAT_X - 70 * cs - y1 * sn, TI_SAT_Y - 70 * sn + y1 * cs);
        ink_close(P);
        ink_fill_within(c, P, R, band_c[i]);
    }
    /* night on its far side */
    ink_gradient n = sm_rad(TI_SAT_X - 26, TI_SAT_Y + 22, TI_SAT_R * 1.15f, TI_SAT_R * 1.15f, 0, 0);
    sm_stop(&n, 0, 0x90180c06); sm_stop(&n, .55f, 0x50180c06); sm_stop(&n, 1, 0x00180c06);
    sm_shade(c, R, R, &n);
    /* the rings' shadow across it */
    ink_clear_path(P);
    ti_ellipse(P, TI_SAT_X + 3, TI_SAT_Y - 7, 92, 13, TI_TILT, false);
    ti_ellipse(P, TI_SAT_X + 3, TI_SAT_Y - 7, 80, 10, TI_TILT, true);
    ink_fill_within(c, P, R, 0x48301808);
    ti_saturn_rings(c, true);
    /* seen through Titan's haze: it melts into the sky lower down */
    ink_gradient h = sm_lin(0, TI_SAT_Y - TI_SAT_R, 0, TI_SAT_Y + TI_SAT_R);
    sm_stop(&h, 0, 0x20d98a3c); sm_stop(&h, .55f, 0x38d98a3c); sm_stop(&h, 1, 0x80c8752f);
    sm_shade(c, R, NULL, &h);
}

static void ti_backdrop(ink_canvas *c, u32 arg)
{
    (void)arg;
    /* the sky */
    ink_clear_path(P);
    ink_add_rect(P, 0, 0, SW, 262);
    static const u32 sky[] = { 0xff170904, 0xff2e150a, 0xff552a12, 0xff8a4519, 0xffc0682a, 0xffe8954a };
    ti_down(c, P, 0, 252, sky, 6);
    sm_glow(c, TI_LAND_X - 20, 250, 300, 0xffb46a, .35f);
    ti_saturn(c);
    /* the hills: far and pale in the haze, then nearer and darker */
    static const u32 far[] = { 0xffb26c3c, 0xffc47a40 }, mid[] = { 0xff7a4526, 0xff9a5a30 },
                     near[] = { 0xff3e2416, 0xff5a3520 };
    ti_ridge(c, -4, SW + 4, 246, 34, 70, 1, far, 2);
    ti_ridge(c, -4, SW + 4, 254, 26, 46, 5, mid, 2);
    /* the ground: dark sand and ice, warmer where the haze meets it */
    ink_clear_path(P);
    ink_add_rect(P, 0, 254, SW, SH - 254);
    static const u32 ground[] = { 0xffa8704a, 0xff7a6a62, 0xff52545a, 0xff30343c };
    ti_down(c, P, 252, SH, ground, 4);
    for (int i = 0; i < 9; i++) {                       /* dunes, in long dark streaks */
        float y = 262 + (float)i * 15 + hf(i, 2, 5) * 8, x = hf(i, 3, 5) * 500 - 60;
        float w = 140 + hf(i, 4, 5) * 220, h = 2 + (float)i * .6f;
        ink_clear_path(P);
        sm_oval(P, x + w / 2, y, w / 2, h);
        ink_gradient g = sm_rad(x + w / 2, y, w / 2, h, 0, -.5f);
        sm_stop(&g, 0, 0x803d2c22); sm_stop(&g, 1, 0x003d2c22);
        sm_shade(c, P, NULL, &g);
    }
    for (int i = 0; i < 160; i++) {                     /* flecks of ice */
        float x = hf(i, 1, 19) * SW, y = 258 + hf(i, 2, 19) * hf(i, 2, 19) * 140, r = .4f + hf(i, 3, 19) * (y - 250) / 90;
        ink_clear_path(P);
        sm_oval(P, x, y, r * 2.2f, r * .5f);
        ink_fill_path(c, P, hf(i, 4, 19) < .6f ? 0x30c9d3dc : 0x40202024);
    }
    ink_clear_path(P);                                  /* the haze where the hills meet the ground */
    sm_oval(P, SW / 2, 252, SW * .7f, 12);
    ink_gradient hz = sm_rad(SW / 2, 252, SW * .7f, 12, 0, 0);
    sm_stop(&hz, 0, 0x80e8954a); sm_stop(&hz, .6f, 0x40e8954a); sm_stop(&hz, 1, 0x00e8954a);
    sm_shade(c, P, NULL, &hz);
    ti_ridge(c, -4, 350, 270, 22, 30, 9, near, 2);    /* the near ridge, behind the lake */
    /* the methane lake, with the sky and Saturn in it */
    ink_clear_path(R);
    ink_move_to(R, -10, 272);
    ink_cubic_to(R, 60, 262, 220, 264, 300, 276);
    ink_cubic_to(R, 330, 284, 300, 300, 230, 304);
    ink_cubic_to(R, 140, 310, 40, 306, -10, 300);
    ink_close(R);
    ink_clear_path(Q);
    ink_stroke(Q, R, 3, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
    ink_fill_path(c, Q, 0x804b4640);
    static const u32 lake[] = { 0xffb0642e, 0xff6a3a1e, 0xff2a1c16, 0xff10141a };
    ti_down(c, R, 266, 306, lake, 4);
    ink_clear_path(P);
    sm_oval(P, TI_SAT_X, 283, 40, 9);
    ink_gradient s = sm_rad(TI_SAT_X, 283, 40, 9, 0, 0);
    sm_stop(&s, 0, 0xa0f0d29a); sm_stop(&s, .6f, 0x40d8b070); sm_stop(&s, 1, 0x00c8a060);
    sm_shade(c, P, R, &s);
    for (int i = 0; i < 7; i++) {                       /* ripples */
        float y = 274 + (float)i * 4.5f, x = 30 + hf(i, 9, 2) * 220;
        sm_line(c, R, x, y, x + 20 + hf(i, 8, 2) * 40, y, .5f, 0x30ffd8a8);
    }
    /* the landing pad, painted on the ice */
    ink_clear_path(P);
    sm_oval(P, TI_LAND_X, TI_LAND_Y + 1, 46, 7);
    ink_fill_path(c, P, 0x30101418);
    ink_clear_path(Q); ink_clear_path(R);
    sm_oval(Q, TI_LAND_X, TI_LAND_Y + 1, 40, 6);
    ink_stroke(R, Q, .8f, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
    ink_fill_path(c, R, 0x70f5821f);
    /* rocks */
    for (int i = 0; i < 12; i++) {
        float x = 300 + hf(i, 1, 7) * 330, y = 318 + hf(i, 2, 7) * 0;
        x = i < 6 ? 20 + hf(i, 1, 7) * 260 : x;
        y = i < 6 ? 312 + hf(i, 3, 7) * 10 : 282 + hf(i, 3, 7) * 28;
        if (x > TI_LAND_X - 60 && x < TI_LAND_X + 60 && y < 312)
            continue;
        float r = 1.2f + hf(i, 4, 7) * 2.6f;
        sm_shadow(c, x + r * .6f, y + r * .7f, r * 1.4f, r * .5f);
        ink_clear_path(P);
        sm_oval(P, x, y, r * 1.2f, r * .75f);
        ink_gradient g = sm_rad(x, y, r * 1.2f, r * .75f, -.4f, -.6f);
        sm_stop(&g, 0, INK_HEX(0xb8b2ac)); sm_stop(&g, .6f, INK_HEX(0x6d6a6c)); sm_stop(&g, 1, INK_HEX(0x2e2a2a));
        sm_shade(c, P, NULL, &g);
    }
    /* the log's panel */
    sm_box_shadow(c, 14, TI_LOG_Y, SW - 28, SH - TI_LOG_Y - 6, 5);
    ink_clear_path(P);
    ink_add_round_rect(P, 14, TI_LOG_Y, SW - 28, SH - TI_LOG_Y - 6, 5);
    ink_gradient g = sm_lin(0, TI_LOG_Y, 0, SH - 6);
    sm_stop(&g, 0, 0xd81c1410); sm_stop(&g, 1, 0xe80c0806);
    sm_shade(c, P, NULL, &g);
    ink_clear_path(Q); ink_clear_path(R);
    ink_add_round_rect(Q, 14.5f, TI_LOG_Y + .5f, SW - 29, SH - TI_LOG_Y - 7, 4.5f);
    ink_stroke(R, Q, .6f, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
    ink_fill_path(c, R, 0x80f5821f);
    ink_rect(c, 24, TI_LOG_Y + 13, SW - 48, .5f, 0x50f5821f);
}

/* ---- The pieces ---- */

static void ti_ship(ink_canvas *c, u32 arg)
{
    (void)arg;
    /* legs and feet, behind the hull */
    for (int k = -1; k <= 1; k += 2) {
        float hx = 32 + (float)k * 15, fx = 32 + (float)k * 27;
        sm_line(c, NULL, hx, 25, fx, 40, 2.2f, INK_HEX(0x3a3f46));
        sm_line(c, NULL, hx, 25, fx, 40, 1.0f, INK_HEX(0x8a929c));
        sm_line(c, NULL, 32 + (float)k * 9, 28, fx, 40, 1.0f, INK_HEX(0x4a5058));
        sm_box(c, fx - 3.5f, 39.5f, 7, 2, 1, 0xb7bec7, 0x4a5058);
    }
    /* the engine bells */
    for (int k = -1; k <= 1; k += 2) {
        float ex = 32 + (float)k * 8;
        ink_clear_path(P);
        ink_move_to(P, ex - 2.5f, 28); ink_line_to(P, ex + 2.5f, 28);
        ink_line_to(P, ex + 4.2f, 36); ink_line_to(P, ex - 4.2f, 36); ink_close(P);
        ink_gradient g = sm_lin(ex - 4, 0, ex + 4, 0);
        sm_stop(&g, 0, INK_HEX(0x9aa2ac)); sm_stop(&g, .5f, INK_HEX(0x5f6b78)); sm_stop(&g, 1, INK_HEX(0x2a2e34));
        sm_shade(c, P, NULL, &g);
        ink_clear_path(P);
        sm_oval(P, ex, 36, 4.2f, 1.2f);
        ink_fill_path(c, P, INK_HEX(0x2a1408));
    }
    /* the hull: a wide lower lens and a deck on top, lit from the top left */
    ink_clear_path(P);
    sm_oval(P, 32, 25, 27, 7.5f);
    ink_gradient g = sm_rad(32, 25, 27, 7.5f, -.3f, -.7f);
    sm_stop(&g, 0, INK_HEX(0xd8d1c2)); sm_stop(&g, .6f, INK_HEX(0x9e978a)); sm_stop(&g, 1, INK_HEX(0x4a463f));
    sm_shade(c, P, NULL, &g);
    sm_box(c, 12, 13, 40, 13, 6, 0xf6f1e6, 0xa49d90);
    ink_clear_path(R);
    ink_add_round_rect(R, 12, 13, 40, 13, 6);
    ink_clear_path(P);
    ink_add_rect(P, 0, 19.5f, 64, 3);
    ink_fill_within(c, P, R, INK_HEX(0xf5821f));
    ink_clear_path(P);
    ink_add_rect(P, 0, 22, 64, .7f);
    ink_fill_within(c, P, R, INK_HEX(0xa8500e));
    for (int i = 0; i < 5; i++) {                        /* the windows, dark until it lands */
        float wx = 21 + (float)i * 5.5f;
        ink_clear_path(P);
        sm_oval(P, wx, 16.6f, 1.5f, 1.1f);
        ink_fill_path(c, P, INK_HEX(0x26303a));
        ink_clear_path(P);
        sm_oval(P, wx - .4f, 16.2f, .5f, .3f);
        ink_fill_path(c, P, 0x90ffffff);
    }
    /* the bridge's dome, and the mast for the beacon */
    sm_line(c, NULL, 41, 13, 45, 4.5f, .7f, INK_HEX(0x5f6b78));
    sm_box(c, 25, 10.5f, 14, 4, 2, 0xe8e2d4, 0x8a8478);
    ink_clear_path(P);
    sm_oval(P, 32, 11, 5.2f, 5.2f);
    ink_clear_path(Q);
    ink_add_rect(Q, 20, 0, 24, 11.5f);
    ink_gradient d = sm_rad(32, 11, 5.2f, 5.2f, -.4f, -.5f);
    sm_stop(&d, 0, INK_HEX(0xe8fbff)); sm_stop(&d, .4f, INK_HEX(0x6cc0e0)); sm_stop(&d, 1, INK_HEX(0x1d4a63));
    sm_shade(c, P, Q, &d);
    /* side thrusters */
    sm_ball(c, 6.5f, 24, 3.4f, 0xe8eef2, 0x9aa2ac, 0x3a3f46);
    sm_ball(c, 57.5f, 24, 3.4f, 0xe8eef2, 0x9aa2ac, 0x3a3f46);
}
/* The engine's flame, hanging from the top middle. */
static void ti_flame(ink_canvas *c, u32 arg)
{
    (void)arg;
    ink_clear_path(P);
    ink_move_to(P, 2, 1);
    ink_cubic_to(P, 2, 10, 6, 22, 7, 33);
    ink_cubic_to(P, 8, 22, 12, 10, 12, 1);
    ink_close(P);
    ink_gradient g = sm_rad(7, 1, 6, 30, 0, -.9f);
    sm_stop(&g, 0, INK_HEX(0xfffbe8)); sm_stop(&g, .18f, INK_HEX(0xffe08a)); sm_stop(&g, .45f, 0xe8fdb827);
    sm_stop(&g, .75f, 0x80f5821f); sm_stop(&g, 1, 0x00f5821f);
    sm_shade(c, P, NULL, &g);
}
static void ti_glow(ink_canvas *c, u32 rgb) { sm_glow(c, ink_width(c) / 2, ink_height(c) / 2, ink_width(c) / 2, rgb, 1); }
static void ti_dust(ink_canvas *c, u32 arg)
{
    (void)arg;
    ink_clear_path(P);
    sm_oval(P, 8, 8, 8, 8);
    ink_gradient g = sm_rad(8, 8, 8, 8, -.2f, -.3f);
    sm_stop(&g, 0, 0xf0efe0c8); sm_stop(&g, .5f, 0xa0d8c0a0); sm_stop(&g, 1, 0x00d8c0a0);
    sm_shade(c, P, NULL, &g);
}
static void ti_shadow(ink_canvas *c, u32 arg) { (void)arg; sm_shadow(c, 20, 5, 20, 5); }
static void ti_haze(ink_canvas *c, u32 arg)
{
    (void)arg;
    ink_clear_path(P);
    sm_oval(P, 60, 9, 60, 9);
    ink_gradient g = sm_rad(60, 9, 60, 9, 0, 0);
    sm_stop(&g, 0, 0x70ffd2a0); sm_stop(&g, .5f, 0x38ffc890); sm_stop(&g, 1, 0x00ffc890);
    sm_shade(c, P, NULL, &g);
}

/* The logo: OCEANUS in Ada.64, gold running down to orange, on a soft
 * glow and a shadow, with A COLONY ON TITAN spaced out underneath. */
enum { TI_LOGO_W = 240, TI_LOGO_H = 74 };
static const float ti_logo_size = 50, ti_sub_size = 11;
static float ti_spaced(ink_canvas *c, float x, float y, const char *s, ink_colour col, bool measure)
{
    for (; *s; s++) {
        char ch[2] = { *s, 0 };
        if (!measure)
            ink_text(c, ti_font, ti_sub_size, x, y, ch, col);
        x += ink_text_width(ti_font, ti_sub_size, ch) + 2.4f;
    }
    return x;
}
static void ti_logo(ink_canvas *c, u32 arg)
{
    (void)arg;
    const char *name = "OCEANUS", *sub = "A COLONY ON TITAN";
    float tw = ink_text_width(ti_font, ti_logo_size, name), x = (TI_LOGO_W - tw) / 2, base = 46;
    for (int r = 2; r >= 1; r--)                        /* the glow */
        for (int i = 0; i < 12; i++) {
            float a = (float)i * (float)M_PI / 6;
            ink_text(c, ti_font, ti_logo_size, x + cosf(a) * 2.2f * (float)r, base + sinf(a) * 2.2f * (float)r,
                     name, r == 2 ? 0x0cf5821f : 0x18fdb827);
        }
    ink_text(c, ti_font, ti_logo_size, x + 1.4f, base + 2, name, 0xc0170904);
    /* the face: drawn white on its own, then coloured by height */
    int w = c->width, h = c->height;
    u32 *face = calloc((usize)w * (usize)h, sizeof(u32));
    if (face) {
        ink_canvas f;
        ink_canvas_init(&f, face, w, h, w, c->scale);
        ink_text(&f, ti_font, ti_logo_size, x, base, name, 0xffffffff);
        float top = (base - ti_logo_size * .72f) * (float)c->scale, bot = base * (float)c->scale;
        for (int y = 0; y < h; y++) {
            float k = ((float)y - top) / (bot - top);
            k = k < 0 ? 0 : k > 1 ? 1 : k;
            u32 r, g, b;                                 /* pale gold, gold, orange */
            if (k < .5f) { float m = k * 2; r = 255; g = (u32)(243 - m * (243 - 184)); b = (u32)(200 - m * (200 - 39)); }
            else { float m = (k - .5f) * 2; r = (u32)(253 - m * 18); g = (u32)(184 - m * 78); b = (u32)(39 - m * 19); }
            if (k > .46f && k < .52f) { r = 255; g = 250; b = 228; }   /* a bright line across */
            for (int xx = 0; xx < w; xx++) {
                u32 a = face[(usize)y * w + xx] >> 24;
                if (!a)
                    continue;
                u32 *d = &c->pixels[(usize)y * c->stride + xx], ia = 255 - a, o = *d;
                *d = (a + (o >> 24) * ia / 255) << 24 | (r * a / 255 + ((o >> 16) & 255) * ia / 255) << 16 |
                     (g * a / 255 + ((o >> 8) & 255) * ia / 255) << 8 | (b * a / 255 + (o & 255) * ia / 255);
            }
        }
        free(face);
    }
    float sw = ti_spaced(c, 0, 0, sub, 0, true) - 2.4f, sx = (TI_LOGO_W - sw) / 2, sy = 66;
    ti_spaced(c, sx + .8f, sy + 1, sub, 0xc0170904, false);
    ti_spaced(c, sx, sy, sub, INK_HEX(0xf6e2bd), false);
    for (int k = -1; k <= 1; k += 2) {                   /* rules either side, fading out */
        float x0 = k < 0 ? 8 : sx + sw + 8, x1 = k < 0 ? sx - 8 : TI_LOGO_W - 8;
        ink_clear_path(P);
        ink_add_rect(P, x0, sy - 4, x1 - x0, .7f);
        ink_gradient g = sm_lin(x0, 0, x1, 0);
        sm_stop(&g, 0, k < 0 ? 0x00f5821f : 0xc0f5821f); sm_stop(&g, 1, k < 0 ? 0xc0f5821f : 0x00f5821f);
        sm_shade(c, P, NULL, &g);
    }
}

/* ---- Keeping them ---- */

typedef void (*ti_painter)(ink_canvas *c, u32 arg);
static bool ti_make(struct smooth *s, int w, int h, int fine, ti_painter paint, u32 arg)
{
    sm_forget(s);
    s->w = w * D * fine;
    s->h = h * D * fine;
    s->px = calloc((usize)s->w * (usize)s->h, sizeof(u32));
    if (!s->px)
        return false;
    ink_canvas c;
    ink_canvas_init(&c, s->px, s->w, s->h, s->w, D * fine);
    paint(&c, arg);
    s->dpp = D;
    s->gk_gen = 0;
    return true;
}

/* Draw everything for this size, if it isn't already. */
static void ti_ready(void)
{
    if (ti_bg.dpp == D)
        return;
    sm_init();
    if (!ti_font_tried) {
        ti_font_tried = true;
        struct gs_volume_info volume;
        char path[240], why[80];
        gs_volume(&volume);
        snprintf(path, sizeof path, "/%s/System/Fonts/Ada.64", volume.name);
        ti_font = ink_open_font(path, why, sizeof why);
    }
    ti_make(&ti_bg, SW, SH, 1, ti_backdrop, 0);
    static const struct { int w, h; ti_painter p; u32 arg; } piece[TI_PIECES] = {
        [TI_SHIP] = { 64, 43, ti_ship, 0 },        [TI_FLAME] = { 14, 34, ti_flame, 0 },
        [TI_FIRE] = { 40, 40, ti_glow, 0xffa040 }, [TI_LAMP] = { 40, 40, ti_glow, 0xffe2a0 },
        [TI_BEACON] = { 40, 40, ti_glow, 0xff4a2a }, [TI_DUST] = { 16, 16, ti_dust, 0 },
        [TI_SHADOW] = { 40, 10, ti_shadow, 0 },    [TI_HAZE] = { 120, 18, ti_haze, 0 },
        [TI_GLINT] = { 8, 8, ti_glow, 0xfff0d0 }, [TI_LOGO] = { TI_LOGO_W, TI_LOGO_H, ti_logo, 0 },
    };
    for (int i = 0; i < TI_PIECES; i++) {
        ti_fine[i] = i == TI_SHIP || i == TI_FLAME ? 2 : 1;
        if (i != TI_LOGO || ti_font)
            ti_make(&ti_piece[i], piece[i].w, piece[i].h, ti_fine[i], piece[i].p, piece[i].arg);
    }
}

/* Let it all go: the game has started. */
static void title_forget(void)
{
    sm_forget(&ti_bg);
    for (int i = 0; i < TI_PIECES; i++)
        sm_forget(&ti_piece[i]);
    if (ti_font)
        ink_dispose_font(ti_font);
    ti_font = NULL;
}

/* ---- Each frame ---- */

/* The backdrop onto the dots in use, solid, clipped. */
static void ti_copy_bg(void)
{
    if (!ti_bg.px)
        return;
    int w = ti_bg.w < dots_w - ox ? ti_bg.w : dots_w - ox, h = ti_bg.h < dots_h - oy ? ti_bg.h : dots_h - oy;
    for (int y = 0; y < h; y++)
        memcpy(dots + (usize)(oy + y) * dots_stride + ox, ti_bg.px + (usize)y * ti_bg.w, (usize)w * 4);
}

/* A piece centred on point (cx, cy), stretched sx by sy, faded `op`:
 * from the GPU in a GPU frame, otherwise (or with no room there) by
 * copying its dots. */
static void ti_put(int k, float cx, float cy, float sx, float sy, float op)
{
    const struct smooth *s = &ti_piece[k];
    if (!s->px || s->dpp != D || op <= .004f)
        return;
    if (op > 1)
        op = 1;
    float fw = (float)s->w * sx / (float)ti_fine[k], fh = (float)s->h * sy / (float)ti_fine[k];
    int x = (int)floorf((float)ox + cx * (float)D - fw / 2 + .5f), y = (int)floorf((float)oy + cy * (float)D - fh / 2 + .5f);
    int w = (int)(fw + .5f), h = (int)(fh + .5f);
    if (w < 1 || h < 1)
        return;
    if (ti_gpu) {
        const foundry_kept *g = sm_on_gpu(s);
        if (g) {
            struct gs_rect to = { (u32)x, (u32)y, (u32)w, (u32)h };
            foundry_smooth(w != s->w || h != s->h);
            foundry_draw_kept(g, &to, op);
            return;
        }
    }
    int lx = x > cx0 ? x : cx0, ly = y > cy0 ? y : cy0, hx = x + w < cx1 ? x + w : cx1, hy = y + h < cy1 ? y + h : cy1;
    if (lx < 0) lx = 0;
    if (ly < 0) ly = 0;
    if (hx > dots_w) hx = dots_w;
    if (hy > dots_h) hy = dots_h;
    if (lx >= hx || ly >= hy)
        return;
    if (ti_gpu) {                                         /* into the ui layer: say where */
        if (lx < ti_spill[0]) ti_spill[0] = lx;
        if (ly < ti_spill[1]) ti_spill[1] = ly;
        if (hx > ti_spill[2]) ti_spill[2] = hx;
        if (hy > ti_spill[3]) ti_spill[3] = hy;
    }
    u32 fade = (u32)(op * 256 + .5f);
    for (int j = ly; j < hy; j++) {
        const u32 *src = s->px + (usize)((j - y) * s->h / h) * s->w;
        u32 *dst = dots + (usize)j * dots_stride;
        for (int i = lx; i < hx; i++) {
            u32 sc = src[(i - x) * s->w / w], a = (sc >> 24) * fade >> 8;
            if (!a)
                continue;
            u32 d = dst[i], ia = 255 - a, o = a + (d >> 24) * ia / 255, out = (o > 255 ? 255 : o) << 24;
            for (int sh = 0; sh < 24; sh += 8) {
                u32 v = (((sc >> sh) & 255) * fade >> 8) + ((d >> sh) & 255) * ia / 255;
                out |= (v > 255 ? 255 : v) << sh;
            }
            dst[i] = out;
        }
    }
}

/* Where the ship is at time t: its feet's middle, and 0 to 1 of the way down. */
static float ti_descent(float t, float *x, float *y)
{
    float p = t / TI_DESCENT < 1 ? t / TI_DESCENT : 1, e = 1 - (1 - p) * (1 - p) * (1 - p);
    *y = -70 + e * (TI_LAND_Y + 70);
    *x = TI_LAND_X + sinf(t * 1.3f) * 4 * (1 - e) - (1 - e) * 60;
    return p;
}

/* The pieces, in order, at the title's time. */
static void ti_pieces(float t)
{
    for (int i = 0; i < 6; i++) {                         /* haze drifting across the sky */
        float speed = 4 + hf(i, 1, 11) * 6, span = SW + 260;
        float x = hf(i, 2, 11) * span + t * speed;
        x = x - floorf(x / span) * span - 130;
        float y = 34 + (float)i * 30 + hf(i, 3, 11) * 14;
        float op = (.28f + .2f * hf(i, 4, 11)) * (.75f + .25f * sinf(t * .4f + (float)i));
        ti_put(TI_HAZE, x, y, 1.4f + hf(i, 5, 11), 1 + hf(i, 6, 11) * .6f, op);
    }
    for (int i = 0; i < 9; i++) {                         /* glints on the lake */
        float s = sinf(t * (1.1f + hf(i, 1, 13)) + (float)i * 2.3f);
        float op = s > 0 ? s * s * s * s : 0;
        ti_put(TI_GLINT, 30 + hf(i, 2, 13) * 250, 276 + hf(i, 3, 13) * 22, 1, .5f, op * .9f);
    }
    float sx, sy, p = ti_descent(t, &sx, &sy);
    float alt = (float)TI_LAND_Y - sy, near = 1 - (alt > 240 ? 240 : alt) / 240;
    float burn = p < 1 ? 1 : 1 - (t - TI_DESCENT) / .5f;  /* the engines: on, then off once it's down */
    if (burn < 0) burn = 0;
    float lit = (t - TI_DESCENT - .4f) / .8f;             /* the lights come on after */
    lit = lit < 0 ? 0 : lit > 1 ? 1 : lit;
    ti_put(TI_SHADOW, sx, TI_LAND_Y + 1, 1.1f + near * .5f, 1 + near * .4f, near * near * .95f);
    ti_put(TI_FIRE, sx, TI_LAND_Y, 4 * (.6f + near * .5f), .5f + near * .3f, burn * near * .9f);
    ti_put(TI_LAMP, TI_LAND_X, TI_LAND_Y + 1, 3.2f, .55f, lit * .5f);
    for (int i = 0; i < 16; i++) {                        /* dust thrown out as it comes down */
        float born = 4.4f + (float)i * .2f, age = (t - born) / 1.9f;
        if (age < 0 || age > 1)
            continue;
        float dir = (i & 1) ? 1 : -1, v = 30 + hf(i, 1, 17) * 30;
        float dx = dir * v * age * (1.6f - age * .6f), dy = -age * (4 + hf(i, 2, 17) * 8);
        float sc = 1 + age * 2.4f;
        ti_put(TI_DUST, sx + dir * 20 + dx, TI_LAND_Y - 3 + dy, sc * 1.6f, sc * 1.1f, (1 - age) * .9f);
    }
    /* points on the ship's picture (64 by 43, feet at the bottom) */
#define SHX(x) (sx + ((x) - 32) * TI_SHIP_K)
#define SHY(y) (sy + ((y) - 43) * TI_SHIP_K)
    float flick = .85f + .15f * sinf(t * 47) + .1f * sinf(t * 31 + 1);
    for (int k = -1; k <= 1; k += 2) {                   /* the flames, under the bells: they stop at the ground */
        float fx = SHX(32 + (float)k * 8), fy = SHY(36);
        float len = (1.1f + .5f * near) * flick, room = ((float)TI_LAND_Y + 2 - fy) / (34 * TI_SHIP_K);
        if (len > room)
            len = room;
        ti_put(TI_FLAME, fx, fy + 17 * TI_SHIP_K * len, TI_SHIP_K, TI_SHIP_K * len, burn);
        ti_put(TI_FIRE, fx, fy + 6, .6f, .8f, burn * .8f);
    }
    ti_put(TI_SHIP, sx, SHY(43 / 2.0f), TI_SHIP_K, TI_SHIP_K, 1);
    for (int i = 0; i < 5; i++)                           /* its windows, once it's down */
        ti_put(TI_LAMP, SHX(21 + (float)i * 5.5f), SHY(16.6f), .16f, .12f,
               lit * (.85f + .15f * sinf(t * 2 + (float)i)));
    bool on = t - floorf(t / 1.2f) * 1.2f < .3f;          /* the beacon on the mast */
    ti_put(TI_BEACON, SHX(45), SHY(4.5f), on ? .4f : .25f, on ? .4f : .25f, p < 1 ? .5f : on ? 1 : .25f);
#undef SHX
#undef SHY
    float l = (t - .6f) / 1.6f;                           /* the logo fades in, rising */
    l = l < 0 ? 0 : l > 1 ? 1 : l;
    if (ti_piece[TI_LOGO].px)
        ti_put(TI_LOGO, 442, 58 + (1 - l) * (1 - l) * 8, 1, 1, l);
}

/* The log's words (pixel letters, as in the game): typed out line by
 * line, with the height above the ground, then the prompt. */
static void ti_cursor(int x, int y);
static void ti_words(float t)
{
    float sx, sy, p = ti_descent(t, &sx, &sy);
    words(26, TI_LOG_Y + 5, "SHIP'S LOG - OCEANUS", 1, RGB(0xf5821f));
    char s[40];
    float shown = (t - .6f) / 1.1f;
    bool typed = shown > 6.5f;
    if (p < 1) {
        int m = (int)(((float)TI_LAND_Y - sy) * 8);
        snprintf(s, sizeof s, "ALTITUDE %d M", m < 0 ? 0 : m);
        words(SW - 26 - words_width(s, 1), TI_LOG_Y + 5, s, 1, RGB(0xfdb827));
    } else if (!typed || (title_ms / 500) % 2)
        words(SW - 26 - words_width(typed ? "CLICK OR PRESS SPACE TO BEGIN" : "TOUCHDOWN", 1), TI_LOG_Y + 5,
              typed ? "CLICK OR PRESS SPACE TO BEGIN" : "TOUCHDOWN", 1, RGB(typed ? 0xffe0a0 : 0x7fd67f));
    for (int i = 0; i < 6; i++) {
        if (shown < (float)i)
            continue;
        char line[64];
        int n = (int)((shown - (float)i) * 48), len = (int)strlen(story[i]);
        strlcpy(line, story[i], (usize)(n + 1 < (int)sizeof line ? n + 1 : (int)sizeof line));
        int y = TI_LOG_Y + 20 + i * 11;
        int x = words(26, y, line, 1, RGB(i >= 4 ? 0xfdb827 : 0xefe6d8));
        if (n < len)
            tb_cursor_typed();                           /* the log is typing: lit */
        if (n < len || (i == 5 && tb_cursor_lit()))
            ti_cursor(x + 1, y);
    }
}

/* GS/OS's text cursor (toolbox-spec, "The text cursor") in the log's own
 * letters: the Apple IIe's checkerboard, a letter's 5 by 7, every other
 * dot, in the log's orange. It blinks in step with every other cursor
 * (tb_cursor_lit). */
static void ti_cursor(int x, int y)
{
    for (int i = 0; i < 35; i++)
        if ((i % 5 + i / 5) % 2 == 0)
            fill(x + i % 5, y + i / 5, 1, 1, RGBA(0xf5821f, 0xc0));
}

/* The title with Ink, straight onto the dots. */
static void draw_title(void)
{
    ti_gpu = false;
    ti_ready();
    float t = (float)title_ms / 1000.0f;
    ti_copy_bg();
    ti_pieces(t);
    ti_words(t);
}
