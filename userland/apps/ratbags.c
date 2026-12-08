/* Ratbags: tile coordinates stay independent of the display scale. The
 * art is SVG (tools/ratbags/sprites.py), drawn by the GPU where there is
 * one (paint_gpu) and by Ink where there isn't (paint): the same picture. */
#include "gs.h"
#include "ink.h"
#include "foundry.h"
#include "math.h"
#include "toolbox.h"
#include "ratbags/audio.h"
#include "common/letters.h"

enum { COLS = 28, ROWS = 16, CELLS = COLS * ROWS, MAX_RATS = 16 };
enum scene { TITLE, READY, RAID, CAUGHT, CLEAR, OVER, FINISH, BAD_FILE };
enum motion { STILL, WALK, CLIMB, SHIMMY, DROP, DIG };
struct actor {
    int at, from, home, face, travel, remaining, trap, respawn, carry_time;
    enum motion motion;
    bool carrying;
};
static struct actor mouse, rats[MAX_RATS];
static int rat_count, house, theme, score, lives, checkpoint, next_life, wedges, total;
static int scene_time, cat_timer, cat_phase, cat_hide, command_key;
static u32 elapsed;
static bool paused, music = true;     /* music: the mood music in play (M) */
static enum scene scene;
static char title[64], tiles[CELLS], message[64];
static bool cheese[CELLS];
static int holes[CELLS];
static tb_window *window;
static unsigned random_below(unsigned n)
{
    u32 r;
    gs_random(&r, sizeof r);
    return r % n;
}
static void points(int n)
{
    score += n;
    if (score >= next_life) {
        lives++;
        next_life += 10000;
    }
}
static struct actor actor(int at) { return (struct actor){.at = at, .from = at, .home = at, .face = 1}; }
static bool load_house(void)
{
    struct gs_volume_info volume;
    char path[240], file[1024];
    gs_volume(&volume);
    snprintf(path, sizeof path, "/%s/Apps/Games/Ratbags/Houses/%d.txt", volume.name, house);
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return false;
    int used = 0;
    while (used < (int)sizeof file - 1) {
        int n = gs_read(fd, file + used, sizeof file - 1 - used);
        if (n < 0) {
            gs_close(fd);
            return false;
        }
        if (!n)
            break;
        used += n;
    }
    gs_close(fd);
    if (used == (int)sizeof file - 1)
        return false;
    int len = 0;
    for (int i = 0; i < used; i++)
        if (file[i] != '\r')
            file[len++] = file[i];
    file[len] = 0;
    char *p = file, *line = strchr(p, '\n');
    if (!line || line - p >= 63)
        return false;
    *line = 0;
    strlcpy(title, p, sizeof title);
    p = line + 1;
    if ((*p != '0' && *p != '1') || p[1] != '\n')
        return false;
    theme = *p - '0';
    p += 2;
    int exits = 0;
    rat_count = total = 0;
    mouse.at = -1;
    memset(holes, 0, sizeof holes);
    for (int i = 0; i < CELLS; i++) {
        char c = *p++;
        if (!c || !strchr(".#XWH-TSCMERU", c))
            return false;
        if (c == 'E')
            exits++;
        tiles[i] = c;
        cheese[i] = c == 'C';
        if (c == 'C') {
            total++;
            tiles[i] = '.';
        }
        if (c == 'M') {
            if (mouse.at >= 0)
                return false;
            mouse = actor(i);
            tiles[i] = '.';
        }
        if (c == 'R') {
            if (rat_count == MAX_RATS)
                return false;
            rats[rat_count++] = actor(i);
            tiles[i] = '.';
        }
        if (i % COLS == COLS - 1) {
            if (*p == '\n')
                p++;
            else if (i != CELLS - 1)
                return false;
        }
    }
    wedges = total;
    score = checkpoint;
    scene = READY;
    scene_time = 1600;
    command_key = 0;
    cat_phase = 0;
    cat_timer = 12000 + random_below(9000);
    paused = false;
    JINGLE(start);
    return !*p && mouse.at >= 0 && exits == 1;
}
static void enter_house(void)
{
    if (!load_house())
        scene = BAD_FILE;
}
static int neighbour(int p, int d)
{
    if ((d == -1 && p % COLS == 0) || (d == 1 && p % COLS == COLS - 1))
        return -1;
    int q = p + d;
    return q >= 0 && q < CELLS ? q : -1;
}
static bool ladder(int p) { return p >= 0 && (tiles[p] == 'H' || (tiles[p] == 'S' && !wedges)); }
static bool solid(int p, bool drawn)
{
    return p < 0 || tiles[p] == 'X' ||
           ((tiles[p] == '#' || tiles[p] == 'W') && (drawn || !holes[p] || holes[p] > 5700));
}
static struct actor *rat_at(int p)
{
    for (int i = 0; i < rat_count; i++)
        if (!rats[i].respawn && rats[i].at == p)
            return &rats[i];
    return NULL;
}
static bool floor_at(int p, bool drawn)
{
    int below = neighbour(p, COLS);
    if (solid(below, drawn) || ladder(p) || ladder(below) || tiles[p] == '-')
        return true;
    if (drawn)
        return tiles[below] == 'T';
    struct actor *r = rat_at(below);
    return r && r->trap;
}
static void move(struct actor *a, int q, enum motion motion)
{
    a->from = a->at;
    a->at = q;
    a->motion = motion;
    int dx = q % COLS - a->from % COLS;
    if (dx)
        a->face = dx > 0 ? 1 : -1;
    if (a == &mouse && scene == RAID) {
        static bool left;                /* which paw: the two steps differ a little */
        if (motion == WALK)
            play((left = !left) ? "step1" : "step2");
        else if (motion == CLIMB)
            FX(rung);
    }
    a->remaining = a->travel = motion == DROP ? 133
                               : a == &mouse  ? (motion == WALK ? 200 : 238)
                                              : (motion == WALK ? 294 : 333);
}
static void step_to(struct actor *a, int q)
{
    int d = q - a->at;
    enum motion m = d == -COLS        ? CLIMB
                    : d == COLS       ? (ladder(q) || ladder(a->at) ? CLIMB : DROP)
                    : tiles[q] == '-' ? SHIMMY
                                      : WALK;
    move(a, q, m);
}
static void die(const char *why)
{
    if (scene != RAID)
        return;
    scene = CAUGHT;
    scene_time = 1500;
    strlcpy(message, why, sizeof message);
    silence();
    FX(caught);
}
static void drop_cheese(struct actor *r, int p)
{
    if (!r->carrying)
        return;
    if (p < 0 || solid(p, false) || cheese[p])
        p = r->home;
    if (cheese[p])
        return;
    cheese[p] = true;
    r->carrying = false;
}
static void bury(struct actor *r)
{
    drop_cheese(r, neighbour(r->at, -COLS));
    r->respawn = 1200;
    r->remaining = r->trap = 0;
    points(75);
}
static void arrived(struct actor *a)
{
    int p = a->at;
    if (holes[p] && holes[p] <= 5700) {
        if (tiles[p] == 'W') {
            if (a == &mouse)
                die("ZAPPED BY LIVE WIRING");
            else
                bury(a);
            FX(zap);
            return;
        }
        if (a != &mouse) {
            a->trap = 2400;
            points(75);
            FX(trap);
            drop_cheese(a, neighbour(p, -COLS));
            return;
        }
    }
    if (a == &mouse) {
        if (cheese[p]) {
            cheese[p] = false;
            wedges--;
            points(250);
            FX(cheese);
            if (!wedges)
                FX(vent);
        }
        if (!wedges && tiles[p] == 'E') {
            points(1500);
            scene = CLEAR;
            scene_time = 2100;
            silence();
            JINGLE(clear);
        }
    } else if (cheese[p] && !a->carrying && random_below(10) < 6) {
        cheese[p] = false;
        a->carrying = true;
        a->carry_time = 4000 + random_below(6001);
    }
}
/* Search the intact house; the rats remember the floors that were there. */
static int rat_step(struct actor *a)
{
    int start = a->at, goal = mouse.at;
    if (start == goal)
        return -1;
    int queue[CELLS], first[CELLS], head = 0, tail = 1;
    memset(first, -1, sizeof first);
    queue[0] = start;
    first[start] = start;
    const int ds[] = {-1, 1, -COLS, COLS};
    while (head < tail) {
        int p = queue[head++];
        bool supported = floor_at(p, true);
        for (int j = 0; j < 4; j++) {
            int d = ds[j], q = neighbour(p, d);
            if (solid(q, true) || first[q] >= 0)
                continue;
            if (!supported && d != COLS)
                continue;
            if (d == -COLS && !ladder(p))
                continue;
            if (d == COLS && tiles[q] == 'T' && supported)
                continue;
            first[q] = p == start ? q : first[p];
            if (q == goal)
                return first[q];
            queue[tail++] = q;
        }
    }
    return -1;
}
static void decide(struct actor *a)
{
    int p = a->at, below = neighbour(p, COLS);
    if (!floor_at(p, false)) {
        if (a == &mouse && a->motion != DROP)
            FX(fall);
        move(a, below, DROP);
        return;
    }
    a->motion = STILL;
    if (a != &mouse) {
        int q = rat_step(a);
        if (cat_phase) {
            int d = p % COLS < mouse.at % COLS ? -1 : 1;
            q = neighbour(p, d);
        }
        if (q >= 0 && !solid(q, false) && !rat_at(q))
            step_to(a, q);
        return;
    }
    int k = command_key;
    command_key = 0;
    int d = k == 'z' || k == 'q' || k == GS_KEY_LEFT || k == 'a' ? -1 : 1;
    if (k == 'z' || k == 'x' || k == 'q' || k == 'e') {
        int side = neighbour(p, d), target = side < 0 ? -1 : neighbour(side, COLS);
        if (target >= 0 && (tiles[target] == '#' || tiles[target] == 'W') && !holes[target] &&
            (solid(below, false) || ladder(below)) && tiles[p] != '-' && !rat_at(side) && !rat_at(target) &&
            !solid(side, false) && !ladder(side) && tiles[side] != '-') {
            holes[target] = 6020;
            a->motion = DIG;
            a->from = p;
            a->remaining = a->travel = 320;
            a->face = d;
            FX(gnaw);
        }
        return;
    }
    if (k == GS_KEY_UP || k == 'w') {
        if (!ladder(p))
            return;
        d = -COLS;
    } else if (k == GS_KEY_DOWN || k == 's')
        d = COLS;
    else if (k != GS_KEY_LEFT && k != GS_KEY_RIGHT && k != 'a' && k != 'd')
        return;
    int q = neighbour(p, d);
    if (!solid(q, false))
        step_to(a, q);
}
static void update_actor(struct actor *a, int dt)
{
    if (a->respawn) {
        if ((a->respawn -= dt) <= 0) {
            bool carry = a->carrying;
            *a = actor(a->home);
            a->carrying = carry;
            FX(respawn);
        }
        return;
    }
    if (a->carrying && (a->carry_time -= dt) <= 0 && solid(neighbour(a->at, COLS), false))
        drop_cheese(a, a->at);
    if (a->trap) {
        if ((a->trap -= dt) > 0)
            return;
        int up = neighbour(a->at, -COLS);
        if (up >= 0)
            for (int d = -1; d <= 1; d += 2) {
                int q = neighbour(up, d);
                if (!solid(q, false) && !rat_at(q)) {
                    move(a, q, CLIMB);
                    return;
                }
            }
        a->trap = 100;
        return;
    }
    if (a->remaining) {
        if ((a->remaining -= dt) > 0)
            return;
        a->remaining = 0;
        if (a->motion != DIG)
            arrived(a);
        if (scene != RAID || a->trap || a->respawn)
            return;
    }
    decide(a);
}
static void tick(int dt)
{
    elapsed += dt;
    if (scene != RAID) {
        if (scene == READY || scene == CAUGHT || scene == CLEAR) {
            if ((scene_time -= dt) > 0)
                return;
            if (scene == READY)
                scene = RAID;
            else if (scene == CAUGHT) {
                if (--lives)
                    enter_house();
                else {
                    scene = OVER;
                    JINGLE(over);
                }
            } else if (house == 6)
                scene = FINISH;
            else {
                house++;
                checkpoint = score;
                enter_house();
            }
        }
        return;
    }
    for (int i = 0; i < CELLS; i++)
        if (holes[i] && (holes[i] -= dt) <= 0) {
            holes[i] = 0;
            if (mouse.at == i) {
                die("BURIED IN THE WALL");
                return;
            }
            struct actor *r = rat_at(i);
            if (r) {
                bury(r);
                FX(bury);
            }
        }
    if (house >= 4 && (cat_timer -= dt) <= 0) {
        if (cat_phase == 0) {
            /* Start the warning when a safe recess is within two level steps. */
            for (int d = -2; d <= 2; d++) {
                int q = mouse.at + d;
                if (q < 0 || q >= CELLS || q / COLS != mouse.at / COLS || tiles[q] != 'U')
                    continue;
                cat_phase = 1;
                cat_timer = 3000;
                FX(warn);
                cat_hide = q;
                break;
            }
            if (!cat_phase)
                cat_timer = 400;
        } else if (cat_phase == 1) {
            cat_phase = 2;
            cat_timer = 1800;
            FX(cat);
        } else {
            cat_phase = 0;
            cat_timer = 14000 + random_below(12000);
        }
    }
    update_actor(&mouse, dt);
    if (scene != RAID)
        return;
    if (cat_phase == 2 && (tiles[mouse.at] != 'U' || mouse.remaining)) {
        die("SPOTTED BY THE CAT");
        return;
    }
    for (int i = 0; i < rat_count && scene == RAID; i++) {
        struct actor *r = &rats[i];
        update_actor(r, dt);
        if (!cat_phase && !r->trap && !r->respawn &&
            (r->at == mouse.at ||
             (r->remaining && mouse.remaining && r->from == mouse.at && r->at == mouse.from)))
            die("CAUGHT BY A RAT");
    }
}
struct palette {
    u32 bg, stud, brick, hi, lo, mortar, beam, steel, rail, cable;
};
static const struct palette palettes[] = {
    {0x0e171f, 0x14212c, 0xb65f3d, 0xdf8a5e, 0x8a4329, 0x3b1d16, 0x566577, 0x93a6b8, 0xd8c49b, 0xe48b4c},
    {0x141327, 0x22213f, 0x6f5a96, 0xa28acb, 0x4f3f70, 0x221b36, 0x3f5a6e, 0x7fb2c9, 0x79d2c0, 0xff7aa8}};

