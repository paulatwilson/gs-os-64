/* Rex Rocket: a side-scrolling run-and-gun through Neon City, in the spirit
 * of the early 90s shareware platformers. Our own game: hero, robots,
 * levels, art and music. Spec: docs/rexrocket-spec.md.
 *
 * The game is drawn at 320 by 200 into its own picture, then scaled into
 * the window by the largest whole zoom that fits, so pixels stay square.
 * It runs in fixed steps of 1/60 s. Positions are in 1/256ths of a pixel
 * (FP), so slow things move smoothly. Keys are read as held keys
 * (tb_key_held), so Rex can run, jump and fire at once. */
#include "gs.h"
#include "ink.h"
#include "toolbox.h"
#include "keyboard.h"
#include "common/letters.h"
#include "common/chiptune.h"
#include "rexrocket/art.h"
#include "rexrocket/score.h"

enum { VW = 320, VH = 200, PLAY_H = 176, T = 16, FP = 256 };
enum { MAX_W = 200, MAX_H = 40, LEVELS = 4 };
enum { MAX_THINGS = 160, MAX_SHOTS = 8, MAX_BOLTS = 24, MAX_SPARKS = 160, MAX_POPS = 8 };
enum { REX_W = 10, REX_H = 22, DUCK_H = 14, MAX_HP = 8 };

/* USB key numbers for letters (keyboard.h has the rest). */
enum { K_A = 0x04, K_D = 0x07, K_J = 0x0d, K_S = 0x16, K_W = 0x1a, K_X = 0x1b, K_Z = 0x1d };

enum scene { TITLE, PLAY, DEAD, CLEAR, BOSS_DOWN, WIN, BAD_FILE };
enum kind { NOTHING, WALKER, DRONE, TURRET, BOSS, ITEM };

struct thing {
    enum kind kind;
    int x, y, vx, vy;                  /* FP, the box's top left */
    int w, h, hp, face, timer, state, flash, home_x, home_y;
    char item;                         /* ITEM: its letter in the level file */
    bool ground;
};
struct shot { bool on; int x, y, vx, vy; };
struct spark { int life, x, y, vx, vy; u32 colour; };
struct pop { int life, x, y; char text[12]; };

static u32 *fb;                        /* the 320 by 200 picture */
static u32 *far_layer, *near_layer;    /* 512 by 176 each, repeating across */
static u32 sky[PLAY_H];
static u32 tile_art[128][T * T];       /* this theme's tiles */

static char map[MAX_H][MAX_W];
static u8 cracks[MAX_H][MAX_W];
static int map_w, map_h, theme, level;
static char level_name[32], bad_line[48];

static struct {
    int x, y, vx, vy, face, hp, hurt, cool, coyote, buffer, keys, anim;
    int push;                          /* steps spent shoving a crate */
    int drop;                          /* steps left of falling through ledges */
    bool ground, duck, power, jumping;
} rex;
static struct thing things[MAX_THINGS];
static int thing_count;
static struct thing *boss;
static struct shot shots[MAX_SHOTS], bolts[MAX_BOLTS];
static struct spark sparks[MAX_SPARKS];
static struct pop pops[MAX_POPS];

/* Crates and steel boxes on the move. At rest a crate is just a tile in
 * the map. When it moves (pushed one tile across, or falling one tile
 * down) it's already in the map at the tile it's going to, and is drawn
 * `left` (FP) short of it, back towards where it came from. */
enum { MAX_SLIDES = 16, SHOVE = 8, SHOVE_SPEED = FP };
struct slide { bool on; int tx, ty, dx, dy, left, speed; };
static struct slide slides[MAX_SLIDES];

static enum scene scene;
static int score, level_score, scene_time, cam_x, cam_y, shake, steps;
static int say_time;
static const char *say_text;
static bool paused, music = true, was_jump, was_up;
static tb_window *window;

/* ---- Small helpers ---- */

static int iabs(int v) { return v < 0 ? -v : v; }
static int sign(int v) { return v < 0 ? -1 : v > 0; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static unsigned random_below(unsigned n)
{
    u32 r;
    gs_random(&r, sizeof r);
    return n ? r % n : 0;
}
static int random_between(int lo, int hi) { return lo + (int)random_below((unsigned)(hi - lo + 1)); }
static bool overlap(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}
#define FX(name) chip_effect(rr_sfx_##name, CHIP_COUNT(rr_sfx_##name))
#define JINGLE(name) chip_jingle(rr_jingle_##name, CHIP_COUNT(rr_jingle_##name), 0, 80)
#define SAY(...) say_one((const char *const[]){__VA_ARGS__}, \
                         (int)(sizeof((const char *const[]){__VA_ARGS__}) / sizeof(const char *)))
static void say_one(const char *const *lines, int n)
{
    say_text = lines[random_below((unsigned)n)];
    say_time = 120;
}

/* ---- The level ---- */

static char at(int tx, int ty)
{
    if (tx < 0 || tx >= map_w)
        return '#';
    if (ty < 0 || ty >= map_h)
        return '.';
    return map[ty][tx];
}
static bool solid(char c) { return c && strchr("#=%CK<>RBY^", c); }
static bool crate(char c) { return c == 'C' || c == 'K'; }
static bool door(char c) { return c == 'R' || c == 'B' || c == 'Y'; }
static int door_key(char c) { return c == 'R' ? 1 : c == 'B' ? 2 : 4; }

static void spark_burst(int x, int y, u32 colour, int n, int speed)
{
    for (int i = 0, j = 0; i < MAX_SPARKS && j < n; i++) {
        if (sparks[i].life > 0)
            continue;
        sparks[i] = (struct spark){random_between(15, 40), x * FP, y * FP,
                                   random_between(-speed, speed), random_between(-speed - 128, speed / 2),
                                   colour};
        j++;
    }
}
static void popup(int x, int y, const char *text)
{
    for (int i = 0; i < MAX_POPS; i++)
        if (pops[i].life <= 0) {
            pops[i] = (struct pop){45, x, y, ""};
            strlcpy(pops[i].text, text, sizeof pops[i].text);
            return;
        }
}
static void points(int n, int x, int y)
{
    char t[12];
    score += n;
    snprintf(t, sizeof t, "%d", n);
    popup(x, y, t);
}

/* Clear every tile joined to (tx, ty) that's `c`: a door opening, a
 * cracked wall falling down. Returns how many. */
static void clear_tile(int tx, int ty);

static int clear_joined(int tx, int ty, char c)
{
    if (at(tx, ty) != c || tx < 0 || ty < 0 || ty >= map_h)
        return 0;
    clear_tile(tx, ty);
    cracks[ty][tx] = 0;
    spark_burst(tx * T + 8, ty * T + 8, c == '%' ? 0xffb08a6a : c == 'R' ? 0xffff4050
                                         : c == 'B' ? 0xff40a0ff : c == 'Y' ? 0xffffd030 : 0xffffffff, 6, 300);
    return 1 + clear_joined(tx + 1, ty, c) + clear_joined(tx - 1, ty, c) + clear_joined(tx, ty + 1, c) +
           clear_joined(tx, ty - 1, c);
}

static struct thing *new_thing(enum kind kind, int x, int y, int w, int h, int hp)
{
    if (thing_count == MAX_THINGS)
        return NULL;
    struct thing *t = &things[thing_count++];
    *t = (struct thing){.kind = kind, .x = x * FP, .y = y * FP, .w = w, .h = h, .hp = hp, .face = -1,
                        .home_x = x * FP, .home_y = y * FP};
    return t;
}

static void build_tiles(void);
static void build_backdrop(void);

static bool load_level(void)
{
    struct gs_volume_info volume;
    char path[240];
    static char file[MAX_W * MAX_H + MAX_H * 2 + 128];
    gs_volume(&volume);
    snprintf(path, sizeof path, "/%s/Apps/Games/Rex Rocket/Levels/%d.txt", volume.name, level);
    strlcpy(bad_line, "Can't open the file", sizeof bad_line);
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return false;
    int used = 0;
    for (;;) {
        int n = gs_read(fd, file + used, (int)sizeof file - 1 - used);
        if (n <= 0)
            break;
        used += n;
        if (used == (int)sizeof file - 1)
            break;
    }
    gs_close(fd);
    strlcpy(bad_line, "Too big", sizeof bad_line);
    if (used >= (int)sizeof file - 1)
        return false;
    file[used] = 0;

    /* Line by line: the name, the theme, then the map. */
    char *p = file;
    int line = 0, starts = 0, exits = 0, bosses = 0;
    map_w = map_h = 0;
    thing_count = 0;
    boss = NULL;
    memset(map, '.', sizeof map);
    memset(cracks, 0, sizeof cracks);
    while (*p) {
        char *end = p;
        while (*end && *end != '\n')
            end++;
        int len = (int)(end - p);
        if (len && p[len - 1] == '\r')
            len--;
        line++;
        snprintf(bad_line, sizeof bad_line, "Line %d", line);
        if (line == 1) {
            if (!len || len >= (int)sizeof level_name)
                return false;
            memcpy(level_name, p, (usize)len);
            level_name[len] = 0;
        } else if (line == 2) {
            if (len != 1 || *p < '0' || *p > '3')
                return false;
            theme = *p - '0';
        } else if (len) {
            if (map_h == MAX_H || (map_w && len != map_w) || len > MAX_W)
                return false;
            map_w = len;
            for (int x = 0; x < len; x++) {
                char c = p[x];
                if (!strchr(".#=-%CK^~<>rbyRBYsp*G@EWDTX", c))
                    return false;
                int px = x * T, py = map_h * T;
                map[map_h][x] = c;
                switch (c) {
                case '@':
                    starts++;
                    rex.x = (px + 3) * FP;
                    rex.y = (py + T - REX_H) * FP;
                    map[map_h][x] = '.';
                    break;
                case 'E':
                    exits++;
                    break;
                case 'W':
                    new_thing(WALKER, px + 1, py + 2, 14, 14, 2);
                    map[map_h][x] = '.';
                    break;
                case 'D':
                    new_thing(DRONE, px + 1, py + 2, 14, 12, 1);
                    map[map_h][x] = '.';
                    break;
                case 'T':
                    new_thing(TURRET, px + 2, py + 5, 12, 11, 3);
                    map[map_h][x] = '.';
                    break;
                case 'X':
                    bosses++;
                    boss = new_thing(BOSS, px + 8 - 22, py + T - 44, 44, 44, 40);
                    map[map_h][x] = '.';
                    break;
                case 'r': case 'b': case 'y': case 's': case 'p': case '*': case 'G': {
                    struct thing *t = new_thing(ITEM, px + 2, py + 2, 12, 12, 1);
                    if (t) {
                        t->item = c;
                        t->state = 1;          /* placed: floats, doesn't fall */
                    }
                    map[map_h][x] = '.';
                    break;
                }
                }
            }
            map_h++;
        }
        p = *end ? end + 1 : end;
    }
    strlcpy(bad_line, starts != 1 ? "Needs one @" : "Needs one E (or a boss X)", sizeof bad_line);
    if (starts != 1 || (exits != 1 && !(exits == 0 && bosses == 1)) || !map_h)
        return false;
    bad_line[0] = 0;
    build_tiles();
    build_backdrop();
    return true;
}

