/* Tiny People: the little people who make GS/OS work. The desktop dims
 * and the front of the computer swings open: inside, on three floors,
 * the crew keep it all going. One turns the big crank for the cogs, one
 * pulls the levers on the switchboard, one stokes the processor's boiler
 * with bits, one stacks files on the conveyor to the disk, one paints
 * the screen, one pedals the power bike, and a runner carries letters
 * up and down the ladder between the letterboxes.
 *
 *   name = Tiny People
 *
 * The house is drawn in its own little pixels (P points each), 240 by
 * 150 of them, scaled to suit the screen. */

#include "saver.h"

#define HW 240                      /* the house, in its pixels */
#define HH 150
#define DUSK INK_HEX(0x1c1c24)

static float P, ox, oy;             /* a pixel's size; the house's top left */
static ink_canvas *c;

static const ink_colour G = INK_HEX(0x61bb46), Y = INK_HEX(0xfdb827), O = INK_HEX(0xf5821f),
                        R = INK_HEX(0xe03a3e), U = INK_HEX(0x963d97), B = INK_HEX(0x009ddc);
#define WALL   INK_HEX(0x34303e)
#define WALL2  INK_HEX(0x3c3848)
#define FLOOR  INK_HEX(0x6b4a34)
#define FLOOR2 INK_HEX(0x8a6244)
#define METAL  INK_HEX(0x9aa0a8)
#define METAL2 INK_HEX(0x6c7280)
#define DARK   INK_HEX(0x14141a)
#define SKIN   INK_HEX(0xf0c8a0)
#define WHITE  INK_HEX(0xf4f4f0)
#define ROOF   INK_HEX(0x4a2c3c)

/* A rectangle in house pixels. */
static void r(float x, float y, float w, float h, ink_colour colour)
{
    ink_rect(c, ox + x * P, oy + y * P, w * P + 0.3f, h * P + 0.3f, colour);
}

static void disc(float x, float y, float radius, ink_colour colour)
{
    ink_circle(c, ox + x * P, oy + y * P, radius * P, colour);
}

/* ---- The crew ----
 * Each tiny person is 5 pixels wide and 9 tall, from their feet. */
enum { STAND, WALK1, WALK2, ARMS_UP, ARMS_DOWN, CLIMB1, CLIMB2, CARRY, PEDAL1, PEDAL2 };

static void person(float x, float feet, int pose, ink_colour shirt, ink_colour hair, bool left)
{
    float y = feet - 9;
    r(x + 1, y, 3, 1, hair);                           /* hair */
    r(x + 1, y + 1, 3, 2, SKIN);                       /* face */
    r(x + (left ? 1 : 3), y + 1.5f, 0.6f, 0.6f, DARK); /* an eye, looking the way they go */
    r(x + 1, y + 3, 3, 3, shirt);                      /* body */
    switch (pose) {                                    /* arms */
    case ARMS_UP:   r(x, y + 1, 1, 2, SKIN); r(x + 4, y + 1, 1, 2, SKIN); break;
    case CARRY:     r(x + (left ? -1 : 4), y + 3, 2, 1, SKIN); break;
    case CLIMB1:    r(x, y + 2, 1, 2, SKIN); r(x + 4, y + 3, 1, 2, SKIN); break;
    case CLIMB2:    r(x, y + 3, 1, 2, SKIN); r(x + 4, y + 2, 1, 2, SKIN); break;
    default:        r(x, y + 3, 1, 2, shirt); r(x + 4, y + 3, 1, 2, shirt); break;
    }
    ink_colour legs = INK_HEX(0x2a3a6a);
    switch (pose) {                                    /* legs */
    case WALK1: case PEDAL1: case CLIMB1:
        r(x + 1, y + 6, 1, 3, legs); r(x + 3, y + 6, 1, 2, legs); break;
    case WALK2: case PEDAL2: case CLIMB2:
        r(x + 1, y + 6, 1, 2, legs); r(x + 3, y + 6, 1, 3, legs); break;
    default:
        r(x + 1, y + 6, 1, 3, legs); r(x + 3, y + 6, 1, 3, legs); break;
    }
}

/* ---- The rooms ----
 * Floors (their tops): 54, 98 and 142. The ladder is at x 214. */
#define F3 54.0f
#define F2 98.0f
#define F1 142.0f
#define LADDER 214.0f

static void cog(float cx, float cy, float radius, int teeth, float turn, ink_colour colour)
{
    ink_path *p = ink_new_path();
    if (!p)
        return;
    for (int i = 0; i < teeth * 4; i++) {
        float a = turn + (float)i * 6.2832f / (float)(teeth * 4);
        float rr = (i % 4 == 1 || i % 4 == 2) ? radius : radius * 0.78f;
        float x = ox + (cx + cosf(a) * rr) * P, y = oy + (cy + sinf(a) * rr) * P;
        if (i == 0) ink_move_to(p, x, y); else ink_line_to(p, x, y);
    }
    ink_close(p);
    ink_fill_path(c, p, colour);
    ink_dispose_path(p);
    disc(cx, cy, radius * 0.35f, DARK);
    disc(cx, cy, radius * 0.15f, colour);
}

