/* Ratbags: the game's crew move in. Brick floors and ladders go up over
 * the (dimmed) desktop, cheese turns up on them, and the masked mouse goes
 * after it with the rats on its tail. The mouse gnaws holes in the floor;
 * a rat that runs into one is stuck until it knits back, then it's sent
 * home. Now and then the cat strolls along a floor and everyone scatters.
 *
 * And one rat at a time gets loose: off the floors and all over the
 * desktop, gnawing holes in it and running off with chunks of it to drop
 * somewhere else, until the cat comes after it.
 *
 * Against burn-in, nothing stays put: the house is pulled down and built
 * again in a new shape every so often, and the loose rats keep moving
 * the desktop about.
 *
 *   name = Ratbags
 *
 * The art is the game's own (apps/ratbags/art.h); the cat here is new. */

#include "saver.h"
#include "../apps/ratbags/art.h"

#define FLOORS   4
#define RATS     3
#define CHEESES  5
#define MAX_COLS 64
#define HOLE_S   5.0f               /* a hole stays open */
#define KNIT_S   0.7f               /* then knits back */
#define GNAW_S   0.32f
#define HOUSE_S  80.0f              /* each layout lasts */
#define BUILD_S  2.0f               /* a new one going up */
#define VOID     INK_HEX(0x08080c)

static float PX, CELL, top;         /* a game pixel; a cell (16 pixels); the grid's top */
static float W, H;
static int cols, rows;
static int floor_row[FLOORS];       /* each floor's row of bricks, bottom floor first */
static bool ladder[FLOORS][MAX_COLS];   /* ladder[f][x]: from floor f up to floor f + 1 */
static float hole[FLOORS][MAX_COLS];    /* seconds left; 0 none */
static bool cheese[FLOORS][MAX_COLS];
static u32 *original;               /* the dimmed desktop, with nothing on it */
static ink_canvas *base;
static float house_t;               /* seconds into this layout */
static int laid, to_lay;            /* bricks of the new layout put down so far, of */
static int lay_order[FLOORS * MAX_COLS];

#define BRICK   INK_HEX(0xa0523d)
#define BRICK2  INK_HEX(0xb8664c)
#define MORTAR  INK_HEX(0x4a2620)
#define RAIL    INK_HEX(0xc8a878)
#define CHEESE  INK_HEX(0xfdb827)

static const ink_colour mouse_colours[10] = {
    INK_HEX(0x1c1418), INK_HEX(0xefe4cc), INK_HEX(0xc8b894), INK_HEX(0xf08c8c), INK_HEX(0xcdbf9f),
    INK_HEX(0x2b2440), INK_HEX(0xffffff), INK_HEX(0x2b2440), INK_HEX(0xf3f2ec), INK_HEX(0xffffff) };
static const ink_colour rat_colours[10] = {
    INK_HEX(0x1c1418), INK_HEX(0x8a7b90), INK_HEX(0x5e5066), INK_HEX(0xd77f8f), 0,
    INK_HEX(0x8a7b90), INK_HEX(0xff4a3d), INK_HEX(0x3a3150), INK_HEX(0x463c5e), INK_HEX(0xffffff) };
#define KEYS "kwgpomebst"

/* Our cat: 22 by 14, two steps, facing left. */
static const char *const cat_walk[2][14] = {
    { "...................k..", "..................kk..", ".kk...kk..........k...", ".kkkkkkk.........k....",
      ".kykkkyk........k.....", ".kkkkkkkk.......k.....", "..kkpkkkkkkkkkkkk.....", "...kkkkkkkkkkkkkk.....",
      "....kkkkkkkkkkkkk.....", "....kkkkkkkkkkkkk.....", "....kk.kk....kk.kk....", "....kk.kk....kk.kk....",
      "...kk...kk..kk...kk...", "......................" },
    { "....................k.", "...................kk.", ".kk...kk...........k..", ".kkkkkkk...........k..",
      ".kykkkyk..........k...", ".kkkkkkkk........k....", "..kkpkkkkkkkkkkkk.....", "...kkkkkkkkkkkkkk.....",
      "....kkkkkkkkkkkkk.....", "....kkkkkkkkkkkkk.....", ".....kkk......kkk.....", ".....kkk......kkk.....",
      ".....kk.......kk......", "......................" },
};
static const ink_colour cat_colours[3] = { INK_HEX(0x14121a), INK_HEX(0xcad775), INK_HEX(0xf08c8c) };

