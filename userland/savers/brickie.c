/* Brickie: a crew of builders put up a brick wall on the desktop, fast,
 * up on their scaffolds as it rises. They cheer... and the monster stomps
 * in and smashes lumps out of it, roaring, then stomps off. The crew come
 * back and patch the holes. Every third visit it knocks the whole lot
 * down, and they start a new wall somewhere else.
 *
 * Against burn-in: the desktop is dimmed, each wall goes up in a new
 * place and size, and the monster crosses most of the screen.
 *
 *   name = Brickie
 *
 * The monster is our own (purple, one horn, orange spikes). */

#include "saver.h"

#define MAX_COURSES 32
#define MAX_COLS    64
#define BUILDERS    4
#define RUBBLE      2200
#define PUFFS       64
#define LAY_S       0.08f
#define VOID_KEEP   120             /* how much of the desktop's brightness is kept */

static float PX, BW, BH, MP, W, H, ground;
static float wall_x;
static int wall_cols, courses;
static u8 laid[MAX_COURSES][MAX_COLS + 1], claimed[MAX_COURSES][MAX_COLS + 1];
static u32 *dimmed;
static ink_canvas *base;

#define BRICK  INK_HEX(0xb85a40)
#define BRICK2 INK_HEX(0xc8704e)
#define BRICK3 INK_HEX(0xa04c36)
#define MORTAR INK_HEX(0xd8d0c0)
#define POLE   INK_HEX(0x9aa0a8)
#define PLANK  INK_HEX(0xb08850)

/* The builders: 16 by 18. */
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
/* Each builder's colours: hat, hat's shade, skin, dark, vest, stripe,
 * jeans, boots, sleeves, tools. The hats and vests differ. */
static const ink_colour crew_colours[4][10] = {
    { INK_HEX(0xfdb827), INK_HEX(0xd89a10), INK_HEX(0xf0c8a0), INK_HEX(0x1c1418), INK_HEX(0xf5821f),
      INK_HEX(0xe8e8e0), INK_HEX(0x3a5aa0), INK_HEX(0x6a4020), INK_HEX(0xf4f4f0), INK_HEX(0x9aa0a8) },
    { INK_HEX(0xf4f4f0), INK_HEX(0xc8c8c8), INK_HEX(0xc89870), INK_HEX(0x1c1418), INK_HEX(0x61bb46),
      INK_HEX(0xe8e8e0), INK_HEX(0x2a3a6a), INK_HEX(0x3a2a20), INK_HEX(0xf4f4f0), INK_HEX(0x9aa0a8) },
    { INK_HEX(0xe03a3e), INK_HEX(0xa82a2e), INK_HEX(0x8a5a3a), INK_HEX(0x1c1418), INK_HEX(0xfdb827),
      INK_HEX(0xe8e8e0), INK_HEX(0x4a4a5a), INK_HEX(0x6a4020), INK_HEX(0xf4f4f0), INK_HEX(0x9aa0a8) },
    { INK_HEX(0x009ddc), INK_HEX(0x0078a8), INK_HEX(0xf0c8a0), INK_HEX(0x1c1418), INK_HEX(0xf5821f),
      INK_HEX(0xe8e8e0), INK_HEX(0x3a5aa0), INK_HEX(0x2a2a2a), INK_HEX(0xf4f4f0), INK_HEX(0x9aa0a8) },
};
#define KEYS "yYskoObBwt"