static void house_still(void)
{
    /* The roof, the walls and the floors. */
    ink_path *roof = ink_new_path();
    if (roof) {
        ink_move_to(roof, ox - 8 * P, oy + 12 * P);
        ink_line_to(roof, ox + HW / 2.0f * P, oy - 18 * P);
        ink_line_to(roof, ox + (HW + 8) * P, oy + 12 * P);
        ink_close(roof);
        ink_fill_path(c, roof, ROOF);
        ink_dispose_path(roof);
    }
    r(176, -16, 12, 20, ROOF);                          /* the chimney */
    r(174, -18, 16, 3, INK_HEX(0x5a3a4c));
    for (int i = 0; i < 6; i++)                         /* the badge's stripes, under the eaves */
        r(96 + i * 8, 2, 8, 4, ink_rainbow[i]);
    r(0, 12, HW, HH - 12, WALL);
    for (int i = 0; i < 3; i++) {
        float top = i == 0 ? 12 : i == 1 ? F3 + 4 : F2 + 4;
        for (float y = top + 3; y < top + 38; y += 6)   /* wallpaper stripes */
            r(2, y, HW - 4, 1, WALL2);
    }
    float floors[3] = { F3, F2, F1 };
    for (int i = 0; i < 3; i++) {
        r(0, floors[i], HW, 4, FLOOR);
        r(0, floors[i], HW, 1, FLOOR2);
    }
    r(-4, 12, 4, HH - 4, INK_HEX(0x24202c));          /* the outer walls */
    r(HW, 12, 4, HH - 4, INK_HEX(0x24202c));
    r(-8, HH, HW + 16, 4, METAL2);                      /* the base */

    /* The ladder through the floors, with holes cut for it. */
    for (int i = 0; i < 2; i++)
        r(LADDER - 2, floors[i], 12, 4, DARK);
    r(LADDER - 1, 14, 1, F1 - 14, METAL);
    r(LADDER + 8, 14, 1, F1 - 14, METAL);
    for (float y = 18; y < F1; y += 5)
        r(LADDER, y, 8, 1, METAL2);

    /* Top floor: the display room. The screen, and the power bike. */
    r(20, 18, 96, 30, METAL2);
    r(22, 20, 92, 26, DARK);
    r(64, 48, 8, 6, METAL2);
    r(140, 38, 14, 2, METAL);                           /* the bike's frame */
    r(146, 30, 2, 10, METAL);
    r(140, 29, 6, 2, DARK);                             /* the seat */
    r(156, 34, 3, 12, METAL);                           /* a cable to the screen */
    r(118, 32, 38, 1, Y);

    /* Middle floor: the processor. Cog housing, switchboard, boiler. */
    r(8, 60, 70, 36, INK_HEX(0x2a2632));
    r(96, 70, 46, 22, METAL2);                          /* the switchboard */
    r(98, 72, 42, 18, DARK);
    r(160, 64, 30, 34, INK_HEX(0x5a5e68));            /* the boiler */
    r(162, 66, 26, 30, INK_HEX(0x484c56));
    r(167, 84, 16, 10, DARK);                           /* its door */
    r(172, 50, 6, 14, INK_HEX(0x5a5e68));             /* its pipe, up to the chimney */

    /* Bottom floor: files to the disk. The conveyor, the disk, the
     * letterbox by the ladder. */
    r(10, 130, 110, 4, METAL2);                         /* the belt */
    r(10, 134, 4, 8, METAL);
    r(116, 134, 4, 8, METAL);
    r(140, 108, 44, 34, INK_HEX(0x3a3a46));           /* the disk */
    r(144, 112, 36, 4, METAL);                          /* its slot */
    for (int i = 0; i < 6; i++)
        r(146 + i * 5, 124, 4, 3, i < 3 ? G : DARK);
    r(196, 122, 10, 8, R);                              /* letterboxes: by the ladder on each floor */
    r(196, 78, 10, 8, R);
    r(196, 34, 10, 8, R);
}

/* ---- What moves ---- */

static float letter_y = F1;         /* the runner, on the ladder */
static int letter_dir = -1;         /* going up */
static float letter_wait;
static float painter_x = 30;
static int painter_dir = 1;
static float stacker_x = 120, box_x[5];
static bool carrying;
static int lever_at;
static float lever_t;
static float stoker_x = 150;
static bool stoker_full = true;
static float smoke_t;
static u32 screen_dots[46 * 13];    /* the picture on the big screen, being painted */
static int paint_at;