/* ---- The grid ---- */

static float cell_x(int x) { return (float)x * CELL; }
static float row_y(int r) { return top + (float)r * CELL; }
static float stand_y(int f) { return row_y(floor_row[f]) - CELL; }    /* an actor's top, standing on f */

static void brick(int x, int r, float height)
{
    float bx = cell_x(x), by = row_y(r) + CELL - height;
    ink_rect(base, bx, by, CELL, height, MORTAR);
    float course = CELL / 2;
    for (int k = 0; k < 2; k++) {
        float cy = row_y(r) + (float)k * course;
        for (int j = -1; j < 2; j++) {
            float x0 = bx + (float)j * CELL / 2 + (k ? CELL / 4 : 0) + PX / 2, x1 = x0 + CELL / 2 - PX;
            if (x0 < bx) x0 = bx;
            if (x1 > bx + CELL) x1 = bx + CELL;
            float y0 = cy + PX / 2, y1 = cy + course - PX / 2;
            if (y0 < by) y0 = by;
            if (x1 > x0 && y1 > y0) {
                ink_rect(base, x0, y0, x1 - x0, y1 - y0, BRICK);
                ink_rect(base, x0, y0, x1 - x0, PX, BRICK2);
            }
        }
    }
    saver_changed(bx, row_y(r), CELL, CELL);
}

static void ladder_piece(int x, int r)
{
    float lx = cell_x(x);
    saver_restore(original, lx, row_y(r), CELL, CELL);
    ink_rect(base, lx + 2 * PX, row_y(r), 2 * PX, CELL, RAIL);
    ink_rect(base, lx + 12 * PX, row_y(r), 2 * PX, CELL, RAIL);
    for (int k = 0; k < 4; k++)
        ink_rect(base, lx + 2 * PX, row_y(r) + (float)k * 4 * PX + PX, 12 * PX, PX * 1.5f, RAIL);
}

static bool hole_at(int f, int x) { return x >= 0 && x < cols && hole[f][x] > 0; }
static bool ladder_up(int f, int x) { return f < FLOORS - 1 && ladder[f][x]; }
static bool ladder_down(int f, int x) { return f > 0 && ladder[f - 1][x]; }
static bool building(void) { return laid < to_lay; }

/* A new layout: floors at new heights, ladders in new places. The old one
 * goes at once; the new one's bricks go down over BUILD_S. */
static void new_house(void)
{
    saver_restore(original, 0, 0, W, H);
    memset(ladder, 0, sizeof(ladder));
    memset(hole, 0, sizeof(hole));
    memset(cheese, 0, sizeof(cheese));
    int gap = (rows - 1) / FLOORS;
    int lift = saver_random_below(gap > 3 ? gap - 2 : 1);     /* the whole house a little higher or lower */
    for (int f = 0; f < FLOORS; f++) {
        floor_row[f] = rows - 1 - lift - f * gap + (f ? saver_random_below(2) : 0);
        if (floor_row[f] < 1)
            floor_row[f] = 1;
    }
    for (int f = 0; f < FLOORS - 1; f++) {
        int want = 2 + saver_random_below(2);
        for (int n = 0; n < want * 4 && want; n++) {
            int x = 1 + saver_random_below(cols - 2);
            if (ladder[f][x - 1] || ladder[f][x + 1] || ladder[f][x] || (f && ladder[f - 1][x]))
                continue;
            ladder[f][x] = true;
            want--;
        }
    }
    to_lay = 0;
    for (int f = 0; f < FLOORS; f++)
        for (int x = 0; x < cols; x++)
            lay_order[to_lay++] = f * MAX_COLS + x;
    for (int i = to_lay - 1; i > 0; i--) {           /* in a random order */
        int j = saver_random_below(i + 1), t = lay_order[i];
        lay_order[i] = lay_order[j];
        lay_order[j] = t;
    }
    laid = 0;
    house_t = 0;
}