/* ---- Pictures ----
 * SVGs drawn by tools/rexrocket's sister, tools/ratbags/sprites.py, in
 * the game's units (a cell is 16 by 16), read from the package's
 * Pictures folder. Each is drawn once by Ink at the window's size (and
 * flipped, for facing left), then copied each frame: by the GPU as a
 * kept picture, or by the CPU when there's no GPU. The two big ones (the
 * title and the wall behind a house) are drawn once into a layer. */
enum pose { STAND, RUN1, RUN2, RUN3, RUN4, CLIMB1, CLIMB2, HANG1, HANG2, FALL, GNAW1, GNAW2, DEAD, POSES };
enum tile_look { BRICK, TRAP, WIRED, BEAM, LADDER, CABLE, VENT, OPEN, RECESS, TILE_LOOKS };
enum {
    P_MOUSE, P_RAT = P_MOUSE + POSES, P_CHEESE = P_RAT + POSES, P_CARRY,
    P_TILES, P_SECRET = P_TILES + 2 * TILE_LOOKS, P_CAT, SMALL,   /* small: kept pictures */
    P_WALL = SMALL, P_TITLE = P_WALL + 2, LOOKS
};
static const char *const pose_names[POSES] = {"stand", "run1", "run2", "run3", "run4", "climb1", "climb2",
                                              "hang1", "hang2", "fall", "gnaw1", "gnaw2", "dead"};