static void start_level(void)
{
    rex.vx = rex.vy = rex.keys = rex.hurt = rex.cool = rex.coyote = rex.buffer = 0;
    rex.hp = MAX_HP;
    rex.face = 1;
    rex.power = rex.duck = rex.ground = rex.jumping = false;
    rex.drop = 0;
    memset(shots, 0, sizeof shots);
    memset(bolts, 0, sizeof bolts);
    memset(sparks, 0, sizeof sparks);
    memset(pops, 0, sizeof pops);
    memset(slides, 0, sizeof slides);
    rex.push = 0;
    level_score = score;
    say_time = 0;
    if (!load_level()) {
        scene = BAD_FILE;
        return;
    }
    scene = PLAY;
    cam_x = clampi((rex.x >> 8) - VW / 2, 0, map_w * T > VW ? map_w * T - VW : 0);
    cam_y = clampi((rex.y >> 8) - PLAY_H / 2, 0, map_h * T > PLAY_H ? map_h * T - PLAY_H : 0);
    chip_silence();
    JINGLE(start);
    if (level == LEVELS)
        SAY("DOCTOR SPROCKET! YOUR LEASE IS UP.", "KNOCK KNOCK.");
    else
        SAY("TIME TO ROCK.", "NEON CITY, I'M HOME.", "LET'S GET LOUD.");
}

/* ---- Moving through the level ---- */

/* Does a box (in pixels) touch anything solid? Rex opens doors he has the
 * card for, just by walking into them. */
static bool blocked(int x, int y, int w, int h, bool is_rex)
{
    for (int i = 0; i < MAX_SLIDES; i++) {
        struct slide *s = &slides[i];
        if (s->on && overlap(x, y, w, h, s->tx * T - s->dx * (s->left >> 8), s->ty * T - s->dy * (s->left >> 8), T, T))
            return true;
    }
    int x0 = x >> 4, x1 = (x + w - 1) >> 4, y0 = y >> 4, y1 = (y + h - 1) >> 4;
    if (x < 0)
        x0 = -1;
    if (y < 0)
        y0 = -1;
    for (int ty = y0; ty <= y1; ty++)
        for (int tx = x0; tx <= x1; tx++) {
            char c = at(tx, ty);
            if (!solid(c))
                continue;
            if (is_rex && door(c) && (rex.keys & door_key(c))) {
                clear_joined(tx, ty, c);
                FX(door);
                SAY("DON'T MIND IF I DO.", "OPEN SESAME.", "ACCESS GRANTED. OBVIOUSLY.");
                continue;
            }
            return true;
        }
    return false;
}

/* Move a box across by dx (FP), a pixel at a time. True if it hit a wall. */
static bool move_x(int *x, int y, int w, int h, int dx, bool is_rex)
{
    int target = *x + dx;
    while (*x != target) {
        int nx = iabs(target - *x) < FP ? target : *x + sign(dx) * FP;
        if ((nx >> 8) != (*x >> 8) && blocked(nx >> 8, y >> 8, w, h, is_rex))
            return true;
        *x = nx;
    }
    return false;
}

/* Move a box down or up by dy (FP). Ledges ('-') hold it up only when it
 * comes onto them from above, and not when `drop`. True if it was
 * stopped. */
static bool move_y(int x, int *y, int w, int h, int dy, bool drop, bool is_rex)
{
    int target = *y + dy;
    while (*y != target) {
        int ny = iabs(target - *y) < FP ? target : *y + sign(dy) * FP;
        if ((ny >> 8) != (*y >> 8)) {
            if (blocked(x >> 8, ny >> 8, w, h, is_rex)) {
                *y &= ~(FP - 1);         /* stopped: on a whole pixel */
                return true;
            }
            int bottom = (ny >> 8) + h - 1;
            if (dy > 0 && !drop && (bottom & 15) == 0) {
                int ty = bottom >> 4;
                for (int tx = (x >> 8) >> 4; tx <= ((x >> 8) + w - 1) >> 4; tx++)
                    if (at(tx, ty) == '-') {
                        *y &= ~(FP - 1);
                        return true;
                    }
            }
        }
        *y = ny;
    }
    return false;
}

/* Is there floor right under a box (pixels)? */
static bool on_floor(int x, int y, int w, int h, bool drop)
{
    if (blocked(x, y + 1, w, h, false))
        return true;
    int bottom = y + h;
    if (drop || (bottom & 15))
        return false;
    for (int tx = x >> 4; tx <= (x + w - 1) >> 4; tx++)
        if (at(tx, bottom >> 4) == '-')
            return true;
    return false;
}

/* The tile under the middle of a box's feet. */
static char under(int x, int y, int w, int h) { return at(((x >> 8) + w / 2) >> 4, ((y >> 8) + h) >> 4); }

/* ---- Crates ---- */

/* Move the crate at tx,ty one tile by dx,dy, keeping `speed`. False if
 * it can't go: the tile must be empty air, with no robot or item in it.
 * Only a crate with nothing on top moves sideways: a stack stays put. */
static bool move_crate(int tx, int ty, int dx, int dy, int speed)
{
    int nx = tx + dx, ny = ty + dy;
    if (!crate(at(tx, ty)) || at(nx, ny) != '.' || ny >= map_h || (dx && crate(at(tx, ty - 1))))
        return false;
    for (int i = 0; i < thing_count; i++) {
        struct thing *t = &things[i];
        if (t->kind != NOTHING && overlap(t->x >> 8, t->y >> 8, t->w, t->h, nx * T, ny * T, T, T))
            return false;
    }
    if (dy && overlap(rex.x >> 8, rex.y >> 8, REX_W, rex.duck ? DUCK_H : REX_H, nx * T, ny * T, T, T))
        return false;
    for (int i = 0; i < MAX_SLIDES; i++)
        if (!slides[i].on) {
            map[ny][nx] = map[ty][tx];
            slides[i] = (struct slide){true, nx, ny, dx, dy, T * FP, speed};
            clear_tile(tx, ty);
            return true;
        }
    return false;
}

/* A tile has become empty: whatever was standing on it falls. */
static void clear_tile(int tx, int ty)
{
    if (tx < 0 || tx >= map_w || ty < 0 || ty >= map_h)
        return;
    map[ty][tx] = '.';
    for (int i = 0; i < MAX_SLIDES; i++)
        if (slides[i].on && slides[i].tx == tx && slides[i].ty == ty)
            slides[i].on = false;          /* a crate broken on the move */
    move_crate(tx, ty - 1, 0, 1, 0);
}

/* Is a crate on its way to this tile? */
static bool sliding(int tx, int ty)
{
    for (int i = 0; i < MAX_SLIDES; i++)
        if (slides[i].on && slides[i].tx == tx && slides[i].ty == ty)
            return true;
    return false;
}

/* Slide and fall. A crate that lands with air under it falls on. */
static void step_crates(void)
{
    for (int i = 0; i < MAX_SLIDES; i++) {
        struct slide *s = &slides[i];
        if (!s->on)
            continue;
        if (s->dy)
            s->speed = s->speed + 90 < 6 * FP ? s->speed + 90 : 6 * FP;
        s->left -= s->speed;
        if (s->left > 0)
            continue;
        s->on = false;
        if (!move_crate(s->tx, s->ty, 0, 1, s->dy ? s->speed : 0) && s->dy)
            FX(thud);
    }
}

/* ---- Rex ---- */

static void die(void)
{
    if (scene != PLAY)
        return;
    scene = DEAD;
    scene_time = 150;
    rex.vy = -5 * FP;
    rex.hp = 0;
    chip_silence();
    JINGLE(dead);
    SAY("THAT'S GONNA LEAVE A MARK.", "I MEANT TO DO THAT.", "NOT MY BEST WORK.");
}

static void hurt(int from_x)
{
    if (rex.hurt || scene != PLAY)
        return;
    if (--rex.hp <= 0) {
        die();
        return;
    }
    rex.hurt = 72;
    rex.vx = (from_x < rex.x ? 2 : -2) * FP;
    rex.vy = -3 * FP;
    rex.ground = false;
    FX(hurt);
    if (random_below(3) == 0)
        SAY("OW. RUDE.", "HEY! THESE ARE NEW JEANS.", "THAT TICKLED. SORT OF.");
}

static void fire(void)
{
    int y = (rex.y >> 8) + (rex.duck ? 7 : 10);
    int x = rex.face > 0 ? (rex.x >> 8) + 13 : (rex.x >> 8) - 9;
    int count = rex.power ? 2 : 1;
    for (int n = 0; n < count; n++)
        for (int i = 0; i < MAX_SHOTS; i++)
            if (!shots[i].on) {
                int dy = count == 2 ? (n ? 3 : -3) : 0;
                shots[i] = (struct shot){true, x * FP, (y + dy) * FP, rex.face * 7 * FP, 0};
                break;
            }
    rex.cool = 11;
    FX(shot);
}