/* The monster: 26 by 28, facing right. */
static const char *const monster_looks[4][28] = {
    { /* walk1 */
      "...............yy.........", "..............yyy.........", "............######........", "...........########.......",
      "..........##wwk#####......", "..........##wkk######.....", "..........############....", "..........#############...",
      "..........######kkkkkkk...", "..........#####wkwkwkw....", "...........###########....", ".....o.....#########......",
      "....ooo...##########......", "...ooo#..###lllll####.....", "...oo#####llllllll###.....", "..oo######lllllllll##dd...",
      "..o#######lllllllll#ddd...", ".oo#######lllllllll##.dd..", ".o########lllllllll##.....", "o#########llllllll###.....",
      "##..######lllllll####.....", "#....#####lllll#####......", "......##############......", "......######..######......",
      "......#####....#####......", "......#####....#####......", ".....######...######......", ".....dddddd...dddddd......",
    },
    { /* walk2 */
      "...............yy.........", "..............yyy.........", "............######........", "...........########.......",
      "..........##wwk#####......", "..........##wkk######.....", "..........############....", "..........#############...",
      "..........######kkkkkkk...", "..........#####wkwkwkw....", "...........###########....", ".....o.....#########......",
      "....ooo...##########......", "...ooo#..###lllll####.....", "...oo#####llllllll###.....", "..oo######lllllllll##dd...",
      "..o#######lllllllll#ddd...", ".oo#######lllllllll##.dd..", ".o########lllllllll##.....", "o#########llllllll###.....",
      "##..######lllllll####.....", "#....#####lllll#####......", "......##############......", "......######..######......",
      ".......#####...#####......", "......#####.....####......", "......#####.....#####.....", ".....dddddd.....ddddd.....",
    },
    { /* roar */
      "...............yy.........", "..............yyy.........", "............######........", "...........########.......",
      "..........##wwk#####......", "..........##wkk######.....", "..........############....", "..........#############...",
      "..........#####wkwkwkwk...", "..........####kkkkkkkk....", "..........####kkkkkkk.....", "...........####wkwkwk.....",
      "....ooo...##########......", "...ooo#..###lllll####.....", "...oo#####llllllll###.....", "..oo######lllllllll##dd...",
      "..o#######lllllllll#ddd...", ".oo#######lllllllll##.dd..", ".o########lllllllll##.....", "o#########llllllll###.....",
      "##..######lllllll####.....", "#....#####lllll#####......", "......##############......", "......######..######......",
      "......#####....#####......", "......#####....#####......", ".....######...######......", ".....dddddd...dddddd......",
    },
    { /* smash */
      "...............yy.........", "..............yyy.........", "............######........", "...........########.......",
      "..........##wwk#####......", "..........##wkk######.....", "..........############....", "..........#############...",
      "..........######kkkkkkk...", "..........#####wkwkwkw....", "...........###########....", ".....o.....#########...dd.",
      "....ooo...##########..ddd.", "...ooo#..###lllll#####dd..", "...oo#####llllllll####....", "..oo######lllllllll##.....",
      "..o#######lllllllll#......", ".oo#######lllllllll##.dd..", ".o########lllllllll##.....", "o#########llllllll###.....",
      "##..######lllllll####.....", "#....#####lllll#####......", "......##############......", "......######..######......",
      "......#####....#####......", "......#####....#####......", ".....######...######......", ".....dddddd...dddddd......",
    },
};
enum { M_WALK1, M_WALK2, M_ROAR, M_SMASH };
static const ink_colour monster_colours[7] = {
    INK_HEX(0x7a4aa8), INK_HEX(0xc9a8e8), INK_HEX(0x4a2a70), INK_HEX(0xffffff),
    INK_HEX(0x141018), INK_HEX(0xfdb827), INK_HEX(0xf5821f) };
#define MONSTER_KEYS "#ldwkyo"

/* ---- The wall ---- */

static int per_course(int course) { return course % 2 ? wall_cols + 1 : wall_cols; }   /* halves at the ends */

static void brick_at(int course, int n, float *x, float *y, float *w)
{
    *w = BW;
    if (course % 2 == 0) {
        *x = wall_x + (float)n * BW;
    } else if (n == 0) {
        *x = wall_x;
        *w = BW / 2;
    } else if (n == wall_cols) {
        *x = wall_x + (float)wall_cols * BW - BW / 2;
        *w = BW / 2;
    } else {
        *x = wall_x + BW / 2 + (float)(n - 1) * BW;
    }
    *y = ground - (float)(course + 1) * BH;
}