static const char *const tile_names[TILE_LOOKS] = {"brick", "trap", "wired", "beam", "ladder",
                                                   "cable", "vent", "open", "recess"};
static struct {
    ink_picture *pic;
    float w, h;                        /* its own size, in game points */
    u32 *px[2];                        /* drawn, facing right and left; NULL: not yet */
    int dw, dh;                        /* in dots */
    foundry_kept k[2];
    bool kept[2];                      /* on the GPU */
} looks[LOOKS];
static float drawn_at;                 /* dots per game point the pictures are drawn at */
static bool pictures_ok;
static char bad_picture[48];

static void look_name(int id, char *name, int size)
{
    if (id < P_RAT)
        snprintf(name, size, "mouse-%s", pose_names[id - P_MOUSE]);
    else if (id < P_CHEESE)
        snprintf(name, size, "rat-%s", pose_names[id - P_RAT]);
    else if (id < P_TILES)
        strlcpy(name, id == P_CHEESE ? "cheese" : "carry", size);
    else if (id < P_SECRET)
        snprintf(name, size, "%s-%d", tile_names[(id - P_TILES) % TILE_LOOKS], (id - P_TILES) / TILE_LOOKS);
    else if (id == P_SECRET)
        strlcpy(name, "ladder-s", size);
    else if (id == P_CAT)
        strlcpy(name, "cat", size);
    else if (id < P_TITLE)
        snprintf(name, size, "wall-%d", id - P_WALL);
    else
        strlcpy(name, "title", size);
}
static bool load_pictures(void)
{
    struct gs_volume_info volume;
    char path[240], name[32], why[80];
    gs_volume(&volume);
    for (int i = 0; i < LOOKS; i++) {
        look_name(i, name, sizeof name);
        snprintf(path, sizeof path, "/%s/Apps/Games/Ratbags/Pictures/%s.svg", volume.name, name);
        if (!(looks[i].pic = ink_open_picture(path, why, sizeof why))) {
            snprintf(bad_picture, sizeof bad_picture, "PICTURES/%s.SVG", name);
            for (char *c = bad_picture; *c; c++)
                if (*c >= 'a' && *c <= 'z')
                    *c -= 32;
            return false;
        }
        ink_picture_size(looks[i].pic, &looks[i].w, &looks[i].h);
    }
    return true;
}