static bool held(int a, int b) { return tb_key_held(a) || tb_key_held(b); }

static void step_rex(void)
{
    bool left = held(GS_USB_LEFT_ARROW, K_A), right = held(GS_USB_RIGHT_ARROW, K_D);
    bool down = held(GS_USB_DOWN_ARROW, K_S), up = held(GS_USB_UP_ARROW, K_W);
    bool jump = held(K_Z, GS_USB_SPACE) || up, shoot = held(K_X, K_J);
    bool jump_pressed = jump && !was_jump, up_pressed = up && !was_up;
    was_jump = jump;
    was_up = up;

    /* At the exit door, Up leaves instead of jumping. */
    int cx = ((rex.x >> 8) + REX_W / 2) >> 4, cy = ((rex.y >> 8) + REX_H - 1) >> 4;
    if (up_pressed && rex.ground && at(cx, cy) == 'E') {
        scene = CLEAR;
        scene_time = 210;
        chip_silence();
        JINGLE(clear);
        SAY("NEXT!", "REX HAS LEFT THE BUILDING.", "TOO EASY.");
        score += 1000 + rex.hp * 100;
        return;
    }

    /* Ducking: only on the ground. Down on a ledge drops through it. */
    bool was_duck = rex.duck;
    rex.duck = down && rex.ground;
    if (was_duck && !rex.duck && blocked(rex.x >> 8, (rex.y >> 8) - (REX_H - DUCK_H), REX_W, REX_H, false))
        rex.duck = true;                 /* no room to stand */
    if (rex.duck != was_duck)
        rex.y += (rex.duck ? REX_H - DUCK_H : DUCK_H - REX_H) * FP;
    int h = rex.duck ? DUCK_H : REX_H;
    if (rex.drop)
        rex.drop--;
    if (down && jump_pressed && rex.ground && under(rex.x, rex.y, REX_W, h) == '-') {
        rex.drop = 12;
        rex.duck = false;
        rex.y -= (REX_H - DUCK_H) * FP;
        h = REX_H;
        rex.vy = FP;
        rex.ground = false;
        jump_pressed = false;
        rex.buffer = rex.coyote = 0;
    }

    /* Running. */
    int want = rex.duck ? 0 : (right - left);
    if (want)
        rex.face = want;
    if (rex.hurt > 60) {
        /* knocked back: no control for a moment */
    } else if (want) {
        rex.vx += want * (rex.ground ? 96 : 64);
        rex.vx = clampi(rex.vx, -2 * FP, 2 * FP);
    } else {
        int f = rex.ground ? 80 : 24;
        rex.vx = iabs(rex.vx) <= f ? 0 : rex.vx - sign(rex.vx) * f;
    }

    /* Jumping, with a little grace: a jump pressed just before landing,
     * or just after running off an edge, still counts. */
    if (jump_pressed)
        rex.buffer = 6;
    else if (rex.buffer)
        rex.buffer--;
    if (rex.ground)
        rex.coyote = 6;
    else if (rex.coyote)
        rex.coyote--;
    if (rex.buffer && rex.coyote && !rex.duck) {
        rex.vy = -1434;                  /* 5.6 pixels a step */
        rex.buffer = rex.coyote = 0;
        rex.ground = false;
        rex.jumping = true;
        FX(jump);
    }
    if (rex.jumping && !jump && rex.vy < -2 * FP)
        rex.vy = -2 * FP;                /* let go early: a lower jump */
    rex.vy = clampi(rex.vy + 90, -8 * FP, 6 * FP);

    move_x(&rex.x, rex.y, REX_W, h, rex.vx, true);

    /* Pushing: on the ground, walking into a crate at his feet. After a
     * short shove it slides a tile, and Rex follows it at its pace. */
    int side = want > 0 ? ((rex.x >> 8) + REX_W) >> 4 : ((rex.x >> 8) - 1) >> 4;
    int feet = ((rex.y >> 8) + h - 1) >> 4;
    if (rex.ground && want && crate(at(side, feet)) && blocked((rex.x >> 8) + want, rex.y >> 8, REX_W, h, false)) {
        rex.vx = clampi(rex.vx, -SHOVE_SPEED, SHOVE_SPEED);
        if (++rex.push >= SHOVE && move_crate(side, feet, want, 0, SHOVE_SPEED))
            FX(shove);
        if (rex.push > SHOVE)
            rex.push = SHOVE;
    } else if (!want || !rex.ground)
        rex.push = 0;
    if (rex.ground) {
        char belt = under(rex.x, rex.y, REX_W, h);
        if (belt == '<' || belt == '>')
            move_x(&rex.x, rex.y, REX_W, h, belt == '<' ? -FP : FP, true);
    }
    bool was_ground = rex.ground;
    rex.ground = false;
    bool stopped = move_y(rex.x, &rex.y, REX_W, h, rex.vy, rex.drop > 0, true);
    if (!stopped && rex.vy >= 0 && on_floor(rex.x >> 8, rex.y >> 8, REX_W, h, rex.drop > 0)) {
        stopped = true;                  /* standing: a fraction of a pixel's fall isn't a fall */
        rex.y &= ~(FP - 1);
    }
    if (stopped) {
        bool landed = rex.vy >= 0;
        rex.vy = 0;
        if (landed) {
            rex.ground = true;
            rex.jumping = false;
            /* Spikes under any part of his feet: they hurt, and bounce. */
            int fy = ((rex.y >> 8) + h) >> 4;
            if (at((rex.x >> 8) >> 4, fy) == '^' || at(((rex.x >> 8) + REX_W - 1) >> 4, fy) == '^') {
                hurt(rex.x + (rex.face > 0 ? FP : -FP));
                rex.vy = -1150;
                rex.ground = false;
                FX(spring);
            }
        }
    }
    if (!was_ground && rex.ground)
        rex.anim = 0;

    /* Acid, and falling out of the bottom. */
    int bx = rex.x >> 8, by = rex.y >> 8;
    if (at((bx + 2) >> 4, (by + h - 3) >> 4) == '~' || at((bx + REX_W - 3) >> 4, (by + h - 3) >> 4) == '~' ||
        by > map_h * T) {
        spark_burst(bx + 5, by + h, 0xff7dff4a, 20, 400);
        die();
        return;
    }

    if (rex.cool)
        rex.cool--;
    if (shoot && !rex.cool)
        fire();
    if (rex.hurt)
        rex.hurt--;
    if (rex.vx || !rex.ground)
        rex.anim++;
}

/* ---- Things ---- */

static void collect(struct thing *t)
{
    int x = t->x >> 8, y = t->y >> 8;
    t->kind = NOTHING;
    switch (t->item) {
    case 's':
        if (rex.hp < MAX_HP)
            rex.hp++;
        FX(pickup);
        SAY("FIZZY. LIKE MY PERSONALITY.", "AHH. SUGAR.");
        points(50, x, y);
        break;
    case 'p':
        rex.hp = MAX_HP;
        FX(pickup);
        SAY("EXTRA CHEESE. EXTRA ME.", "WHO ORDERED THE HERO SPECIAL?");
        points(100, x, y);
        break;
    case '*':
        FX(floppy);
        points(100, x, y);
        break;
    case 'G':
        rex.power = true;
        FX(key);
        SAY("TWICE THE REX.", "NOW WE'RE TALKING.");
        points(500, x, y);
        break;
    default:                             /* a key card */
        rex.keys |= t->item == 'r' ? 1 : t->item == 'b' ? 2 : 4;
        FX(key);
        SAY("SHINY.", "THAT'S MY KIND OF PLASTIC.");
        points(250, x, y);
        break;
    }
}

static void explode(struct thing *t, int pts)
{
    int cx = (t->x >> 8) + t->w / 2, cy = (t->y >> 8) + t->h / 2;
    spark_burst(cx, cy, 0xffffa62b, 14, 500);
    spark_burst(cx, cy, 0xffffe08a, 8, 300);
    spark_burst(cx, cy, 0xffb8c2d0, 6, 400);
    FX(boom);
    points(pts, cx - 8, cy - 8);
    t->kind = NOTHING;
}

static void enemy_bolt(int x, int y, int vx, int vy)
{
    for (int i = 0; i < MAX_BOLTS; i++)
        if (!bolts[i].on) {
            bolts[i] = (struct shot){true, x * FP, y * FP, vx, vy};
            return;
        }
}

static void step_boss(struct thing *t, int rx, int ry)
{
    int cx = (t->x >> 8) + t->w / 2;
    if (t->state == 0) {                 /* asleep until Rex is close */
        if (iabs(rx - cx) < 190 && iabs(ry - ((t->y >> 8) + t->h)) < 80) {
            t->state = 1;
            t->timer = 60;
            SAY("SPROCKET: YOU AGAIN?", "SPROCKET: MEET MY MEGA-MECH!");
        }
        return;
    }
    if (t->state == 2) {                 /* blowing up */
        if (t->timer % 6 == 0) {
            int x = (t->x >> 8) + random_between(0, t->w), y = (t->y >> 8) + random_between(0, t->h);
            spark_burst(x, y, 0xffffa62b, 10, 500);
            spark_burst(x, y, 0xffffffff, 4, 300);
            FX(boom);
            shake = 8;
        }
        if (--t->timer <= 0) {
            t->kind = NOTHING;
            points(5000, cx - 16, (t->y >> 8));
            scene = BOSS_DOWN;
            scene_time = 240;
            chip_silence();
            JINGLE(win);
            SAY("SCRAP METAL. NEXT.", "BATTERIES NOT INCLUDED.");
        }
        return;
    }
    bool angry = t->hp <= 15;
    t->face = rx < cx ? -1 : 1;
    if (!t->vx)
        t->vx = t->face * FP;
    int speed = angry ? 330 : 200;
    t->vx = sign(t->vx) * speed;
    if (t->ground) {                     /* it stays on its floor, and jumps straight up */
        int ahead = t->vx > 0 ? (t->x >> 8) + t->w + 2 : (t->x >> 8) - 3;
        if (!solid(at(ahead >> 4, ((t->y >> 8) + t->h + 1) >> 4)) ||
            move_x(&t->x, t->y, t->w, t->h, t->vx, false))
            t->vx = -t->vx;
    }
    t->vy = clampi(t->vy + 90, -8 * FP, 6 * FP);
    bool was_air = !t->ground;
    t->ground = false;
    bool stopped = move_y(t->x, &t->y, t->w, t->h, t->vy, true, false);   /* too heavy for ledges */
    if (!stopped && t->vy >= 0 && on_floor(t->x >> 8, t->y >> 8, t->w, t->h, true))
        stopped = true;
    if (stopped) {
        if (t->vy >= 0) {
            t->ground = true;
            if (was_air && t->vy > 3 * FP) {
                shake = 14;
                FX(boom);
                spark_burst(cx, (t->y >> 8) + t->h, 0xffb8c2d0, 16, 600);
            }
        }
        t->vy = 0;
    }
    if (--t->timer <= 0) {
        int n = angry ? 5 : 3;
        int gx = cx + t->face * 24, gy = (t->y >> 8) + 18;
        for (int i = 0; i < n; i++)
            enemy_bolt(gx, gy, t->face * 2 * FP + t->face * 64, (i - n / 2) * 150);
        FX(zap);
        t->timer = angry ? 70 : 100;
    }
}

