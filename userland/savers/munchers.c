/* Munchers: the gorilla, the wisp and the alien from Solitaire's feast
 * get out and eat the desktop, a bite at a time. When there's next to
 * nothing left they sit back, and the desktop grows back, bite by bite,
 * for the next helping.
 *
 *   name = Munchers
 */

#include "saver.h"

#define CELL     32.0f              /* a bite, in points */
#define PX       4.0f               /* the critters' pixels */
#define CW       (13 * PX)
#define CH       (15 * PX)
#define SPEED    170.0f             /* points a second */
#define BITE_S   0.32f              /* chewing one bite */
#define FULL     0.94f              /* this much eaten: they've had enough */
#define CRUMBS   120
#define VOID     INK_HEX(0x000000)

static const char *const gorilla[2][15] = {
    { "...g..g..g...", "...gggwggg...", "...#######...", "..#########..", "..##wk#kw##..",
      "..#lllllll#..", ".##llklkll##.", ".##lkkkkkl##.", "####lllll####", "#############",
      "##.#######.##", "##.##lll##.##", "##.#lllll#.##", "ll.#######.ll", "ll.##...##.ll" },
    { "...g..g..g...", "...gggwggg...", "...#######...", "..#########..", "..##wk#kw##..",
      "..#lllllll#..", ".##llklkll##.", ".##kkkkkkk##.", "####lkkkl####", "#############",
      "##.#######.##", "##.##lll##.##", "##.#lllll#.##", "ll.#######.ll", "ll.##...##.ll" },
};
static const char *const wisp[2][15] = {
    { "...g..g..g...", "...gggwggg...", "...#######...", "..#########..", "..##w###w##..",
      "#.#########.#", "##.##ww###.##", "...##ww####..", "...########..", "....########.",
      ".....#######.", "......######.", ".......#####.", "........###..", ".........#..." },
    { "...g..g..g...", "...gggwggg...", "...#######...", "..#########..", "..##w###w##..",
      "#.#########.#", "##.#kkkk##.##", "...#kkkk###..", "...########..", "....########.",
      ".....#######.", "......######.", ".......#####.", "........###..", ".........#..." },
};
static const char *const alien[2][15] = {
    { ".....###.....", "......#......", "....#####....", "...#######...", "..##wwwww##..",
      "..#wwkkkww#..", "..#wwkkkww#..", "..##wwwww##..", "..#########..", "..##w###w##..",
      "..###www###..", ".###########.", ".#l#l###l#l#.", ".#.##.#.##.#.", "#..#..#..#..#" },
    { ".....###.....", "......#......", "....#####....", "...#######...", "..##wwwww##..",
      "..#wwkkkww#..", "..#wwkkkww#..", "..##wwwww##..", "..#########..", "..#kkkkkkk#..",
      "..##kkkkk##..", ".###########.", ".#l#l###l#l#.", ".#.##.#.##.#.", "#..#..#..#..#" },
};

static struct critter {
    const char *const (*look)[15];
    ink_colour colours[5];          /* # l w k g */
    float x, y;                     /* its feet's middle */
    int target;                     /* the cell it's after, or -1 */
    float chew;                     /* seconds left chewing */
    float bob;
    bool left;
} critters[3];

static int cols, rows, cells, eaten_count;
static u8 *eaten;                   /* 0 whole, 1 claimed, 2 eaten */
static u32 *original;               /* the desktop, for growing back */
static int last_cell[3] = { -1, -1, -1 };
static enum { EATING, SATED, GROWING } stage;
static float stage_t;
static int *order, grown;           /* the order cells grow back in */

static struct crumb { float x, y, vx, vy, life; ink_colour colour; } crumbs[CRUMBS];

static ink_canvas *base;

static float cell_x(int c) { return (float)(c % cols) * CELL; }
static float cell_y(int c) { return (float)(c / cols) * CELL; }