static void draw_brick(ink_canvas *c, float x, float y, float w, int n)
{
    ink_rect(c, x, y, w, BH, MORTAR);
    ink_colour shade = n % 3 == 0 ? BRICK2 : n % 3 == 1 ? BRICK : BRICK3;
    ink_rect(c, x + PX * 0.5f, y + PX * 0.5f, w - PX, BH - PX, shade);
    ink_rect(c, x + PX * 0.5f, y + PX * 0.5f, w - PX, PX * 0.7f, BRICK2);
}

static void lay(int course, int n)
{
    float x, y, w;
    brick_at(course, n, &x, &y, &w);
    draw_brick(base, x, y, w, course * 7 + n);
    saver_changed(x, y, w, BH);
    laid[course][n] = 1;
}

/* Every brick in the course below that it would sit on is there. */
static bool supported(int course, int n)
{
    if (course == 0)
        return true;
    float x, y, w;
    brick_at(course, n, &x, &y, &w);
    for (int m = 0; m < per_course(course - 1); m++) {
        float bx, by, bw;
        brick_at(course - 1, m, &bx, &by, &bw);
        if (bx < x + w - 0.5f && bx + bw > x + 0.5f && !laid[course - 1][m])
            return false;
    }
    return true;
}

static int missing(void)
{
    int n = 0;
    for (int c = 0; c < courses; c++)
        for (int k = 0; k < per_course(c); k++)
            n += !laid[c][k];
    return n;
}

/* ---- Rubble and dust ---- */

static struct rubble { float x, y, w, vx, vy, turn, spin, rest; int n; bool on; } rubble[RUBBLE];
static struct puff { float x, y, age; } puffs[PUFFS];

static void puff(float x, float y)
{
    for (int i = 0; i < PUFFS; i++)
        if (puffs[i].age <= 0) {
            puffs[i] = (struct puff){ x, y, 0.01f };
            return;
        }
}

/* Knock a brick out: it flies off (away from `from_x`). */
static void knock(int course, int n, float from_x, float force)
{
    if (!laid[course][n])
        return;
    float x, y, w;
    brick_at(course, n, &x, &y, &w);
    laid[course][n] = 0;
    saver_restore(dimmed, x, y, w, BH);
    for (int i = 0; i < RUBBLE; i++)
        if (!rubble[i].on) {
            float away = x + w / 2 > from_x ? 1 : -1;
            rubble[i] = (struct rubble){ x, y, w, away * (40 + saver_random() * 160) * force * PX / 4,
                                         -(saver_random() * 180) * force * PX / 4, 0,
                                         (saver_random() - 0.5f) * 10, 0, course * 7 + n, true };
            return;
        }
}

static void rubble_update(float dt)
{
    for (int i = 0; i < RUBBLE; i++) {
        struct rubble *b = &rubble[i];
        if (!b->on)
            continue;
        if (b->rest > 0) {                          /* on the ground: fades away */
            if ((b->rest += dt) > 4)
                b->on = false;
            continue;
        }
        b->vy += 900 * dt * PX / 4;
        b->x += b->vx * dt;
        b->y += b->vy * dt;
        b->turn += b->spin * dt;
        if (b->y + BH >= ground) {
            b->y = ground - BH;
            if (b->vy > 120) {
                if (saver_random() < 0.12f)
                    puff(b->x + b->w / 2, ground);
                b->vy = -b->vy * 0.3f;
                b->vx *= 0.6f;
                b->spin *= 0.5f;
            } else {
                b->rest = 0.001f;
                b->turn = 0;
            }
        }
    }
    for (int i = 0; i < PUFFS; i++)
        if (puffs[i].age > 0 && (puffs[i].age += dt) > 1.2f)
            puffs[i].age = 0;
}

/* ---- The crew ---- */

enum { WORK, LAYING, FLEE, CHEER };
static struct builder {
    float x, feet, tx, ty;          /* his left and feet; where he's going */
    int state, course, n;           /* the brick he's after, or course -1 */
    float t;
    bool left;
} crew[BUILDERS];