static void lay_some(void)
{
    int want = (int)(house_t / BUILD_S * (float)to_lay) + 1;
    for (; laid < to_lay && laid < want; laid++) {
        int f = lay_order[laid] / MAX_COLS, x = lay_order[laid] % MAX_COLS;
        if (ladder_down(f, x))
            continue;                                 /* its ladder goes through: done below */
        brick(x, floor_row[f], CELL);
    }
    if (!building())                                  /* all down: the ladders through them */
        for (int f = 0; f < FLOORS - 1; f++)
            for (int x = 0; x < cols; x++)
                if (ladder[f][x])
                    for (int r = floor_row[f + 1]; r < floor_row[f]; r++)
                        ladder_piece(x, r);
}

/* ---- The crew ---- */

enum { WALK, CLIMB, GNAW, STUCK, CAUGHT, HOME };
struct actor {
    int f, x, dir;                  /* floor, column, -1 or 1 (0 standing) */
    int state;
    float t;                        /* progress to the next cell, or time in this state */
    int climb;                      /* +1 up, -1 down */
    bool rat;
    /* Not getting anywhere: going back and forth turns it into a wander
     * to somewhere at random for a while. */
    int last_dir, flips;
    float flip_t, wander;
    int wf, wx;
};
static struct actor mouse, rats[RATS];
static struct { bool on; int f; float x; int dir; } cat;      /* along a floor */
static float cat_wait = 25;

static int count_cheese(void)
{
    int n = 0;
    for (int f = 0; f < FLOORS; f++)
        for (int x = 0; x < cols; x++)
            n += cheese[f][x];
    return n;
}

static void more_cheese(void)
{
    for (int i = 0; i < CHEESES; i++) {
        int f = saver_random_below(FLOORS), x = 1 + saver_random_below(cols - 2);
        if (!ladder_up(f, x) && !ladder_down(f, x))
            cheese[f][x] = true;
    }
}

static void turned(struct actor *a, int dir)
{
    if (dir && a->last_dir && dir != a->last_dir && ++a->flips >= 5) {
        a->wander = 8;                                /* stuck: go somewhere else for a bit */
        a->wf = saver_random_below(FLOORS);
        a->wx = saver_random_below(cols);
        a->flips = 0;
    }
    if (dir)
        a->last_dir = dir;
}

/* Which way to go, on floor f at column x, for (tf, tx). Sets climb if
 * that's at a ladder here. */
static int way_to(const struct actor *a, int tf, int tx, int *climb)
{
    *climb = 0;
    if (tf == a->f)
        return tx < a->x ? -1 : tx > a->x ? 1 : 0;
    bool up = tf > a->f;
    if ((up && ladder_up(a->f, a->x)) || (!up && ladder_down(a->f, a->x))) {
        *climb = up ? 1 : -1;
        return 0;
    }
    int best = -1, best_d = 1000;           /* the nearest ladder the right way */
    for (int x = 0; x < cols; x++)
        if ((up && ladder_up(a->f, x)) || (!up && ladder_down(a->f, x))) {
            int d = x > a->x ? x - a->x : a->x - x;
            if (d < best_d)
                best_d = d, best = x;
        }
    return best < 0 ? (a->dir ? a->dir : 1) : best < a->x ? -1 : 1;
}

static void go(struct actor *a, int tf, int tx)
{
    int climb, dir = way_to(a, tf, tx, &climb);
    if (climb) {
        a->state = CLIMB;
        a->climb = climb;
        a->t = 0;
        return;
    }
    turned(a, dir);
    a->dir = dir;
}

static void send_home(struct actor *r)
{
    r->state = HOME;
    r->t = 1.2f + saver_random() * 2;
}

static void arrive(struct actor *r)
{
    r->f = FLOORS - 1;
    r->x = saver_random_below(2) ? 0 : cols - 1;
    r->dir = r->x ? -1 : 1;
    r->state = WALK;
    r->t = 0;
    r->wander = 0;
}