static void step_things(void)
{
    int rx = (rex.x >> 8) + REX_W / 2, ry = (rex.y >> 8) + (rex.duck ? DUCK_H : REX_H) / 2;
    int rh = rex.duck ? DUCK_H : REX_H;
    for (int i = 0; i < thing_count; i++) {
        struct thing *t = &things[i];
        if (t->kind == NOTHING)
            continue;
        if (t->flash)
            t->flash--;
        int tx = t->x >> 8, ty = t->y >> 8, cx = tx + t->w / 2, cy = ty + t->h / 2;
        /* Things far off screen wait (as in the old games), but items
         * that fell out of crates keep falling. */
        bool near = iabs(cx - (cam_x + VW / 2)) < VW && iabs(cy - (cam_y + PLAY_H / 2)) < PLAY_H + 64;
        switch (t->kind) {
        case WALKER:
            if (!near)
                break;
            t->timer++;
            if (!t->vx)
                t->vx = -150;
            {
                /* Turn at walls, and before walking off an edge. */
                int ahead = t->vx > 0 ? tx + t->w + 1 : tx - 2;
                char floor = at(ahead >> 4, (ty + t->h + 1) >> 4);
                if (!solid(floor) && floor != '-')
                    t->vx = -t->vx;
                else if (move_x(&t->x, t->y, t->w, t->h, t->vx, false))
                    t->vx = -t->vx;
                t->face = sign(t->vx);
            }
            break;
        case DRONE:
            if (!near)
                break;
            t->timer++;
            if (t->state == 0) {         /* hovering */
                int bob = (t->timer / 3) % 16;
                t->y = t->home_y + (bob < 8 ? bob : 16 - bob) * FP / 2;
                t->face = rx < cx ? -1 : 1;
                if (t->state == 0 && t->flash == 0 && iabs(rx - cx) < 120 && iabs(ry - cy) < 90 &&
                    t->timer > 60) {
                    t->state = 1;
                    t->timer = 0;
                }
            } else if (t->state == 1) {  /* swooping at Rex */
                int vx = sign(rx - cx) * 330, vy = iabs(ry - cy) > 4 ? sign(ry - cy) * 250 : 0;
                move_x(&t->x, t->y, t->w, t->h, vx, false);
                move_y(t->x, &t->y, t->w, t->h, vy, true, false);
                if (t->timer > 90) {
                    t->state = 2;
                    t->timer = 0;
                }
            } else {                     /* back home */
                int dx = t->home_x - t->x, dy = t->home_y - t->y;
                if (iabs(dx) < FP && iabs(dy) < FP) {
                    t->x = t->home_x;
                    t->y = t->home_y;
                    t->state = 0;
                    t->timer = 0;
                } else {
                    t->x += iabs(dx) < 200 ? dx : sign(dx) * 200;
                    t->y += iabs(dy) < 200 ? dy : sign(dy) * 200;
                }
            }
            break;
        case TURRET:
            if (!near)
                break;
            t->face = rx < cx ? -1 : 1;
            if (t->timer)
                t->timer--;
            else if (iabs(ry - cy) < 18 && iabs(rx - cx) < 220) {
                enemy_bolt(cx + t->face * 10, ty + 3, t->face * 640, 0);
                t->timer = 90;
                t->state = 8;            /* the muzzle flash */
                FX(zap);
            }
            if (t->state)
                t->state--;
            break;
        case BOSS:
            step_boss(t, rx, ry);
            break;
        case ITEM:
            if (t->state == 0) {         /* out of a crate: falls */
                t->vy = clampi(t->vy + 70, -6 * FP, 5 * FP);
                if (move_y(t->x, &t->y, t->w, t->h, t->vy, false, false))
                    t->vy = 0;
            }
            if (overlap(rex.x >> 8, rex.y >> 8, REX_W, rh, t->x >> 8, t->y >> 8, t->w, t->h) &&
                scene == PLAY)
                collect(t);
            continue;
        default:
            break;
        }
        if (t->kind != NOTHING && t->kind != ITEM && scene == PLAY &&
            !(t->kind == BOSS && t->state == 2) &&
            overlap(rex.x >> 8, rex.y >> 8, REX_W, rh, t->x >> 8, t->y >> 8, t->w, t->h))
            hurt(t->x + t->w * FP / 2);
    }
}

static void open_crate(int tx, int ty)
{
    static const char loot[] = "ss**ss**sppG";
    clear_tile(tx, ty);
    spark_burst(tx * T + 8, ty * T + 8, 0xffc08040, 12, 400);
    FX(crate);
    points(25, tx * T, ty * T);
    struct thing *t = new_thing(ITEM, tx * T + 2, ty * T + 2, 12, 12, 1);
    if (t) {
        t->item = loot[random_below(sizeof loot - 1)];
        t->vy = -3 * FP;
        if (random_below(4) == 0)
            SAY("SPECIAL DELIVERY.", "OOH, A PRESENT.");
    }
}

static void step_shots(void)
{
    for (int i = 0; i < MAX_SHOTS; i++) {
        struct shot *s = &shots[i];
        if (!s->on)
            continue;
        s->x += s->vx;
        int x = s->x >> 8, y = s->y >> 8;
        if (x < cam_x - 16 || x > cam_x + VW + 16) {
            s->on = false;
            continue;
        }
        int tx = (x + 3) >> 4, ty = y >> 4;
        char c = at(tx, ty);
        if (solid(c)) {
            s->on = false;
            if (c == '%' && ++cracks[ty][tx] >= 3) {
                int n = clear_joined(tx, ty, '%');
                FX(boom);
                points(50 * n, tx * T, ty * T);
            } else if (c == 'C')
                open_crate(tx, ty);
            else {
                spark_burst(x + 3, y + 1, c == '%' ? 0xffb08a6a : 0xffffe08a, 4, 250);
                if (c == '%')
                    FX(hit);
            }
            continue;
        }
        for (int j = 0; j < thing_count; j++) {
            struct thing *t = &things[j];
            if (t->kind == NOTHING || t->kind == ITEM || (t->kind == BOSS && t->state != 1))
                continue;
            if (!overlap(x, y, 6, 2, t->x >> 8, t->y >> 8, t->w, t->h))
                continue;
            s->on = false;
            t->flash = 6;
            spark_burst(x + 3, y + 1, 0xffffffff, 3, 250);
            if (--t->hp <= 0) {
                if (t->kind == BOSS) {
                    t->state = 2;
                    t->timer = 150;
                } else
                    explode(t, t->kind == WALKER ? 100 : t->kind == DRONE ? 150 : 200);
            } else {
                FX(hit);
                if (t->kind == BOSS && t->hp % 10 == 0 && t->ground) {
                    t->vy = -6 * FP;     /* hurt badly: it jumps */
                    t->ground = false;
                }
            }
            break;
        }
    }
    int rh = rex.duck ? DUCK_H : REX_H;
    for (int i = 0; i < MAX_BOLTS; i++) {
        struct shot *b = &bolts[i];
        if (!b->on)
            continue;
        b->x += b->vx;
        b->y += b->vy;
        int x = b->x >> 8, y = b->y >> 8;
        if (solid(at((x + 2) >> 4, (y + 2) >> 4)) || x < cam_x - 64 || x > cam_x + VW + 64 || y < cam_y - 64 ||
            y > cam_y + PLAY_H + 64) {
            if (solid(at((x + 2) >> 4, (y + 2) >> 4)))
                spark_burst(x + 2, y + 2, 0xffff4a5a, 3, 200);
            b->on = false;
            continue;
        }
        if (scene == PLAY && overlap(x, y, 4, 4, rex.x >> 8, rex.y >> 8, REX_W, rh)) {
            b->on = false;
            hurt(b->x);
        }
    }
}

static void step_effects(void)
{
    for (int i = 0; i < MAX_SPARKS; i++) {
        struct spark *s = &sparks[i];
        if (s->life <= 0)
            continue;
        s->life--;
        s->x += s->vx;
        s->y += s->vy;
        s->vy += 40;
    }
    for (int i = 0; i < MAX_POPS; i++)
        if (pops[i].life > 0) {
            pops[i].life--;
            if (pops[i].life % 2)
                pops[i].y--;
        }
    if (say_time)
        say_time--;
    if (shake)
        shake--;
}