static bool choose_brick(struct builder *b)
{
    for (int c = 0; c < courses; c++) {
        int best = -1;
        float best_d = 1e9f;
        for (int k = 0; k < per_course(c); k++) {
            if (laid[c][k] || claimed[c][k] || !supported(c, k))
                continue;
            float x, y, w;
            brick_at(c, k, &x, &y, &w);
            float d = fabsf(x - b->x);
            if (d < best_d)
                best_d = d, best = k;
        }
        if (best >= 0) {
            b->course = c;
            b->n = best;
            claimed[c][best] = 1;
            return true;
        }
    }
    b->course = -1;
    return false;
}

static void move_toward(struct builder *b, float dt, float speed)
{
    float dx = b->tx - b->x, dy = b->ty - b->feet;
    float sx = speed * dt, sy = speed * 0.8f * dt;
    if (fabsf(dx) > 0.5f)
        b->left = dx < 0;
    b->x += fabsf(dx) < sx ? dx : (dx > 0 ? sx : -sx);
    b->feet += fabsf(dy) < sy ? dy : (dy > 0 ? sy : -sy);
}

static bool there(const struct builder *b) { return fabsf(b->tx - b->x) < 0.5f && fabsf(b->ty - b->feet) < 0.5f; }

/* ---- The story ---- */

enum { BUILD, ADMIRE, MONSTER_IN, SMASHING, MONSTER_OUT };
static int stage = BUILD, visits, smashes;
static float stage_t;
static float mx, mstep;             /* the monster's left; its walking clock */
static int mdir, mlook;             /* which way it faces; its picture */
static bool collapse;

static void new_wall(void)
{
    memset(laid, 0, sizeof(laid));
    memset(claimed, 0, sizeof(claimed));
    int most = (int)(H * 0.6f / BH);
    if (most > MAX_COURSES) most = MAX_COURSES;
    courses = 14 + saver_random_below(most > 14 ? most - 13 : 1);
    wall_cols = (int)((0.4f + saver_random() * 0.3f) * W / BW);
    if (wall_cols > MAX_COLS - 1) wall_cols = MAX_COLS - 1;
    float width = (float)wall_cols * BW;
    wall_x = 2 * BW + saver_random() * (W - width - 4 * BW);
    for (int i = 0; i < BUILDERS; i++)
        crew[i].course = -1;
}

void saver_start(struct saver *s)
{
    W = s->w;
    H = s->h;
    base = s->base;
    saver_dim_base(SAVER_DARK, VOID_KEEP);
    dimmed = saver_copy_base();
    PX = floorf(s->h / 260);
    if (PX < 2) PX = 2;
    BW = 12 * PX;
    BH = 6 * PX;
    MP = PX * 2.4f;
    ground = s->h;
    new_wall();
    for (int i = 0; i < BUILDERS; i++) {
        crew[i].x = i % 2 ? W + 20 * PX : -20 * PX;     /* they arrive from both sides */
        crew[i].feet = ground;
        crew[i].state = WORK;
        crew[i].course = -1;
    }
}

static float monster_w(void) { return 26 * MP; }