static void crumble(float x, float y, ink_colour colour, int n)
{
    for (int i = 0; i < CRUMBS && n; i++)
        if (crumbs[i].life <= 0) {
            crumbs[i] = (struct crumb){ x, y, (saver_random() - 0.5f) * 220, -60 - saver_random() * 160,
                                        0.5f + saver_random() * 0.5f, colour };
            n--;
        }
}

/* The next cell: a neighbour of the last bite if there is one (they eat
 * in runs), otherwise the nearest of a handful picked at random. */
static int choose(int who)
{
    struct critter *k = &critters[who];
    int last = last_cell[who];
    if (last >= 0) {
        int start = saver_random_below(8);
        for (int i = 0; i < 8; i++) {
            static const int dx[8] = { 1, 1, 0, -1, -1, -1, 0, 1 }, dy[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
            int d = (start + i) % 8, x = last % cols + dx[d], y = last / cols + dy[d];
            if (x >= 0 && y >= 0 && x < cols && y < rows && !eaten[y * cols + x])
                return y * cols + x;
        }
    }
    int best = -1;
    float best_d = 1e9f;
    for (int tries = 0; tries < 400; tries++) {
        int c = saver_random_below(cells);
        if (eaten[c])
            continue;
        float dx = cell_x(c) + CELL / 2 - k->x, dy = cell_y(c) + CELL - k->y;
        float d = dx * dx + dy * dy;
        if (d < best_d)
            best_d = d, best = c;
    }
    if (best < 0)
        for (int c = 0; c < cells; c++)
            if (!eaten[c])
                return c;
    return best;
}

/* A bite out of the desktop: the cell gone, with round nibbles at its edges. */
static void bite(int c)
{
    float x = cell_x(c), y = cell_y(c);
    crumble(x + CELL / 2, y + CELL / 2, saver_base_colour(x + CELL / 2, y + CELL / 2), 6);
    ink_rect(base, x, y, CELL, CELL, VOID);
    for (int i = 0; i < 3; i++) {
        float a = saver_random() * 6.2832f, r = 5 + saver_random() * 5;
        ink_circle(base, x + CELL / 2 + cosf(a) * CELL / 2, y + CELL / 2 + sinf(a) * CELL / 2,
                   r, VOID);
    }
    saver_changed(x - 12, y - 12, CELL + 24, CELL + 24);
    eaten[c] = 2;
    eaten_count++;
}

/* A cell back as it was. */
static void grow(int c)
{
    saver_restore(original, cell_x(c) - 12, cell_y(c) - 12, CELL + 24, CELL + 24);
    eaten[c] = 0;
}

void saver_start(struct saver *s)
{
    base = s->base;
    cols = (int)ceilf(s->w / CELL);
    rows = (int)ceilf(s->h / CELL);
    cells = cols * rows;
    eaten = calloc((usize)cells, 1);
    order = calloc((usize)cells, sizeof(int));
    original = saver_copy_base();
    static const u32 shades[3][2] = { { 0xf5821f, 0xf9b77e }, { 0x963d97, 0xc99acb }, { 0x61bb46, 0xa6dc93 } };
    static const char *const (*looks[3])[15] = { gorilla, wisp, alien };
    for (int i = 0; i < 3; i++) {
        struct critter *k = &critters[i];
        k->look = looks[i];
        k->colours[0] = INK_HEX(shades[i][0]);
        k->colours[1] = INK_HEX(shades[i][1]);
        k->colours[2] = INK_HEX(0xffffff);
        k->colours[3] = INK_HEX(0x1c1c24);
        k->colours[4] = INK_HEX(0xfdb827);
        k->x = s->w * (0.25f + 0.25f * (float)i);
        k->y = s->h + CH;                      /* they climb in from the bottom */
        k->target = -1;
    }
}

void saver_update(struct saver *s, float dt)
{
    stage_t += dt;
    if (stage == EATING && eaten_count >= (int)(FULL * (float)cells)) {
        stage = SATED;
        stage_t = 0;
        for (int i = 0; i < 3; i++)
            if (critters[i].target >= 0 && eaten[critters[i].target] == 1)
                eaten[critters[i].target] = 0;
    }
    if (stage == SATED && stage_t > 3) {       /* a rest, then the desktop grows back */
        stage = GROWING;
        stage_t = 0;
        grown = 0;
        int n = 0;
        for (int c = 0; c < cells; c++)
            order[n++] = c;
        for (int i = n - 1; i > 0; i--) {
            int j = saver_random_below(i + 1), t = order[i];
            order[i] = order[j];
            order[j] = t;
        }
    }
    if (stage == GROWING) {
        int want = (int)(stage_t * (float)cells / 4);         /* four seconds */
        for (; grown < want && grown < cells; grown++)
            grow(order[grown]);
        if (grown >= cells) {
            stage = EATING;
            eaten_count = 0;
            for (int i = 0; i < 3; i++)
                last_cell[i] = -1, critters[i].target = -1;
        }
    }

    for (int i = 0; i < 3; i++) {
        struct critter *k = &critters[i];
        if (stage != EATING) {
            k->bob = stage == SATED ? -fabsf(sinf(s->t * 6 + (float)i)) * 10 : 0;   /* full and happy */
            continue;
        }
        if (k->chew > 0) {
            k->chew -= dt;
            if ((int)(k->chew * 10) % 3 == 0)
                crumble(k->x + (saver_random() - 0.5f) * 20, k->y - CH * 0.5f,
                        k->colours[saver_random_below(2)], 1);
            if (k->chew <= 0) {
                bite(k->target);
                last_cell[i] = k->target;
                k->target = -1;
            }
            continue;
        }
        if (k->target < 0) {
            k->target = choose(i);
            if (k->target < 0)
                continue;
            eaten[k->target] = 1;
        }
        float tx = cell_x(k->target) + CELL / 2, ty = cell_y(k->target) + CELL / 2 + CH / 2;
        float dx = tx - k->x, dy = ty - k->y, d = sqrtf(dx * dx + dy * dy), step = SPEED * dt;
        if (fabsf(dx) > 1)
            k->left = dx < 0;
        if (d <= step) {
            k->x = tx;
            k->y = ty;
            k->chew = BITE_S;
            k->bob = 0;
        } else {
            k->x += dx / d * step;
            k->y += dy / d * step;
            k->bob = i == 0 ? (float)((int)(s->t * 8) % 2) * 3          /* the gorilla stomps */
                   : i == 1 ? sinf(s->t * 5) * 4                         /* the wisp sways */
                   : -fabsf(sinf(s->t * 9)) * 9;                         /* the alien hops */
        }
    }

    for (int i = 0; i < CRUMBS; i++) {
        struct crumb *c = &crumbs[i];
        if (c->life <= 0)
            continue;
        c->life -= dt;
        c->vy += 600 * dt;
        c->x += c->vx * dt;
        c->y += c->vy * dt;
    }
}

void saver_draw(struct saver *s)
{
    for (int i = 0; i < CRUMBS; i++)
        if (crumbs[i].life > 0) {
            ink_rect(s->screen, crumbs[i].x, crumbs[i].y, 4, 4, crumbs[i].colour);
            saver_drawn(crumbs[i].x, crumbs[i].y, 4, 4);
        }
    for (int i = 0; i < 3; i++) {
        struct critter *k = &critters[i];
        bool open = k->chew > 0 && (int)(k->chew * 12) % 2 == 0;
        float x = k->x - CW / 2, y = k->y - CH + k->bob;
        saver_pixels(s->screen, k->look[open ? 1 : 0], 15, x, y, PX, "#lwkg", k->colours, k->left);
        saver_drawn(x, y, CW, CH);
    }
}