/* Where drawing goes: the GPU (in paint_gpu), or Ink into a canvas (the
 * window, or one of paint_gpu's layers). The game's 448 by 272 points are
 * fitted into the window whatever its size (zoomed, full screen), keeping
 * their shape, centred, with black round them: s is dots per game point,
 * and (ox, oy) the dot where the game's top left is. */
static struct {
    bool gpu, fresh;
    ink_canvas *c;
    float s;
    int ox, oy, scale;                 /* scale: the window's dots per Ink point */
} d;
enum { GAME_W = 448, GAME_H = 272 };
static int dot_x(int x) { return d.ox + (int)floorf((float)x * d.s + 0.5f); }
static int dot_y(int y) { return d.oy + (int)floorf((float)y * d.s + 0.5f); }
static void fit(int width, int height, int scale)
{
    d.s = (float)width / GAME_W < (float)height / GAME_H ? (float)width / GAME_W : (float)height / GAME_H;
    d.ox = (width - (int)floorf(GAME_W * d.s + 0.5f)) / 2;
    d.oy = (height - (int)floorf(GAME_H * d.s + 0.5f)) / 2;
    d.scale = scale;
}
static tb_layer *ground, *bar, *top;
static bool bar_stale = true;          /* the bar layer must be drawn again (new layers) */
static bool short_of_room;             /* a picture wouldn't fit on the GPU: Ink draws it all */

/* Every picture drawn again, at a new size. */
static void forget_looks(void)
{
    for (int i = 0; i < LOOKS; i++)
        for (int f = 0; f < 2; f++) {
            free(looks[i].px[f]);
            looks[i].px[f] = NULL;
            looks[i].kept[f] = false;
        }
    foundry_forget_kept();
    short_of_room = false;
}
/* Picture id drawn at d.s dots a point, facing right or left (flip). */
static u32 *drawn(int id, int flip)
{
    if (drawn_at != d.s) {
        forget_looks();
        drawn_at = d.s;
    }
    if (looks[id].px[flip] || !looks[id].pic)
        return looks[id].px[flip];
    int w = (int)ceilf(looks[id].w * d.s), h = (int)ceilf(looks[id].h * d.s);
    u32 *px = calloc((usize)w * (usize)h, 4);
    if (!px)
        return NULL;
    if (flip) {
        u32 *right = drawn(id, 0);
        if (!right) {
            free(px);
            return NULL;
        }
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                px[y * w + x] = right[y * w + w - 1 - x];
    } else {
        ink_canvas c;
        ink_canvas_init(&c, px, w, h, w, 1);
        ink_draw_picture(&c, looks[id].pic, 0, 0, (float)w, (float)h, 1);
    }
    looks[id].dw = w, looks[id].dh = h;
    return looks[id].px[flip] = px;
}