void saver_start(struct saver *s)
{
    /* From the smoke's top (50 above the house) to the base's foot (HH + 4). */
    P = floorf(saver_min(s->w * 0.9f / HW, (s->h - 40) * 0.92f / (HH + 54)) * 2) / 2;
    if (P < 1)
        P = 1;
    ox = floorf((s->w - HW * P) / 2);
    oy = floorf((s->h - (HH + 54) * P) / 2 + 50 * P + 12);
    saver_dim_base(DUSK, 70);                           /* the desktop, dimmed behind */
    c = s->base;
    house_still();
    for (int i = 0; i < 5; i++)
        box_x[i] = 10 + (float)i * 22;
    for (int i = 0; i < 46 * 13; i++)
        screen_dots[i] = 0;
}

void saver_update(struct saver *s, float dt)
{
    (void)s;
    /* The runner: up and down the ladder, posting a letter at each floor. */
    if (letter_wait > 0) {
        letter_wait -= dt;
    } else {
        letter_y += (float)letter_dir * 26 * dt;
        if (letter_y <= F3 && letter_dir < 0) letter_y = F3, letter_dir = 1, letter_wait = 1.2f;
        if (letter_y >= F1 && letter_dir > 0) letter_y = F1, letter_dir = -1, letter_wait = 1.2f;
        if (fabsf(letter_y - F2) < 0.4f && letter_wait <= 0) letter_wait = 0.8f, letter_y += (float)letter_dir;
    }
    /* The painter, along the screen, colouring it in dot by dot. */
    painter_x += (float)painter_dir * 14 * dt;
    if (painter_x > 108) painter_dir = -1;
    if (painter_x < 22) painter_dir = 1;
    static float brush;
    brush += dt;
    while (brush > 0.05f) {
        brush -= 0.05f;
        int col = (int)((painter_x - 20) / 2), row = saver_random_below(13);
        if (col >= 0 && col < 46) {
            int band = row * 6 / 13;                    /* the six stripes, top to bottom */
            screen_dots[row * 46 + col] = ink_rainbow[band];
        }
        if (++paint_at > 46 * 13 * 3) {             /* a fresh canvas now and then */
            paint_at = 0;
            for (int i = 0; i < 46 * 13; i++) screen_dots[i] = 0;
        }
    }
    /* The stacker: takes a box off the end of the belt into the disk. */
    for (int i = 0; i < 5; i++) {
        box_x[i] += 9 * dt;
        if (box_x[i] > 112 && !carrying) { box_x[i] = -1000; carrying = true; }
    }
    for (int i = 0; i < 5; i++)
        if (box_x[i] < -500 && !carrying) {
            float least = 1000;
            for (int k = 0; k < 5; k++) if (box_x[k] > -500 && box_x[k] < least) least = box_x[k];
            box_x[i] = least - 22 < 2 ? least - 22 : 2;
        }
    if (carrying) {
        stacker_x += 22 * dt;
        if (stacker_x >= 136) { carrying = false; }
    } else if (stacker_x > 120) {
        stacker_x -= 22 * dt;
    }
    /* The levers: one after another, along the board. */
    lever_t += dt;
    if (lever_t > 0.6f) { lever_t = 0; lever_at = (lever_at + 1) % 6; }
    /* The stoker: a shovel of bits from the bin to the boiler, and back. */
    stoker_x += (stoker_full ? 1 : -1) * 16 * dt;
    if (stoker_x > 156) stoker_full = false;
    if (stoker_x < 146) stoker_full = true;
    smoke_t += dt;
}