static void step_camera(bool snap)
{
    int h = rex.duck ? DUCK_H : REX_H;
    int tx = (rex.x >> 8) + REX_W / 2 - VW / 2 + rex.face * 24;
    int ty = (rex.y >> 8) + h - PLAY_H / 2 - 16;
    int max_x = map_w * T > VW ? map_w * T - VW : 0, max_y = map_h * T > PLAY_H ? map_h * T - PLAY_H : 0;
    tx = clampi(tx, 0, max_x);
    ty = clampi(ty, 0, max_y);
    if (snap) {
        cam_x = tx;
        cam_y = ty;
        return;
    }
    int dx = tx - cam_x, dy = ty - cam_y;
    cam_x += dx / 8 ? dx / 8 : sign(dx);
    cam_y += dy / 6 ? dy / 6 : sign(dy);
}

static void step(void)
{
    steps++;
    switch (scene) {
    case PLAY:
        step_rex();
        step_crates();
        if (scene == PLAY || scene == DEAD) {
            step_things();
            step_shots();
        }
        step_camera(false);
        break;
    case DEAD:
        rex.vy = clampi(rex.vy + 60, -8 * FP, 5 * FP);
        rex.y += rex.vy;
        step_things();
        step_shots();
        if (--scene_time <= 0) {
            score = level_score;
            start_level();
        }
        break;
    case CLEAR:
        if (--scene_time <= 0) {
            level++;
            start_level();
        }
        break;
    case BOSS_DOWN:
        step_rex();
        if (scene == CLEAR)              /* there's no exit in the boss's level */
            scene = BOSS_DOWN;
        if (scene == DEAD)
            scene = BOSS_DOWN;
        step_camera(false);
        if (--scene_time <= 0) {
            scene = WIN;
            chip_silence();
        }
        break;
    default:
        break;
    }
    step_effects();
}

/* ---- Drawing ---- */

static void pixel(int x, int y, u32 c)
{
    if ((unsigned)x < VW && (unsigned)y < VH)
        fb[y * VW + x] = c;
}
static void box(int x, int y, int w, int h, u32 c)
{
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y, x1 = x + w > VW ? VW : x + w, y1 = y + h > VH ? VH : y + h;
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++)
            fb[j * VW + i] = c;
}
/* A see-through box: a is how much of c, out of 256. */
static void shade(int x, int y, int w, int h, u32 c, int a)
{
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y, x1 = x + w > VW ? VW : x + w, y1 = y + h > VH ? VH : y + h;
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++) {
            u32 d = fb[j * VW + i];
            u32 r = (((d >> 16) & 255) * (256 - a) + ((c >> 16) & 255) * a) >> 8;
            u32 g = (((d >> 8) & 255) * (256 - a) + ((c >> 8) & 255) * a) >> 8;
            u32 b = ((d & 255) * (256 - a) + (c & 255) * a) >> 8;
            fb[j * VW + i] = 0xff000000u | r << 16 | g << 8 | b;
        }
}
static int text_width(const char *s, int size) { return (int)strlen(s) * 6 * size - size; }
static void text(int x, int y, const char *s, int size, u32 c)
{
    for (; *s; s++, x += 6 * size) {
        const char *g = game_letter((u8)*s);
        if (g)
            for (int i = 0; i < 35; i++)
                if (g[i] == '#')
                    box(x + i % 5 * size, y + i / 5 * size, size, size, c);
    }
}
static void text_shadow(int x, int y, const char *s, int size, u32 c)
{
    text(x + size, y + size, s, size, 0xff0a0812);
    text(x, y, s, size, c);
}
static void centred(int y, const char *s, int size, u32 c) { text_shadow((VW - text_width(s, size)) / 2, y, s, size, c); }

/* A sprite at x, y (screen pixels); `tint` replaces 'c'; `white` flashes it. */
static void sprite(const struct sprite *sp, int x, int y, bool flip, u32 tint, bool white, int scale)
{
    for (int j = 0; j < sp->h; j++)
        for (int i = 0; i < sp->w; i++) {
            char ch = sp->rows[j][flip ? sp->w - 1 - i : i];
            if (ch == '.')
                continue;
            u32 c = ch == 'c' && tint ? tint : palette[(int)ch];
            if (!c)
                continue;
            if (white)
                c = ch == 'k' ? 0xffffffff : 0xffffe0e0;
            if (scale == 1)
                pixel(x + i, y + j, c);
            else
                box(x + i * scale, y + j * scale, scale, scale, c);
        }
}

/* Tiles: drawn once per level into tile_art for its theme. */
static u32 *tile_px;
static void tpx(int x, int y, u32 c)
{
    if ((unsigned)x < T && (unsigned)y < T)
        tile_px[y * T + x] = c;
}
static void tbox(int x, int y, int w, int h, u32 c)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            tpx(i, j, c);
}
struct theme_colours { u32 wall, hi, lo, mortar, beam, beam_hi, sky_top, sky_low; };
static const struct theme_colours themes[] = {
    {0xff6a4a7a, 0xff8c6aa0, 0xff47305a, 0xff2a1c38, 0xffe0a030, 0xffffd070, 0xff0d0624, 0xff8a2f6a},
    {0xff4a5e3c, 0xff6a7f52, 0xff2f3d26, 0xff1c2618, 0xff7a8a90, 0xffaabbc0, 0xff070a07, 0xff1d2a1a},
    {0xff5a6070, 0xff7c8496, 0xff3a3f4c, 0xff23262f, 0xffd0a020, 0xfff0d060, 0xff12131a, 0xff3a2a3a},
    {0xff3c3458, 0xff5a5080, 0xff26203a, 0xff14101f, 0xffb0b8c8, 0xffe0e8f0, 0xff03030b, 0xff2a1650},
};
static void build_tiles(void)
{
    const struct theme_colours *p = &themes[theme];
    memset(tile_art, 0, sizeof tile_art);
    /* Wall: bricks (city, sewer, tower) or panels (factory). */
    tile_px = tile_art['#'];
    if (theme == 2) {
        tbox(0, 0, 16, 16, p->wall);
        tbox(0, 0, 16, 1, p->hi);
        tbox(0, 0, 1, 16, p->hi);
        tbox(15, 0, 1, 16, p->lo);
        tbox(0, 15, 16, 1, p->lo);
        tpx(3, 3, p->lo); tpx(12, 3, p->lo); tpx(3, 12, p->lo); tpx(12, 12, p->lo);
    } else
        for (int j = 0; j < 2; j++) {
            int y = j * 8;
            tbox(0, y, 16, 8, p->mortar);
            tbox(0, y, 16, 7, p->wall);
            tbox(0, y, 16, 1, p->hi);
            tbox(0, y + 6, 16, 1, p->lo);
            tbox(j ? 4 : 12, y, 1, 7, p->mortar);
        }
    /* Cracked wall: the wall, with cracks. */
    memcpy(tile_art['%'], tile_art['#'], sizeof tile_art['#']);
    tile_px = tile_art['%'];
    static const u8 crack[][2] = {{7, 1}, {7, 2}, {6, 3}, {6, 4}, {7, 5}, {8, 6}, {8, 7}, {9, 8}, {8, 9},
                                  {7, 10}, {7, 11}, {6, 12}, {10, 8}, {11, 9}, {12, 9}, {5, 4}, {4, 5}, {3, 5}};
    for (unsigned i = 0; i < sizeof crack / sizeof crack[0]; i++)
        tpx(crack[i][0], crack[i][1], 0xff0c0810);
    /* Girder. */
    tile_px = tile_art['='];
    tbox(0, 0, 16, 16, p->beam);
    tbox(0, 0, 16, 2, p->beam_hi);
    tbox(0, 14, 16, 2, 0xff201810);
    for (int i = 0; i < 16; i += 4) {
        tbox(i, 4 + (i / 4 % 2) * 5, 4, 1, 0xff201810);
    }
    tpx(2, 3, p->beam_hi); tpx(13, 3, p->beam_hi); tpx(2, 11, p->beam_hi); tpx(13, 11, p->beam_hi);
    /* Ledge: a thin plank. */
    tile_px = tile_art['-'];
    tbox(0, 0, 16, 4, p->beam);
    tbox(0, 0, 16, 1, p->beam_hi);
    tbox(0, 4, 16, 1, 0xff100c14);
    tbox(2, 5, 2, 3, p->lo);
    tbox(12, 5, 2, 3, p->lo);
    /* Crate. */
    tile_px = tile_art['C'];
    tbox(0, 0, 16, 16, 0xff3a2210);
    tbox(1, 1, 14, 14, 0xffb07a3c);
    tbox(1, 1, 14, 2, 0xffd8a060);
    tbox(1, 13, 14, 2, 0xff7a4e22);
    for (int i = 2; i < 14; i++) {
        tpx(i, i, 0xff7a4e22);
        tpx(15 - i, i, 0xff7a4e22);
    }
    tbox(6, 6, 4, 4, 0xffd8a060);
    tpx(7, 7, 0xff3a2210);
    /* Steel box: riveted plates, nothing breaks it. */
    tile_px = tile_art['K'];
    tbox(0, 0, 16, 16, 0xff1c2028);
    tbox(1, 1, 14, 14, 0xff6c7888);
    tbox(1, 1, 14, 1, 0xffb8c4d4);
    tbox(1, 1, 1, 14, 0xff9aa6b6);
    tbox(1, 14, 14, 1, 0xff3e4652);
    tbox(14, 1, 1, 14, 0xff4c5664);
    tbox(3, 7, 10, 2, 0xff4c5664);
    tbox(3, 7, 10, 1, 0xff9aa6b6);
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            tpx(3 + i * 9, 3 + j * 9, 0xffdce4ee);
            tpx(4 + i * 9, 4 + j * 9, 0xff2a3038);
        }
    /* Spikes. */
    tile_px = tile_art['^'];
    tbox(0, 13, 16, 3, 0xff4a4f60);
    for (int s = 0; s < 4; s++)
        for (int j = 0; j < 9; j++) {
            int half = j / 3;
            tbox(s * 4 + 2 - half, 4 + j, half * 2 + 1, 1, j < 2 ? 0xffffffff : 0xffc8d0e0);
        }
}