/* Ink drew dots x0 to x1, y0 to y1 into d.c. */
static void touched(int x0, int y0, int x1, int y1)
{
    ink_canvas *c = d.c;
    if (c->changed_x1 <= c->changed_x0 || c->changed_y1 <= c->changed_y0) {
        c->changed_x0 = x0, c->changed_y0 = y0, c->changed_x1 = x1, c->changed_y1 = y1;
        return;
    }
    if (x0 < c->changed_x0) c->changed_x0 = x0;
    if (y0 < c->changed_y0) c->changed_y0 = y0;
    if (x1 > c->changed_x1) c->changed_x1 = x1;
    if (y1 > c->changed_y1) c->changed_y1 = y1;
}
/* Picture dots (premultiplied, as Ink draws them on clear dots) over the canvas's. */
static void copy_over(const u32 *px, int w, int h, int x, int y, bool solid)
{
    ink_canvas *c = d.c;
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > c->width ? c->width : x + w, y1 = y + h > c->height ? c->height : y + h;
    if (x0 >= x1 || y0 >= y1)
        return;
    for (int j = y0; j < y1; j++) {
        u32 *to = c->pixels + (usize)j * (usize)c->stride;
        const u32 *from = px + (usize)(j - y) * (usize)w - x;
        if (solid) {
            memcpy(to + x0, from + x0, (usize)(x1 - x0) * 4);
            continue;
        }
        for (int i = x0; i < x1; i++) {
            u32 s = from[i], a = s >> 24;
            if (a == 255)
                to[i] = s;
            else if (a) {
                u32 t = to[i], out = 0;
                for (int shift = 0; shift < 32; shift += 8)
                    out |= (((s >> shift) & 255) + ((t >> shift) & 255) * (255 - a) / 255) << shift;
                to[i] = out;
            }
        }
    }
    touched(x0, y0, x1, y1);
}

/* ---- Drawing, the same on the GPU and with Ink ---- */

static void rect(int x, int y, int w, int h, u32 c)
{
    int x0 = dot_x(x), y0 = dot_y(y), x1 = dot_x(x + w), y1 = dot_y(y + h);
    if (x1 <= x0 || y1 <= y0)
        return;
    if (d.gpu)
        foundry_fill(&(struct gs_rect){(u32)x0, (u32)y0, (u32)(x1 - x0), (u32)(y1 - y0)}, 0xff000000u | c);
    else {
        float k = (float)d.scale;
        ink_rect(d.c, (float)x0 / k, (float)y0 / k, (float)(x1 - x0) / k, (float)(y1 - y0) / k, INK_HEX(c));
    }
}
static void pic(int id, int x, int y, bool flip)
{
    u32 *px = drawn(id, flip);
    if (!px)
        return;
    int w = looks[id].dw, h = looks[id].dh;
    if (!d.gpu) {
        copy_over(px, w, h, dot_x(x), dot_y(y), false);
        return;
    }
    if (!looks[id].kept[flip]) {
        u32 row, *to = foundry_keep((u32)w, (u32)h, &looks[id].k[flip], &row);
        if (!to) {
            short_of_room = true;      /* next frame, Ink draws it all */
            return;
        }
        for (int j = 0; j < h; j++)
            memcpy(to + (usize)j * row, px + (usize)j * (usize)w, (usize)w * 4);
        foundry_kept_done(&looks[id].k[flip]);
        looks[id].kept[flip] = true;
    }
    /* Its edges on the same dots as the tiles beside it (it may stretch a dot). */
    int x0 = dot_x(x), y0 = dot_y(y);
    int x1 = dot_x(x + (int)looks[id].w), y1 = dot_y(y + (int)looks[id].h);
    foundry_draw_kept(&looks[id].k[flip], &(struct gs_rect){(u32)x0, (u32)y0, (u32)(x1 - x0), (u32)(y1 - y0)}, 1.0f);
}

/* Draw into a layer with Ink, then stack it (paint_gpu only). */
static void into(tb_layer *l)
{
    d.gpu = false;
    d.c = tb_layer_canvas(l);
}
static void stack(tb_layer *l)
{
    int x, y, w, h;
    if (ink_take_changed(d.c, &x, &y, &w, &h))
        tb_layer_changed(l, x, y, w, h);
    tb_draw_layer(l, 1.0f);
    d.gpu = true;
    d.c = NULL;
}

/* The title or a house's wall: the whole game area, solid. On the GPU it
 * lives in the ground layer, drawn into it only when it's a new one. */
static void backdrop(int id)
{
    static int in_ground = -1;
    static float ground_s;
    u32 *px = drawn(id, 0);
    if (!px)
        return;
    if (!d.gpu) {
        copy_over(px, looks[id].dw, looks[id].dh, d.ox, d.oy, true);
        return;
    }
    if (d.fresh || in_ground != id || ground_s != d.s) {
        into(ground);
        copy_over(px, looks[id].dw, looks[id].dh, d.ox, d.oy, true);
        in_ground = id, ground_s = d.s;
        stack(ground);
    } else
        tb_draw_layer(ground, 1.0f);
}
/* Only one big picture is kept in memory at a time, beside the small ones. */
static void let_go_of_backdrops(int keep)
{
    for (int i = P_WALL; i <= P_TITLE; i++)
        if (i != keep) {
            free(looks[i].px[0]);
            looks[i].px[0] = NULL;
        }
}