static void mouse_decide(void)
{
    struct actor *m = &mouse;
    if (cheese[m->f][m->x]) {
        cheese[m->f][m->x] = false;
        saver_changed(cell_x(m->x), stand_y(m->f), CELL, CELL);
    }
    if (!count_cheese())
        more_cheese();
    if (cat.on && cat.f == m->f) {           /* hold still: the cat's about */
        m->dir = 0;
        return;
    }
    /* A rat close on this floor: gnaw a hole between us. */
    for (int i = 0; i < RATS; i++) {
        struct actor *r = &rats[i];
        if (r->state != WALK || r->f != m->f)
            continue;
        int d = r->x - m->x, side = d > 0 ? 1 : -1, hx = m->x + side;
        if (d * side <= 4 && d * side >= 2 && hx > 0 && hx < cols - 1 && !hole_at(m->f, hx) &&
            !ladder_up(m->f, hx) && !ladder_down(m->f, hx) && m->f > 0) {
            hole[m->f][hx] = HOLE_S + KNIT_S;
            saver_restore(original, cell_x(hx), row_y(floor_row[m->f]), CELL, CELL);
            m->state = GNAW;
            m->dir = side;
            m->t = GNAW_S;
            return;
        }
    }
    if (m->wander > 0) {
        go(m, m->wf, m->wx);
        return;
    }
    int tf = m->f, tx = m->x, best = 1000;
    for (int f = 0; f < FLOORS; f++)
        for (int x = 0; x < cols; x++)
            if (cheese[f][x]) {
                int d = (f > m->f ? f - m->f : m->f - f) * 12 + (x > m->x ? x - m->x : m->x - x);
                if (d < best)
                    best = d, tf = f, tx = x;
            }
    go(m, tf, tx);                           /* the mouse hops over holes */
}

static void rat_decide(struct actor *r)
{
    if (hole_at(r->f, r->x) && r->f > 0) {   /* in it */
        r->state = STUCK;
        return;
    }
    if (cat.on && cat.f == r->f) {          /* run from the cat */
        r->dir = cat.x < cell_x(r->x) ? 1 : -1;
        if (r->x + r->dir < 0 || r->x + r->dir >= cols)
            send_home(r);
        return;
    }
    if (r->wander > 0)
        go(r, r->wf, r->wx);
    else
        go(r, mouse.f, mouse.x);
    if (r->state == CLIMB && saver_random() < 0.15f) {     /* not always the quickest way */
        r->state = WALK;
        r->dir = r->dir ? r->dir : 1;
    }
}

static void decide(struct actor *a)
{
    if (a->rat)
        rat_decide(a);
    else
        mouse_decide();
}

static void step(struct actor *a, float dt, float speed)
{
    if (a->wander > 0)
        a->wander -= dt;
    if ((a->flip_t += dt) > 10)
        a->flip_t = 0, a->flips = 0;
    if (a->state == CLIMB) {
        int gap = a->climb > 0 ? floor_row[a->f] - floor_row[a->f + 1] : floor_row[a->f - 1] - floor_row[a->f];
        a->t += dt * speed / (float)(gap > 0 ? gap : 1);
        if (a->t >= 1) {
            a->f += a->climb;
            a->state = WALK;
            a->t = 0;
            decide(a);
        }
        return;
    }
    if (a->state != WALK)
        return;
    if (!a->dir) {                           /* standing: think again */
        decide(a);
        return;
    }
    a->t += dt * speed;
    if (a->t >= 1) {
        a->t = 0;
        a->x += a->dir;
        if (a->x < 0) a->x = 0, a->dir = 1;
        if (a->x >= cols) a->x = cols - 1, a->dir = -1;
        decide(a);
    }
}

static float actor_x(const struct actor *a)
{
    return cell_x(a->x) + (a->state == WALK ? (float)a->dir * a->t * CELL : 0);
}

static float actor_y(const struct actor *a)
{
    if (a->state == CLIMB) {
        float from = stand_y(a->f), to = stand_y(a->f + a->climb);
        return from + (to - from) * a->t;
    }
    float y = stand_y(a->f) + (a->state == STUCK ? CELL * 0.6f : 0);
    if (!a->rat && a->state == WALK && a->dir && (hole_at(a->f, a->x + a->dir) || hole_at(a->f, a->x)))
        y -= sinf(a->t * 3.1416f) * CELL * 0.45f;   /* the mouse hops over a hole */
    return y;
}

