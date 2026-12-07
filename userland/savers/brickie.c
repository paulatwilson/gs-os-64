/* Brickie: a builder turns up and lays a brick wall across the desktop,
 * course by course, up on his scaffold as it rises. He steps back, gives
 * it a thumbs up... it wobbles, and down it comes. He sweeps up, puts
 * his hat back on, and starts again.
 *
 *   name = Brickie
 */

#include "saver.h"

#define COURSES  14
#define MAX_COLS 40
#define LAY_S    0.16f              /* one brick */
#define WALK     2.6f               /* bricks a second, walking */

static float PX, BW, BH;            /* a pixel; a brick's width and height */
static float wall_x, ground;        /* the wall's left, the ground's top */
static int wall_cols;               /* whole bricks a course */
static u32 *original;
static ink_canvas *base;

#define BRICK  INK_HEX(0xb85a40)
#define BRICK2 INK_HEX(0xc8704e)
#define BRICK3 INK_HEX(0xa04c36)
#define MORTAR INK_HEX(0xd8d0c0)
#define POLE   INK_HEX(0x9aa0a8)
#define PLANK  INK_HEX(0xb08850)

/* The builder: 16 by 18. */
static const char *const looks[7][18] = {
    { ".....yyyyy......", "....yyyyyyy.....", "...YYYYYYYYY....", ".....sssss......", ".....skssk......",
      ".....sssss......", ".....skkks......", "....wooooow.....", "...wwoOOOoww....", "...swooooows....",
      "...s.ooooo.s....", ".....OOOOO......", ".....bbbbb......", ".....bb.bb......", ".....bb.bb......",
      ".....bb.bb......", ".....bb.bb......", "....BBB.BBB....." },                      /* standing */
    { ".....yyyyy......", "....yyyyyyy.....", "...YYYYYYYYY....", ".....sssss......", ".....sssks......",
      ".....sssss......", ".....skkks......", "....wooooow.....", "...wwoOOOoww....", "...swooooows....",
      "....sooooos.....", ".....OOOOO......", ".....bbbbb......", "....bb...bb.....", "...bb.....bb....",
      "...bb.....bb....", "..BB.......BB...", "..BBB......BBB.." },                      /* walking */
    { ".....yyyyy......", "....yyyyyyy.....", "...YYYYYYYYY....", ".....sssss......", ".....sssks......",
      ".....sssss......", ".....skkks......", "....wooooow.....", "...wwoOOOoww....", "...swooooows....",
      "....sooooos.....", ".....OOOOO......", ".....bbbbb......", "......bbb.......", "......bb........",
      ".....bb.b.......", ".....bb.bb......", "....BBBBBBB....." },                      /* walking */
    { ".....yyyyy......", "....yyyyyyy.....", "...YYYYYYYYY....", ".....sssss......", ".....sssks......",
      ".....sssss......", ".....skkks......", "....woooowwwss..", "...wwoOOOo..stt.", "...swoooo....tt.",
      "...s.ooooo......", ".....OOOOO......", ".....bbbbb......", ".....bb.bb......", ".....bb.bb......",
      ".....bb.bb......", ".....bb.bb......", "....BBB.BBB....." },                      /* laying, trowel out */
    { "..s..yyyyy..s...", "..s.yyyyyyy.s...", "..sYYYYYYYYYs...", "..w..sssss..w...", "..w..skssk..w...",
      "..w..sssss..w...", "..ww.skkks.ww...", "...wwoooooww....", "....woOOOow.....", "....ooooooo.....",
      ".....ooooo......", ".....OOOOO......", ".....bbbbb......", ".....bb.bb......", ".....bb.bb......",
      ".....bb.bb......", ".....bb.bb......", "....BBB.BBB....." },                      /* hooray */
    { "................", "................", "................", ".....sssss......", ".....kskks......",
      ".....sssss......", "......kkk.......", "..s.wooooow.s...", "..swwoOOOowws...", "....woooooow....",
      "....sooooos.....", ".....OOOOO......", ".....bbbbb......", ".....bb.bb......", ".....bb.bb......",
      ".....bb.bb......", ".....bb.bb......", "....BBB.BBB....." },                      /* oh no: hat gone */
    { "................", "................", "................", ".....sssss......", ".....sssks......",
      ".....sssss......", ".....skkks......", "....wooooow.....", "...wwoOOOoww....", "...swooooows....",
      "....sooooo.s....", ".....OOOOO..t...", ".....bbbbb..t...", ".....bb.bb..t...", ".....bb.bb.ttt..",
      ".....bb.bb.ttt..", ".....bb.bb......", "....BBB.BBB....." },                      /* sweeping */
};
enum { STAND, WALK1, WALK2, LAY, HOORAY, OH_NO, SWEEP };
static const ink_colour colours[10] = {
    INK_HEX(0xfdb827), INK_HEX(0xd89a10), INK_HEX(0xf0c8a0), INK_HEX(0x1c1418), INK_HEX(0xf5821f),
    INK_HEX(0xe8e8e0), INK_HEX(0x3a5aa0), INK_HEX(0x6a4020), INK_HEX(0xf4f4f0), INK_HEX(0x9aa0a8) };