static void words(int x, int y, const char *s, int size, u32 c)
{
    while (*s) {
        unsigned ch = (u8)*s++;
        const char *g = ch < 128 ? game_glyph[ch] : NULL;
        if (g)
            for (int i = 0; i < 35; i++)
                if (g[i] == '#')
                    rect(x + i % 5 * size, y + i / 5 * size, size, size, c);
        x += 6 * size;
    }
}
static void centered(int y, const char *s, int size, u32 c)
{
    words((448 - (int)strlen(s) * 6 * size) / 2, y, s, size, c);
}
static void draw_actor(struct actor *a)
{
    if (a->respawn)
        return;
    int x = a->at % COLS * 16, y = a->at / COLS * 16;
    if (a->remaining && a->travel) {
        x += (a->from % COLS - a->at % COLS) * 16 * a->remaining / a->travel;
        y += (a->from / COLS - a->at / COLS) * 16 * a->remaining / a->travel;
    }
    enum pose f = STAND;
    bool odd = (elapsed / 120) % 2;
    if (a == &mouse && scene == CAUGHT)
        f = DEAD;
    else if (a->trap || a->motion == SHIMMY || (a->motion == STILL && tiles[a->at] == '-'))
        f = odd ? HANG1 : HANG2;
    else if (a->motion == CLIMB)
        f = odd ? CLIMB1 : CLIMB2;
    else if (a->motion == DIG)
        f = odd ? GNAW1 : GNAW2;
    else if (a->motion == DROP)
        f = FALL;
    else if (a->motion == WALK)
        f = RUN1 + elapsed / 90 % 4;
    pic((a == &mouse ? P_MOUSE : P_RAT) + f, x, y, a->face < 0);
    if (a->carrying)
        pic(P_CARRY, x, y, a->face < 0);
}
/* A number from n that looks random, the same each time: so things can
 * happen at random moments without keeping any state. */
static u32 hash(u32 n)
{
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    return n ^ (n >> 16);
}
/* Wired brick sparking now and then, along a run `width` long whose top
 * is at y: each run (`id`) on its own clock, at a random spot. */