/* ---- The rat that gets loose ---- */

enum { OFF, RUN, GNAWING, CHASED };
static struct {
    int state;
    float x, y, tx, ty;             /* its feet's middle; where it's going */
    float t;                        /* time left gnawing */
    int jobs;                       /* mischief left before the cat turns up */
    u32 *chunk;                     /* a piece of the desktop it's carrying */
    int cw, chh;
    bool left;
} loose;
static float loose_wait = 12;
static struct { bool on; float x, y; bool left; } chaser;       /* the cat after it */

static void anywhere(float *x, float *y)
{
    *x = CELL + saver_random() * (W - 2 * CELL);
    *y = CELL * 1.5f + saver_random() * (H - 2.5f * CELL);
}

static void bite_out(float x, float y, float size)
{
    for (int i = 0; i < 4; i++) {
        float a = saver_random() * 6.2832f, d = saver_random() * size * 0.4f;
        ink_circle(base, x + cosf(a) * d, y + sinf(a) * d, size * (0.25f + saver_random() * 0.2f), VOID);
    }
    saver_changed(x - size, y - size, 2 * size, 2 * size);
}

static void loose_update(float dt)
{
    if (loose.state == OFF) {
        if ((loose_wait -= dt) > 0 || building())
            return;
        loose.state = RUN;
        loose.left = saver_random_below(2);
        loose.x = loose.left ? W + CELL : -CELL;
        loose.y = CELL * 2 + saver_random() * (H - 3 * CELL);
        anywhere(&loose.tx, &loose.ty);
        loose.jobs = 4 + saver_random_below(4);
        return;
    }
    float speed = (loose.state == CHASED ? 7.5f : 4.5f) * CELL;
    float dx = loose.tx - loose.x, dy = loose.ty - loose.y, d = sqrtf(dx * dx + dy * dy);
    if (loose.state == GNAWING) {
        if ((loose.t -= dt) <= 0)
            loose.state = RUN;
        return;
    }
    if (fabsf(dx) > 1)
        loose.left = dx < 0;
    if (d > speed * dt) {
        loose.x += dx / d * speed * dt;
        loose.y += dy / d * speed * dt;
    } else if (loose.state == CHASED) {
        loose.state = OFF;                            /* gone: off the screen */
        loose_wait = 18 + saver_random() * 15;
        free(loose.chunk);
        loose.chunk = NULL;
    } else if (loose.chunk) {                         /* drop what it pinched here */
        saver_place(loose.chunk, loose.cw, loose.chh, loose.x - CELL * 0.8f, loose.y - CELL * 0.8f, false);
        free(loose.chunk);
        loose.chunk = NULL;
        loose.jobs--;
        anywhere(&loose.tx, &loose.ty);
    } else if (loose.jobs > 0 && saver_random() < 0.5f) {    /* pinch a piece of the desktop */
        float size = CELL * 1.6f;
        loose.chunk = saver_take(loose.x - size / 2, loose.y - size / 2, size, size, &loose.cw, &loose.chh);
        ink_rect(base, loose.x - size / 2, loose.y - size / 2, size, size, VOID);
        bite_out(loose.x, loose.y, size * 0.8f);
        saver_changed(loose.x - size / 2, loose.y - size / 2, size, size);
        loose.state = GNAWING;
        loose.t = 0.5f;
        anywhere(&loose.tx, &loose.ty);
    } else if (loose.jobs > 0) {                      /* gnaw a hole */
        bite_out(loose.x, loose.y - CELL * 0.3f, CELL);
        loose.state = GNAWING;
        loose.t = 0.9f;
        loose.jobs--;
        anywhere(&loose.tx, &loose.ty);
    } else if (!chaser.on) {                          /* enough: here comes the cat */
        chaser.on = true;
        chaser.left = loose.x < W / 2;
        chaser.x = chaser.left ? W + 30 * PX : -30 * PX;
        chaser.y = loose.y;
        loose.state = CHASED;
        loose.tx = chaser.left ? -3 * CELL : W + 3 * CELL;   /* away from it */
        loose.ty = loose.y + (saver_random() - 0.5f) * H * 0.5f;
    }
    if (chaser.on) {
        float cx = (loose.state == OFF ? (chaser.left ? -40 * PX : W + 40 * PX) : loose.x) - chaser.x;
        float cy = (loose.state == OFF ? chaser.y : loose.y) - chaser.y;
        float cd = sqrtf(cx * cx + cy * cy), cs = 6.8f * CELL * dt;
        chaser.left = cx < 0;
        if (cd > cs) {
            chaser.x += cx / cd * cs;
            chaser.y += cy / cd * cs;
        }
        if (loose.state == OFF && (chaser.x < -35 * PX || chaser.x > W + 35 * PX))
            chaser.on = false;
    }
}