#define KEYS "yYskoObBwt"

/* ---- The wall ---- */

static int laid;                    /* bricks laid so far */
static int per_course(int course) { return course % 2 ? wall_cols + 1 : wall_cols; }   /* halves at the ends */
static int total;

/* Where brick n is, and how wide. */
static void brick_at(int n, float *x, float *y, float *w, int *course_out)
{
    int course = 0;
    while (n >= per_course(course)) {
        n -= per_course(course);
        course++;
    }
    if (course % 2)
        n = per_course(course) - 1 - n;          /* odd courses go right to left: no walking back */
    float left = wall_x, width = BW;
    if (course % 2) {                       /* this course starts and ends with half bricks */
        if (n == 0) width = BW / 2;
        else left += BW / 2 + (float)(n - 1) * BW;
        if (n == wall_cols) width = BW / 2;
    } else {
        left += (float)n * BW;
    }
    if (course % 2 && n == 0)
        left = wall_x;
    *x = left;
    *y = ground - (float)(course + 1) * BH;
    *w = width;
    if (course_out) *course_out = course;
}

static void draw_brick(ink_canvas *c, float x, float y, float w, int n)
{
    ink_rect(c, x, y, w, BH, MORTAR);
    ink_colour shade = n % 3 == 0 ? BRICK2 : n % 3 == 1 ? BRICK : BRICK3;
    ink_rect(c, x + PX * 0.5f, y + PX * 0.5f, w - PX, BH - PX, shade);
    ink_rect(c, x + PX * 0.5f, y + PX * 0.5f, w - PX, PX * 0.7f, BRICK2);
}

/* ---- The story ---- */

enum { BUILDING, DOWN, ADMIRE, WOBBLE, FALL, SWEEPING };
static int stage = BUILDING;
static float stage_t, lay_t;
static float man_x, man_y, man_tx;  /* his left, his feet; where he's walking to */
static bool facing_left;
static float hat_x, hat_y, hat_vy;  /* the hat, once it's flown */

static struct rubble { float x, y, w, vx, vy, turn, spin; int n; bool rest; } bricks[COURSES * (MAX_COLS + 1)];
static struct puff { float x, y, age; } puffs[32];

static void puff(float x, float y)
{
    for (int i = 0; i < 32; i++)
        if (puffs[i].age <= 0 || puffs[i].age > 1.2f) {
            puffs[i] = (struct puff){ x, y, 0.01f };
            return;
        }
}

static float scaffold(void)          /* the plank's height above the ground he stands on */
{
    int course = 0, n = laid;
    while (course < COURSES && n >= per_course(course))
        n -= per_course(course), course++;
    return course > 3 ? (float)(course - 3) * BH : 0;
}

void saver_start(struct saver *s)
{
    base = s->base;
    PX = floorf(s->h / 260);
    if (PX < 2) PX = 2;
    BW = 12 * PX;
    BH = 6 * PX;
    wall_cols = (int)(s->w * 0.55f / BW);
    if (wall_cols > MAX_COLS) wall_cols = MAX_COLS;
    wall_x = floorf((s->w - (float)wall_cols * BW) / 2);
    ground = s->h - 10 * PX;
    total = 0;
    for (int c = 0; c < COURSES; c++)
        total += per_course(c);
    /* The ground: a strip of paving under the wall. */
    ink_rect(base, 0, ground, s->w, s->h - ground, INK_HEX(0x5a5a64));
    ink_rect(base, 0, ground, s->w, PX, INK_HEX(0x8a8a96));
    for (float x = 0; x < s->w; x += 16 * PX)
        ink_rect(base, x, ground + PX, PX * 0.6f, s->h - ground, INK_HEX(0x4a4a54));
    /* The pile of bricks he works from. */
    for (int k = 0; k < 4; k++)
        for (int i = 0; i < 4 - k; i++)
            draw_brick(base, wall_x - 7 * BW + (float)i * BW + (float)k * BW / 2, ground - (float)(k + 1) * BH, BW, i + k);
    original = saver_copy_base();                    /* the desktop with the ground: what's left when the wall goes */
    man_x = wall_x - 2 * BW;
    man_tx = wall_x;
    man_y = ground;
}