static void spark(u32 id, int x, int y, int width)
{
    u32 period = 600 + hash(id) % 1400, t = elapsed + hash(id + 7) % period;
    u32 phase = t % period, h = hash(t / period * 977 + id);
    if (h % 3 || phase >= 150)
        return;
    int at = x + 1 + (int)(h / 3 % (u32)(width - 4));
    rect(at - 1, y + 7, 4, 1, 0xffd08a);
    rect(at, y + 7, 2, 1, 0xffffff);
    if (phase < 70) {                  /* the flash, then it dies down */
        rect(at, y + 4, 1, 3, 0xfff6c8);
        rect(at + 2, y + 5, 1, 2, 0xfff6c8);
        rect(at - 2, y + 8, 1, 2, 0xffefac);
    }
}
static void tile(int x, int y, char t, int hole)
{
    const struct palette *p = &palettes[theme];
    int base = P_TILES + theme * TILE_LOOKS;
    switch (t) {
    case '#': pic(base + BRICK, x, y, false); break;
    case 'T': pic(base + TRAP, x, y, false); break;
    case 'W': pic(base + WIRED, x, y, false); break;
    case 'X': pic(base + BEAM, x, y, false); break;
    case 'H': pic(base + LADDER, x, y, false); break;
    case '-': pic(base + CABLE, x, y, false); break;
    case 'U': pic(base + RECESS, x, y, false); break;
    case 'E': pic(base + (wedges ? VENT : OPEN), x, y, false); break;
    case 'S':
        if (!wedges)
            pic(P_SECRET, x, y, false);
        break;
    }
    if (t == 'W' && !hole)
        spark((u32)(y * COLS + x), x, y, 16);
    if (hole && (t == '#' || t == 'W' || t == 'T')) {
        int h = hole > 5700 ? (6020 - hole) * 16 / 320 : hole < 700 ? hole * 16 / 700 : 16;
        rect(x, y, 16, h, 0x080910);
        if (h > 0 && h < 16)
            rect(x, y + h, 16, 1, p->lo);
        if (t == 'W' && hole <= 5700) {
            rect(x, y + 7, 4, 1, p->cable);
            rect(x + 12, y + 7, 4, 1, p->cable);
            if (elapsed / 100 % 3 == 0)
                rect(x + 4, y + 5, 1, 3, 0xfff6c8);
        }
    }
}
static void draw_title(void)
{
    backdrop(P_TITLE);
    /* The same places as in title.svg (HOLES and WIRES in
     * tools/ratbags/sprites.py). */
    static const short holes_at[5][2] = {{56, 184}, {136, 184}, {360, 184}, {96, 234}, {312, 234}};
    static const short wires_at[4][3] = {{56, 206, 64}, {248, 206, 48}, {136, 256, 64}, {344, 256, 48}};
    for (int i = 0; i < 4; i++)
        spark(100 + i, wires_at[i][0], wires_at[i][1], wires_at[i][2]);
    for (int i = 0; i < 5; i++) {      /* each rat blinks, and ducks away, in its own time */
        u32 period = 1700 + hash((u32)i) % 1900, t = elapsed + hash((u32)i + 50) % period;
        u32 phase = t % period, h = hash(t / period * 131 + (u32)i);
        bool away = h % 6 == 0 && phase < 1200;
        bool shut = phase < 130 || (h % 3 == 0 && phase >= 260 && phase < 380);
        if (!away && !shut) {
            int x = holes_at[i][0], y = holes_at[i][1];
            rect(x + 9, y + 11, 2, 1, 0xff4a3d);
            rect(x + 17, y + 11, 2, 1, 0xff4a3d);
        }
    }
    pic(P_MOUSE + (elapsed / 140 % 2 ? HANG1 : HANG2), 30 + (int)(elapsed / 28 % 373), 149, false);
}
static char bar_text[2][80];
static void draw_bar(void)
{
    rect(0, 256, 448, 16, 0x06090c);
    rect(0, 256, 448, 1, 0x1c2530);
    words(6, 261, bar_text[0], 1, 0xf2e4c9);
    pic(P_MOUSE + STAND, 182, 256, false);
    words(201, 261, bar_text[1], 1, 0xf2e4c9);
}
static void draw_label(void)
{
    const char *label = NULL;
    if (paused)
        label = "PAUSED";
    else if (scene == READY)
        label = title;
    else if (scene == CAUGHT)
        label = message;
    else if (scene == CLEAR)
        label = "HOUSE CLEARED";
    else if (scene == FINISH)
        label = "SIX HOUSES RAIDED";
    else if (scene == OVER)
        label = "GAME OVER";
    else if (scene == BAD_FILE)
        label = "INVALID HOUSE FILE";
    if (label) {
        rect(62, 101, 324, 54, 0xffdb80);
        rect(64, 103, 320, 50, 0x080d13);
        centered(115, label, 2, 0xffdb80);
        if (scene == OVER || scene == FINISH || scene == BAD_FILE)
            centered(139, "SPACE TO RESTART", 1, 0xffffff);
    } else if (cat_phase == 1) {
        rect(100, 0, 248, 13, 0x090d12);
        centered(3, "RATS ARE FLEEING - HIDE IN A RECESS", 1, 0xffdb80);
    }
}
static void draw_play(void)
{
    backdrop(P_WALL + theme);
    for (int i = 0; i < CELLS; i++) {
        int x = i % COLS * 16, y = i / COLS * 16;
        if (tiles[i] != '.')
            tile(x, y, tiles[i], holes[i]);
        if (cheese[i])
            pic(P_CHEESE, x, y, false);
    }
    for (int i = 0; i < rat_count; i++)
        draw_actor(&rats[i]);
    if (mouse.at >= 0)
        draw_actor(&mouse);
    if (cat_phase == 2)
        pic(P_CAT, cat_hide % COLS * 16 - 10, cat_hide / COLS * 16 - 32, false);
    char now[2][80];
    snprintf(now[0], sizeof now[0], "CHEESE %d/%d  SCORE %06d", total - wedges, total, score);
    snprintf(now[1], sizeof now[1], "X%d   %02d %s", lives, house, title);
    bool changed = memcmp(now, bar_text, sizeof now) != 0;
    memcpy(bar_text, now, sizeof now);
    if (!d.gpu)
        draw_bar();
    else if (bar_stale || changed) {   /* the bar is a kept layer: drawn when it changes */
        bar_stale = false;
        into(bar);
        draw_bar();
        stack(bar);
    } else
        tb_draw_layer(bar, 1.0f);
    if (d.gpu) {                       /* labels go over everything, in the top layer */
        into(top);
        draw_label();
        stack(top);
    } else
        draw_label();
}
static void draw_bad_pictures(void)
{
    rect(0, 0, 448, 272, 0x0d1529);
    centered(110, "BAD PICTURE FILE", 2, 0xffdb80);
    centered(136, bad_picture, 1, 0xffffff);
}
static void draw(void)
{
    if (!pictures_ok)
        draw_bad_pictures();
    else if (scene == TITLE) {
        let_go_of_backdrops(P_TITLE);
        draw_title();
    } else {
        let_go_of_backdrops(P_WALL + theme);
        draw_play();
    }
}

/* With Ink: the window's canvas, by the CPU. */
static void paint(ink_canvas *c)
{
    d.gpu = false;
    d.c = c;
    fit(c->width, c->height, c->scale);
    draw();
    /* Black round the game: anything drawn past its edges goes too. */
    int x1 = dot_x(GAME_W), y1 = dot_y(GAME_H);
    for (int y = 0; y < c->height; y++) {
        u32 *row = c->pixels + (usize)y * (usize)c->stride;
        for (int x = 0; x < c->width; x++)
            if (y < d.oy || y >= y1 || x < d.ox || x >= x1)
                row[x] = 0xff000000;
            else
                x = x1 - 1;            /* skip the game's own dots */
    }
    c->changed_x0 = c->changed_y0 = 0;
    c->changed_x1 = c->width;
    c->changed_y1 = c->height;
}

/* With the GPU: the same picture, through Foundry. If a picture wouldn't
 * fit on the GPU, Ink draws the whole frame into the top layer instead. */