/* ---- The saver ---- */

void saver_start(struct saver *s)
{
    W = s->w;
    H = s->h;
    base = s->base;
    saver_dim_base(SAVER_DARK, 170);
    original = saver_copy_base();
    PX = floorf(s->h / (16 * 15));
    if (PX < 2) PX = 2;
    CELL = 16 * PX;
    cols = (int)(s->w / CELL);
    if (cols > MAX_COLS) cols = MAX_COLS;
    rows = (int)((s->h - 30) / CELL);
    top = s->h - (float)rows * CELL;
    new_house();
    mouse = (struct actor){ .f = 0, .x = cols / 2, .dir = 1, .state = WALK };
    for (int i = 0; i < RATS; i++)
        rats[i] = (struct actor){ .state = HOME, .t = 2.0f + (float)i * 2.5f, .rat = true };
}

void saver_update(struct saver *s, float dt)
{
    house_t += dt;
    if (building()) {
        lay_some();
        if (!building())
            more_cheese();
        return;                                       /* everyone waits for the house */
    }
    if (house_t > HOUSE_S + BUILD_S) {                /* a new house */
        new_house();
        mouse = (struct actor){ .f = 0, .x = cols / 2, .dir = 1, .state = WALK };
        for (int i = 0; i < RATS; i++)
            send_home(&rats[i]);
        cat.on = false;
        return;
    }

    /* Holes: open, then knitting back up from the bottom. */
    for (int f = 0; f < FLOORS; f++)
        for (int x = 0; x < cols; x++) {
            if (hole[f][x] <= 0)
                continue;
            hole[f][x] -= dt;
            if (hole[f][x] <= 0) {
                hole[f][x] = 0;
                brick(x, floor_row[f], CELL);
                for (int i = 0; i < RATS; i++)
                    if (rats[i].state == STUCK && rats[i].f == f && rats[i].x == x)
                        send_home(&rats[i]);
            } else if (hole[f][x] < KNIT_S) {
                saver_restore(original, cell_x(x), row_y(floor_row[f]), CELL, CELL);
                brick(x, floor_row[f], CELL * (1 - hole[f][x] / KNIT_S));
            }
        }

    /* The mouse. */
    if (mouse.state == GNAW) {
        mouse.t -= dt;
        if (mouse.t <= 0) {
            mouse.state = WALK;
            mouse.dir = -mouse.dir;          /* and away */
        }
    } else if (mouse.state == CAUGHT) {
        mouse.t -= dt;
        if (mouse.t <= 0) {
            mouse.f = saver_random_below(FLOORS);
            mouse.x = saver_random_below(cols);
            mouse.state = WALK;
            mouse.t = 0;
        }
    } else {
        step(&mouse, dt, mouse.state == CLIMB ? 4.2f : 5.0f);
    }

    /* The rats. */
    for (int i = 0; i < RATS; i++) {
        struct actor *r = &rats[i];
        if (r->state == HOME) {
            if ((r->t -= dt) <= 0)
                arrive(r);
            continue;
        }
        if (r->state == STUCK)
            continue;
        step(r, dt, r->state == CLIMB ? 3.0f : cat.on && cat.f == r->f ? 6.0f : 3.4f);
        if (mouse.state == WALK && r->state == WALK && r->f == mouse.f &&
            fabsf(actor_x(r) - actor_x(&mouse)) < CELL * 0.6f) {
            mouse.state = CAUGHT;            /* got it: it's back somewhere else in a moment */
            mouse.t = 1.5f;
        }
    }

    /* The cat: now and then, along one floor. */
    if (!cat.on && (cat_wait -= dt) <= 0) {
        cat.on = true;
        cat.f = saver_random_below(FLOORS);
        cat.dir = saver_random_below(2) ? 1 : -1;
        cat.x = cat.dir > 0 ? -22 * PX : s->w;
    }
    if (cat.on) {
        cat.x += (float)cat.dir * 2.2f * CELL * dt;
        if (cat.x < -30 * PX || cat.x > s->w + 10 * PX) {
            cat.on = false;
            cat_wait = 20 + saver_random() * 20;
        }
    }
    loose_update(dt);
}