void saver_update(struct saver *s, float dt)
{
    (void)s;
    stage_t += dt;
    rubble_update(dt);
    float speed = 9 * BW;

    /* The crew. */
    for (int i = 0; i < BUILDERS; i++) {
        struct builder *b = &crew[i];
        if (stage == MONSTER_IN || stage == SMASHING || stage == MONSTER_OUT) {
            if (b->state != FLEE) {                  /* run for it */
                if (b->course >= 0)
                    claimed[b->course][b->n] = 0;
                b->course = -1;
                b->state = FLEE;
                b->tx = mdir > 0 ? W - 4 * BW - (float)i * 3 * BW : 2 * BW + (float)i * 3 * BW;
                b->ty = ground;
            }
            move_toward(b, dt, speed * 1.3f);
            continue;
        }
        if (stage == ADMIRE) {
            b->state = CHEER;
            b->ty = ground;
            move_toward(b, dt, speed);
            continue;
        }
        if (b->state == FLEE || b->state == CHEER)
            b->state = WORK;
        if (b->state == LAYING) {
            if ((b->t -= dt) <= 0) {
                lay(b->course, b->n);
                claimed[b->course][b->n] = 0;
                b->course = -1;
                b->state = WORK;
            }
            continue;
        }
        if (b->course < 0 && !choose_brick(b)) {
            b->ty = ground;                          /* nothing to lay just now: down */
            move_toward(b, dt, speed);
            continue;
        }
        float x, y, w;
        brick_at(b->course, b->n, &x, &y, &w);
        b->tx = x + w / 2 - 16 * PX;                 /* beside it, trowel to it */
        b->ty = y + BH + 4 * PX;
        if (b->ty > ground) b->ty = ground;
        move_toward(b, dt, speed);
        if (there(b)) {
            b->state = LAYING;
            b->t = LAY_S;
            b->left = false;
        }
    }

    switch (stage) {
    case BUILD:
        if (!missing()) {
            stage = ADMIRE;
            stage_t = 0;
        }
        break;
    case ADMIRE:
        if (stage_t > 2.2f) {                        /* here it comes */
            stage = MONSTER_IN;
            stage_t = 0;
            visits++;
            collapse = visits % 3 == 0;
            smashes = 3 + saver_random_below(3);
            mdir = wall_x + (float)wall_cols * BW / 2 < W / 2 ? -1 : 1;   /* from the side with more room */
            mdir = -mdir;
            mx = mdir > 0 ? -monster_w() - 10 : W + 10;
        }
        break;
    case MONSTER_IN: {
        mstep += dt;
        mlook = (int)(mstep * 3) % 2 ? M_WALK2 : M_WALK1;
        float stop = mdir > 0 ? wall_x - monster_w() * 0.7f : wall_x + (float)wall_cols * BW - monster_w() * 0.3f;
        mx += (float)mdir * 2.6f * BW * dt;
        if ((mdir > 0 && mx >= stop) || (mdir < 0 && mx <= stop)) {
            mx = stop;
            stage = SMASHING;
            stage_t = 0;
            mlook = M_ROAR;
        }
        break;
    }
    case SMASHING:
        mlook = stage_t < 0.7f ? M_ROAR : stage_t < 1.1f ? M_SMASH : M_WALK1;
        if (stage_t >= 1.1f && stage_t - dt < 1.1f) {          /* the blow lands */
            if (collapse) {
                for (int c = 0; c < courses; c++)
                    for (int k = 0; k < per_course(c); k++)
                        knock(c, k, mx + monster_w() / 2, 1.2f);
                for (int i = 0; i < 10; i++)
                    puff(wall_x + saver_random() * (float)wall_cols * BW, ground);
                smashes = 0;
            } else {
                float edge = mdir > 0 ? wall_x : wall_x + (float)wall_cols * BW;
                float inward = (float)(5 - smashes) * 1.6f * BW + saver_random() * 2 * BW;
                float px = edge + (float)mdir * inward;
                float py = ground - (0.25f + saver_random() * 0.6f) * 28 * MP;
                float reach = 2.2f * BW;
                for (int c = 0; c < courses; c++)
                    for (int k = 0; k < per_course(c); k++) {
                        float x, y, w;
                        brick_at(c, k, &x, &y, &w);
                        float dx = x + w / 2 - px, dy = (y + BH / 2 - py) * 1.6f;
                        if (dx * dx + dy * dy < reach * reach)
                            knock(c, k, mx + monster_w() / 2, 1);
                    }
                puff(px, py);
                smashes--;
            }
        }
        if (stage_t > 1.6f) {
            stage_t = 0;
            if (smashes <= 0) {
                stage = MONSTER_OUT;
                mdir = -mdir;                            /* off the way it came */
            }
        }
        break;
    case MONSTER_OUT:
        mstep += dt;
        mlook = (int)(mstep * 3) % 2 ? M_WALK2 : M_WALK1;
        mx += (float)mdir * 3 * BW * dt;
        if (mx < -monster_w() - 20 || mx > W + 20) {
            stage = BUILD;
            stage_t = 0;
            if (collapse)
                new_wall();                              /* knocked flat: start again elsewhere */
        }
        break;
    }
}