static void paint_gpu(const struct tb_gpu_frame *f)
{
    tb_layer *all[3] = {ground, bar, top};
    for (int i = 0; i < 3; i++) {
        int x, y, w, h;
        ink_take_changed(tb_layer_canvas(all[i]), &x, &y, &w, &h);
    }
    fit((int)f->width, (int)f->height, (int)f->scale);
    d.fresh = f->fresh;
    if (f->fresh)
        bar_stale = true;
    foundry_fill(&(struct gs_rect){0, 0, f->width, f->height}, 0xff000000);
    foundry_premultiplied(true);       /* kept pictures and layers: Ink drew them on clear dots */
    foundry_clip(&(struct gs_rect){(u32)d.ox, (u32)d.oy, (u32)(dot_x(GAME_W) - d.ox), (u32)(dot_y(GAME_H) - d.oy)});
    if (short_of_room) {
        into(top);
        draw();
        stack(top);
    } else {
        d.gpu = true;
        d.c = NULL;
        draw();
    }
    d.gpu = false;
    foundry_clip(NULL);
    foundry_premultiplied(false);
}
static void input(int k)
{
    if (k == 'm') {
        music = !music;
        silence();
        return;
    }
    if (k == 'p' && scene == RAID) {
        paused = !paused;
        command_key = 0;
        theme_wanted(!paused && music);  /* held while paused, then on from there */
        return;
    }
    if (paused)
        return;
    if (scene == TITLE || scene == OVER || scene == FINISH || scene == BAD_FILE) {
        if (k == ' ' || k == '\r') {
            silence();
            house = 1;
            checkpoint = score = 0;
            lives = 5;
            next_life = 10000;
            enter_house();
        }
    } else if (scene == READY) {
        scene = RAID;
        command_key = k;
    } else if (scene == RAID)
        command_key = k;
}
int main(void)
{
    if (!tb_start())
        return 1;
    if (!tb_has(TB_FEATURE_PICTURES)) {
        tb_end();
        printf("Ratbags needs the desktop.\n");
        return 1;
    }
    struct gs_screen_info screen;
    int zoom = gs_display_size(&screen) == GS_OK && screen.scale && screen.width / screen.scale >= 960 &&
                   screen.height / screen.scale >= 640
               ? 2
               : 1;
    window = tb_new_window("Ratbags", 17 * zoom - 2, 56 * zoom - 4, TB_WINDOW_CLOSE);   /* zoom and full screen: the game fits */
    if (!window) {
        tb_end();
        return 1;
    }
    tb_set_key_bar(window, "Arrows or WASD: move    Z/X: gnaw left/right    P: pause    M: music");
    tb_menu *game = tb_new_menu("Game");
    if (!game) {
        tb_end();
        return 1;
    }
    int new_item = tb_add_item(game, "New Game", 0, 0);
    int pause_item = tb_add_item(game, "Pause", 'P', 0);
    int music_item = tb_add_item(game, "Music in play", 0, 0);
    tb_add_separator(game);
    int quit_item = tb_add_item(game, "Quit", 'Q', 0);
    tb_set_menu_bar(window, &game, 1);
    tb_set_painter(window, paint);
    pictures_ok = load_pictures();
    /* With a GPU, the same picture through it: the wall in a kept layer,
     * tiles and sprites as kept pictures, the bar in a kept layer, the
     * labels in a layer on top. */
    ground = tb_new_layer(window, TB_LAYER_KEPT | TB_LAYER_SOLID);
    bar = tb_new_layer(window, TB_LAYER_KEPT);
    top = tb_new_layer(window, 0);
    if (!ground || !bar || !top || !tb_set_gpu_painter(window, paint_gpu)) {
        tb_dispose_layer(ground);
        tb_dispose_layer(bar);
        tb_dispose_layer(top);
        ground = bar = top = NULL;
    }
    audio_init();
    /* Frames as fast as the screen takes them; the game moves on by real
     * time. A timer only where there's no desktop. */
    bool paced = tb_want_frames(window, true);
    int timer = paced ? 0 : tb_set_timer(32, true);
    if (!paced && !timer) {
        tb_end();
        return 1;
    }
    u64 last = gs_uptime();
    bool background = false;
    tb_event event;
    while (tb_next_event(&event, TB_FOREVER)) {
        if (event.kind == TB_EVENT_CLOSE || event.kind == TB_EVENT_QUIT)
            break;
        if (event.kind == TB_EVENT_MENU && event.menu == game) {
            if (event.item == quit_item)
                break;
            if (event.item == pause_item)
                input('p');
            if (event.item == music_item)
                input('m');
            if (event.item == new_item) {
                paused = false;
                scene = TITLE;
                input(' ');
            }
        }
        if (event.kind == TB_EVENT_KEY)
            input(GS_KEY_BASE(event.key));
        int pause_flags = scene != RAID ? TB_ITEM_DISABLED : paused ? TB_ITEM_TICKED : 0;
        if (tb_get_item(game, pause_item) != pause_flags)
            tb_set_item(game, pause_item, pause_flags);
        if (tb_get_item(game, music_item) != (music ? TB_ITEM_TICKED : 0))
            tb_set_item(game, music_item, music ? TB_ITEM_TICKED : 0);
        if (paced ? event.kind != TB_EVENT_FRAME || event.window != window : event.kind != TB_EVENT_TIMER)
            continue;
        u64 now = gs_uptime(), delta = now - last;
        last = now;
        if (tb_window_background(window)) {
            if (!background) {
                theme_wanted(false);     /* held; the effects are short, and ring out */
                command_key = 0;
                background = true;
            }
            continue;
        }
        if (background)
            audio_init();
        background = false;
        if (!paused) {
            tick(delta > 100 ? 100 : (int)delta);
            audio_tick(scene == TITLE, house, scene == TITLE || (music && scene == RAID));
        }
        tb_redraw_window(window);
    }
    gs_sound_quiet();
    tb_end();
    return 0;
}