static void say_pose(int *pose, struct saver *s)
{
    bool step = (int)(s->t * 7) % 2;
    *pose = fabsf(man_tx - man_x) > 0.5f ? (step ? WALK1 : WALK2) : STAND;
}

void saver_update(struct saver *s, float dt)
{
    stage_t += dt;
    float speed = WALK * BW;
    if (fabsf(man_tx - man_x) > 0.5f) {             /* walking somewhere */
        float d = man_tx - man_x, stepx = speed * dt;
        facing_left = d < 0;
        man_x += fabsf(d) < stepx ? d : (d > 0 ? stepx : -stepx);
    }

    switch (stage) {
    case BUILDING: {
        float x, y, w;
        int course;
        brick_at(laid, &x, &y, &w, &course);
        man_y = ground - scaffold();
        bool back = course % 2;                      /* laying right to left */
        man_tx = back ? x + 2 * PX : x + w - 14 * PX;
        if (fabsf(man_tx - man_x) > 0.5f)
            break;
        facing_left = back;
        lay_t += dt;
        if (lay_t >= LAY_S) {
            lay_t = 0;
            draw_brick(base, x, y, w, laid);
            saver_changed(x, y, w, BH);
            if (++laid >= total) {
                stage = DOWN;
                stage_t = 0;
            }
        }
        break;
    }
    case DOWN:                                       /* down off the scaffold, and back to look */
        man_y += (ground - man_y) * dt * 4;
        man_tx = wall_x - 5 * BW;
        if (fabsf(man_tx - man_x) < 0.5f && ground - man_y < 1) {
            man_y = ground;
            stage = ADMIRE;
            stage_t = 0;
            facing_left = false;
        }
        break;
    case ADMIRE:
        if (stage_t > 2.2f) {
            stage = WOBBLE;
            stage_t = 0;
            saver_restore(original, 0, ground - (float)(COURSES + 6) * BH, s->w, (float)(COURSES + 6) * BH);
            for (int i = 0; i < total; i++) {
                struct rubble *b = &bricks[i];
                int course;
                brick_at(i, &b->x, &b->y, &b->w, &course);
                b->n = i;
                b->vx = (saver_random() - 0.3f) * 160 * PX / 4 + (float)course * 10;
                b->vy = -saver_random() * 60;
                b->turn = 0;
                b->spin = (saver_random() - 0.5f) * 6;
                b->rest = false;
            }
            /* the scaffold too: it's in the base, under where the wall was */
        }
        break;
    case WOBBLE:
        if (stage_t > 1.6f) {
            stage = FALL;
            stage_t = 0;
            hat_x = man_x + 4 * PX;
            hat_y = man_y - 18 * PX;
            hat_vy = -260;
        }
        break;
    case FALL: {
        for (int i = 0; i < total; i++) {
            struct rubble *b = &bricks[i];
            float course = (ground - b->y) / BH - 1;
            if (b->rest || stage_t < ((float)COURSES - 1 - course) * 0.05f)   /* the top goes first */
                continue;
            b->vy += 900 * dt;
            b->x += b->vx * dt;
            b->y += b->vy * dt;
            b->turn += b->spin * dt;
            if (b->y + BH >= ground) {
                b->y = ground - BH;
                if (b->vy > 120) {
                    if (saver_random() < 0.08f)
                        puff(b->x + b->w / 2, ground);
                    b->vy = -b->vy * 0.3f;
                    b->vx *= 0.6f;
                    b->spin *= 0.5f;
                } else {
                    b->rest = true;
                    b->turn = 0;
                }
            }
        }
        hat_vy += 900 * dt;
        hat_y += hat_vy * dt;
        hat_x -= 60 * dt;
        if (hat_y > ground - 3 * PX) hat_y = ground - 3 * PX, hat_vy = 0;
        if (stage_t > 4.5f) {
            stage = SWEEPING;
            stage_t = 0;
        }
        break;
    }
    case SWEEPING:                                   /* sweep across, the rubble fading */
        man_tx = wall_x + (float)wall_cols * BW + 6 * BW;
        if (fabsf(man_tx - man_x) < 0.5f) {
            stage = BUILDING;
            stage_t = 0;
            laid = 0;
            man_tx = wall_x;
        }
        break;
    }
    for (int i = 0; i < 32; i++)
        if (puffs[i].age > 0)
            puffs[i].age += dt;
}