/* Tiles that move, drawn each frame. */
static void draw_tile(int x, int y, char c)
{
    if (tile_art[(int)c][0] || tile_art[(int)c][T * T - 1] || c == '-' || c == '^') {
        const u32 *src = tile_art[(int)c];
        for (int j = 0; j < T; j++) {
            int yy = y + j;
            if ((unsigned)yy >= PLAY_H)
                continue;
            for (int i = 0; i < T; i++) {
                u32 v = src[j * T + i];
                if (v && (unsigned)(x + i) < VW)
                    fb[yy * VW + x + i] = v;
            }
        }
        return;
    }
    switch (c) {
    case '<':
    case '>': {
        box(x, y, 16, 16, 0xff22242c);
        box(x, y, 16, 3, 0xff3c404c);
        box(x, y + 13, 16, 3, 0xff111218);
        int off = (steps / 3) % 8;
        if (c == '<')
            off = 7 - off;
        for (int k = -1; k < 3; k++) {
            int cx = x + k * 8 + off;
            for (int j = 0; j < 4; j++) {
                int d = c == '>' ? j : 3 - j;
                box(cx + d, y + 5 + j, 2, 1, 0xffffcc33);
                box(cx + d, y + 11 - j, 2, 1, 0xffffcc33);
            }
        }
        break;
    }
    case '~': {
        box(x, y + 3, 16, 13, 0xff2a8a1a);
        for (int i = 0; i < 16; i++) {
            int w = ((x + i) / 2 + steps / 6) % 6;
            int top = w < 3 ? w : 6 - w;
            box(x + i, y + 1 + top, 1, 2, 0xff7dff4a);
        }
        if ((steps / 8 + x / 16) % 9 == 0)
            box(x + (x / 16 * 5) % 12 + 2, y + 6, 2, 2, 0xffc8ff9a);
        break;
    }
    case 'R':
    case 'B':
    case 'Y': {
        u32 col = c == 'R' ? 0xffff4050 : c == 'B' ? 0xff40a0ff : 0xffffd030;
        box(x, y, 16, 16, 0xff181420);
        box(x + 2, y, 12, 16, col);
        for (int j = 0; j < 16; j += 4)
            shade(x + 2, y + (j + steps / 4) % 16, 12, 2, 0xffffffff, 110);
        box(x, y, 2, 16, 0xff6c7686);
        box(x + 14, y, 2, 16, 0xff6c7686);
        break;
    }
    case 'E': {
        /* The exit: a door two tiles tall, standing on this tile's floor. */
        box(x - 1, y - 16, 18, 32, 0xff6c7686);
        box(x + 1, y - 14, 14, 30, 0xff0a0a12);
        box(x + 2, y - 13, 12, 28, (steps / 20) % 2 ? 0xff1c3a24 : 0xff163020);
        for (int j = 0; j < 5; j++) {   /* an arrow, pointing up */
            box(x + 8 - j, y - 9 + j, j * 2, 1, 0xff61ff7a);
        }
        box(x + 7, y - 4, 2, 6, 0xff61ff7a);
        break;
    }
    }
}

static void build_backdrop(void)
{
    const struct theme_colours *p = &themes[theme];
    for (int y = 0; y < PLAY_H; y++) {
        int a = y * 256 / PLAY_H;
        u32 t = p->sky_top, b = p->sky_low;
        u32 r = (((t >> 16) & 255) * (256 - a) + ((b >> 16) & 255) * a) >> 8;
        u32 g = (((t >> 8) & 255) * (256 - a) + ((b >> 8) & 255) * a) >> 8;
        u32 bl = ((t & 255) * (256 - a) + (b & 255) * a) >> 8;
        sky[y] = 0xff000000u | r << 16 | g << 8 | bl;
    }
    memset(far_layer, 0, 512 * PLAY_H * 4);
    memset(near_layer, 0, 512 * PLAY_H * 4);
    u32 seed = 12345u + (u32)level * 777u;
#define RND(n) ((seed = seed * 1103515245u + 12345u), (int)((seed >> 16) % (u32)(n)))
    for (int layer = 0; layer < 2; layer++) {
        u32 *l = layer ? near_layer : far_layer;
        int x = 0;
        while (x < 512) {
            int w, h;
            u32 body, light;
            if (theme == 0 || theme == 3) {
                w = 20 + RND(36);
                h = layer ? 30 + RND(60) : 50 + RND(80);
                if (theme == 3)
                    h = layer ? 6 + RND(20) : 20 + RND(40);
                body = layer ? 0xff1a1230 : 0xff2a1d4a;
                light = layer ? (RND(2) ? 0xffff7ad5 : 0xff7ef9ff) : 0xffffd36b;
                if (theme == 3)
                    body = layer ? 0xff0e0a1e : 0xff1a1236;
            } else if (theme == 1) {
                w = 40 + RND(40);
                h = layer ? 40 + RND(50) : PLAY_H;
                body = layer ? 0xff22301e : 0xff141c12;
                light = 0xff3c5232;
            } else {
                w = 30 + RND(40);
                h = layer ? 50 + RND(70) : 90 + RND(60);
                body = layer ? 0xff262a36 : 0xff1c1e28;
                light = 0xff6a4a28;
            }
            if (x + w > 512)
                w = 512 - x;
            for (int j = PLAY_H - h; j < PLAY_H; j++)
                for (int i = x; i < x + w; i++) {
                    u32 c = body;
                    int lx = i - x, ly = j - (PLAY_H - h);
                    if (theme == 0 || theme == 3) {
                        if (lx > 2 && lx < w - 2 && lx % 5 < 2 && ly % 6 > 2 && ly > 3 &&
                            ((u32)(i * 7 + j * 13 + layer) % 11) < (layer ? 2 : 3))
                            c = light;
                    } else if (theme == 1) {
                        if (layer == 0)
                            c = ((j / 6 + (i / 12) % 2) % 2 == 0 && ((i + (j / 6 % 2) * 6) % 12 == 0)) ||
                                        j % 6 == 0
                                    ? 0xff0e140c
                                    : body;
                        else if (ly < 6)
                            c = light;     /* a pipe's top edge */
                        else if (lx % 16 == 0 && ly % 10 < 2)
                            c = 0xff52704a;
                    } else {
                        if (layer == 0 && (lx % 10 == 0 || ly % 10 == 0 || (lx + ly) % 10 == 0))
                            c = 0xff262a38;
                        if (layer == 1 && ly < 4 && (lx / 4) % 2)
                            c = light;
                    }
                    l[j * 512 + i] = c;
                }
            x += w + (theme == 1 && layer ? 30 + RND(60) : RND(10));
        }
    }
    /* Stars and a moon for the night skies; pipes stay dark. */
    if (theme == 0 || theme == 3)
        for (int i = 0; i < 70; i++) {
            int sx = RND(512), sy = RND(PLAY_H - 40);
            if (!far_layer[sy * 512 + sx])
                far_layer[sy * 512 + sx] = 0xffc8c8e8 - (u32)RND(3) * 0x202020;
        }
#undef RND
}

static void draw_backdrop(void)
{
    for (int y = 0; y < PLAY_H; y++) {
        u32 *row = fb + y * VW;
        const u32 *f = far_layer + y * 512, *n = near_layer + y * 512;
        int fo = cam_x / 4, no = cam_x / 2;
        for (int x = 0; x < VW; x++) {
            u32 c = n[(x + no) & 511];
            if (!c)
                c = f[(x + fo) & 511];
            row[x] = c ? c : sky[y];
        }
    }
    if (theme == 0 && scene != TITLE && scene != WIN)   /* the moon */
        for (int j = -14; j <= 14; j++)
            for (int i = -14; i <= 14; i++)
                if (i * i + j * j <= 196) {
                    int x = 260 - cam_x / 16 + i, y = 34 + j;
                    if ((unsigned)x < VW && fb[y * VW + x] == sky[y])
                        fb[y * VW + x] = (i + 4) * (i + 4) + (j - 3) * (j - 3) < 30 ? 0xffe8d8a0 : 0xfffff0c0;
                }
    if (theme == 3 && (steps % 400) < 6)  /* lightning */
        shade(0, 0, VW, PLAY_H, 0xffd8d0ff, 70);
}

static void draw_boss(struct thing *t, int x, int y)
{
    bool white = t->flash > 0 && t->flash % 2;
    u32 body = white ? 0xffffffff : 0xff5a6478, dark = white ? 0xffe0e0e0 : 0xff343a4a,
        hi = white ? 0xffffffff : 0xff8c96aa;
    int step = (steps / 8) % 2;
    /* Legs. */
    box(x + 6, y + 30 + step, 10, 14 - step, dark);
    box(x + 28, y + 30 + (1 - step), 10, 14 - (1 - step), dark);
    box(x + 3, y + 40, 16, 4, body);
    box(x + 25, y + 40, 16, 4, body);
    /* Body. */
    box(x + 2, y + 12, 40, 22, 0xff16121c);
    box(x + 3, y + 13, 38, 20, body);
    box(x + 3, y + 13, 38, 2, hi);
    for (int i = 0; i < 5; i++)
        box(x + 6 + i * 7, y + 27, 4, 4, (steps / 6 + i) % 5 == 0 ? 0xffff2f45 : 0xffffcc33);
    /* Cannon arm, on the side it faces. */
    int ax = t->face > 0 ? x + 36 : x - 6;
    box(ax, y + 16, 14, 6, dark);
    box(t->face > 0 ? ax + 10 : ax, y + 15, 4, 8, 0xff16121c);
    /* The cockpit: Dr Sprocket in a glass dome. */
    box(x + 12, y + 2, 20, 12, 0xff16121c);
    box(x + 13, y + 3, 18, 10, 0xff3a6080);
    box(x + 18, y + 5, 8, 7, 0xffc8e080);     /* his face, a bit green */
    box(x + 18, y + 4, 8, 2, 0xffe8e8f0);      /* white hair */
    box(x + 19, y + 7, 2, 1, 0xff16121c);
    box(x + 23, y + 7, 2, 1, 0xff16121c);
    box(x + 20, y + 10, 4, 1, 0xff6a1020);
    shade(x + 13, y + 3, 6, 4, 0xffffffff, 80);
    /* The eye. */
    box(x + 14, y + 18, 16, 5, 0xff16121c);
    box(x + 15 + (t->face > 0 ? 8 : 0), y + 19, 6, 3, 0xffff2f45);
}

