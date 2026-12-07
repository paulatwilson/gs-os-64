/* Rat Race: the Ratbags crew move in. Brick floors and ladders go up over
 * the desktop, cheese turns up on them, and the masked mouse goes after
 * it with the rats on its tail. The mouse gnaws holes in the floor; a rat
 * that runs into one is stuck until it knits back, then it's sent home.
 * Now and then the cat strolls along a floor, and everyone scatters.
 *
 *   name = Rat Race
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

static float PX, CELL, top;         /* a game pixel; a cell (16 pixels); the grid's top */
static int cols, rows;
static int floor_row[FLOORS];       /* each floor's row of bricks, bottom floor first */
static bool ladder[FLOORS][MAX_COLS];   /* ladder[f][x]: from floor f up to floor f + 1 */
static float hole[FLOORS][MAX_COLS];    /* seconds left; 0 none */
static bool cheese[FLOORS][MAX_COLS];
static u32 *original;
static ink_canvas *base;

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

/* Our cat: 22 by 14, two steps. */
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

/* ---- The crew ---- */

enum { WALK, CLIMB, GNAW, STUCK, CAUGHT, HOME };
struct actor {
    int f, x, dir;                  /* floor, column, -1 or 1 */
    int state;
    float t;                        /* progress to the next cell, or time in this state */
    int climb;                      /* +1 up, -1 down */
    bool rat;
};
static struct actor mouse, rats[RATS];
static struct { bool on; int f; float x; int dir; } cat;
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
    return best < 0 ? a->dir : best < a->x ? -1 : 1;
}

static void send_home(struct actor *r)
{
    r->state = HOME;
    r->t = 1.2f;
}

static void arrive(struct actor *r)
{
    r->f = FLOORS - 1;
    r->x = saver_random_below(2) ? 0 : cols - 1;
    r->dir = r->x ? -1 : 1;
    r->state = WALK;
    r->t = 0;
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
    int tf = m->f, tx = m->x, best = 1000;
    for (int f = 0; f < FLOORS; f++)
        for (int x = 0; x < cols; x++)
            if (cheese[f][x]) {
                int d = (f > m->f ? f - m->f : m->f - f) * 12 + (x > m->x ? x - m->x : m->x - x);
                if (d < best)
                    best = d, tf = f, tx = x;
            }
    int climb, dir = way_to(m, tf, tx, &climb);
    if (climb) {
        m->state = CLIMB;
        m->climb = climb;
        m->t = 0;
        return;
    }
    if (dir && hole_at(m->f, m->x + dir))
        dir = -dir;                          /* not into its own hole */
    m->dir = dir;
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
    int climb, dir = way_to(r, mouse.f, mouse.x, &climb);
    if (climb && saver_random() < 0.8f) {
        r->state = CLIMB;
        r->climb = climb;
        r->t = 0;
        return;
    }
    r->dir = dir ? dir : r->dir;
}

static void step(struct actor *a, float dt, float speed)
{
    if (a->state == CLIMB) {
        int gap = a->climb > 0 ? floor_row[a->f] - floor_row[a->f + 1] : floor_row[a->f - 1] - floor_row[a->f];
        a->t += dt * speed / (float)gap;
        if (a->t >= 1) {
            a->f += a->climb;
            a->state = WALK;
            a->t = 0;
            if (a->rat) rat_decide(a); else mouse_decide();
        }
        return;
    }
    if (a->state != WALK || !a->dir) {
        if (a->state == WALK) {             /* standing: think again */
            if (a->rat) rat_decide(a); else mouse_decide();
        }
        return;
    }
    a->t += dt * speed;
    if (a->t >= 1) {
        a->t = 0;
        a->x += a->dir;
        if (a->x < 0) a->x = 0, a->dir = 1;
        if (a->x >= cols) a->x = cols - 1, a->dir = -1;
        if (a->rat) rat_decide(a); else mouse_decide();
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
    return stand_y(a->f) + (a->state == STUCK ? CELL * 0.6f : 0);
}

/* ---- The saver ---- */

void saver_start(struct saver *s)
{
    base = s->base;
    original = saver_copy_base();
    PX = floorf(s->h / (16 * 15));
    if (PX < 2) PX = 2;
    CELL = 16 * PX;
    cols = (int)(s->w / CELL);
    if (cols > MAX_COLS) cols = MAX_COLS;
    rows = (int)((s->h - 30) / CELL);
    top = s->h - (float)rows * CELL;
    int gap = (rows - 1) / FLOORS;
    for (int f = 0; f < FLOORS; f++) {
        floor_row[f] = rows - 1 - f * gap;
        for (int x = 0; x < cols; x++)
            brick(x, floor_row[f], CELL);
    }
    for (int f = 0; f < FLOORS - 1; f++)
        for (int n = 0; n < 2; n++) {
            int x = 2 + saver_random_below(cols - 4);
            if (ladder_up(f, x - 1) || ladder_up(f, x + 1) || (f && ladder[f - 1][x]))
                continue;
            ladder[f][x] = true;
            for (int r = floor_row[f + 1]; r < floor_row[f]; r++)
                ladder_piece(x, r);
        }
    for (int f = 0; f < FLOORS - 1; f++) {       /* every floor reachable */
        bool any = false;
        for (int x = 0; x < cols; x++) any |= ladder[f][x];
        if (!any) {
            int x = cols / 2 + f;
            ladder[f][x] = true;
            for (int r = floor_row[f + 1]; r < floor_row[f]; r++)
                ladder_piece(x, r);
        }
    }
    more_cheese();
    mouse = (struct actor){ 0, cols / 2, 1, WALK, 0, 0, false };
    for (int i = 0; i < RATS; i++) {
        rats[i] = (struct actor){ 0, 0, 1, HOME, 2.0f + (float)i * 2.5f, 0, true };
    }
}

void saver_update(struct saver *s, float dt)
{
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
            cat_wait = 25 + saver_random() * 20;
        }
    }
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

void saver_draw(struct saver *s)
{
    ink_canvas *c = s->screen;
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
    if (cat.on) {
        float y = stand_y(cat.f) + CELL - 14 * PX;
        saver_pixels(c, cat_walk[(int)(s->t * 5) % 2], 14, cat.x, y, PX, "kyp", cat_colours, cat.dir > 0);
        saver_drawn(cat.x, y, 22 * PX, 14 * PX);
    }
}