static void draw_rubble(ink_canvas *c)
{
    for (int i = 0; i < RUBBLE; i++) {
        struct rubble *b = &rubble[i];
        if (!b->on)
            continue;
        float cx = b->x + b->w / 2, cy = b->y + BH / 2, cs = cosf(b->turn), sn = sinf(b->turn);
        float hw = b->w / 2, hh = BH / 2;
        u32 alpha = b->rest > 3 ? (u32)((4 - b->rest) * 255) : 255;
        ink_colour colour = ((b->n % 3 ? BRICK : BRICK2) & 0x00ffffffu) | alpha << 24;
        if (b->turn == 0) {
            ink_rect(c, b->x, b->y, b->w, BH, colour);
        } else {
            ink_path *p = ink_new_path();
            if (!p)
                return;
            float px[4] = { -hw, hw, hw, -hw }, py[4] = { -hh, -hh, hh, hh };
            for (int k = 0; k < 4; k++) {
                float x = cx + px[k] * cs - py[k] * sn, y = cy + px[k] * sn + py[k] * cs;
                if (k == 0) ink_move_to(p, x, y); else ink_line_to(p, x, y);
            }
            ink_close(p);
            ink_fill_path(c, p, colour);
            ink_dispose_path(p);
        }
        saver_drawn(cx - hw - hh, cy - hw - hh, 2 * (hw + hh), 2 * (hw + hh));
    }
    for (int i = 0; i < PUFFS; i++)
        if (puffs[i].age > 0) {
            float r = (4 + puffs[i].age * 14) * PX;
            ink_circle(c, puffs[i].x, puffs[i].y - r / 2, r,
                       (u32)((1.2f - puffs[i].age) / 1.2f * 120) << 24 | 0xc8c0b0);
            saver_drawn(puffs[i].x - r, puffs[i].y - 1.5f * r, 2 * r, 2 * r);
        }
}

void saver_draw(struct saver *s)
{
    ink_canvas *c = s->screen;
    draw_rubble(c);

    for (int i = 0; i < BUILDERS; i++) {
        struct builder *b = &crew[i];
        /* His scaffold: a plank under his feet, poles to the ground. */
        if (b->feet < ground - 1) {
            float left = b->x - 2 * BW + 8 * PX, width = 4 * BW;
            ink_rect(c, left, b->feet, width, 2 * PX, PLANK);
            ink_rect(c, left + PX, b->feet, PX, ground - b->feet, POLE);
            ink_rect(c, left + width - 2 * PX, b->feet, PX, ground - b->feet, POLE);
            saver_drawn(left, b->feet, width, ground - b->feet);
        }
        bool moving = !there(b);
        bool step = (int)(s->t * 9 + (float)i) % 2;
        int pose = b->state == FLEE ? (step ? OH_NO : WALK1)
                 : b->state == CHEER ? ((int)(s->t * 3 + (float)i) % 2 ? HOORAY : STAND)
                 : b->state == LAYING ? LAY
                 : moving ? (step ? WALK1 : WALK2) : STAND;
        float x = b->x, y = b->feet - 18 * PX;
        saver_pixels(c, looks[pose], 18, x, y, PX, KEYS, crew_colours[i % 4], b->left);
        saver_drawn(x, y, 16 * PX, 18 * PX);
        if (b->state == WORK && b->course >= 0) {    /* a brick in his hand */
            float hx = x + (b->left ? 10 : -2) * PX;
            ink_rect(c, hx, y + 9 * PX, 6 * PX, 3 * PX, BRICK);
            saver_drawn(hx, y + 9 * PX, 6 * PX, 3 * PX);
        }
    }

    if (stage >= MONSTER_IN) {
        float y = ground - 28 * MP;
        float bob = mlook == M_WALK2 ? MP : 0;
        saver_pixels(c, monster_looks[mlook], 28, mx, y + bob, MP, MONSTER_KEYS, monster_colours, mdir < 0);
        saver_drawn(mx, y, monster_w(), 28 * MP + MP);
    }
}