/* The moving parts, drawn each frame. */
void saver_draw(struct saver *s)
{
    c = s->screen;
    float t = s->t;
    bool step = ((int)(t * 6)) % 2;

    /* The big screen: the picture as painted so far. */
    for (int row = 0; row < 13; row++)
        for (int col = 0; col < 46; col++)
            if (screen_dots[row * 46 + col])
                r(22 + col * 2, 20 + row * 2, 2, 2, screen_dots[row * 46 + col]);
    person(painter_x, F3, step ? ARMS_UP : STAND, Y, INK_HEX(0x6a3a1a), painter_dir < 0);
    r(painter_x + (painter_dir < 0 ? -1 : 4), F3 - 12, 1, 4, METAL);   /* the brush */
    r(painter_x + (painter_dir < 0 ? -1 : 4), F3 - 13, 1, 1, ink_rainbow[(int)(t * 3) % 6]);

    /* The power bike: pedalling, its wheel going round, the cable lit. */
    person(141, F3 - 7, step ? PEDAL1 : PEDAL2, G, DARK, false);
    disc(140, 44, 5, METAL2);
    disc(140, 44, 3.5f, DARK);
    float a = t * 8;
    r(140 + cosf(a) * 3 - 0.5f, 44 + sinf(a) * 3 - 0.5f, 1, 1, METAL);
    r(118 + (float)((int)(t * 30) % 38), 32, 3, 1, WHITE);              /* power along the cable */

    /* The cogs, and the cranker. */
    cog(28, 76, 13, 10, t * 1.2f, METAL);
    cog(50, 70, 9, 7, -t * 1.2f * 13 / 9 + 0.2f, Y);
    cog(62, 86, 7, 6, t * 1.2f * 13 / 7, O);
    float crank = t * 1.2f, hx = 28 + cosf(crank) * 8, hy = 76 + sinf(crank) * 8;
    ink_path *rod = ink_new_path(), *pen = ink_new_path();
    if (rod && pen) {                                   /* the cranker's arm on the handle */
        ink_move_to(rod, ox + 12.5f * P, oy + 92 * P);
        ink_line_to(rod, ox + hx * P, oy + hy * P);
        ink_stroke(pen, rod, P, INK_CAP_ROUND, INK_JOIN_ROUND, 4);
        ink_fill_path(c, pen, SKIN);
    }
    ink_dispose_path(rod);
    ink_dispose_path(pen);
    r(hx - 1, hy - 1, 2, 2, R);                         /* the handle */
    person(8, F2, STAND, R, INK_HEX(0xd8b040), false);

    /* The switchboard: six levers, lamps lit by the last one pulled. */
    for (int i = 0; i < 6; i++) {
        bool down = i == lever_at;
        r(102 + i * 6, down ? 82 : 76, 2, 6, METAL);
        r(101 + i * 6, down ? 87 : 74, 4, 2, down ? R : INK_HEX(0x404048));
        r(102 + i * 6, 72.5f, 3, 1.5f, i <= lever_at ? ink_rainbow[i] : INK_HEX(0x303038));
    }
    person(100 + lever_at * 6 - 1, F2, lever_t < 0.3f ? ARMS_DOWN : ARMS_UP, B, INK_HEX(0x202020), false);

    /* The boiler: its fire, and the stoker's shovel of bits. */
    ink_colour flame = ((int)(t * 8)) % 2 ? O : Y;
    r(169, 87, 12, 6, flame);
    r(171, 85, 4, 3, R);
    person(stoker_x, F2, step ? WALK1 : WALK2, U, INK_HEX(0xe0e0e0), !stoker_full);
    if (stoker_full)
        for (int i = 0; i < 3; i++)
            r(stoker_x + 5 + i, F2 - 6 - (i % 2), 1, 1, ink_rainbow[(i + (int)(t * 4)) % 6]);

    /* Smoke from the chimney: puffs in the six colours, drifting up. */
    for (int i = 0; i < 5; i++) {
        float age = saver_wrap(smoke_t + (float)i * 0.7f, 3.5f);
        disc(182 + age * 6 + sinf(age * 3) * 2, -20 - age * 10, 2 + age * 1.4f, ink_rainbow[(i + (int)(smoke_t / 3.5f)) % 6]);
    }

    /* The conveyor: boxes (files) moving to the disk, and the stacker. */
    for (int i = 0; i < 5; i++)
        if (box_x[i] > -500 && box_x[i] < 116) {
            r(box_x[i], 124, 8, 6, INK_HEX(0xd8c090));
            r(box_x[i] + 1, 126, 6, 1, INK_HEX(0x9a8060));
        }
    for (float x = 12 + saver_wrap(t * 9, 6); x < 118; x += 6)
        r(x, 131, 2, 1, DARK);                                           /* the belt moving */
    person(stacker_x, F1, carrying ? CARRY : (step ? WALK1 : WALK2), O, INK_HEX(0x3a2010), !carrying && stacker_x > 120);
    if (carrying)
        r(stacker_x + 3, F1 - 8, 6, 4, INK_HEX(0xd8c090));
    static const int lit[6] = { 0, 1, 2, 3, 4, 5 };
    r(146 + lit[(int)(t * 4) % 6] * 5, 124, 4, 3, Y);                    /* the disk's busy light */

    /* The runner, with a letter. */
    float lx = LADDER + 1;
    bool climbing = letter_wait <= 0;
    person(lx, letter_y, climbing ? (((int)(letter_y / 3)) % 2 ? CLIMB1 : CLIMB2) : ARMS_UP, INK_HEX(0x40a0a0),
           INK_HEX(0x804020), true);
    r(lx - 2, letter_y - 7, 3, 2, WHITE);

    /* Clouds of letters at the letterbox being posted to. */
    if (!climbing) {
        float y = letter_y - 20;
        r(197, y, 8, 5, WHITE);
        r(198, y + 1, 6, 1, R);
    }

    saver_drawn(ox - 10 * P, oy - 60 * P, (HW + 20) * P, (HH + 70) * P);
}