static void draw_hud(void)
{
    box(0, PLAY_H, VW, VH - PLAY_H, 0xff0c0b16);
    box(0, PLAY_H, VW, 1, 0xff3a3a5a);
    text(4, PLAY_H + 4, "HEALTH", 1, 0xff9a98c0);
    for (int i = 0; i < MAX_HP; i++)
        box(4 + i * 8, PLAY_H + 13, 6, 7, i < rex.hp ? (rex.hp <= 2 && steps / 15 % 2 ? 0xffffa0a0 : 0xffe0303a)
                                                     : 0xff2a2838);
    char s[32];
    text(82, PLAY_H + 4, "SCORE", 1, 0xff9a98c0);
    snprintf(s, sizeof s, "%06d", score);
    text(82, PLAY_H + 13, s, 1, 0xffffffff);
    text(136, PLAY_H + 4, "CARDS", 1, 0xff9a98c0);
    static const u32 card_colours[] = {0xffff4050, 0xff40a0ff, 0xffffd030};
    for (int i = 0; i < 3; i++)
        box(136 + i * 11, PLAY_H + 13, 9, 7, rex.keys & (1 << i) ? card_colours[i] : 0xff2a2838);
    if (rex.power)
        text(176, PLAY_H + 13, "X2", 1, 0xffffa62b);
    snprintf(s, sizeof s, "LEVEL %d", level);
    text(VW - 4 - text_width(s, 1), PLAY_H + 4, s, 1, 0xff9a98c0);
    text(VW - 4 - text_width(level_name, 1), PLAY_H + 13, level_name, 1, 0xffffd447);
}

static void draw_speech(void)
{
    if (!say_time || !say_text)
        return;
    int w = text_width(say_text, 1) + 12, x = (VW - w) / 2, y = 6;
    box(x, y, w, 15, 0xff16121c);
    box(x + 1, y + 1, w - 2, 13, 0xfff8f4e8);
    box(x + 14, y + 15, 5, 2, 0xff16121c);
    box(x + 15, y + 14, 3, 2, 0xfff8f4e8);
    text(x + 6, y + 4, say_text, 1, 0xff16121c);
}

static void draw_play(void)
{
    int sx = shake ? random_between(-2, 2) : 0, sy = shake ? random_between(-2, 2) : 0;
    int ox = cam_x + sx, oy = cam_y + sy;
    draw_backdrop();
    /* Tiles that can be seen, and the exit's top half. */
    for (int ty = oy >> 4; ty <= (oy + PLAY_H) >> 4; ty++)
        for (int tx = ox >> 4; tx <= (ox + VW) >> 4; tx++) {
            char c = at(tx, ty);
            if (c == '.' || ty < 0 || ty >= map_h || tx < 0 || tx >= map_w || sliding(tx, ty))
                continue;
            draw_tile(tx * T - ox, ty * T - oy, c);
        }
    /* Crates on the move, where they are now. */
    for (int i = 0; i < MAX_SLIDES; i++) {
        struct slide *s = &slides[i];
        if (s->on)
            draw_tile(s->tx * T - ox - s->dx * (s->left >> 8), s->ty * T - oy - s->dy * (s->left >> 8), at(s->tx, s->ty));
    }
    if (map_h * T - oy < PLAY_H + 16) {  /* the exit's door can reach into the row below the map */
        for (int tx = ox >> 4; tx <= (ox + VW) >> 4; tx++)
            if (at(tx, (oy + PLAY_H) >> 4) == 'E')
                draw_tile(tx * T - ox, ((oy + PLAY_H) >> 4) * T - oy, 'E');
    }
    /* Things. */
    static const u32 key_colours[128] = {['r'] = 0xffff4050, ['b'] = 0xff40a0ff, ['y'] = 0xffffd030};
    for (int i = 0; i < thing_count; i++) {
        struct thing *t = &things[i];
        if (t->kind == NOTHING)
            continue;
        int x = (t->x >> 8) - ox, y = (t->y >> 8) - oy;
        if (x < -64 || x > VW + 64 || y < -64 || y > PLAY_H + 64)
            continue;
        bool white = t->flash > 0 && t->flash % 2;
        switch (t->kind) {
        case WALKER:
            sprite((steps / 10) % 2 ? &walker1 : &walker2, x - 1, y - 2, t->face < 0, 0, white, 1);
            break;
        case DRONE:
            sprite((steps / 4) % 2 ? &drone1 : &drone2, x - 1, y - 2, t->face < 0, 0, white, 1);
            break;
        case TURRET:
            sprite(&turret, x - 2, y - 5, t->face < 0, 0, white, 1);
            if (t->state)
                box(t->face > 0 ? x + 14 : x - 4, y + 1, 3, 3, 0xffffe08a);
            break;
        case BOSS:
            if (t->state == 2 && (t->timer / 3) % 2)
                break;
            draw_boss(t, x, y);
            break;
        case ITEM: {
            int bob = t->state == 1 ? ((steps / 8 + i) % 4 == 0 ? -1 : 0) : 0;
            const struct sprite *sp = t->item == 's' ? &soda : t->item == 'p' ? &pizza
                                    : t->item == '*' ? &floppy : t->item == 'G' ? &blaster : &card;
            sprite(sp, x - 2, y - 2 + bob, false, key_colours[(int)t->item & 127], false, 1);
            break;
        }
        default:
            break;
        }
    }
    /* Rex. */
    if (scene != WIN && !(rex.hurt && (rex.hurt / 3) % 2 && scene == PLAY)) {
        int x = (rex.x >> 8) - ox - 3, y = (rex.y >> 8) - oy - 2;
        const struct sprite *f = &rex_stand;
        if (scene == DEAD)
            f = &rex_jump;
        else if (rex.duck) {
            f = &rex_duck;
            y = (rex.y >> 8) - oy - 10;
        } else if (!rex.ground)
            f = &rex_jump;
        else if (rex.vx) {
            static const struct sprite *const run[] = {&rex_run1, &rex_run2, &rex_run3, &rex_run2};
            f = run[(rex.anim / 6) % 4];
        }
        if (scene == DEAD) {             /* upside down, falling away */
            for (int j = 0; j < 24; j++)
                for (int i = 0; i < 16; i++) {
                    char ch = f->rows[23 - j][rex.face < 0 ? 15 - i : i];
                    if (ch != '.' && palette[(int)ch])
                        pixel(x + i, y + j, palette[(int)ch]);
                }
        } else
            sprite(f, x, y, rex.face < 0, 0, false, 1);
        if (rex.cool > 8 && scene == PLAY) {   /* the muzzle flash */
            int my = rex.duck ? y + 17 : y + 12;
            int mx = rex.face > 0 ? x + 16 : x - 4;
            box(mx, my, 4, 3, 0xffffe08a);
            box(mx + (rex.face > 0 ? 1 : 0), my - 1, 2, 5, 0xffffa62b);
        }
    }
    /* Shots, bolts, sparks, points. */
    for (int i = 0; i < MAX_SHOTS; i++)
        if (shots[i].on) {
            int x = (shots[i].x >> 8) - ox, y = (shots[i].y >> 8) - oy;
            box(x, y, 6, 2, 0xffffe08a);
            box(x + (shots[i].vx > 0 ? 4 : 0), y, 2, 2, 0xffffffff);
        }
    for (int i = 0; i < MAX_BOLTS; i++)
        if (bolts[i].on) {
            int x = (bolts[i].x >> 8) - ox, y = (bolts[i].y >> 8) - oy;
            box(x, y, 4, 4, (steps / 3) % 2 ? 0xffff2f45 : 0xffff9aa8);
            box(x + 1, y + 1, 2, 2, 0xffffffff);
        }
    for (int i = 0; i < MAX_SPARKS; i++)
        if (sparks[i].life > 0) {
            int x = (sparks[i].x >> 8) - ox, y = (sparks[i].y >> 8) - oy;
            if (y < PLAY_H)
                box(x, y, sparks[i].life > 20 ? 2 : 1, sparks[i].life > 20 ? 2 : 1, sparks[i].colour);
        }
    for (int i = 0; i < MAX_POPS; i++)
        if (pops[i].life > 0 && pops[i].y - oy < PLAY_H - 8)
            text_shadow(pops[i].x - ox, pops[i].y - oy, pops[i].text, 1, 0xffffd447);
    /* The boss's health. */
    if (boss && boss->kind == BOSS && boss->state == 1) {
        text_shadow(60, 26, "DR SPROCKET", 1, 0xffff9aa8);
        box(130, 26, 130, 7, 0xff16121c);
        box(131, 27, boss->hp * 128 / 40, 5, 0xffff2f45);
    }
    draw_speech();
    draw_hud();
    if (scene == CLEAR) {
        shade(0, 50, VW, 60, 0xff000000, 170);
        centred(60, "LEVEL CLEAR", 3, 0xff61ff7a);
        char s[48];
        snprintf(s, sizeof s, "BONUS %d", 1000 + rex.hp * 100);
        centred(92, s, 1, 0xffffffff);
    }
    if (scene == BOSS_DOWN && scene_time < 180) {
        shade(0, 50, VW, 50, 0xff000000, 170);
        centred(62, "MEGA-MECH DOWN!", 2, 0xffffd447);
    }
    if (paused) {
        shade(0, 70, VW, 36, 0xff000000, 170);
        centred(80, "PAUSED", 3, 0xffffffff);
    }
}