void saver_draw(struct saver *s)
{
    ink_canvas *c = s->screen;
    /* The scaffold, as high as he is. */
    float plank = scaffold();
    if (stage == BUILDING && plank > 0) {
        float left = wall_x - BW, right = wall_x + (float)wall_cols * BW + BW;
        for (float x = left; x <= right; x += 6 * BW)
            ink_rect(c, x, ground - plank, PX, plank, POLE);
        ink_rect(c, left, ground - plank, right - left + PX, 2 * PX, PLANK);
        saver_drawn(left, ground - plank, right - left + 2 * PX, plank);
    }

    /* The wall moving, or in pieces. */
    if (stage == WOBBLE) {
        float lean = sinf(stage_t * 9) * stage_t * 0.9f;
        for (int i = 0; i < total; i++) {
            float x, y, w;
            int course;
            brick_at(i, &x, &y, &w, &course);
            draw_brick(c, x + lean * (float)(course + 1) * PX * 0.5f, y, w, i);
        }
        float h = (float)COURSES * BH;
        saver_drawn(wall_x - 4 * BW, ground - h, (float)wall_cols * BW + 8 * BW, h);
    } else if (stage == FALL || stage == SWEEPING) {
        for (int i = 0; i < total; i++) {
            struct rubble *b = &bricks[i];
            if (stage == SWEEPING && b->x + b->w < man_x + 4 * PX)
                continue;                        /* swept up already */
            ink_path *p = ink_new_path();
            if (!p)
                break;
            float cx = b->x + b->w / 2, cy = b->y + BH / 2, cs = cosf(b->turn), sn = sinf(b->turn);
            float hw = b->w / 2, hh = BH / 2;
            float px[4] = { -hw, hw, hw, -hw }, py[4] = { -hh, -hh, hh, hh };
            for (int k = 0; k < 4; k++) {
                float x = cx + px[k] * cs - py[k] * sn, y = cy + px[k] * sn + py[k] * cs;
                if (k == 0) ink_move_to(p, x, y); else ink_line_to(p, x, y);
            }
            ink_close(p);
            ink_fill_path(c, p, b->n % 3 ? BRICK : BRICK2);
            ink_dispose_path(p);
            saver_drawn(cx - hw - hh, cy - hw - hh, 2 * (hw + hh), 2 * (hw + hh));
        }
        for (int i = 0; i < 32; i++)
            if (puffs[i].age > 0 && puffs[i].age < 1.2f) {
                float r = (4 + puffs[i].age * 14) * PX;
                ink_circle(c, puffs[i].x, puffs[i].y - r / 2, r,
                           (u32)((1.2f - puffs[i].age) / 1.2f * 120) << 24 | 0xc8c0b0);
                saver_drawn(puffs[i].x - r, puffs[i].y - 1.5f * r, 2 * r, 2 * r);
            }
        if (stage == FALL || stage == SWEEPING) {     /* his hat, on the ground */
            ink_rect(c, hat_x, hat_y, 7 * PX, 2 * PX, colours[0]);
            ink_rect(c, hat_x - PX, hat_y + 2 * PX, 9 * PX, PX, colours[1]);
            saver_drawn(hat_x - PX, hat_y, 9 * PX, 3 * PX);
        }
    }

    /* Him. */
    int pose;
    say_pose(&pose, s);
    if (stage == BUILDING && pose == STAND)
        pose = lay_t < LAY_S / 2 ? LAY : STAND;
    if (stage == ADMIRE)
        pose = stage_t > 0.8f ? HOORAY : STAND;
    if (stage == WOBBLE)
        pose = STAND;
    if (stage == FALL)
        pose = OH_NO;
    if (stage == SWEEPING)
        pose = (int)(s->t * 6) % 2 ? SWEEP : OH_NO;
    float x = man_x, y = man_y - 18 * PX;
    saver_pixels(c, looks[pose], 18, x, y, PX, KEYS, colours, facing_left);
    saver_drawn(x, y, 16 * PX, 18 * PX);
    if (pose == LAY || (stage == BUILDING && pose == STAND)) {       /* a brick in his other hand */
        ink_rect(c, x + (facing_left ? 10 : -2) * PX, y + 9 * PX, 6 * PX, 3 * PX, BRICK);
    }
}