static void sprite(ink_canvas *c, const char *const *frame, float x, float y, bool rat, bool flip)
{
    saver_pixels(c, frame, 16, x, y, PX, KEYS, rat ? rat_colours : mouse_colours, flip);
    saver_drawn(x, y, CELL, CELL);
}

static const char *const *frame_of(const struct actor *a, float t)
{
    static const char *const *const runs[4] = { run1, run2, run3, run4 };
    bool odd = (int)(t * 8) % 2;
    switch (a->state) {
    case CLIMB:  return odd ? climb1 : climb2;
    case GNAW:   return odd ? gnaw1 : gnaw2;
    case STUCK:  return odd ? hang1 : hang2;
    case CAUGHT: return dead;
    default:     return a->dir ? runs[(int)(t * 11) % 4] : stand;
    }
}

static void draw_cat(ink_canvas *c, float x, float y, bool facing_right, float t)
{
    saver_pixels(c, cat_walk[(int)(t * 6) % 2], 14, x, y, PX, "kyp", cat_colours, facing_right);
    saver_drawn(x, y, 22 * PX, 14 * PX);
}

void saver_draw(struct saver *s)
{
    ink_canvas *c = s->screen;
    if (building())
        return;
    for (int f = 0; f < FLOORS; f++)               /* the cheese */
        for (int x = 0; x < cols; x++)
            if (cheese[f][x]) {
                float cx = cell_x(x) + 4 * PX, cy = stand_y(f) + 9 * PX;
                ink_path *p = ink_new_path();
                if (p) {
                    ink_move_to(p, cx, cy + 6 * PX);
                    ink_line_to(p, cx + 9 * PX, cy + 6 * PX);
                    ink_line_to(p, cx + 9 * PX, cy);
                    ink_close(p);
                    ink_fill_path(c, p, CHEESE);
                    ink_dispose_path(p);
                }
                ink_circle(c, cx + 6.5f * PX, cy + 4 * PX, PX * 0.8f, INK_HEX(0xc88a10));
                saver_drawn(cx, cy, 10 * PX, 7 * PX);
            }
    for (int i = 0; i < RATS; i++)
        if (rats[i].state != HOME)
            sprite(c, frame_of(&rats[i], s->t + (float)i * 0.3f), actor_x(&rats[i]), actor_y(&rats[i]),
                   true, rats[i].dir < 0);
    if (mouse.state != CAUGHT || (int)(s->t * 6) % 2)
        sprite(c, frame_of(&mouse, s->t), actor_x(&mouse), actor_y(&mouse), false, mouse.dir < 0);
    if (cat.on)
        draw_cat(c, cat.x, stand_y(cat.f) + CELL - 14 * PX, cat.dir > 0, s->t);

    if (loose.state != OFF) {                       /* the loose rat, and what it's carrying */
        static const char *const *const runs[4] = { run1, run2, run3, run4 };
        const char *const *f = loose.state == GNAWING ? ((int)(s->t * 8) % 2 ? gnaw1 : gnaw2)
                             : runs[(int)(s->t * 12) % 4];
        float x = loose.x - CELL / 2, y = loose.y - CELL;
        if (loose.chunk)
            saver_place(loose.chunk, loose.cw, loose.chh, x - CELL * 0.3f, y - CELL * 1.4f, true);
        sprite(c, f, x, y, true, loose.left);
    }
    if (chaser.on)
        draw_cat(c, chaser.x - 11 * PX, chaser.y - 14 * PX, !chaser.left, s->t);
}
