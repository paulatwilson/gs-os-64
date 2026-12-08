/* Oceanus: the buildings, drawn smooth by Ink.
 *
 * Each building is drawn in game points at (x, y), the top left of its
 * footprint (16 points a tile), lit from the top left, in the design
 * pack's colours. Drawing a building with Ink takes dozens of shapes, so
 * each kind is drawn once for the current size, kept as dots, and copied
 * onto the map each frame (sm_blit). It's drawn again only when the
 * size changes (the window's zoom or the map's).
 *
 * The moving parts (turbine blades, flames, glows, dust, a leak's gas) are
 * drawn live, straight onto the map, each frame (sm_live); with the
 * GPU, they're kept pictures it moves, turns and fades (sm_live_gpu).
 *
 * Ink mixes into a see-through canvas as "premultiplied" colour (each
 * dot's colour already scaled by how solid it is), so copying a kept
 * picture is: new = picture + old * (1 - picture's alpha). */

static ink_path *P, *Q, *R;          /* scratch paths */

static void sm_init(void)
{
    if (!P) { P = ink_new_path(); Q = ink_new_path(); R = ink_new_path(); }
}

/* ---- Drawing helpers ---- */

static void sm_oval(ink_path *p, float cx, float cy, float rx, float ry)
{
    const float k = 0.5523f;
    ink_move_to(p, cx + rx, cy);
    ink_cubic_to(p, cx + rx, cy + ry * k, cx + rx * k, cy + ry, cx, cy + ry);
    ink_cubic_to(p, cx - rx * k, cy + ry, cx - rx, cy + ry * k, cx - rx, cy);
    ink_cubic_to(p, cx - rx, cy - ry * k, cx - rx * k, cy - ry, cx, cy - ry);
    ink_cubic_to(p, cx + rx * k, cy - ry, cx + rx, cy - ry * k, cx + rx, cy);
    ink_close(p);
}
/* A gradient along the line (x0, y0) to (x1, y1). */
static ink_gradient sm_lin(float x0, float y0, float x1, float y1)
{
    ink_gradient g = {0};
    g.a = x1 - x0; g.b = y1 - y0; g.c = -(y1 - y0); g.d = x1 - x0; g.e = x0; g.f = y0;
    return g;
}
/* A round one, rx by ry, lit from (fx, fy): -1 to 1 of the radius. */
static ink_gradient sm_rad(float cx, float cy, float rx, float ry, float fx, float fy)
{
    ink_gradient g = {0};
    g.radial = true; g.a = rx; g.d = ry; g.e = cx; g.f = cy; g.fx = fx; g.fy = fy;
    return g;
}
static void sm_stop(ink_gradient *g, float at, ink_colour c)
{
    if (g->stops < INK_MAX_STOPS) { g->offset[g->stops] = at; g->colour[g->stops++] = c; }
}
static void sm_shade(ink_canvas *c, const ink_path *shape, const ink_path *within, ink_gradient *g)
{
    const ink_path *w[1] = {within};
    ink_fill_gradient(c, shape, w, within ? 1 : 0, g, 1);
}
static void sm_fill(ink_canvas *c, const ink_path *shape, const ink_path *within, ink_colour col)
{
    if (within) ink_fill_within(c, shape, within, col); else ink_fill_path(c, shape, col);
}
static void sm_line(ink_canvas *c, const ink_path *within, float x0, float y0, float x1, float y1, float w,
                    ink_colour col)
{
    ink_clear_path(Q); ink_clear_path(R);
    ink_move_to(Q, x0, y0); ink_line_to(Q, x1, y1);
    ink_stroke(R, Q, w, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
    sm_fill(c, R, within, col);
}
static void sm_ring(ink_canvas *c, float cx, float cy, float r, float w, ink_colour col)
{
    ink_clear_path(Q); ink_clear_path(R);
    sm_oval(Q, cx, cy, r, r);
    ink_stroke(R, Q, w, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
    ink_fill_path(c, R, col);
}
/* A soft shadow on the ground: an oval that fades at its edge. */
static void sm_shadow(ink_canvas *c, float cx, float cy, float rx, float ry)
{
    ink_clear_path(P);
    sm_oval(P, cx, cy, rx, ry);
    ink_gradient g = sm_rad(cx, cy, rx, ry, 0, 0);
    sm_stop(&g, 0, 0x70000000); sm_stop(&g, .55f, 0x58000000); sm_stop(&g, 1, 0);
    sm_shade(c, P, NULL, &g);
}
/* A lamp's glow: brightest in the middle, fading to nothing at radius r. */
static void sm_glow(ink_canvas *c, float cx, float cy, float r, u32 rgb, float alpha)
{
    if (alpha <= 0 || r <= 0)
        return;
    u32 a = (u32)((alpha > 1 ? 1 : alpha) * 255);
    ink_clear_path(P);
    sm_oval(P, cx, cy, r, r);
    ink_gradient g = sm_rad(cx, cy, r, r, 0, 0);
    sm_stop(&g, 0, a << 24 | rgb);
    sm_stop(&g, .35f, (a * 3 / 5) << 24 | rgb);
    sm_stop(&g, .7f, (a / 5) << 24 | rgb);
    sm_stop(&g, 1, rgb);
    sm_shade(c, P, NULL, &g);
}
/* The same for something square: rounded boxes, each a little bigger and fainter. */
static void sm_box_shadow(ink_canvas *c, float x, float y, float w, float h, float r)
{
    for (int i = 0; i < 4; i++) {
        float g = (float)i * .55f;
        ink_clear_path(P);
        ink_add_round_rect(P, x + 1.4f - g, y + 1.6f - g, w + g * 2, h + g * 2, r + g);
        ink_fill_path(c, P, 0x1e000000);
    }
}
/* A lit ball: light at the top left, dark at the bottom right. */
static void sm_ball(ink_canvas *c, float cx, float cy, float r, u32 light, u32 mid, u32 dark)
{
    ink_clear_path(P);
    sm_oval(P, cx, cy, r, r);
    ink_gradient g = sm_rad(cx, cy, r, r, -.42f, -.48f);
    sm_stop(&g, 0, INK_HEX(light)); sm_stop(&g, .55f, INK_HEX(mid)); sm_stop(&g, 1, INK_HEX(dark));
    sm_shade(c, P, NULL, &g);
}
/* A rounded box with a gradient from the top left to the bottom right. */
static void sm_box(ink_canvas *c, float x, float y, float w, float h, float r, u32 light, u32 dark)
{
    ink_clear_path(P);
    ink_add_round_rect(P, x, y, w, h, r);
    ink_gradient g = sm_lin(x, y, x + w * .6f, y + h);
    sm_stop(&g, 0, INK_HEX(light)); sm_stop(&g, 1, INK_HEX(dark));
    sm_shade(c, P, NULL, &g);
}
/* A metal deck: a bevelled plate that most small buildings stand on. */
static void sm_plate(ink_canvas *c, float x, float y, float w, float h)
{
    sm_box_shadow(c, x + 1, y + 1, w - 2, h - 2, 2);
    sm_box(c, x + 1, y + 1, w - 2, h - 2, 2, 0x7a828c, 0x353a41);
    sm_box(c, x + 1.8f, y + 1.8f, w - 3.6f, h - 3.6f, 1.4f, 0x5a616b, 0x434951);
}
/* A rivet or a bolt head. */
static void sm_bolt(ink_canvas *c, float x, float y)
{
    sm_ball(c, x, y, .55f, 0xc9d3dc, 0x8a929c, 0x3a3f46);
}

/* ---- The buildings ---- */

static void sm_hull(ink_canvas *c, float x, float y)
{
    sm_shadow(c, x + 26, y + 18, 23, 11);
    static const float leg[4][4] = {{13, 12, 6.5f, 4}, {35, 12, 41.5f, 4}, {13, 20, 6.5f, 28}, {35, 20, 41.5f, 28}};
    for (int i = 0; i < 4; i++) {                    /* four legs */
        sm_line(c, NULL, x + leg[i][0] + .4f, y + leg[i][1] + .6f, x + leg[i][2] + .4f, y + leg[i][3] + .6f, 1.6f,
                0x50000000);
        sm_line(c, NULL, x + leg[i][0], y + leg[i][1], x + leg[i][2], y + leg[i][3], 1.3f, INK_HEX(0x5a616b));
        sm_line(c, NULL, x + leg[i][0], y + leg[i][1], x + leg[i][2], y + leg[i][3], .45f, INK_HEX(0x9aa3ad));
        ink_clear_path(P);
        sm_oval(P, x + leg[i][2], y + leg[i][3], 2.2f, 1.6f);
        ink_gradient g = sm_rad(x + leg[i][2], y + leg[i][3], 2.2f, 1.6f, -.4f, -.5f);
        sm_stop(&g, 0, INK_HEX(0x9aa3ad)); sm_stop(&g, 1, INK_HEX(0x3a3f46));
        sm_shade(c, P, NULL, &g);
    }
    ink_clear_path(P);                               /* the engine bell */
    ink_move_to(P, x + 6, y + 11.5f);
    ink_quad_to(P, x + 3, y + 10, x + 1.2f, y + 9);
    ink_quad_to(P, x + .2f, y + 16, x + 1.2f, y + 23);
    ink_quad_to(P, x + 3, y + 22, x + 6, y + 20.5f);
    ink_close(P);
    ink_gradient g = sm_lin(x, y + 9, x, y + 23);
    sm_stop(&g, 0, INK_HEX(0x6a717b)); sm_stop(&g, .5f, INK_HEX(0x3a3f46)); sm_stop(&g, 1, INK_HEX(0x1f2328));
    sm_shade(c, P, NULL, &g);
    ink_path *body = ink_new_path();
    if (!body) return;
    ink_add_round_rect(body, x + 4.5f, y + 8.5f, 39.5f, 15, 7.5f);
    g = sm_lin(x, y + 8.5f, x, y + 23.5f);
    sm_stop(&g, 0, INK_HEX(0xfaf5e8)); sm_stop(&g, .3f, INK_HEX(0xe6e0d0)); sm_stop(&g, .7f, INK_HEX(0xc2bbaa));
    sm_stop(&g, 1, INK_HEX(0x837d71));
    sm_shade(c, body, NULL, &g);
    ink_clear_path(P);                               /* the orange band */
    ink_add_rect(P, x + 19.5f, y + 8, 4.5f, 16);
    g = sm_lin(x, y + 8.5f, x, y + 23.5f);
    sm_stop(&g, 0, INK_HEX(0xffc48a)); sm_stop(&g, .35f, INK_HEX(0xf5821f)); sm_stop(&g, 1, INK_HEX(0x9c4708));
    sm_shade(c, P, body, &g);
    sm_line(c, body, x + 12, y + 8, x + 12, y + 24, .35f, 0x38000000);
    sm_line(c, body, x + 31, y + 8, x + 31, y + 24, .35f, 0x38000000);
    sm_line(c, body, x + 24, y + 19.2f, x + 44, y + 19.2f, .3f, 0x28000000);
    for (int i = 0; i < 3; i++) {                    /* windows, lit from inside */
        float wx = x + 26.5f + (float)i * 4.2f, wy = y + 13.6f;
        ink_clear_path(P);
        sm_oval(P, wx + 1.4f, wy + 1.4f, 3.2f, 3);
        ink_gradient h = sm_rad(wx + 1.4f, wy + 1.4f, 3.2f, 3, 0, 0);
        sm_stop(&h, 0, 0x60ffb84a); sm_stop(&h, 1, 0);
        sm_shade(c, P, body, &h);
        ink_clear_path(P);
        ink_add_round_rect(P, wx, wy, 2.8f, 2.8f, 1);
        ink_fill_path(c, P, INK_HEX(0x3a2a1a));
        ink_clear_path(P);
        ink_add_round_rect(P, wx + .35f, wy + .35f, 2.1f, 2.1f, .8f);
        h = sm_rad(wx + 1.1f, wy + 1.1f, 1.6f, 1.6f, -.3f, -.3f);
        sm_stop(&h, 0, INK_HEX(0xffe6b0)); sm_stop(&h, 1, INK_HEX(0xf0a020));
        sm_shade(c, P, NULL, &h);
    }
    ink_clear_path(P);                               /* a gloss along the top */
    ink_add_round_rect(P, x + 8, y + 9.6f, 32, 1.8f, .9f);
    g = sm_lin(x + 8, y, x + 40, y);
    sm_stop(&g, 0, 0); sm_stop(&g, .3f, 0x90ffffff); sm_stop(&g, .8f, 0x50ffffff); sm_stop(&g, 1, 0);
    sm_shade(c, P, body, &g);
    ink_clear_path(P);                               /* the docking port */
    sm_oval(P, x + 41.6f, y + 16, 1.4f, 3.2f);
    ink_fill_path(c, P, INK_HEX(0x4a4f57));
    ink_clear_path(P);
    sm_oval(P, x + 41.9f, y + 16, .8f, 2.4f);
    ink_fill_path(c, P, INK_HEX(0x2a2e33));
    ink_dispose_path(body);
}

static void sm_dome(ink_canvas *c, float x, float y)
{
    float cx = x + 16, cy = y + 16;
    sm_shadow(c, cx + 2.5f, cy + 2.5f, 16, 15.5f);
    ink_clear_path(P);                               /* the rim */
    sm_oval(P, cx, cy, 15.4f, 15.4f);
    ink_gradient g = sm_lin(x + 4, y + 4, x + 28, y + 28);
    sm_stop(&g, 0, INK_HEX(0xb7bec7)); sm_stop(&g, .5f, INK_HEX(0x6a717b)); sm_stop(&g, 1, INK_HEX(0x2f343a));
    sm_shade(c, P, NULL, &g);
    ink_path *glass = ink_new_path();
    if (!glass) return;
    sm_oval(glass, cx, cy, 13.4f, 13.4f);
    g = sm_rad(cx, cy, 13.4f, 13.4f, -.35f, -.4f);
    sm_stop(&g, 0, INK_HEX(0xb4dfec)); sm_stop(&g, .45f, INK_HEX(0x6fa6bb)); sm_stop(&g, .85f, INK_HEX(0x3b6a7c));
    sm_stop(&g, 1, INK_HEX(0x2a4f5e));
    sm_shade(c, glass, NULL, &g);
    ink_clear_path(P);                               /* warm light from the homes inside */
    sm_oval(P, cx, cy, 10, 10);
    g = sm_rad(cx, cy, 10, 10, 0, 0);
    sm_stop(&g, 0, 0xd0ffd27a); sm_stop(&g, .35f, 0x70ffb84a); sm_stop(&g, 1, 0);
    sm_shade(c, P, glass, &g);
    for (int i = -2; i <= 2; i++) {                  /* ribs, like lines on a globe */
        ink_clear_path(Q); ink_clear_path(R);
        if (i == 0) { ink_move_to(Q, cx, cy - 13.4f); ink_line_to(Q, cx, cy + 13.4f); }
        else sm_oval(Q, cx, cy, 13.4f * fabsf((float)i) / 2.6f, 13.4f);
        ink_stroke(R, Q, .55f, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
        ink_fill_within(c, R, glass, 0xb0254652);
    }
    for (int i = -2; i <= 2; i++) {
        float yy = cy + 13.4f * (float)i / 2.6f, hw = sqrtf(13.4f * 13.4f - (yy - cy) * (yy - cy));
        ink_clear_path(Q); ink_clear_path(R);
        ink_move_to(Q, cx - hw, yy);
        ink_quad_to(Q, cx, yy + 2.2f, cx + hw, yy);
        ink_stroke(R, Q, .55f, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
        ink_fill_within(c, R, glass, 0xb0254652);
    }
    ink_clear_path(P);                               /* the lamp at the top */
    sm_oval(P, cx, cy, 3.4f, 3.4f);
    ink_fill_path(c, P, INK_HEX(0x3a3f46));
    ink_clear_path(P);
    sm_oval(P, cx, cy, 2.7f, 2.7f);
    g = sm_rad(cx, cy, 2.7f, 2.7f, -.3f, -.3f);
    sm_stop(&g, 0, INK_HEX(0xfff4d6)); sm_stop(&g, .6f, INK_HEX(0xffc45a)); sm_stop(&g, 1, INK_HEX(0xe08a10));
    sm_shade(c, P, NULL, &g);
    ink_clear_path(P); ink_clear_path(Q);            /* the shine on the glass */
    sm_oval(P, cx - 2.2f, cy - 2.2f, 11.2f, 11.2f);
    sm_oval(Q, cx - .4f, cy - .4f, 11.6f, 11.6f);
    ink_fill_cut(c, P, Q, 0x48ffffff);
    ink_clear_path(P);
    sm_oval(P, cx - 6.5f, cy - 7.5f, 2.4f, 1.3f);
    ink_fill_within(c, P, glass, 0xb0ffffff);
    ink_dispose_path(glass);
}

static void sm_mine(ink_canvas *c, float x, float y)
{
    sm_shadow(c, x + 9, y + 9, 8, 8);
    ink_clear_path(P);                               /* the shaft, into the ice */
    sm_oval(P, x + 8, y + 8, 6.2f, 6.2f);
    ink_gradient g = sm_rad(x + 8, y + 8, 6.2f, 6.2f, .3f, .35f);
    sm_stop(&g, 0, INK_HEX(0x0c0f12)); sm_stop(&g, .7f, INK_HEX(0x1c2228)); sm_stop(&g, 1, INK_HEX(0x4a525c));
    sm_shade(c, P, NULL, &g);
    sm_ring(c, x + 8, y + 8, 6.2f, .8f, INK_HEX(0x3a3f46));
    for (int i = 0; i < 2; i++) {                    /* the gantry: two crossed beams */
        float x0 = i ? x + 1.5f : x + 8, y0 = i ? y + 8 : y + 1.5f, x1 = i ? x + 14.5f : x + 8, y1 = i ? y + 8 : y + 14.5f;
        sm_line(c, NULL, x0 + .5f, y0 + .7f, x1 + .5f, y1 + .7f, 2.4f, 0x50000000);
        sm_line(c, NULL, x0, y0, x1, y1, 2.2f, INK_HEX(0xc98a12));
        sm_line(c, NULL, x0 - (i ? 0 : .3f), y0 - (i ? .3f : 0), x1 - (i ? 0 : .3f), y1 - (i ? .3f : 0), 1.2f,
                INK_HEX(0xfdc84a));
    }
    sm_bolt(c, x + 8, y + 1.6f); sm_bolt(c, x + 8, y + 14.4f); sm_bolt(c, x + 1.6f, y + 8); sm_bolt(c, x + 14.4f, y + 8);
    sm_ball(c, x + 8, y + 8, 2.4f, 0xe8eef2, 0x9aa3ad, 0x4a4f57);     /* the drill head */
    static const float chunk[3][3] = {{2.6f, 2.8f, 1.3f}, {13, 13.2f, 1.1f}, {13.2f, 3, .8f}};
    for (int i = 0; i < 3; i++)                      /* ice brought up */
        sm_ball(c, x + chunk[i][0], y + chunk[i][1], chunk[i][2], 0xffffff, 0xc9d3dc, 0x8a96a1);
}

static void sm_melter(ink_canvas *c, float x, float y)
{
    sm_plate(c, x, y, 16, 16);
    ink_clear_path(P);                               /* the heater */
    ink_add_round_rect(P, x + 11.2f, y + 2.6f, 2.8f, 10.8f, 1.4f);
    ink_gradient g = sm_lin(x + 11.2f, y, x + 14, y);
    sm_stop(&g, 0, INK_HEX(0xf08a5a)); sm_stop(&g, .5f, INK_HEX(0xc4502a)); sm_stop(&g, 1, INK_HEX(0x6a2410));
    sm_shade(c, P, NULL, &g);
    for (int i = 0; i < 4; i++)
        sm_line(c, NULL, x + 11.4f, y + 4.5f + (float)i * 2.4f, x + 13.8f, y + 4.5f + (float)i * 2.4f, .3f, 0x50000000);
    ink_clear_path(Q); ink_clear_path(R);            /* a pipe from the heater to the tank */
    ink_move_to(Q, x + 11.4f, y + 12);
    ink_quad_to(Q, x + 9, y + 13.6f, x + 7, y + 12);
    ink_stroke(R, Q, 1, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
    ink_fill_path(c, R, INK_HEX(0x8a929c));
    sm_ball(c, x + 7, y + 7.6f, 5, 0xc9d3dc, 0x8a929c, 0x3a3f46);      /* the tank */
    ink_clear_path(P);
    sm_oval(P, x + 7, y + 7.6f, 3.9f, 3.9f);
    g = sm_rad(x + 7, y + 7.6f, 3.9f, 3.9f, -.4f, -.4f);
    sm_stop(&g, 0, INK_HEX(0x9be0f4)); sm_stop(&g, .5f, INK_HEX(0x3f9ec0)); sm_stop(&g, 1, INK_HEX(0x1f5a72));
    sm_shade(c, P, NULL, &g);
    ink_clear_path(P);
    sm_oval(P, x + 5.4f, y + 6, 1.3f, .8f);
    ink_fill_path(c, P, 0xb0ffffff);
}

static void sm_splitter(ink_canvas *c, float x, float y)
{
    sm_plate(c, x, y, 16, 16);
    ink_clear_path(P);                               /* the cell between the two gases */
    ink_add_round_rect(P, x + 3, y + 11, 10, 2.6f, 1.3f);
    ink_gradient g = sm_lin(x, y + 11, x, y + 13.6f);
    sm_stop(&g, 0, INK_HEX(0x5a616b)); sm_stop(&g, 1, INK_HEX(0x22262b));
    sm_shade(c, P, NULL, &g);
    sm_box(c, x + 6.6f, y + 10.4f, 2.8f, 3.8f, .8f, 0xffd27a, 0xc98a12);
    sm_line(c, NULL, x + 5, y + 9.6f, x + 5, y + 11, .8f, INK_HEX(0x8a929c));
    sm_line(c, NULL, x + 11, y + 9.6f, x + 11, y + 11, .8f, INK_HEX(0x8a929c));
    sm_shadow(c, x + 5.6f, y + 7, 3.6f, 3.6f);
    sm_shadow(c, x + 11.6f, y + 7, 3.6f, 3.6f);
    sm_ball(c, x + 5, y + 6.4f, 3.2f, 0xffffff, 0xe0e4e8, 0x8a929c);   /* oxygen */
    sm_ball(c, x + 11, y + 6.4f, 3.2f, 0xd6f0ff, 0x7cc3e8, 0x2f6a8e);  /* hydrogen */
}

static void sm_green(ink_canvas *c, float x, float y)
{
    sm_box_shadow(c, x + 1, y + 1, 30, 30, 2.5f);
    ink_clear_path(P);
    ink_add_round_rect(P, x + 1, y + 1, 30, 30, 2.5f);
    ink_gradient g = sm_lin(x, y, x + 32, y + 32);
    sm_stop(&g, 0, INK_HEX(0x8a929c)); sm_stop(&g, .5f, INK_HEX(0x4a4f57)); sm_stop(&g, 1, INK_HEX(0x262a30));
    sm_shade(c, P, NULL, &g);
    ink_path *bed = ink_new_path();
    if (!bed) return;
    ink_add_round_rect(bed, x + 3, y + 3, 26, 26, 1.5f);
    g = sm_rad(x + 16, y + 16, 18, 18, -.2f, -.2f);
    sm_stop(&g, 0, INK_HEX(0xd877c4)); sm_stop(&g, .6f, INK_HEX(0xa04a8e)); sm_stop(&g, 1, INK_HEX(0x6a2c60));
    sm_shade(c, bed, NULL, &g);
    for (int r = 0; r < 5; r++) {                    /* rows of leafy plants */
        float ry = y + 6 + (float)r * 5;
        for (int i = 0; i < 12; i++) {
            float lx = x + 4.6f + (float)i * 2.1f + (float)(r % 2), ly = ry + (float)((i * 7 + r * 3) % 5) * .18f;
            float s = 1.35f + (float)((i * 5 + r) % 3) * .2f;
            ink_clear_path(P);
            sm_oval(P, lx + .5f, ly + .7f, s, s * .9f);
            ink_fill_within(c, P, bed, 0x50000000);
            ink_clear_path(P);
            sm_oval(P, lx, ly, s, s * .9f);
            ink_gradient h = sm_rad(lx, ly, s, s * .9f, -.4f, -.5f);
            sm_stop(&h, 0, INK_HEX(0x9be27a)); sm_stop(&h, .6f, INK_HEX(0x61bb46)); sm_stop(&h, 1, INK_HEX(0x2f6a22));
            sm_shade(c, P, bed, &h);
        }
    }
    for (int i = 1; i < 4; i++)                      /* the glazing bars */
        sm_line(c, bed, x + 3 + (float)i * 6.5f, y + 3, x + 3 + (float)i * 6.5f, y + 29, .5f, 0x90e9c4e2);
    for (int i = 0; i < 3; i++) {                    /* the shine on the glass */
        float s = x + 2 + (float)i * 11;
        ink_clear_path(P);
        ink_move_to(P, s, y + 29); ink_line_to(P, s + 3, y + 29);
        ink_line_to(P, s + 14, y + 3); ink_line_to(P, s + 11, y + 3); ink_close(P);
        ink_fill_within(c, P, bed, 0x26ffffff);
    }
    sm_line(c, bed, x + 3, y + 3.3f, x + 29, y + 3.3f, .6f, 0x80ffffff);
    ink_dispose_path(bed);
}

static void sm_burner(ink_canvas *c, float x, float y)
{
    sm_box_shadow(c, x + 1, y + 1, 14, 14, 2);
    sm_box(c, x + 1, y + 1, 14, 14, 2, 0x5a616b, 0x262a30);
    for (int i = 0; i < 4; i++) {                    /* hazard marks along the front */
        ink_clear_path(P);
        ink_add_round_rect(P, x + 1.8f + (float)i * 3.4f, y + 13.3f, 1.8f, 1, .3f);
        ink_fill_path(c, P, INK_HEX(0xfdb827));
    }
    sm_ring(c, x + 8, y + 7.6f, 5, 1.1f, INK_HEX(0x6a717b));          /* the firebox */
    ink_clear_path(P);
    sm_oval(P, x + 8, y + 7.6f, 4.4f, 4.4f);
    ink_gradient g = sm_rad(x + 8, y + 7.6f, 4.4f, 4.4f, 0, 0);
    sm_stop(&g, 0, INK_HEX(0x6a3418)); sm_stop(&g, .6f, INK_HEX(0x2e1a10)); sm_stop(&g, 1, INK_HEX(0x14100e));
    sm_shade(c, P, NULL, &g);
    sm_bolt(c, x + 2.6f, y + 2.6f); sm_bolt(c, x + 13.4f, y + 2.6f);
}

static void sm_wind(ink_canvas *c, float x, float y)
{
    sm_shadow(c, x + 9, y + 9, 4, 4);
    sm_ball(c, x + 8, y + 8, 3.4f, 0xb7bec7, 0x6a717b, 0x2f343a);      /* the footing */
    sm_ring(c, x + 8, y + 8, 3.4f, .4f, 0x60000000);
}

static void sm_reactor(ink_canvas *c, float x, float y)
{
    sm_box_shadow(c, x + 1, y + 1, 30, 30, 3.5f);
    ink_path *pad = ink_new_path();
    if (!pad) return;
    ink_add_round_rect(pad, x + 1, y + 1, 30, 30, 3.5f);
    ink_fill_path(c, pad, INK_HEX(0x1c1c24));
    for (int i = -8; i < 16; i++) {                  /* the hazard stripes */
        float s = x + (float)i * 4;
        ink_clear_path(P);
        ink_move_to(P, s, y + 32); ink_line_to(P, s + 2, y + 32);
        ink_line_to(P, s + 34, y); ink_line_to(P, s + 32, y); ink_close(P);
        ink_fill_within(c, P, pad, INK_HEX(0xfdb827));
    }
    ink_gradient g = sm_lin(x, y, x + 32, y + 32);    /* the pad's bevel */
    sm_stop(&g, 0, 0x40ffffff); sm_stop(&g, .5f, 0); sm_stop(&g, 1, 0x50000000);
    sm_shade(c, pad, NULL, &g);
    ink_path *floor = ink_new_path();
    if (!floor) { ink_dispose_path(pad); return; }
    ink_add_round_rect(floor, x + 4, y + 4, 24, 24, 2);
    g = sm_lin(x + 4, y + 4, x + 28, y + 28);
    sm_stop(&g, 0, INK_HEX(0xaab0b7)); sm_stop(&g, 1, INK_HEX(0x737980));
    sm_shade(c, floor, NULL, &g);
    sm_line(c, floor, x + 16, y + 4, x + 16, y + 28, .3f, 0x30000000);
    sm_line(c, floor, x + 4, y + 16, x + 28, y + 16, .3f, 0x30000000);
    ink_clear_path(P);                               /* the cooling pool's blue */
    sm_oval(P, x + 16, y + 16, 12.5f, 12.5f);
    g = sm_rad(x + 16, y + 16, 12.5f, 12.5f, 0, 0);
    sm_stop(&g, 0, 0xc05ad1ff); sm_stop(&g, .72f, 0xa05ad1ff); sm_stop(&g, 1, 0);
    sm_shade(c, P, floor, &g);
    ink_clear_path(P);
    sm_oval(P, x + 17, y + 17, 9.8f, 9.8f);
    ink_fill_path(c, P, 0x60000000);
    sm_ball(c, x + 16, y + 16, 9.6f, 0xffffff, 0xd6dde3, 0x6a717b);   /* the dome */
    sm_ring(c, x + 16, y + 16, 6.2f, .4f, 0x40000000);
    sm_ball(c, x + 16, y + 16, 2.4f, 0xc9d3dc, 0x8a929c, 0x5f6b78);
    ink_dispose_path(pad);
    ink_dispose_path(floor);
}

static void sm_scrubber(ink_canvas *c, float x, float y)
{
    sm_plate(c, x, y, 16, 16);
    sm_box(c, x + 2.4f, y + 2.2f, 11.2f, 2.6f, 1.2f, 0xffb066, 0xc45f10);   /* the intake */
    for (int i = 0; i < 4; i++) {                    /* the filter's slats */
        float sy = y + 6.4f + (float)i * 2.1f;
        ink_clear_path(P);
        ink_add_round_rect(P, x + 3, sy, 10, 1.3f, .65f);
        ink_fill_path(c, P, INK_HEX(0x1e2226));
        sm_line(c, NULL, x + 3.6f, sy + 1.45f, x + 12.4f, sy + 1.45f, .3f, 0x60c9d3dc);
    }
    sm_bolt(c, x + 2.8f, y + 13.6f); sm_bolt(c, x + 13.2f, y + 13.6f);
}

static void sm_pump(ink_canvas *c, float x, float y)
{
    sm_box_shadow(c, x + 1, y + 4, 14, 8, 1.5f);
    ink_clear_path(P);                               /* the pipe, out to the lake */
    ink_add_rect(P, x, y + 6.8f, 16, 2.6f);
    ink_gradient g = sm_lin(x, y + 6.8f, x, y + 9.4f);
    sm_stop(&g, 0, INK_HEX(0xffc48a)); sm_stop(&g, .4f, INK_HEX(0xf5821f)); sm_stop(&g, 1, INK_HEX(0x9c4708));
    sm_shade(c, P, NULL, &g);
    sm_box(c, x + 1.5f, y + 4, 8, 8, 1.6f, 0x8a929c, 0x3a3f46);      /* the housing */
    sm_ball(c, x + 5.5f, y + 8, 2.4f, 0x9aa3ad, 0x4a4f57, 0x22262b); /* the motor */
    sm_ring(c, x + 12.3f, y + 8, 2.3f, .7f, INK_HEX(0xc9d3dc));      /* the valve wheel */
    sm_line(c, NULL, x + 10.3f, y + 8, x + 14.3f, y + 8, .5f, INK_HEX(0xc9d3dc));
    sm_line(c, NULL, x + 12.3f, y + 6, x + 12.3f, y + 10, .5f, INK_HEX(0xc9d3dc));
    sm_bolt(c, x + 12.3f, y + 8);
}

static void sm_tank(ink_canvas *c, float x, float y)
{
    sm_shadow(c, x + 9.2f, y + 9.2f, 7.6f, 7.6f);
    sm_ball(c, x + 8, y + 8, 7, 0xeef2f5, 0x9aa3ad, 0x3f4851);
    sm_ring(c, x + 8, y + 8, 4.6f, .35f, 0x40000000);
    ink_clear_path(P);
    sm_oval(P, x + 5.2f, y + 5, 2.2f, 1.3f);
    ink_fill_path(c, P, 0x90ffffff);
    sm_ball(c, x + 8, y + 8, 1.5f, 0x8a929c, 0x5f6b78, 0x2f343a);    /* the valve */
}

static void sm_pad(ink_canvas *c, float x, float y)
{
    sm_shadow(c, x + 17, y + 17, 15.5f, 15.5f);
    ink_clear_path(P);
    sm_oval(P, x + 16, y + 16, 15, 15);
    ink_gradient g = sm_lin(x + 4, y + 4, x + 28, y + 28);
    sm_stop(&g, 0, INK_HEX(0x5a616b)); sm_stop(&g, 1, INK_HEX(0x262a30));
    sm_shade(c, P, NULL, &g);
    ink_clear_path(P);
    sm_oval(P, x + 16, y + 16, 13.4f, 13.4f);
    g = sm_rad(x + 16, y + 16, 13.4f, 13.4f, -.3f, -.3f);
    sm_stop(&g, 0, INK_HEX(0x3e434a)); sm_stop(&g, 1, INK_HEX(0x24272c));
    sm_shade(c, P, NULL, &g);
    for (int i = 0; i < 8; i++) {                    /* the dashed ring */
        float a = (float)i * 0.7854f;
        ink_clear_path(Q); ink_clear_path(R);
        ink_arc(Q, x + 16, y + 16, 11.2f, a + .12f, a + .62f);
        ink_stroke(R, Q, 1.3f, INK_CAP_BUTT, INK_JOIN_ROUND, 4);
        ink_fill_path(c, R, INK_HEX(0xfdb827));
    }
    for (int i = 0; i < 3; i++) {                    /* the H */
        ink_clear_path(P);
        if (i < 2) ink_add_round_rect(P, x + 11 + (float)i * 8, y + 10, 2, 12, .5f);
        else ink_add_round_rect(P, x + 11, y + 15, 10, 2, .5f);
        ink_fill_path(c, P, INK_HEX(0xfdb827));
    }
    for (int i = 0; i < 8; i++) {                    /* landing lights round the edge */
        float a = (float)i * 0.7854f + .39f;
        sm_ball(c, x + 16 + cosf(a) * 14.2f, y + 16 + sinf(a) * 14.2f, .7f, 0xfff0c0, 0xfdb827, 0xc98a12);
    }
}

static void sm_pyro(ink_canvas *c, float x, float y)
{
    sm_plate(c, x, y, 16, 16);
    ink_clear_path(P);                               /* soot, piled by it */
    ink_move_to(P, x + 9.6f, y + 14.2f);
    ink_quad_to(P, x + 10.4f, y + 9.4f, x + 12.6f, y + 9.2f);
    ink_quad_to(P, x + 15, y + 10, x + 14.8f, y + 14.2f);
    ink_close(P);
    ink_gradient g = sm_lin(x + 10, y + 9, x + 14, y + 14);
    sm_stop(&g, 0, INK_HEX(0x3a2c22)); sm_stop(&g, 1, INK_HEX(0x0e0b09));
    sm_shade(c, P, NULL, &g);
    sm_line(c, NULL, x + 2.6f, y + 13.2f, x + 8.4f, y + 13.2f, 1, INK_HEX(0xc9d3dc));
    sm_ring(c, x + 7, y + 7, 5, 1.2f, INK_HEX(0x6a717b));            /* the retort */
    ink_clear_path(P);
    sm_oval(P, x + 7, y + 7, 4.3f, 4.3f);
    g = sm_rad(x + 7, y + 7, 4.3f, 4.3f, 0, 0);
    sm_stop(&g, 0, INK_HEX(0xc4501a)); sm_stop(&g, .45f, INK_HEX(0x7a2a10)); sm_stop(&g, 1, INK_HEX(0x1a1210));
    sm_shade(c, P, NULL, &g);
}

static void sm_harvest(ink_canvas *c, float x, float y)
{
    sm_box_shadow(c, x + 2, y + 3, 12, 10, 1.5f);
    for (int t = 0; t < 2; t++) {                    /* the tracks */
        float ty = y + (t ? 11 : 2.6f);
        sm_box(c, x + 1.8f, ty, 12.4f, 2.4f, 1.2f, 0x4a4f57, 0x16181b);
        for (int i = 0; i < 6; i++)
            sm_line(c, NULL, x + 3 + (float)i * 2, ty + .4f, x + 3 + (float)i * 2, ty + 2, .4f, 0x70000000);
    }
    sm_box(c, x + 2.8f, y + 4.6f, 9.6f, 6.8f, 1.6f, 0xffd27a, 0xc98a12);       /* the body */
    sm_box(c, x + 7.4f, y + 5.8f, 3.4f, 3.2f, .9f, 0xb4e4f4, 0x3f8aa8);       /* the cab */
    ink_clear_path(P);
    sm_oval(P, x + 8.3f, y + 6.6f, .9f, .5f);
    ink_fill_path(c, P, 0xb0ffffff);
    sm_box(c, x + 12.6f, y + 3.6f, 2.4f, 8.8f, .8f, 0xc9d3dc, 0x4a4f57);      /* the scoop */
    for (int i = 0; i < 4; i++)
        sm_line(c, NULL, x + 12.8f, y + 4.6f + (float)i * 2.2f, x + 14.8f, y + 4.6f + (float)i * 2.2f, .3f,
                0x60000000);
}

static void sm_plastics(ink_canvas *c, float x, float y)
{
    sm_plate(c, x, y, 32, 32);
    for (int i = 0; i < 2; i++) {                    /* ethylene, in two spheres */
        float cy = y + (i ? 23 : 9);
        ink_clear_path(P);
        ink_add_rect(P, x + 13, cy - 1.1f, 6, 2.2f);
        ink_gradient g = sm_lin(x, cy - 1.1f, x, cy + 1.1f);
        sm_stop(&g, 0, INK_HEX(0xffc48a)); sm_stop(&g, .4f, INK_HEX(0xf5821f)); sm_stop(&g, 1, INK_HEX(0x9c4708));
        sm_shade(c, P, NULL, &g);
        sm_shadow(c, x + 9.8f, cy + 1, 6.6f, 6.6f);
        sm_ball(c, x + 9, cy, 5.8f, 0xffffff, 0xd6dde3, 0x7a848e);
        sm_ring(c, x + 9, cy, 3.6f, .35f, 0x30000000);
    }
    sm_box(c, x + 18, y + 4, 11, 24, 1.8f, 0x5a616b, 0x262a30);       /* the hopper */
    ink_path *hop = ink_new_path();
    if (!hop) return;
    ink_add_round_rect(hop, x + 19.2f, y + 5.2f, 8.6f, 21.6f, 1.2f);
    ink_fill_path(c, hop, INK_HEX(0x1c1f23));
    for (int i = 0; i < 26; i++) {                   /* white pellets */
        float px = x + 20 + hf(i, 1, 5) * 7, py = y + 6 + hf(i, 2, 5) * 20;
        ink_clear_path(P);
        sm_oval(P, px, py, .8f, .8f);
        ink_gradient h = sm_rad(px, py, .8f, .8f, -.4f, -.4f);
        sm_stop(&h, 0, INK_HEX(0xffffff)); sm_stop(&h, 1, INK_HEX(0xb8b4aa));
        sm_shade(c, P, hop, &h);
    }
    ink_dispose_path(hop);
}

static void sm_ammonia(ink_canvas *c, float x, float y)
{
    sm_plate(c, x, y, 32, 32);
    for (int i = 0; i < 3; i++) {                    /* three tall columns */
        float cx = x + 5 + (float)i * 8;
        sm_box_shadow(c, cx, y + 4, 6, 18, 3);
        ink_clear_path(P);
        ink_add_round_rect(P, cx, y + 4, 6, 18, 3);
        ink_gradient g = sm_lin(cx, y, cx + 6, y);
        sm_stop(&g, 0, INK_HEX(0x6cc0dc)); sm_stop(&g, .25f, INK_HEX(0xc0eaf6)); sm_stop(&g, .6f, INK_HEX(0x4aa0c0));
        sm_stop(&g, 1, INK_HEX(0x1f5a72));
        sm_shade(c, P, NULL, &g);
        for (int b = 0; b < 2; b++)
            sm_line(c, NULL, cx + .3f, y + 9 + (float)(b * 6 + i * 2), cx + 5.7f, y + 9 + (float)(b * 6 + i * 2), .6f,
                    INK_HEX(0x2f7f9e));
        ink_clear_path(P);
        sm_oval(P, cx + 3, y + 7, 2.2f, 2);
        ink_fill_path(c, P, 0x50ffffff);
    }
    sm_box(c, x + 4, y + 24, 24, 5, 1.2f, 0x3a3f46, 0x1c1f23);        /* the cold box */
    ink_clear_path(P);
    ink_add_round_rect(P, x + 5, y + 25, 22, 3, .8f);
    ink_gradient g = sm_lin(x, y + 25, x, y + 28);
    sm_stop(&g, 0, INK_HEX(0xa8e890)); sm_stop(&g, .5f, INK_HEX(0x61bb46)); sm_stop(&g, 1, INK_HEX(0x2f6a22));
    sm_shade(c, P, NULL, &g);
    for (int i = 0; i < 5; i++)
        sm_line(c, NULL, x + 7 + (float)i * 4.4f, y + 25.4f, x + 8.4f + (float)i * 4.4f, y + 27.6f, .3f, 0x80ffffff);
}

static void sm_workshop(ink_canvas *c, float x, float y)
{
    sm_box_shadow(c, x + 1, y + 1, 30, 30, 1.5f);
    sm_box(c, x + 1, y + 1, 30, 30, 1.5f, 0x7a828c, 0x3a3f46);
    for (int i = 0; i < 4; i++) {                    /* the saw-tooth roof, its skylights */
        float ry = y + 2 + (float)i * 6;
        ink_clear_path(P);
        ink_add_rect(P, x + 2, ry, 28, 4);
        ink_gradient g = sm_lin(x, ry, x, ry + 4);
        sm_stop(&g, 0, INK_HEX(0xd6dde3)); sm_stop(&g, 1, INK_HEX(0x6a717b));
        sm_shade(c, P, NULL, &g);
        ink_clear_path(P);
        ink_add_rect(P, x + 2, ry + 4, 28, 2);
        g = sm_lin(x, ry + 4, x, ry + 6);
        sm_stop(&g, 0, INK_HEX(0xc8ecf8)); sm_stop(&g, 1, INK_HEX(0x5a9ab4));
        sm_shade(c, P, NULL, &g);
    }
    sm_box(c, x + 10.5f, y + 24, 11, 7, .8f, 0xffb066, 0xb8560c);    /* the big door */
    for (int i = 0; i < 5; i++)
        sm_line(c, NULL, x + 12.2f + (float)i * 1.9f, y + 25.5f, x + 12.2f + (float)i * 1.9f, y + 30.4f, .35f,
                0x60000000);
}

static void sm_silo(ink_canvas *c, float x, float y)
{
    sm_shadow(c, x + 9.4f, y + 9.4f, 7.8f, 7.8f);
    sm_ball(c, x + 8, y + 8, 7.1f, 0xe8cf9a, 0xa8854a, 0x5a4024);     /* the wall */
    ink_clear_path(P);                               /* the cone roof */
    sm_oval(P, x + 8, y + 8, 5.8f, 5.8f);
    ink_gradient g = sm_rad(x + 8, y + 8, 5.8f, 5.8f, -.5f, -.5f);
    sm_stop(&g, 0, INK_HEX(0xf4e2bc)); sm_stop(&g, .5f, INK_HEX(0xc9a66b)); sm_stop(&g, 1, INK_HEX(0x8a6a3a));
    sm_shade(c, P, NULL, &g);
    for (int i = 0; i < 6; i++) {
        float a = (float)i * 1.0472f;
        sm_line(c, NULL, x + 8 + cosf(a) * 1.6f, y + 8 + sinf(a) * 1.6f, x + 8 + cosf(a) * 5.6f,
                y + 8 + sinf(a) * 5.6f, .3f, 0x40000000);
    }
    sm_ball(c, x + 8, y + 8, 1.6f, 0x8a6a3a, 0x6a5030, 0x3a2a18);     /* the hatch */
}

static void sm_shed(ink_canvas *c, float x, float y)
{
    sm_box_shadow(c, x + 1, y + 2, 14, 12, 1.2f);
    ink_path *roof = ink_new_path();
    if (!roof) return;
    ink_add_round_rect(roof, x + 1, y + 2, 14, 12, 1.2f);
    ink_gradient g = sm_lin(x, y + 2, x + 8, y + 14);
    sm_stop(&g, 0, INK_HEX(0xd090d0)); sm_stop(&g, .5f, INK_HEX(0x963d97)); sm_stop(&g, 1, INK_HEX(0x501e52));
    sm_shade(c, roof, NULL, &g);
    for (int i = 0; i < 5; i++) {                    /* ridged sheet roofing */
        float rx = x + 2.4f + (float)i * 2.8f;
        sm_line(c, roof, rx, y + 2, rx, y + 14, .5f, 0x60000000);
        sm_line(c, roof, rx + .6f, y + 2, rx + .6f, y + 14, .35f, 0x40ffffff);
    }
    sm_box(c, x + 5, y + 10, 6, 4, .5f, 0x3a3f46, 0x1c1f23);          /* the door */
    sm_line(c, NULL, x + 5, y + 10.2f, x + 11, y + 10.2f, .6f, INK_HEX(0xfdb827));
}

/* A tunnel: a tube, joined to whatever is next to it. `mask`: 1 up, 2 down,
 * 4 left, 8 right. Its lamp is drawn live. */
static void sm_tube_outline(ink_path *p, int mask, float x, float y, float off)
{
    float cx = x + 8 + off, cy = y + 8 + off, w = 3.1f, x0 = x + off, y0 = y + off;
    ink_move_to(p, cx - w, cy - w);
    if (mask & 1) { ink_line_to(p, cx - w, y0); ink_line_to(p, cx + w, y0); }
    ink_line_to(p, cx + w, cy - w);
    if (mask & 8) { ink_line_to(p, x0 + 16, cy - w); ink_line_to(p, x0 + 16, cy + w); }
    ink_line_to(p, cx + w, cy + w);
    if (mask & 2) { ink_line_to(p, cx + w, y0 + 16); ink_line_to(p, cx - w, y0 + 16); }
    ink_line_to(p, cx - w, cy + w);
    if (mask & 4) { ink_line_to(p, x0, cy + w); ink_line_to(p, x0, cy - w); }
    ink_close(p);
}
static void sm_tube(ink_canvas *c, int mask, float x, float y)
{
    ink_path *tube = ink_new_path();
    if (!tube) return;
    ink_clear_path(P);
    sm_tube_outline(P, mask, x, y, .9f);
    ink_fill_path(c, P, 0x48000000);
    sm_tube_outline(tube, mask, x, y, 0);
    ink_fill_path(c, tube, INK_HEX(0x9aa3ad));
    if (mask & 12) {                                 /* lit along its top */
        ink_clear_path(P);
        ink_add_rect(P, x, y + 4.9f, 16, 6.2f);
        ink_gradient g = sm_lin(x, y + 4.9f, x, y + 11.1f);
        sm_stop(&g, 0, INK_HEX(0xdfe6ec)); sm_stop(&g, .35f, INK_HEX(0xa8b1bb)); sm_stop(&g, 1, INK_HEX(0x4f5a66));
        sm_shade(c, P, tube, &g);
    }
    if (mask & 3) {                                  /* and down its left side */
        ink_clear_path(P);
        ink_add_rect(P, x + 4.9f, (mask & 1) ? y : y + 4.9f, 6.2f, (mask & 1 ? 4.9f : 0) + 6.2f + (mask & 2 ? 4.9f : 0));
        ink_gradient g = sm_lin(x + 4.9f, y, x + 11.1f, y);
        sm_stop(&g, 0, INK_HEX(0xdfe6ec)); sm_stop(&g, .35f, INK_HEX(0xa8b1bb)); sm_stop(&g, 1, INK_HEX(0x4f5a66));
        sm_shade(c, P, tube, &g);
    }
    for (int i = 0; i < 2; i++) {                    /* joints along it */
        float a = (float)i * 11.4f + 2.3f;
        if (mask & (i ? 8 : 4)) sm_line(c, tube, x + a, y + 4.9f, x + a, y + 11.1f, .45f, 0x50000000);
        if (mask & (i ? 2 : 1)) sm_line(c, tube, x + 4.9f, y + a, x + 11.1f, y + a, .45f, 0x50000000);
    }
    sm_ball(c, x + 8, y + 8, 3.6f, 0xdfe6ec, 0x9aa3ad, 0x4f5a66);     /* the hub */
    sm_ring(c, x + 8, y + 8, 3.6f, .35f, 0x50000000);
    ink_dispose_path(tube);
}

static void sm_draw(ink_canvas *c, int k, float x, float y)
{
    switch (k) {
    case HULL: sm_hull(c, x, y); break;
    case DOME: sm_dome(c, x, y); break;
    case MINE: sm_mine(c, x, y); break;
    case MELTER: sm_melter(c, x, y); break;
    case SPLITTER: sm_splitter(c, x, y); break;
    case GREEN: sm_green(c, x, y); break;
    case BURNER: sm_burner(c, x, y); break;
    case WIND: sm_wind(c, x, y); break;
    case REACTOR: sm_reactor(c, x, y); break;
    case SCRUBBER: sm_scrubber(c, x, y); break;
    case PUMP: sm_pump(c, x, y); break;
    case TANK: sm_tank(c, x, y); break;
    case PAD: sm_pad(c, x, y); break;
    case TUNNEL: sm_tube(c, 0, x, y); break;
    case PYRO: sm_pyro(c, x, y); break;
    case HARVEST: sm_harvest(c, x, y); break;
    case PLASTICS: sm_plastics(c, x, y); break;
    case AMMONIA: sm_ammonia(c, x, y); break;
    case WORKSHOP: sm_workshop(c, x, y); break;
    case SILO: sm_silo(c, x, y); break;
    case SHED: sm_shed(c, x, y); break;
    }
}

/* ---- Kept pictures ---- */

enum { SM_M = 4 };                    /* room round each picture for its shadow, in points */

struct smooth {
    int dpp;                          /* dots a point it was drawn at; 0: not drawn */
    int w, h;                         /* in dots */
    u32 *px;                          /* premultiplied */
    foundry_kept gk;                  /* the same on the GPU (sm_on_gpu) */
    int gk_dpp;                       /* the dpp it was kept at */
    u32 gk_gen;                       /* sm_gen when it was kept */
};
static u32 sm_gen = 1;                /* goes up when Foundry forgets every kept picture */
static struct smooth sm_kind[KINDS], sm_tunnel[16], sm_icon[KINDS];

static void sm_forget(struct smooth *s)
{
    free(s->px);
    s->px = NULL;
    s->dpp = 0;
}

/* Draw a kind (or a tunnel, kind -1 - mask) into a kept picture. */
static bool sm_make(struct smooth *s, int k, int tw, int th, int dpp)
{
    sm_forget(s);
    sm_init();
    s->w = (tw * T + SM_M * 2) * dpp;
    s->h = (th * T + SM_M * 2) * dpp;
    s->px = calloc((usize)s->w * (usize)s->h, sizeof(u32));
    if (!s->px)
        return false;
    ink_canvas c;
    ink_canvas_init(&c, s->px, s->w, s->h, s->w, dpp);
    if (k >= 0) sm_draw(&c, k, SM_M, SM_M);
    else sm_tube(&c, -1 - k, SM_M, SM_M);
    s->dpp = dpp;
    return true;
}

static const struct smooth *sm_get(int k, int dpp)
{
    struct smooth *s = &sm_kind[k];
    if (s->dpp != dpp && !sm_make(s, k, kinds[k].w, kinds[k].h, dpp))
        return NULL;
    return s;
}
static const struct smooth *sm_get_tunnel(int mask, int dpp)
{
    struct smooth *s = &sm_tunnel[mask & 15];
    if (s->dpp != dpp && !sm_make(s, -1 - (mask & 15), 1, 1, dpp))
        return NULL;
    return s;
}

/* Copy a kept picture onto the dots, its footprint's top left at point
 * (px, py), clipped. `fade` 256 is as drawn, less is see-through. */
static bool sm_draw_gpu(const struct smooth *s, int px, int py, int fade);

static void sm_blit(const struct smooth *s, int px, int py, int fade)
{
    if (!s || !s->px || s->dpp != D)
        return;
    if (!dots) {                         /* the panels on the GPU (oceanus.c) */
        if (words_done)
            words_done();
        foundry_premultiplied(true);
        sm_draw_gpu(s, px, py, fade);
        foundry_premultiplied(false);
        return;
    }
    int x0 = ox + (px - SM_M) * D, y0 = oy + (py - SM_M) * D;
    int lx = x0 < cx0 ? cx0 : x0, ly = y0 < cy0 ? cy0 : y0;
    int hx = x0 + s->w, hy = y0 + s->h;
    if (lx < 0) lx = 0;
    if (ly < 0) ly = 0;
    if (hx > cx1) hx = cx1;
    if (hy > cy1) hy = cy1;
    if (hx > dots_w) hx = dots_w;
    if (hy > dots_h) hy = dots_h;
    for (int y = ly; y < hy; y++) {
        const u32 *src = s->px + (usize)(y - y0) * s->w + (lx - x0);
        u32 *dst = dots + (usize)y * dots_stride + lx;
        for (int x = lx; x < hx; x++, src++, dst++) {
            u32 sc = *src, a = sc >> 24;
            if (!a)
                continue;
            if (fade < 256) {
                sc = ((((sc >> 16) & 255) * (u32)fade >> 8) << 16) | ((((sc >> 8) & 255) * (u32)fade >> 8) << 8) |
                     ((sc & 255) * (u32)fade >> 8);
                a = a * (u32)fade >> 8;
            } else if (a == 255) {
                *dst = sc;
                continue;
            }
            u32 d = *dst, ia = 255 - a;
            u32 r = ((sc >> 16) & 255) + ((d >> 16) & 255) * ia / 255;
            u32 g = ((sc >> 8) & 255) + ((d >> 8) & 255) * ia / 255;
            u32 b = (sc & 255) + (d & 255) * ia / 255;
            u32 o = a + (d >> 24) * ia / 255;            /* solid stays solid; a layer stays see-through */
            *dst = (o > 255 ? 255 : o) << 24 | (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 |
                   (b > 255 ? 255 : b);
        }
    }
}

/* A kept picture on the GPU (Foundry's kept pictures): copied there the
 * first time, and again after it's drawn at a new size. NULL if there's
 * no room. */
static const foundry_kept *sm_on_gpu(const struct smooth *cs)
{
    struct smooth *s = (struct smooth *)cs;
    if (!s || !s->px)
        return NULL;
    if (s->gk_gen == sm_gen && s->gk_dpp == s->dpp)
        return &s->gk;
    u32 row, *d = foundry_keep((u32)s->w, (u32)s->h, &s->gk, &row);
    if (!d)
        return NULL;
    for (int y = 0; y < s->h; y++)
        memcpy(d + (usize)y * row, s->px + (usize)y * s->w, (usize)s->w * 4);
    if (foundry_kept_done(&s->gk) != GS_OK)
        return NULL;
    s->gk_gen = sm_gen;
    s->gk_dpp = s->dpp;
    return &s->gk;
}
/* As sm_blit, drawn by the GPU into the frame (the caller clips): false
 * if it couldn't be, so the caller can blit it instead. */
static bool sm_draw_gpu(const struct smooth *s, int px, int py, int fade)
{
    if (!s || !s->px || s->dpp != D)
        return true;                  /* nothing to draw, as sm_blit */
    const foundry_kept *k = sm_on_gpu(s);
    if (!k)
        return false;
    struct gs_rect to = { (u32)(ox + (px - SM_M) * D), (u32)(oy + (py - SM_M) * D), (u32)s->w, (u32)s->h };
    foundry_draw_kept(k, &to, (float)fade / 256.0f);
    return true;
}

/* The build panel's icon: the kind drawn at this size, shrunk to fit a box
 * `size` points square, each dot the average of the dots it covers. */
static const struct smooth *sm_get_icon(int k, int size)
{
    struct smooth *s = &sm_icon[k];
    if (s->dpp == D && s->w == size * D)
        return s;
    struct smooth big = {0};
    int up = D * 3;                                  /* drawn bigger, then shrunk, for a clean icon */
    if (!sm_make(&big, k, kinds[k].w, kinds[k].h, up))
        return NULL;
    sm_forget(s);
    int n = size * D;
    s->px = calloc((usize)n * (usize)n, sizeof(u32));
    if (!s->px) { sm_forget(&big); return NULL; }
    s->w = s->h = n;
    /* the footprint, without the shadow's margin, fills the box */
    int fx = SM_M * up, fy = SM_M * up, fw = kinds[k].w * T * up, fh = kinds[k].h * T * up;
    int side = fw > fh ? fw : fh;
    fx -= (side - fw) / 2;
    fy -= (side - fh) / 2;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            int sx0 = fx + i * side / n, sx1 = fx + (i + 1) * side / n;
            int sy0 = fy + j * side / n, sy1 = fy + (j + 1) * side / n;
            u32 sum[4] = {0}, cnt = 0;
            for (int y = sy0; y < sy1; y++)
                for (int x = sx0; x < sx1; x++, cnt++) {
                    if (x < 0 || y < 0 || x >= big.w || y >= big.h)
                        continue;
                    u32 v = big.px[(usize)y * big.w + x];
                    sum[0] += v >> 24; sum[1] += (v >> 16) & 255; sum[2] += (v >> 8) & 255; sum[3] += v & 255;
                }
            if (cnt)
                s->px[j * n + i] = (sum[0] / cnt) << 24 | (sum[1] / cnt) << 16 | (sum[2] / cnt) << 8 | sum[3] / cnt;
        }
    sm_forget(&big);
    s->dpp = D;
    return s;
}
/* Copy an icon, its top left at point (px, py). */
static void sm_blit_icon(const struct smooth *s, int px, int py)
{
    if (!s)
        return;
    sm_blit(s, px + SM_M, py + SM_M, 256);
}

/* ---- Moving parts, drawn live each frame ----
 * `c` is the map view's canvas: its points are game points less (ax, ay). */

/* How big a burner's flame is now: it flickers. */
static float sm_flicker(u32 ms)
{
    return .85f + .15f * sinf((float)ms / 60.0f) * sinf((float)ms / 97.0f);
}
static void sm_flame(ink_canvas *c, float cx, float cy, float r, u32 ms)
{
    float f = sm_flicker(ms);
    ink_clear_path(P);
    sm_oval(P, cx, cy, r * f, r * f);
    ink_gradient g = sm_rad(cx, cy, r * f, r * f, 0, 0);
    sm_stop(&g, 0, INK_HEX(0xfff0c0)); sm_stop(&g, .3f, INK_HEX(0xfdb827)); sm_stop(&g, .7f, 0xe0f5821f);
    sm_stop(&g, 1, 0);
    sm_shade(c, P, NULL, &g);
}

/* Rimed with frost: a frozen building. */
static void sm_frost(ink_canvas *c, const struct building *b, float x, float y)
{
    if (!(b->flags & F_FROZEN))
        return;
    sm_init();
    int w = kinds[b->kind].w * T, h = kinds[b->kind].h * T;
    bool round = b->kind == DOME || b->kind == TANK || b->kind == SILO || b->kind == PAD || b->kind == MINE;
    ink_clear_path(P);
    if (round) sm_oval(P, x + (float)w / 2, y + (float)h / 2, (float)w / 2 - .4f, (float)h / 2 - .4f);
    else ink_add_round_rect(P, x + 1, y + 1, (float)w - 2, (float)h - 2, 2);
    ink_gradient g = sm_lin(x, y, x + (float)w, y + (float)h);
    sm_stop(&g, 0, 0x90f4fbff); sm_stop(&g, 1, 0x60b8d8e8);
    sm_shade(c, P, NULL, &g);
    for (int i = 0; i < 5; i++)
        sm_line(c, NULL, x + hf(i, b->x, 3) * (float)w, y + hf(b->y, i, 4) * (float)h,
                x + hf(i, b->x, 3) * (float)w + 1.6f, y + hf(b->y, i, 4) * (float)h + 1.6f, .35f, 0xd0ffffff);
}

static void sm_live(ink_canvas *c, const struct building *b, float x, float y, u32 ms)
{
    sm_init();
    switch (b->kind) {
    case BURNER:
        if (b->on) sm_flame(c, x + 8, y + 7.6f, 4.4f, ms);
        break;
    case PYRO:
        if (b->on) {
            float p = .5f + .5f * sinf((float)ms / 240.0f);
            ink_clear_path(P);
            sm_oval(P, x + 7, y + 7, 3.4f, 3.4f);
            ink_gradient g = sm_rad(x + 7, y + 7, 3.4f, 3.4f, 0, 0);
            sm_stop(&g, 0, INK_HEX(0xffe0a0)); sm_stop(&g, .4f, 0xc0f5821f); sm_stop(&g, 1, 0);
            ink_fill_gradient(c, P, NULL, 0, &g, .5f + .5f * p);
        }
        break;
    case REACTOR: {
        float p = b->on ? .5f + .5f * sinf((float)ms / 330.0f) : 0;
        ink_clear_path(P);
        sm_oval(P, x + 16, y + 16, 3.6f, 3.6f);
        ink_gradient g = sm_rad(x + 16, y + 16, 3.6f, 3.6f, 0, 0);
        sm_stop(&g, 0, b->on ? INK_HEX(0xe8fbff) : INK_HEX(0x8a929c));
        sm_stop(&g, .45f, b->on ? INK_HEX(0x6cd6ff) : INK_HEX(0x5f6b78)); sm_stop(&g, 1, 0);
        ink_fill_gradient(c, P, NULL, 0, &g, b->on ? .55f + .45f * p : .8f);
        break;
    }
    case WIND: {
        float a = b->on ? (float)ms / 420.0f : 0;
        for (int pass = 0; pass < 2; pass++)         /* the blades' shadow, then the blades */
            for (int i = 0; i < 3; i++) {
                float g = a + (float)i * 2.0944f, ca = cosf(g), sa = sinf(g), off = pass ? 0 : 1.4f;
                float bx = x + 8 + off, by = y + 8 + off;
                ink_clear_path(P);
                ink_move_to(P, bx - sa * .9f, by + ca * .9f);
                ink_quad_to(P, bx + ca * 4 - sa * 1.6f, by + sa * 4 + ca * 1.6f, bx + ca * 7.6f, by + sa * 7.6f);
                ink_quad_to(P, bx + ca * 4 + sa * .5f, by + sa * 4 - ca * .5f, bx + sa * .9f, by - ca * .9f);
                ink_close(P);
                ink_fill_path(c, P, pass ? INK_HEX(0xe8eef2) : 0x50000000);
                if (pass) {
                    ink_clear_path(Q); ink_clear_path(R);
                    ink_move_to(Q, bx, by); ink_line_to(Q, bx + ca * 7, by + sa * 7);
                    ink_stroke(R, Q, .3f, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
                    ink_fill_path(c, R, 0x30000000);
                }
            }
        sm_ball(c, x + 8, y + 8, 1.4f, 0xffffff, 0xb7bec7, 0x5f6b78);
        break;
    }
    case HARVEST:
        if (b->on)                                   /* dust from the scoop */
            for (int i = 0; i < 4; i++) {
                float t = (float)((ms / 40 + (u32)i * 13) % 50) / 50.0f;
                ink_clear_path(P);
                sm_oval(P, x + 15 + t * 3, y + 8 + sinf((float)i * 2.1f) * 3 * t, .8f + t * 1.6f, .8f + t * 1.6f);
                ink_fill_path(c, P, ((u32)((1 - t) * 120) << 24) | 0x8a6a4a);
            }
        break;
    case TUNNEL:
        break;
    }
    sm_frost(c, b, x, y);
    if (b->flags & F_LEAK) {                         /* gas puffing out of a leak */
        int w = kinds[b->kind].w * T, h = kinds[b->kind].h * T;
        for (int i = 0; i < 4; i++) {
            float t = (float)((ms / 30 + (u32)i * 19) % 76) / 76.0f;
            float px = x + (float)w * .7f + t * 6 + sinf(t * 6 + (float)i) * 1.5f, py = y + (float)h * .3f - t * 12;
            ink_clear_path(P);
            sm_oval(P, px, py, 1.4f + t * 3.4f, 1.4f + t * 3.4f);
            ink_fill_path(c, P, ((u32)((1 - t) * 190) << 24) | 0xeef4f8);
        }
    }
}

/* A tunnel's lamp: amber, brighter at night. */
static void sm_tunnel_lamp(ink_canvas *c, float x, float y, bool night)
{
    sm_init();
    if (night) {
        ink_clear_path(P);
        sm_oval(P, x + 8, y + 8, 3.4f, 3.4f);
        ink_gradient g = sm_rad(x + 8, y + 8, 3.4f, 3.4f, 0, 0);
        sm_stop(&g, 0, 0xc0ffd27a); sm_stop(&g, 1, 0);
        sm_shade(c, P, NULL, &g);
    }
    sm_ball(c, x + 8, y + 8, 1.2f, 0xfff0c0, night ? 0xffd27a : 0xfdb827, 0xc98a12);
}

/* A building's trouble light: a small lamp in its top right corner. */
static void sm_marker(ink_canvas *c, float cx, float cy, u32 colour)
{
    sm_init();
    ink_clear_path(P);
    sm_oval(P, cx, cy, 2.9f, 2.9f);
    ink_fill_path(c, P, 0xd0120d0a);
    ink_clear_path(P);
    sm_oval(P, cx, cy, 2.1f, 2.1f);
    ink_gradient g = sm_rad(cx, cy, 2.1f, 2.1f, -.4f, -.4f);
    sm_stop(&g, 0, 0xffffffff); sm_stop(&g, .35f, INK_HEX(colour)); sm_stop(&g, 1, 0xff000000u | ((colour >> 1) & 0x7f7f7fu));
    sm_shade(c, P, NULL, &g);
}

/* ---- Moving parts and glows on the GPU (paint_gpu) ----
 * Each is drawn once with Ink into a Foundry kept picture at the current
 * size, centred in a box of whole points, and the GPU draws it every
 * frame: moved, stretched, turned and faded. They're kept again after
 * foundry_forget_kept (a new zoom: sm_gen goes up). Frost stays on Ink:
 * each building's is different and it doesn't move. */

struct sm_sprite {
    foundry_kept k;
    u32 gen;                          /* sm_gen when kept; 0: never */
    int dpp;
    int w, h;                         /* the box, in points */
    bool ok;
};
typedef void (*sm_painter)(ink_canvas *c, float cx, float cy, u32 arg);

/* Keep it at this size, if it isn't already: false if there's no room. */
static bool sm_sprite_keep(struct sm_sprite *s, int w, int h, sm_painter paint, u32 arg)
{
    if (s->gen == sm_gen && s->dpp == D)
        return s->ok;
    s->gen = sm_gen;
    s->dpp = D;
    s->w = w;
    s->h = h;
    s->ok = false;
    u32 row, *d = foundry_keep((u32)(w * D), (u32)(h * D), &s->k, &row);
    if (!d)
        return false;
    ink_canvas c;
    ink_canvas_init(&c, d, w * D, h * D, (int)row, D);
    sm_init();
    paint(&c, (float)w / 2, (float)h / 2, arg);
    s->ok = foundry_kept_done(&s->k) == GS_OK;
    return s->ok;
}

/* Draw it centred on game point (px, py) of the map (ox, oy and D in
 * use), `scale` times as big, turned by `turn` (radians, clockwise).
 * In a frame, premultiplied. */
static void sm_sprite_draw(const struct sm_sprite *s, float px, float py, float scale, float opacity,
                           float turn)
{
    if (!s->ok || opacity <= 0)
        return;
    float w = (float)(s->w * D) * scale, h = (float)(s->h * D) * scale;
    float x = (float)ox + px * (float)D - w / 2, y = (float)oy + py * (float)D - h / 2;
    struct gs_rect to = { (u32)(i32)floorf(x + .5f), (u32)(i32)floorf(y + .5f), (u32)(w + .5f), (u32)(h + .5f) };
    foundry_smooth(scale != 1 || turn != 0);
    if (turn != 0)
        foundry_draw_kept_turned(&s->k, &to, opacity, turn);
    else
        foundry_draw_kept(&s->k, &to, opacity);
}

/* The painters: each centred on (cx, cy). */
enum { SM_GLOW_R = 20 };              /* a kept glow's radius, in points: stretched to fit */
static void sp_glow(ink_canvas *c, float cx, float cy, u32 rgb) { sm_glow(c, cx, cy, SM_GLOW_R, rgb, 1); }
static void sp_flame(ink_canvas *c, float cx, float cy, u32 arg)
{
    (void)arg;
    ink_clear_path(P);
    sm_oval(P, cx, cy, 4.4f, 4.4f);
    ink_gradient g = sm_rad(cx, cy, 4.4f, 4.4f, 0, 0);
    sm_stop(&g, 0, INK_HEX(0xfff0c0)); sm_stop(&g, .3f, INK_HEX(0xfdb827)); sm_stop(&g, .7f, 0xe0f5821f);
    sm_stop(&g, 1, 0);
    sm_shade(c, P, NULL, &g);
}
static void sp_pyro(ink_canvas *c, float cx, float cy, u32 arg)
{
    (void)arg;
    ink_clear_path(P);
    sm_oval(P, cx, cy, 3.4f, 3.4f);
    ink_gradient g = sm_rad(cx, cy, 3.4f, 3.4f, 0, 0);
    sm_stop(&g, 0, INK_HEX(0xffe0a0)); sm_stop(&g, .4f, 0xc0f5821f); sm_stop(&g, 1, 0);
    sm_shade(c, P, NULL, &g);
}
static void sp_core(ink_canvas *c, float cx, float cy, u32 on)
{
    ink_clear_path(P);
    sm_oval(P, cx, cy, 3.6f, 3.6f);
    ink_gradient g = sm_rad(cx, cy, 3.6f, 3.6f, 0, 0);
    sm_stop(&g, 0, on ? INK_HEX(0xe8fbff) : INK_HEX(0x8a929c));
    sm_stop(&g, .45f, on ? INK_HEX(0x6cd6ff) : INK_HEX(0x5f6b78)); sm_stop(&g, 1, 0);
    sm_shade(c, P, NULL, &g);
}
/* The turbine's three blades at angle 0: their shadow (pass 0) or themselves. */
static void sp_blades(ink_canvas *c, float bx, float by, u32 pass)
{
    for (int i = 0; i < 3; i++) {
        float g = (float)i * 2.0944f, ca = cosf(g), sa = sinf(g);
        ink_clear_path(P);
        ink_move_to(P, bx - sa * .9f, by + ca * .9f);
        ink_quad_to(P, bx + ca * 4 - sa * 1.6f, by + sa * 4 + ca * 1.6f, bx + ca * 7.6f, by + sa * 7.6f);
        ink_quad_to(P, bx + ca * 4 + sa * .5f, by + sa * 4 - ca * .5f, bx + sa * .9f, by - ca * .9f);
        ink_close(P);
        ink_fill_path(c, P, pass ? INK_HEX(0xe8eef2) : 0x50000000);
        if (pass) {
            ink_clear_path(Q); ink_clear_path(R);
            ink_move_to(Q, bx, by); ink_line_to(Q, bx + ca * 7, by + sa * 7);
            ink_stroke(R, Q, .3f, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
            ink_fill_path(c, R, 0x30000000);
        }
    }
}
static void sp_hub(ink_canvas *c, float cx, float cy, u32 arg)
{
    (void)arg;
    sm_ball(c, cx, cy, 1.4f, 0xffffff, 0xb7bec7, 0x5f6b78);
}
/* A puff (dust, gas) at its biggest, radius `r` tenths of a point, solid. */
static u32 sp_puff_colour;
static void sp_puff(ink_canvas *c, float cx, float cy, u32 r)
{
    ink_clear_path(P);
    sm_oval(P, cx, cy, (float)r / 10, (float)r / 10);
    ink_fill_path(c, P, 0xff000000u | sp_puff_colour);
}
static void sp_tunnel_lamp(ink_canvas *c, float cx, float cy, u32 night)
{
    sm_tunnel_lamp(c, cx - 8, cy - 8, night);
}
static void sp_marker(ink_canvas *c, float cx, float cy, u32 colour) { sm_marker(c, cx, cy, colour); }

enum { SM_GLOWS = 5 };              /* the lamps' colours, and the blasts' */
static const u32 sm_glow_rgb[SM_GLOWS] = { 0xffaa3c, 0xd060c0, 0x6cd6ff, 0xf5821f, 0xfdb827 };
static struct sm_sprite sp_glows[SM_GLOWS], sp_fl, sp_py, sp_cores[2], sp_bl[2], sp_hb, sp_dust, sp_gas,
                        sp_lamps[2], sp_marks[8];

/* The kept glow for a colour (one of sm_glow_rgb), or NULL. */
static const struct sm_sprite *sm_glow_sprite(u32 rgb)
{
    for (int i = 0; i < SM_GLOWS; i++)
        if (sm_glow_rgb[i] == rgb)
            return &sp_glows[i];
    return NULL;
}
/* A glow of radius r, faded `alpha`, as sm_glow, from the GPU. */
static void sm_glow_gpu(float px, float py, float r, u32 rgb, float alpha)
{
    const struct sm_sprite *s = sm_glow_sprite(rgb);
    if (s && r > 0)
        sm_sprite_draw(s, px, py, r / SM_GLOW_R, alpha > 1 ? 1 : alpha, 0);
}

/* Keep every moving part at this size: false if one has no room on the
 * GPU (then they're drawn with Ink). `marks` are the trouble lights'
 * colours, `nmarks` of them. */
static bool sm_sprites_ready(const u32 *marks, int nmarks)
{
    bool ok = true;
    for (int i = 0; i < SM_GLOWS; i++)
        ok &= sm_sprite_keep(&sp_glows[i], SM_GLOW_R * 2, SM_GLOW_R * 2, sp_glow, sm_glow_rgb[i]);
    ok &= sm_sprite_keep(&sp_fl, 10, 10, sp_flame, 0);
    ok &= sm_sprite_keep(&sp_py, 8, 8, sp_pyro, 0);
    for (u32 i = 0; i < 2; i++) {
        ok &= sm_sprite_keep(&sp_cores[i], 8, 8, sp_core, i);
        ok &= sm_sprite_keep(&sp_bl[i], 18, 18, sp_blades, i);
        ok &= sm_sprite_keep(&sp_lamps[i], 8, 8, sp_tunnel_lamp, i);
    }
    ok &= sm_sprite_keep(&sp_hb, 4, 4, sp_hub, 0);
    sp_puff_colour = 0x8a6a4a;
    ok &= sm_sprite_keep(&sp_dust, 6, 6, sp_puff, 24);
    sp_puff_colour = 0xeef4f8;
    ok &= sm_sprite_keep(&sp_gas, 10, 10, sp_puff, 48);
    for (int i = 0; i < nmarks && i < 8; i++)
        ok &= sm_sprite_keep(&sp_marks[i], 8, 8, sp_marker, marks[i]);
    return ok;
}

/* sm_live and sm_tunnel_lamp from the GPU: x, y the footprint's top left
 * in game points of the map. Frost is left to sm_frost (Ink). */
static void sm_live_gpu(const struct building *b, float x, float y, u32 ms, bool night)
{
    switch (b->kind) {
    case BURNER:
        if (b->on) sm_sprite_draw(&sp_fl, x + 8, y + 7.6f, sm_flicker(ms), 1, 0);
        break;
    case PYRO:
        if (b->on) sm_sprite_draw(&sp_py, x + 7, y + 7, 1, .75f + .25f * sinf((float)ms / 240.0f), 0);
        break;
    case REACTOR: {
        float p = b->on ? .5f + .5f * sinf((float)ms / 330.0f) : 0;
        sm_sprite_draw(&sp_cores[b->on ? 1 : 0], x + 16, y + 16, 1, b->on ? .55f + .45f * p : .8f, 0);
        break;
    }
    case WIND: {
        float a = b->on ? (float)ms / 420.0f : 0;
        a -= 6.2831853f * floorf(a / 6.2831853f);
        sm_sprite_draw(&sp_bl[0], x + 9.4f, y + 9.4f, 1, 1, a);
        sm_sprite_draw(&sp_bl[1], x + 8, y + 8, 1, 1, a);
        sm_sprite_draw(&sp_hb, x + 8, y + 8, 1, 1, 0);
        break;
    }
    case HARVEST:
        if (b->on)
            for (int i = 0; i < 4; i++) {
                float t = (float)((ms / 40 + (u32)i * 13) % 50) / 50.0f;
                sm_sprite_draw(&sp_dust, x + 15 + t * 3, y + 8 + sinf((float)i * 2.1f) * 3 * t,
                               (.8f + t * 1.6f) / 2.4f, (float)(u32)((1 - t) * 120) / 255.0f, 0);
            }
        break;
    case TUNNEL:
        sm_sprite_draw(&sp_lamps[night ? 1 : 0], x + 8, y + 8, 1, 1, 0);
        break;
    }
    if (b->flags & F_LEAK) {
        int w = kinds[b->kind].w * T, h = kinds[b->kind].h * T;
        for (int i = 0; i < 4; i++) {
            float t = (float)((ms / 30 + (u32)i * 19) % 76) / 76.0f;
            float px = x + (float)w * .7f + t * 6 + sinf(t * 6 + (float)i) * 1.5f, py = y + (float)h * .3f - t * 12;
            sm_sprite_draw(&sp_gas, px, py, (1.4f + t * 3.4f) / 4.8f, (float)(u32)((1 - t) * 190) / 255.0f, 0);
        }
    }
    foundry_smooth(false);
}
/* A trouble light from the GPU: `why` indexes the colours given to sm_sprites_ready. */
static void sm_marker_gpu(int why, float cx, float cy)
{
    if (why >= 0 && why < 8)
        sm_sprite_draw(&sp_marks[why], cx, cy, 1, 1, 0);
}