static void draw_title(void)
{
    cam_x = steps / 2;
    draw_backdrop();
    shade(0, 0, VW, VH, 0xff000000, 60);
    /* The name: big letters, shaded from gold to red. */
    const char *name = "REX ROCKET";
    int size = 4, w = text_width(name, size), x0 = (VW - w) / 2, y0 = 18;
    text(x0 + 3, y0 + 3, name, size, 0xff16121c);
    text(x0 + 2, y0 + 2, name, size, 0xff16121c);
    text(x0, y0, name, size, 0xffffffff);
    for (int y = y0; y < y0 + 7 * size; y++)
        for (int x = x0; x < x0 + w; x++)
            if (fb[y * VW + x] == 0xffffffff) {
                int a = (y - y0) * 255 / (7 * size);
                fb[y * VW + x] = a < 128 ? 0xff000000u | 0xff << 16 | (u32)(0xe0 - a / 2) << 8 | 0x40
                                         : 0xff000000u | 0xff << 16 | (u32)(0x90 - (a - 128) / 2) << 8 | 0x30;
            }
    centred(52, "RUN AND GUN THROUGH NEON CITY", 1, 0xff7ef9ff);
    shade(14, 68, VW - 28, 44, 0xff0a0812, 170);
    centred(73, "NEON CITY, 1993. DR SPROCKET HAS SWITCHED", 1, 0xffe0dcf0);
    centred(84, "EVERY ROBOT IN TOWN TO EVIL.", 1, 0xffe0dcf0);
    centred(98, "GOOD THING REX ROCKET IS IN TOWN.", 1, 0xffffd447);
    /* Rex, big, and a walker for him to sort out. */
    sprite(&rex_stand, 6, 124, false, 0, false, 2);
    sprite((steps / 10) % 2 ? &walker1 : &walker2, 276, 156, true, 0, false, 2);
    box(0, PLAY_H, VW, VH - PLAY_H, 0xff16121c);
    if ((steps / 30) % 2)
        centred(128, "PRESS SPACE TO ROCK", 2, 0xffffffff);
    centred(152, "ARROWS RUN   Z JUMP   X FIRE", 1, 0xffc0bcd8);
    centred(164, "DOWN DUCKS   UP AT A DOOR LEAVES", 1, 0xffc0bcd8);
    centred(190, "AN ORIGINAL GS/OS 64 GAME", 1, 0xff6a6890);
}

static void draw_win(void)
{
    theme = 0;
    cam_x = steps / 2;
    draw_backdrop();
    box(0, PLAY_H, VW, VH - PLAY_H, 0xff16121c);
    shade(0, 0, VW, VH, 0xff000000, 90);
    centred(26, "NEON CITY IS SAVED", 2, 0xffffd447);
    centred(52, "DR SPROCKET'S ROBOTS ARE SCRAP.", 1, 0xffe0dcf0);
    centred(64, "THE POLICE HAVE COME OUT OF HIDING.", 1, 0xffe0dcf0);
    centred(76, "REX HAS GONE FOR PIZZA.", 1, 0xffe0dcf0);
    char s[32];
    snprintf(s, sizeof s, "FINAL SCORE %06d", score);
    centred(100, s, 2, 0xffffffff);
    sprite(&pizza, 150, 122, false, 0, false, 2);
    if ((steps / 30) % 2)
        centred(170, "PRESS SPACE TO PLAY AGAIN", 1, 0xffc0bcd8);
}

static void draw_bad_file(void)
{
    box(0, 0, VW, VH, 0xff10101a);
    centred(70, "BAD LEVEL FILE", 2, 0xffff4050);
    char s[48];
    snprintf(s, sizeof s, "LEVELS/%d.TXT", level);
    centred(96, s, 1, 0xffffffff);
    centred(110, bad_line, 1, 0xffffd447);
    centred(140, "SPACE FOR THE TITLE", 1, 0xffc0bcd8);
}

/* Draw the game, then scale it into the window's canvas. */
static void paint(ink_canvas *c)
{
    switch (scene) {
    case TITLE: draw_title(); break;
    case WIN: draw_win(); break;
    case BAD_FILE: draw_bad_file(); break;
    default: draw_play(); break;
    }
    int z = c->width / VW < c->height / VH ? c->width / VW : c->height / VH;
    if (z < 1)
        z = 1;
    int w = VW * z < c->width ? VW * z : c->width, h = VH * z < c->height ? VH * z : c->height;
    int ox = (c->width - w) / 2, oy = (c->height - h) / 2;
    for (int y = 0; y < c->height; y++) {
        u32 *row = c->pixels + (usize)y * (usize)c->stride;
        if (y < oy || y >= oy + h) {
            for (int x = 0; x < c->width; x++)
                row[x] = 0xff000000;
            continue;
        }
        for (int x = 0; x < ox; x++)
            row[x] = 0xff000000;
        for (int x = ox + w; x < c->width; x++)
            row[x] = 0xff000000;
        int sy = (y - oy) / z;
        if ((y - oy) % z && y > oy) {    /* the same as the row above */
            memcpy(row + ox, row - c->stride + ox, (usize)w * 4);
            continue;
        }
        const u32 *src = fb + sy * VW;
        u32 *d = row + ox;
        for (int x = 0; x < w / z; x++) {
            u32 v = src[x];
            for (int k = 0; k < z; k++)
                *d++ = v;
        }
    }
    c->changed_x0 = c->changed_y0 = 0;
    c->changed_x1 = c->width;
    c->changed_y1 = c->height;
}

/* ---- Keys and the main loop ---- */

static void new_game(void)
{
    score = 0;
    level = 1;
    paused = false;
    start_level();
}

static void input(int k)
{
    if (k == 'm' || k == 'M') {
        music = !music;
        chip_silence();
        return;
    }
    if ((k == 'p' || k == 'P') && (scene == PLAY || scene == BOSS_DOWN)) {
        paused = !paused;
        chip_silence();
        return;
    }
    if (paused)
        return;
    bool go = k == ' ' || k == GS_KEY_RETURN || k == 'z' || k == 'Z';
    if (scene == TITLE && go)
        new_game();
    else if ((scene == WIN || scene == BAD_FILE) && go) {
        scene = TITLE;
        theme = 0;
        level = 1;
        build_backdrop();
        chip_silence();
    }
}

int main(void)
{
    if (!tb_start())
        return 1;
    if (!tb_has(TB_FEATURE_PICTURES)) {
        tb_end();
        printf("Rex Rocket needs the desktop.\n");
        return 1;
    }
    fb = malloc(VW * VH * 4);
    far_layer = malloc(512 * PLAY_H * 4);
    near_layer = malloc(512 * PLAY_H * 4);
    if (!fb || !far_layer || !near_layer) {
        tb_end();
        printf("Rex Rocket: not enough memory.\n");
        return 1;
    }
    palette_init();
    memset(fb, 0, VW * VH * 4);

    /* As big as fits: three times on a big screen, twice on most. */
    struct gs_screen_info screen;
    int zoom = 1;
    if (gs_display_size(&screen) == GS_OK && screen.scale) {
        int sw = (int)(screen.width / screen.scale), sh = (int)(screen.height / screen.scale);
        zoom = sw >= 1060 && sh >= 720 ? 3 : sw >= 700 && sh >= 500 ? 2 : 1;
    }
    int cols = VW * zoom / 8, rows = (VH * zoom + 15) / 16;
    window = tb_new_window("Rex Rocket", rows - 2, cols - 4, TB_WINDOW_CLOSE);
    if (!window) {
        tb_end();
        return 1;
    }
    tb_set_key_bar(window, "Arrows: run    Z or Space: jump    X: fire    Down: duck    P: pause    M: music");
    tb_menu *game = tb_new_menu("Game");
    if (!game) {
        tb_end();
        return 1;
    }
    int new_item = tb_add_item(game, "New Game", 0, 0);
    int pause_item = tb_add_item(game, "Pause", 'P', 0);
    int music_item = tb_add_item(game, "Music", 0, 0);
    tb_add_separator(game);
    int quit_item = tb_add_item(game, "Quit", 'Q', 0);
    tb_set_menu_bar(window, &game, 1);
    tb_set_painter(window, paint);

    /* The title has the city behind it. */
    scene = TITLE;
    level = 1;
    theme = 0;
    build_backdrop();
    static const struct chip_part tune[] = {
        {rr_lead, CHIP_COUNT(rr_lead), 0, 72, 0, 0, 0},
        {rr_bass, CHIP_COUNT(rr_bass), 2, 104, 0, 0, 0},
        {rr_stabs, CHIP_COUNT(rr_stabs), 1, 26, 0, 0, 0},
        {rr_drums, CHIP_COUNT(rr_drums), 3, 40, 0, 0, 0},
    };
    chip_start();
    chip_tune(tune, CHIP_COUNT(tune), RR_TICK_MS);

    int timer = tb_set_timer(16, true);
    if (!timer) {
        tb_end();
        return 1;
    }
    u64 last = gs_uptime();
    int owed = 0;                        /* in thirds of a millisecond: a step is 50 */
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
            if (event.item == new_item)
                new_game();
        }
        if (event.kind == TB_EVENT_KEY)
            input(GS_KEY_BASE(event.key));
        int pause_flags = scene != PLAY && scene != BOSS_DOWN ? TB_ITEM_DISABLED : paused ? TB_ITEM_TICKED : 0;
        if (tb_get_item(game, pause_item) != pause_flags)
            tb_set_item(game, pause_item, pause_flags);
        if (tb_get_item(game, music_item) != (music ? TB_ITEM_TICKED : 0))
            tb_set_item(game, music_item, music ? TB_ITEM_TICKED : 0);
        if (event.kind != TB_EVENT_TIMER)
            continue;
        u64 now = gs_uptime();
        int delta = (int)(now - last);
        last = now;
        if (tb_window_background(window)) {
            if (!background) {
                gs_sound_quiet();
                background = true;
            }
            continue;
        }
        if (background)
            chip_start();
        background = false;
        if (!paused) {
            owed += (delta > 100 ? 100 : delta) * 3;
            while (owed >= 50) {
                owed -= 50;
                if (scene == TITLE || scene == WIN || scene == BAD_FILE)
                    steps++;
                else
                    step();
            }
            chip_tick(now, music && (scene == PLAY || scene == TITLE));
        }
        tb_redraw_window(window);
    }
    gs_sound_quiet();
    tb_end();
    return 0;
}
