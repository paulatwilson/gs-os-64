/* Rex Rocket: a side-scrolling run-and-gun through Neon City, in the spirit
 * of the early 90s shareware platformers. Our own game: hero, robots,
 * levels, art and music. Spec: docs/rexrocket-spec.md.
 *
 * The game is laid out at 320 by 200 units and fills the window, keeping
 * its shape. Its pictures are SVGs, drawn once at the window's scale.
 * With a GPU, it draws through the Toolbox's GPU framework (paint_gpu):
 * the pictures are kept on the GPU and drawn by it each frame; otherwise
 * Ink draws the same picture (paint). Frames come as fast as the screen
 * takes them (tb_want_frames); the game runs in fixed steps of 1/60 s by
 * real time, however many frames there are. Positions are in 1/256ths
 * of a unit (FP), so slow things move smoothly. Keys are read as held
 * keys (tb_key_held), so Rex can run, jump and fire at once. */
#include "gs.h"
#include "ink.h"
#include "toolbox.h"
#include "foundry.h"
#include "math.h"
#include "keyboard.h"
#include "common/chiptune.h"
#include "common/theme.h"
#include "rexrocket/score.h"

enum { VW = 320, VH = 200, PLAY_H = 176, T = 16, FP = 256 };
enum { MAX_W = 200, MAX_H = 40, LEVELS = 4 };
enum { MAX_THINGS = 160, MAX_SHOTS = 16, MAX_BOLTS = 24, MAX_SPARKS = 160, MAX_POPS = 8, MAX_FX = 12, MAX_ARCS = 4 };
enum { REX_W = 10, REX_H = 22, DUCK_H = 14, MAX_HP = 8 };

/* USB key numbers for letters (keyboard.h has the rest). */
enum { K_A = 0x04, K_D = 0x07, K_J = 0x0d, K_S = 0x16, K_W = 0x1a, K_X = 0x1b, K_Z = 0x1d };

enum scene { TITLE, PLAY, DEAD, CLEAR, BOSS_DOWN, WIN, BAD_FILE };
enum kind { NOTHING, WALKER, DRONE, TURRET, BOSS, ITEM };

struct thing {
    enum kind kind;
    int x, y, vx, vy;                  /* FP, the box's top left */
    int w, h, hp, face, timer, state, flash, home_x, home_y;
    int frozen;                        /* steps left, stopped by the Flash Cam */
    char item;                         /* ITEM: its letter in the level file */
    bool ground;
};
struct shot {
    bool on;
    int x, y, vx, vy, weapon;
    int timer;                         /* a gel pot: steps left before it goes off, once stuck */
    struct thing *stuck;               /* ... and the robot it's stuck to, if any */
    int sx, sy;                        /* where on the robot */
};
struct spark { int life, x, y, vx, vy; u32 colour; };
struct pop { int life, x, y; char text[16]; };
struct fx { int life, x, y, vx, vy, pic, k; bool fall; };     /* a picture for a moment: a blast, a photo */
struct arc { int life, n, x[4], y[4]; };                      /* the Arc Glove's spark, robot to robot */

/* ---- Weapons ----
 *
 * One table: a new weapon is a new row. All but the Keytar use charge from
 * one battery meter. A battery picked up fills the meter, or goes in the
 * pocket if it's full; a pocketed one is used as soon as a shot needs it.
 * The Keytar never needs charge, and any weapon breaks cracked walls and
 * crates, so running flat can't leave Rex stuck. */
enum { KEYTAR, GLOVE, DEBUGGER, GEL, CAM, BOOMBOX, WEAPONS };
enum how { STRAIGHT, CHAIN, LOB, FLASH, RING };
enum { CHARGE = 100, POCKET = 3 };
static const struct weapon {
    const char *name;
    enum how how;
    int cool, cost, power, speed;      /* steps between shots, charge, damage, FP a step */
} weapons[WEAPONS] = {
    {"KEYTAR", STRAIGHT, 11, 0, 1, 6 * FP},
    {"ARC GLOVE", CHAIN, 16, 6, 1, 0},
    {"DEBUGGER", STRAIGHT, 40, 10, 3, 3 * FP},
    {"HAIR GEL", LOB, 30, 12, 3, 0},
    {"FLASH CAM", FLASH, 60, 30, 0, 0},
    {"BOOMBOX", RING, 90, 25, 1, 0},
};
enum { ARC_RANGE = 80, ARC_HOP = 56, GEL_FUSE = 45, GEL_REACH = 26, FREEZE = 120, RING_REACH = 72 };

/* The pictures (see "Pictures", below). Rex has a picture for each pose
 * with each thing in his hand: none, then the six weapons. */
enum { POSES = 9, POSE_STAND = 0, POSE_RUN = 1, POSE_JUMP = 7, POSE_DUCK = 8, HOLDS = 1 + WEAPONS };
enum {
    P_REX, P_WALKER1 = P_REX + POSES * HOLDS, P_WALKER2, P_DRONE1, P_DRONE2, P_TURRET,
    P_SODA, P_PIZZA, P_FLOPPY, P_CARD_R, P_CARD_B, P_CARD_Y, P_WEAPON, P_BATTERY = P_WEAPON + WEAPONS,
    P_WALL, P_CRACKED = P_WALL + 4, P_GIRDER = P_CRACKED + 4, P_LEDGE = P_GIRDER + 4,   /* each + the theme */
    P_CRATE = P_LEDGE + 4, P_STEEL, P_SPIKES, P_BELT, P_BELT_ARROW, P_ACID, P_DOOR_R = P_ACID + 3, P_DOOR_B, P_DOOR_Y,
    P_EXIT, P_BOLT = P_EXIT + 2, P_FLASH, P_MECH, P_FAR = P_MECH + 2, P_NEAR = P_FAR + 4, P_SKY = P_NEAR + 4, P_MOON = P_SKY + 4, P_LOGO,
    P_WAVE, P_BEAM, P_GEL_POT, P_GEL_SPLAT, P_GEL_BOOM, P_CAM_FLASH, P_PHOTO,
    P_STAR_REX, P_STAR_SHRAPNEL, P_STAR_MADDOX, P_STAR_REAPERS,        /* the opening's big pictures */
    P_SHOP_DOOR, P_SHOP_ROOM = P_SHOP_DOOR + 2, P_COUNTER, P_MADDOX, P_POSTER_REAPERS = P_MADDOX + 3, P_POSTER_BANDS,
    P_GIFT, P_SHELF = P_GIFT + 4,                                       /* Maddox's gifts, one a level */
    LOOKS
};

enum { STAR_W = 112, STAR_H = 142 };            /* the opening's pictures, in game units */

/* What Rex carries: the weapons found, the one in hand (-1: none), the
 * meter and the pocket. Kept from level to level; dying puts back what he
 * had when the level began. */
static struct kit { int found, hand, charge, pocket, gifts; } kit, level_kit;   /* gifts: a bit a level */


static char map[MAX_H][MAX_W];
static u8 cracks[MAX_H][MAX_W];
static int map_w, map_h, theme, level;
static char level_name[32], bad_line[96];
static char bad_file[48];                /* the file that couldn't be read */
static const char *bad_what = "BAD LEVEL FILE";
static bool pictures_ok;

static struct {
    int x, y, vx, vy, face, hp, hurt, cool, coyote, buffer, keys, anim;
    int push;                          /* steps spent shoving a crate */
    int drop;                          /* steps left of falling through ledges */
    bool ground, duck, jumping;
} rex;
static struct thing things[MAX_THINGS];
static int thing_count;
static struct thing *boss;
static struct shot shots[MAX_SHOTS], bolts[MAX_BOLTS];
static struct spark sparks[MAX_SPARKS];
static struct pop pops[MAX_POPS];
static struct fx fxs[MAX_FX];
static struct arc arcs[MAX_ARCS];
static int flash_time, ring_time, ring_x, ring_y;        /* the camera's flash, the Boombox's ring */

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
/* Maddox's record shop: Rex is in it; the song playing; steps till it
 * ends; when it started (Maddox dances). */
static struct { bool in; int song, song_steps, said; } shop;
enum { SHOP_COUNTER = 15 };          /* in the shop, Up from this tile on is Up at Maddox */
static void enter_shop(void), leave_shop(void), maddox_gift(void);
static void draw_shelf(void), shelf_open(void);   /* paused: the trophy shelf */
static bool shelf_key(int k);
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


/* A robot or a pick-up from its letter, in the tile whose top left is
 * px, py. False if the letter is neither. */
static bool place(char c, int px, int py)
{
    struct thing *t = NULL;
    if (c == 'W')
        new_thing(WALKER, px + 1, py + 2, 14, 14, 2);
    else if (c == 'D')
        new_thing(DRONE, px + 1, py + 2, 14, 12, 1);
    else if (c == 'T')
        new_thing(TURRET, px + 2, py + 5, 12, 11, 3);
    else if (c && strchr("rbysp*+123456", c) && (t = new_thing(ITEM, px + 2, py + 2, 12, 12, 1))) {
        t->item = c;
        t->state = 1;                    /* placed: floats, doesn't fall */
    } else
        return c && strchr("rbysp*+123456", c);
    return true;
}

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
    int line = 0, starts = 0, exits = 0, bosses = 0, shops = 0;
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
                if (!strchr(".#=-%CK^~<>rbyRBYsp*+123456@EMWDTX", c))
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
                case 'M':
                    shops++;
                    break;
                case 'X':
                    bosses++;
                    boss = new_thing(BOSS, px + 8 - 22, py + T - 44, 44, 44, 40);
                    map[map_h][x] = '.';
                    break;
                default:
                    if (place(c, px, py))
                        map[map_h][x] = '.';
                    break;
                }
            }
            map_h++;
        }
        p = *end ? end + 1 : end;
    }
    strlcpy(bad_line, starts != 1 ? "Needs one @" : shops > 1 ? "Only one shop M" : "Needs one E (or a boss X)",
            sizeof bad_line);
    if (starts != 1 || shops > 1 || (exits != 1 && !(exits == 0 && bosses == 1)) || !map_h)
        return false;
    bad_line[0] = 0;
    return true;
}

static void start_level(void)
{
    rex.vx = rex.vy = rex.keys = rex.hurt = rex.cool = rex.coyote = rex.buffer = 0;
    rex.hp = MAX_HP;
    rex.face = 1;
    rex.duck = rex.ground = rex.jumping = false;
    rex.drop = 0;
    flash_time = ring_time = 0;
    memset(fxs, 0, sizeof fxs);
    memset(arcs, 0, sizeof arcs);
    memset(shots, 0, sizeof shots);
    memset(bolts, 0, sizeof bolts);
    memset(sparks, 0, sizeof sparks);
    memset(pops, 0, sizeof pops);
    memset(slides, 0, sizeof slides);
    rex.push = 0;
    level_score = score;
    level_kit = kit;
    say_time = 0;
    if (!load_level()) {
        snprintf(bad_file, sizeof bad_file, "LEVELS/%d.TXT", level);
        bad_what = "BAD LEVEL FILE";
        scene = BAD_FILE;
        return;
    }
    scene = PLAY;
    cam_x = clampi((rex.x >> 8) - VW / 2, 0, map_w * T > VW ? map_w * T - VW : 0);
    cam_y = clampi((rex.y >> 8) - PLAY_H / 2, 0, map_h * T > PLAY_H ? map_h * T - PLAY_H : 0);
    chip_silence();
    /* Each level has its own tune (Music/<name>.mid, from
     * tools/rexrocket/music.py), from the top each time. */
    static const char *const level_song[] = { "Downtown", "Sewers", "Factory", "Tower" };
    theme_pick("Rex Rocket", level_song[(level - 1) % 4]);
    theme_stop();
    shop.in = false;
    JINGLE(start);
    if (level == LEVELS)
        SAY("DOCTOR SPROCKET! YOUR LEASE IS UP.", "KNOCK KNOCK.");
    else
        SAY("TIME TO ROCK.", "NEON CITY, I'M HOME.", "LET'S GET LOUD.");
}

/* ---- Maddox Grim's record shop (docs/rexrocket-spec.md) ----
 * Up at a shop door (M) puts the level aside, just as it is, and Rex is
 * in a one-screen room: he runs and jumps as anywhere (the record racks
 * are ledges), but can't fire. Up at the counter, Maddox gives that
 * level's gift, once. Up at the door puts the level back. The shop plays
 * its own songs (Music/Shop1.mid and on, from tools/rexrocket/music.py),
 * a different one at random as each ends. */

static const char *const shop_room[] = {
    "####################",
    "#..................#",
    "#..................#",
    "#..................#",
    "#..................#",
    "#..................#",
    "#..................#",
    "#..................#",
    "#...-----..---.....#",
    "#M.................#",
    "####################",
};
enum { SHOP_SONGS = 5 };
static const char *const shop_songs[SHOP_SONGS] = { "Shop1", "Shop2", "Shop3", "Shop4", "Shop5" };
static const char *const gift_names[LEVELS] = {       /* placeholders: Paul writes them */
    "AN ENSONIQ SYNTH CHIP", "A RARE 7-INCH SINGLE", "A BUBBLEGUM FROM 1981", "MY OLD TOUR JACKET",
};

/* The level, put aside while Rex is in the shop. */
static struct {
    char map[MAX_H][MAX_W];
    u8 cracks[MAX_H][MAX_W];
    int map_w, map_h, theme, cam_x, cam_y, thing_count;
    struct thing things[MAX_THINGS];
    struct thing *boss;
    struct slide slides[MAX_SLIDES];
    __typeof__(rex) rex;
} outside;

/* A song, not the one just played; and how long it runs, in steps. */
static void shop_song(void)
{
    int pick = (shop.song + 1 + (int)random_below(SHOP_SONGS - 1)) % SHOP_SONGS;
    shop.song = pick;
    theme_pick("Rex Rocket", shop_songs[pick]);
    theme_stop();
    u32 ms = theme_song_ms("Rex Rocket", shop_songs[pick]);
    shop.song_steps = ms ? (int)(ms * 60 / 1000) : -1;  /* -1: it can't be read; it loops */
    shop.said = steps;                                  /* Maddox does his dance */
}

static void enter_shop(void)
{
    memcpy(outside.map, map, sizeof map);
    memcpy(outside.cracks, cracks, sizeof cracks);
    memcpy(outside.things, things, sizeof things);
    memcpy(outside.slides, slides, sizeof slides);
    outside.map_w = map_w, outside.map_h = map_h, outside.theme = theme;
    outside.cam_x = cam_x, outside.cam_y = cam_y, outside.thing_count = thing_count;
    outside.boss = boss;
    outside.rex = rex;
    memset(map, '.', sizeof map);
    memset(cracks, 0, sizeof cracks);
    memset(slides, 0, sizeof slides);
    memset(shots, 0, sizeof shots);
    memset(bolts, 0, sizeof bolts);
    map_h = (int)(sizeof shop_room / sizeof shop_room[0]);
    map_w = (int)strlen(shop_room[0]);
    for (int y = 0; y < map_h; y++)
        memcpy(map[y], shop_room[y], (usize)map_w);
    thing_count = 0;
    boss = NULL;
    rex.x = (2 * T + 3) * FP;
    rex.y = ((map_h - 1) * T - REX_H) * FP;
    rex.vx = rex.vy = 0;
    rex.face = 1;
    cam_x = cam_y = 0;
    shop.in = true;
    chip_silence();
    FX(door);
    shop.song = (int)random_below(SHOP_SONGS);
    shop_song();
    SAY("AH. A CUSTOMER. WE GET ONE A DECADE.", "WELCOME, DEAR BOY. MIND THE VINYL.",
        "BROWSE BY ALL MEANS. TOUCH NOTHING.");
}

static void leave_shop(void)
{
    memcpy(map, outside.map, sizeof map);
    memcpy(cracks, outside.cracks, sizeof cracks);
    memcpy(things, outside.things, sizeof things);
    memcpy(slides, outside.slides, sizeof slides);
    map_w = outside.map_w, map_h = outside.map_h, theme = outside.theme;
    cam_x = outside.cam_x, cam_y = outside.cam_y, thing_count = outside.thing_count;
    boss = outside.boss;
    int keys = rex.keys, hp = rex.hp;            /* what he has stays with him */
    rex = outside.rex;
    rex.keys = keys, rex.hp = hp;
    rex.vx = rex.vy = 0;
    shop.in = false;
    FX(door);
    static const char *const level_song[] = { "Downtown", "Sewers", "Factory", "Tower" };
    theme_pick("Rex Rocket", level_song[(level - 1) % 4]);
    theme_stop();
    SAY("STAY RETRO, MADDOX.", "BACK TO WORK.");
}

static void maddox_gift(void)
{
    int bit = 1 << ((level - 1) % LEVELS);
    if (kit.gifts & bit) {
        SAY("ONE GIFT PER CUSTOMER. HOUSE RULES.", "I'VE NOTHING MORE FOR YOU. SHOO.");
        return;
    }
    kit.gifts |= bit;
    points(1000, (rex.x >> 8) + REX_W / 2, rex.y >> 8);
    FX(pickup);
    say_text = gift_names[(level - 1) % LEVELS];          /* "FOR YOU, DEAR BOY: ..." would be Paul's */
    say_time = 180;
}

/* Each step in the shop: the next song when this one ends. */
static void step_shop(void)
{
    if (shop.in && shop.song_steps > 0 && --shop.song_steps == 0)
        shop_song();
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

static void fire(void);              /* with the weapons, below */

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
    if (up_pressed && rex.ground && (at(cx, cy) == 'M' || (shop.in && cx >= SHOP_COUNTER))) {
        if (at(cx, cy) == 'M')
            shop.in ? leave_shop() : enter_shop();
        else
            maddox_gift();
        return;
    }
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
    if (shoot && !rex.cool && !shop.in)  /* not in Maddox's shop */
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
    case '+':                            /* a battery: in the meter, or the pocket */
        FX(pickup);
        if (kit.charge < CHARGE)
            kit.charge = CHARGE;
        else if (kit.pocket < POCKET)
            kit.pocket++;
        points(50, x, y);
        break;
    case '1': case '2': case '3': case '4': case '5': case '6':
        kit.found |= 1 << (t->item - '1');
        kit.hand = t->item - '1';
        FX(key);
        popup(x - 8, y - 10, weapons[kit.hand].name);
        SAY("NOW WE'RE TALKING.", "OH, I LIKE THIS.", "COME TO PAPA.");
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

/* Something to pick up, popping out of a crate or a robot. */
static void drop_item(char item, int x, int y)
{
    struct thing *t = new_thing(ITEM, x, y, 12, 12, 1);
    if (t) {
        t->item = item;
        t->vy = -3 * FP;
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
    if (t != boss)
        drop_item('+', cx - 6, cy - 6);  /* every robot runs on a battery */
}

static void enemy_bolt(int x, int y, int vx, int vy)
{
    for (int i = 0; i < MAX_BOLTS; i++)
        if (!bolts[i].on) {
            bolts[i] = (struct shot){.on = true, .x = x * FP, .y = y * FP, .vx = vx, .vy = vy};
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
        if (t->frozen) {                 /* caught in the flash: stands still, harmless */
            t->frozen--;
            continue;
        }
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
    static const char loot[] = "ss**ss**spp+";
    clear_tile(tx, ty);
    spark_burst(tx * T + 8, ty * T + 8, 0xffc08040, 12, 400);
    FX(crate);
    points(25, tx * T, ty * T);
    drop_item(loot[random_below(sizeof loot - 1)], tx * T + 2, ty * T + 2);
    if (random_below(4) == 0)
        SAY("SPECIAL DELIVERY.", "OOH, A PRESENT.");
}

/* ---- Firing ---- */

static bool can_hit(const struct thing *t)
{
    return t->kind != NOTHING && t->kind != ITEM && !(t->kind == BOSS && t->state != 1);
}

/* n points of damage to a robot or the boss. */
static void hit_thing(struct thing *t, int n)
{
    int was = t->hp;
    t->flash = 6;
    t->hp -= n;
    if (t->hp <= 0) {
        if (t->kind == BOSS) {
            t->state = 2;
            t->timer = 150;
        } else
            explode(t, t->kind == WALKER ? 100 : t->kind == DRONE ? 150 : 200);
        return;
    }
    FX(hit);
    if (t->kind == BOSS && was / 10 != t->hp / 10 && t->ground) {
        t->vy = -6 * FP;                 /* hurt badly: it jumps */
        t->ground = false;
    }
}

/* n points of damage to a tile: three break a cracked wall, any opens a
 * wooden crate. False if the tile isn't solid. */
static bool hit_tile(int tx, int ty, int n)
{
    char c = at(tx, ty);
    if (!solid(c) || sliding(tx, ty))
        return false;
    if (c == '%' && (cracks[ty][tx] = (u8)(cracks[ty][tx] + n)) >= 3) {
        int k = clear_joined(tx, ty, '%');
        FX(boom);
        points(50 * k, tx * T, ty * T);
    } else if (c == 'C')
        open_crate(tx, ty);
    else {
        spark_burst(tx * T + 8, ty * T + 8, c == '%' ? 0xffb08a6a : 0xffffe08a, 4, 250);
        if (c == '%')
            FX(hit);
    }
    return true;
}

static void show(int pic, int x, int y, int k, int life, int vx, int vy)
{
    for (int i = 0; i < MAX_FX; i++)
        if (fxs[i].life <= 0) {
            fxs[i] = (struct fx){life, x * FP, y * FP, vx, vy, pic, k, vx || vy};
            return;
        }
}

/* The Arc Glove: the spark leaps to the first robot in front, then on to
 * two more close by. With no robot in reach it strikes the first solid
 * tile; a crate with more on top knocks the top one off, away from Rex. */
static void arc_from(int x, int y)
{
    struct arc a = {12, 1, {x}, {y}};
    struct thing *hit[3] = {0};
    int reach = ARC_RANGE, tx = -1, ty = y >> 4;
    for (int d = 0; d < ARC_RANGE; d += 4)
        if (solid(at((x + rex.face * d) >> 4, ty))) {
            reach = d;
            tx = (x + rex.face * d) >> 4;
            break;
        }
    for (int n = 0; n < 3; n++) {
        struct thing *best = NULL;
        int best_d = 1 << 30, fx = a.x[a.n - 1], fy = a.y[a.n - 1];
        for (int i = 0; i < thing_count; i++) {
            struct thing *t = &things[i];
            if (!can_hit(t) || t == hit[0] || t == hit[1])
                continue;
            int cx = (t->x >> 8) + t->w / 2, cy = (t->y >> 8) + t->h / 2, dx = cx - fx, dy = cy - fy;
            int d = iabs(dx) + iabs(dy);
            bool ok = n ? d < ARC_HOP : dx * rex.face > 0 && dx * rex.face < reach && iabs(dy) < 20;
            if (ok && d < best_d) {
                best = t;
                best_d = d;
            }
        }
        if (!best)
            break;
        hit[n] = best;
        a.x[a.n] = (best->x >> 8) + best->w / 2;
        a.y[a.n++] = (best->y >> 8) + best->h / 2;
    }
    if (a.n == 1 && tx >= 0) {           /* no robot: the tile */
        a.x[a.n] = x + rex.face * reach;
        a.y[a.n++] = y;
        int top = ty;
        while (crate(at(tx, top - 1)))
            top--;
        if (top < ty && crate(at(tx, ty)))
            move_crate(tx, top, rex.face, 0, 2 * FP);
        else
            hit_tile(tx, ty, 1);
    } else if (a.n == 1) {               /* nothing in reach: a short fizzle */
        a.x[a.n] = x + rex.face * 24;
        a.y[a.n++] = y;
    }
    for (int n = 0; n < 3 && hit[n]; n++)
        hit_thing(hit[n], weapons[GLOVE].power);
    for (int i = 0; i < MAX_ARCS; i++)
        if (arcs[i].life <= 0) {
            arcs[i] = a;
            break;
        }
}

/* Hair Gel going off: every robot, cracked wall and crate in reach. */
static void gel_blast(int x, int y)
{
    for (int i = 0; i < thing_count; i++) {
        struct thing *t = &things[i];
        int cx = (t->x >> 8) + t->w / 2, cy = (t->y >> 8) + t->h / 2;
        if (can_hit(t) && iabs(cx - x) < GEL_REACH + t->w / 2 && iabs(cy - y) < GEL_REACH + t->h / 2)
            hit_thing(t, weapons[GEL].power);
    }
    for (int ty = (y - GEL_REACH) >> 4; ty <= (y + GEL_REACH) >> 4; ty++)
        for (int tx = (x - GEL_REACH) >> 4; tx <= (x + GEL_REACH) >> 4; tx++)
            if (at(tx, ty) == '%' || at(tx, ty) == 'C')
                hit_tile(tx, ty, weapons[GEL].power);
    spark_burst(x, y, 0xff30b8f0, 14, 450);
    spark_burst(x, y, 0xffffe060, 10, 350);
    show(P_GEL_BOOM, x, y, 2, 14, 0, 0);
    FX(boom);
    shake = 8;
}

static void fire(void)
{
    if (kit.hand < 0)
        return;
    const struct weapon *w = &weapons[kit.hand];
    if (kit.charge < w->cost) {
        if (!kit.pocket) {               /* flat: a click, and the Keytar still works */
            rex.cool = 20;
            FX(thud);
            SAY("OUT OF JUICE.", "NEED BATTERIES.");
            return;
        }
        kit.pocket--;
        kit.charge = CHARGE;
        FX(pickup);
    }
    kit.charge -= w->cost;
    rex.cool = w->cool;
    int x = (rex.x >> 8) + (rex.face > 0 ? 13 : -3), y = (rex.y >> 8) + (rex.duck ? 8 : 11);
    switch (w->how) {
    case STRAIGHT:
    case LOB:
        for (int i = 0; i < MAX_SHOTS; i++)
            if (!shots[i].on) {
                shots[i] = (struct shot){true, x * FP, y * FP, rex.face * w->speed, 0, kit.hand, 0, NULL, 0, 0};
                if (w->how == LOB) {
                    shots[i].vx = rex.face * 2 * FP + rex.vx / 2;
                    shots[i].vy = -3 * FP;
                }
                break;
            }
        if (w->how == LOB)
            FX(jump);
        else
            FX(shot);
        break;
    case CHAIN:
        arc_from(x, y);
        FX(zap);
        break;
    case FLASH:                          /* every robot on screen stops */
        for (int i = 0; i < thing_count; i++) {
            struct thing *t = &things[i];
            int cx = t->x >> 8, cy = t->y >> 8;
            if (can_hit(t) && cx + t->w > cam_x && cx < cam_x + VW && cy + t->h > cam_y && cy < cam_y + PLAY_H)
                t->frozen = t->kind == BOSS ? FREEZE / 3 : FREEZE;
        }
        flash_time = 12;
        show(P_CAM_FLASH, x, y - 2, 1, 8, 0, 0);
        show(P_PHOTO, x - rex.face * 4, y - 4, 1, 70, -rex.face * FP / 2, -3 * FP);
        FX(key);
        popup(x - 10, y - 20, "SNAP!");
        break;
    case RING: {                         /* one big bass drop */
        ring_time = 1;
        ring_x = x - rex.face * 8;
        ring_y = y;
        for (int i = 0; i < thing_count; i++) {
            struct thing *t = &things[i];
            int dx = (t->x >> 8) + t->w / 2 - ring_x, dy = (t->y >> 8) + t->h / 2 - ring_y;
            if (!can_hit(t) || dx * dx + dy * dy > RING_REACH * RING_REACH)
                continue;
            hit_thing(t, w->power);
            if (t->kind == WALKER)
                move_x(&t->x, t->y, t->w, t->h, (dx < 0 ? -1 : 1) * 12 * FP, false);
        }
        shake = 10;
        FX(boom);
        break;
    }
    }
}

static void step_shots(void)
{
    for (int i = 0; i < MAX_SHOTS; i++) {
        struct shot *s = &shots[i];
        if (!s->on)
            continue;
        if (s->timer) {                  /* a gel pot, stuck and fizzing */
            if (s->stuck && s->stuck->kind != NOTHING) {
                s->x = s->stuck->x + s->sx;
                s->y = s->stuck->y + s->sy;
            }
            if (--s->timer == 0) {
                s->on = false;
                gel_blast(s->x >> 8, s->y >> 8);
            }
            continue;
        }
        s->x += s->vx;
        if (weapons[s->weapon].how == LOB)
            s->y += s->vy += 40;
        int x = s->x >> 8, y = s->y >> 8;
        if (x < cam_x - 16 || x > cam_x + VW + 16 || y > map_h * T) {
            s->on = false;
            continue;
        }
        struct thing *t = NULL;
        for (int j = 0; j < thing_count && !t; j++)
            if (can_hit(&things[j]) && overlap(x - 3, y - 1, 6, 3, things[j].x >> 8, things[j].y >> 8, things[j].w, things[j].h))
                t = &things[j];
        bool wall = solid(at(x >> 4, y >> 4));
        if (!t && !wall)
            continue;
        if (weapons[s->weapon].how == LOB) {   /* sticks where it lands */
            s->timer = GEL_FUSE;
            s->stuck = t;
            if (t) {
                s->sx = s->x - t->x;
                s->sy = s->y - t->y;
            } else {
                s->x -= s->vx;           /* back out of the wall, onto its face */
                s->y -= s->vy;
            }
            continue;
        }
        s->on = false;
        if (t) {
            spark_burst(x, y, 0xffffffff, 3, 250);
            hit_thing(t, weapons[s->weapon].power);
            if (s->weapon == DEBUGGER)
                popup(x - 20, y - 14, "SYNTAX ERROR");
        } else
            hit_tile(x >> 4, y >> 4, weapons[s->weapon].power);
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
    for (int i = 0; i < MAX_FX; i++) {
        struct fx *f = &fxs[i];
        if (f->life <= 0)
            continue;
        f->life--;
        f->x += f->vx;
        f->y += f->vy;
        if (f->fall)
            f->vy += 12;
    }
    for (int i = 0; i < MAX_ARCS; i++)
        if (arcs[i].life > 0)
            arcs[i].life--;
    if (flash_time)
        flash_time--;
    if (ring_time && ++ring_time > 24)
        ring_time = 0;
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
        step_shop();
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
            kit = level_kit;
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

/* ---- Pictures ----
 *
 * Every picture is an SVG in the package's Pictures folder, made by
 * tools/rexrocket/sprites.py, in the game's own units (a tile is 16 by
 * 16). Ink draws each once at the window's scale, see-through where it's
 * empty, and each frame copies it from there: smooth at any size, and as
 * quick as copying. A picture is drawn again only when the scale
 * changes. */

static const char *const pose_names[POSES] = {"stand", "run1", "run2", "run3", "run4", "run5", "run6", "jump", "duck"};
static const char *const look_names[LOOKS] = {     /* Rex's are named rex-POSE-HOLD */
    [P_WALKER1] = "walker-1", "walker-2", "drone-1", "drone-2", "turret",
    "soda", "pizza", "floppy", "card-r", "card-b", "card-y",
    "weapon-1", "weapon-2", "weapon-3", "weapon-4", "weapon-5", "weapon-6", "battery",
    "wall-0", "wall-1", "wall-2", "wall-3", "cracked-0", "cracked-1", "cracked-2", "cracked-3",
    "girder-0", "girder-1", "girder-2", "girder-3", "ledge-0", "ledge-1", "ledge-2", "ledge-3",
    "crate", "steel", "spikes", "belt", "belt-arrow", "acid-0", "acid-1", "acid-2", "door-r", "door-b", "door-y",
    "exit-0", "exit-1", "bolt", "flash", "mech-0", "mech-1",
    "far-0", "far-1", "far-2", "far-3", "near-0", "near-1", "near-2", "near-3",
    "sky-0", "sky-1", "sky-2", "sky-3", "moon", "logo",
    "wave", "beam", "gel-pot", "gel-splat", "gel-boom", "cam-flash", "photo",
    "star-rex", "star-shrapnel", "star-maddox", "star-reapers",
    "shop-door-0", "shop-door-1", "shop-room", "counter", "maddox-0", "maddox-1", "maddox-2",
    "poster-reapers", "poster-bands", "gift-1", "gift-2", "gift-3", "gift-4", "trophy-shelf",
};

/* A picture drawn at a size: k is 1 (as in the game) or 2 (twice as big). */
struct drawn { u32 *px; int w, h; float scale; };
static struct { ink_picture *pic; float w, h; struct drawn at[2]; } looks[LOOKS];
static ink_font *font;

/* Read every picture, and the font. False, with the reason in bad_line,
 * if a picture can't be read. */
static bool load_pictures(void)
{
    struct gs_volume_info volume;
    char path[240], why[80];
    gs_volume(&volume);
    snprintf(path, sizeof path, "/%s/System/Fonts/Ada.64", volume.name);
    font = ink_open_font(path, why, sizeof why);
    for (int i = 0; i < LOOKS; i++) {
        char name[32];
        if (look_names[i])
            strlcpy(name, look_names[i], sizeof name);
        else
            snprintf(name, sizeof name, "rex-%s-%d", pose_names[(i - P_REX) % POSES], (i - P_REX) / POSES);
        snprintf(path, sizeof path, "/%s/Apps/Games/Rex Rocket/Pictures/%s.svg", volume.name, name);
        looks[i].pic = ink_open_picture(path, why, sizeof why);
        if (!looks[i].pic) {
            snprintf(bad_file, sizeof bad_file, "PICTURES/%s.SVG", name);
            strlcpy(bad_line, why, sizeof bad_line);
            return false;
        }
        ink_picture_size(looks[i].pic, &looks[i].w, &looks[i].h);
        /* The big pictures are drawn at a size in game units. */
        static const struct { int id; float w, h; } sized[] = {
            { P_STAR_REX, STAR_W, STAR_H }, { P_STAR_SHRAPNEL, STAR_W, STAR_H }, { P_STAR_MADDOX, STAR_W, STAR_H },
            { P_STAR_REAPERS, STAR_W, STAR_H }, { P_POSTER_REAPERS, 40, 55 }, { P_POSTER_BANDS, 152, 76 },
            { P_GIFT, 24, 24 }, { P_GIFT + 1, 24, 24 }, { P_GIFT + 2, 24, 24 }, { P_GIFT + 3, 24, 24 },
        };
        for (int k = 0; k < (int)(sizeof sized / sizeof sized[0]); k++)
            if (sized[k].id == i)
                looks[i].w = sized[k].w, looks[i].h = sized[k].h;
    }
    return true;
}

/* ---- Drawing ---- */

/* Where the game's 320 by 200 is on the window's canvas, and how big. */
static struct {
    ink_canvas *c;
    float s;                           /* dots per game unit */
    int ox, oy;                        /* where (0, 0) is, in dots */
    int x0, y0, x1, y1;                /* draw only inside this, in dots */
} view;

/* Drawing with the GPU (paint_gpu, below): this frame is the GPU's, and
 * pictures and boxes go to it; Ink draws on the frame's GPU canvas. */
static struct {
    bool on;                           /* this frame is drawn by paint_gpu */
    bool gpu;                          /* pictures and boxes go to the GPU now */
    u32 gen;                           /* goes up when the kept pictures are forgotten */
    struct gs_rect clip;               /* the GPU's clip now */
} g = { .gen = 1 };

static int dot_x(float x) { return view.ox + (int)floorf(x * view.s + 0.5f); }
static int dot_y(float y) { return view.oy + (int)floorf(y * view.s + 0.5f); }

/* Draw only inside this box (game units), or anywhere. */
static void clip_to(float x, float y, float w, float h)
{
    view.x0 = dot_x(x), view.y0 = dot_y(y), view.x1 = dot_x(x + w), view.y1 = dot_y(y + h);
    if (view.x0 < 0) view.x0 = 0;
    if (view.y0 < 0) view.y0 = 0;
    if (view.x1 > view.c->width) view.x1 = view.c->width;
    if (view.y1 > view.c->height) view.y1 = view.c->height;
    if (g.on) {
        g.clip = (struct gs_rect){ (u32)view.x0, (u32)view.y0, (u32)(view.x1 - view.x0), (u32)(view.y1 - view.y0) };
        foundry_clip(&g.clip);
    }
}
static void clip_all(void) { clip_to(0, 0, VW, VH); }

/* `a` (0 to 256) of c over the dot d. Pictures' dots have their colour
 * already scaled by how solid they are, so `over` adds; a plain colour
 * (always solid) is mixed. A solid dot stays solid; a see-through one
 * (in a layer, paint_gpu) comes out premultiplied, as Ink's do. */
static u32 over(u32 d, u32 s)
{
    u32 a = s >> 24;
    if (a == 255)
        return s;
    u32 out = 0;
    for (int shift = 0; shift < 32; shift += 8)
        out |= (((s >> shift) & 255) + ((d >> shift) & 255) * (255 - a) / 255) << shift;
    return out;
}
static u32 mix_in(u32 d, u32 c, int a)
{
    u32 out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        int dv = (d >> shift) & 255, cv = (c >> shift) & 255;
        out |= (u32)(dv + (cv - dv) * a / 256) << shift;
    }
    return out;
}

enum { FLIP = 1, UPSIDE_DOWN = 2, WHITE = 4 };   /* how a picture is drawn */

/* ---- Drawing with the GPU ----
 *
 * paint_gpu draws the same picture as paint, through the same code:
 * pictures are kept on the GPU once at the window's scale (flipped,
 * upside-down and white copies too) and drawn by it; boxes are GPU
 * fills; what Ink draws (text, rounded boxes, sparks, the ring, the Arc
 * Glove's spark) goes onto the frame's Ink canvas, which the GPU draws
 * too (GPU step 7, Ink's GPU engine), in order with the rest. So the
 * order, and the picture, are the same. Words and shapes drawn the same
 * way as last frame (the bar, the title) are kept on the GPU by Ink's
 * engine, so they cost only a draw. */

/* Ink drew dots x0 to x1, y0 to y1 into the layer (or the window). */
static void touched(int x0, int y0, int x1, int y1)
{
    ink_canvas *c = view.c;
    if (x0 >= x1 || y0 >= y1)
        return;
    if (c->changed_x1 <= c->changed_x0 || c->changed_y1 <= c->changed_y0) {
        c->changed_x0 = x0, c->changed_y0 = y0, c->changed_x1 = x1, c->changed_y1 = y1;
        return;
    }
    if (x0 < c->changed_x0) c->changed_x0 = x0;
    if (y0 < c->changed_y0) c->changed_y0 = y0;
    if (x1 > c->changed_x1) c->changed_x1 = x1;
    if (y1 > c->changed_y1) c->changed_y1 = y1;
}

/* May the GPU draw the next picture or box? */
static bool gpu_op(void)
{
    return g.gpu;
}

/* Pictures kept on the GPU, by look, size (k) and how they're drawn. One
 * bigger than a sheet (the backdrop's layers, at most sizes) is a GPU
 * picture of its own, dropped at a new scale or theme. */
struct kept_look {
    u32 gen;                           /* kept for this g.gen; 0: not kept */
    bool ok;
    int w, h;                          /* in dots */
    int pic, share;                    /* its own picture, or 0 */
    foundry_kept k;
};
enum { OWN_MAX = 12, OWN_SIZE = 1000 };
static struct kept_look kept[LOOKS][2][8];
static struct kept_look *own[OWN_MAX];
static int owns;

static void drop_own(void)
{
    for (int i = 0; i < owns; i++) {
        foundry_drop(own[i]->pic);
        gs_share_drop(own[i]->share);
        own[i]->pic = own[i]->share = 0;
        own[i]->gen = 0;
    }
    owns = 0;
}
static void forget_looks(void)
{
    foundry_forget_kept();
    drop_own();
    g.gen++;
}

/* Look `id` at k times its size, drawn `how`, on the GPU: drawn by Ink
 * once, as draw_at's cache is, then flipped or whitened. NULL: no room. */
static const struct kept_look *keep_look(int id, int k, int how)
{
    struct kept_look *e = &kept[id][k - 1][how & 7];
    if (e->gen == g.gen)
        return e->ok ? e : NULL;
    e->gen = g.gen;
    e->ok = false;
    int w = (int)ceilf(looks[id].w * view.s * (float)k), h = (int)ceilf(looks[id].h * view.s * (float)k);
    if (w <= 0 || h <= 0)
        return NULL;
    u32 row, *px;
    struct gs_share_info info;
    bool big = w > OWN_SIZE || h > OWN_SIZE;
    if (big) {
        if (owns == OWN_MAX || gs_share_make((usize)w * (usize)h * 4, &info) < 0)
            return NULL;
        px = (u32 *)info.address;
        row = (u32)w;
        memset(px, 0, (usize)w * (usize)h * 4);
    } else if (!(px = foundry_keep((u32)w, (u32)h, &e->k, &row)))
        return NULL;
    float fw = (float)w / looks[id].w, fh = (float)h / looks[id].h, fit = fw > fh ? fw : fh;
    ink_canvas c;
    ink_canvas_init(&c, px, w, h, (int)row, 1);
    ink_draw_picture(&c, looks[id].pic, 0, 0, looks[id].w * fit, looks[id].h * fit, 1);
    for (int j = 0; j < (how & UPSIDE_DOWN ? h / 2 : 0); j++)
        for (int i = 0; i < w; i++) {
            u32 *a = px + (usize)j * row + i, *b = px + (usize)(h - 1 - j) * row + i, t = *a;
            *a = *b, *b = t;
        }
    for (int j = 0; j < h; j++) {
        u32 *r = px + (usize)j * row;
        if (how & FLIP)
            for (int i = 0; i < w / 2; i++) {
                u32 t = r[i];
                r[i] = r[w - 1 - i], r[w - 1 - i] = t;
            }
        if (how & WHITE)
            for (int i = 0; i < w; i++) {
                u32 a = r[i] >> 24;
                r[i] = a << 24 | a << 16 | a << 8 | a;
            }
    }
    if (big) {
        e->pic = foundry_new_picture(info.number, 0, (u32)w, (u32)h, (u32)w * 4, GS_GPU_BGRA, GS_GPU_DRAW_FROM);
        if (e->pic <= 0 || foundry_upload(e->pic, NULL) != GS_OK) {
            if (e->pic > 0)
                foundry_drop(e->pic);
            gs_share_drop(info.number);
            e->pic = 0;
            return NULL;
        }
        e->share = info.number;
        own[owns++] = e;
    } else if (foundry_kept_done(&e->k) != GS_OK)
        return NULL;
    e->w = w, e->h = h;
    e->ok = true;
    return e;
}

/* A box in game units, `a` (out of 256) solid. */
static void shade(float x, float y, float w, float h, u32 c, int a)
{
    int x0 = dot_x(x), y0 = dot_y(y), x1 = dot_x(x + w), y1 = dot_y(y + h);
    if (x0 < view.x0) x0 = view.x0;
    if (y0 < view.y0) y0 = view.y0;
    if (x1 > view.x1) x1 = view.x1;
    if (y1 > view.y1) y1 = view.y1;
    if (x0 >= x1 || y0 >= y1)
        return;
    if (gpu_op()) {
        struct gs_rect to = { (u32)x0, (u32)y0, (u32)(x1 - x0), (u32)(y1 - y0) };
        foundry_fill(&to, a >= 256 ? c : (c & 0xffffffu) | (u32)((a * 255 + 128) / 256) << 24);
        return;
    }
    touched(x0, y0, x1, y1);
    for (int j = y0; j < y1; j++) {
        u32 *row = view.c->pixels + (usize)j * (usize)view.c->stride;
        for (int i = x0; i < x1; i++)
            row[i] = a >= 256 ? c : mix_in(row[i], c, a);
    }
}
static void box(float x, float y, float w, float h, u32 c) { shade(x, y, w, h, c, 256); }

/* Smooth shapes, through Ink (which works in points). */
static float pt(int dots) { return (float)dots / (float)view.c->scale; }
static void rounded(float x, float y, float w, float h, float r, u32 c)
{
    float k = view.s / (float)view.c->scale;
    ink_round_rect(view.c, pt(dot_x(x)), pt(dot_y(y)), w * k, h * k, r * k, c);
}
static void dot(float x, float y, float r, u32 c)
{
    float k = view.s / (float)view.c->scale;
    ink_circle(view.c, pt(dot_x(x)), pt(dot_y(y)), r * k, c);
}

/* Text in Ada.64, GS/OS's own font: `size` as the old letters were (1
 * is 7 units tall), its top at y. */
static float em(int size) { return 9.4f * (float)size; }
static float text_width(const char *s, int size) { return font ? ink_text_width(font, em(size), s) : 0; }
static void text(float x, float y, const char *s, int size, u32 c)
{
    if (font)
        ink_text(view.c, font, em(size) * view.s / (float)view.c->scale, pt(dot_x(x)), pt(dot_y(y + 7.0f * (float)size)), s, c);
}
static void text_shadow(float x, float y, const char *s, int size, u32 c)
{
    text(x + 0.8f * (float)size, y + 0.8f * (float)size, s, size, 0xff0a0812);
    text(x, y, s, size, c);
}
static void centred(float y, const char *s, int size, u32 c) { text_shadow((VW - text_width(s, size)) / 2, y, s, size, c); }

/* Picture `id`, its top left at x, y (game units), k times its size. */
static void draw_at(int id, float x, float y, int k, int how)
{
    const struct kept_look *e;
    if (gpu_op() && (e = keep_look(id, k, how))) {
        struct gs_rect to = { (u32)dot_x(x), (u32)dot_y(y), (u32)e->w, (u32)e->h };
        if (e->pic)
            foundry_picture(e->pic, NULL, &to, 1.0f);
        else
            foundry_draw_kept(&e->k, &to, 1.0f);
        return;
    }
    if (g.on) {
        /* No room on the GPU for it: Ink draws it on the frame's canvas
         * (not flipped or white: that needs its dots). */
        float s = (float)view.c->scale;
        ink_draw_picture(view.c, looks[id].pic, (float)dot_x(x) / s, (float)dot_y(y) / s,
                         looks[id].w * view.s * (float)k / s, looks[id].h * view.s * (float)k / s, 1);
        return;
    }
    struct drawn *d = &looks[id].at[k - 1];
    if (!d->px || d->scale != view.s) {
        free(d->px);
        d->w = (int)ceilf(looks[id].w * view.s * (float)k);
        d->h = (int)ceilf(looks[id].h * view.s * (float)k);
        d->px = calloc((usize)d->w * (usize)d->h, 4);
        d->scale = view.s;
        if (!d->px)
            return;
        /* Big enough to cover every dot of its box, so tiles meet with
         * no seams at any scale (the box is rounded up to whole dots). */
        float fw = (float)d->w / looks[id].w, fh = (float)d->h / looks[id].h, fit = fw > fh ? fw : fh;
        ink_canvas c;
        ink_canvas_init(&c, d->px, d->w, d->h, d->w, 1);
        ink_draw_picture(&c, looks[id].pic, 0, 0, looks[id].w * fit, looks[id].h * fit, 1);
    }
    int dx = dot_x(x), dy = dot_y(y);
    int i0 = view.x0 - dx > 0 ? view.x0 - dx : 0, i1 = view.x1 - dx < d->w ? view.x1 - dx : d->w;
    int j0 = view.y0 - dy > 0 ? view.y0 - dy : 0, j1 = view.y1 - dy < d->h ? view.y1 - dy : d->h;
    touched(dx + i0, dy + j0, dx + i1, dy + j1);
    for (int j = j0; j < j1; j++) {
        const u32 *src = d->px + (usize)(how & UPSIDE_DOWN ? d->h - 1 - j : j) * (usize)d->w;
        u32 *row = view.c->pixels + (usize)(dy + j) * (usize)view.c->stride + dx;
        for (int i = i0; i < i1; i++) {
            u32 s = src[how & FLIP ? d->w - 1 - i : i], a = s >> 24;
            if (!a)
                continue;
            if (how & WHITE)
                s = a << 24 | a << 16 | a << 8 | a;
            row[i] = over(row[i], s);
        }
    }
}
static void draw(int id, float x, float y, int how) { draw_at(id, x, y, 1, how); }
static void draw_centred(int id, float x, float y, int k, int how)
{
    draw_at(id, x - looks[id].w * (float)k / 2, y - looks[id].h * (float)k / 2, k, how);
}

/* Lines and rings, drawn by Ink as they are (they change every frame). */
static ink_path *line_path, *edge_path;
static float ink_x(float x) { return ((float)view.ox + x * view.s) / (float)view.c->scale; }
static float ink_y(float y) { return ((float)view.oy + y * view.s) / (float)view.c->scale; }
static float ink_len(float n) { return n * view.s / (float)view.c->scale; }
static bool paths(void)
{
    if (!line_path)
        line_path = ink_new_path();
    if (!edge_path)
        edge_path = ink_new_path();
    if (!line_path || !edge_path)
        return false;
    ink_clear_path(line_path);
    ink_clear_path(edge_path);
    return true;
}

/* The Arc Glove's spark: a jagged line, new every frame, blue round white. */
static void zap(const struct arc *a, int ox, int oy)
{
    for (int pass = 0; pass < 2 && paths(); pass++) {
        unsigned seed = (unsigned)steps;
        for (int n = 1; n < a->n; n++) {
            float x0 = (float)(a->x[n - 1] - ox), y0 = (float)(a->y[n - 1] - oy);
            float x1 = (float)(a->x[n] - ox), y1 = (float)(a->y[n] - oy);
            ink_move_to(line_path, ink_x(x0), ink_y(y0));
            for (int k = 1; k < 6; k++) {
                seed = seed * 1103515245u + 12345u;
                float j = (float)((int)(seed >> 16) % 7 - 3);
                ink_line_to(line_path, ink_x(x0 + (x1 - x0) * (float)k / 6), ink_y(y0 + (y1 - y0) * (float)k / 6 + j));
            }
            ink_line_to(line_path, ink_x(x1), ink_y(y1));
        }
        ink_stroke(edge_path, line_path, ink_len(pass ? 0.7f : 2.2f), INK_CAP_ROUND, INK_JOIN_ROUND, 4);
        ink_fill_path(view.c, edge_path, pass ? 0xffffffff : (u32)(a->life * 14) << 24 | 0x40a0ff);
    }
}

/* The Boombox's ring, growing and fading. */
static void ring(float x, float y, float r, float width, u32 colour)
{
    if (!paths())
        return;
    ink_add_circle(line_path, ink_x(x), ink_y(y), ink_len(r));
    ink_add_circle(edge_path, ink_x(x), ink_y(y), ink_len(r - width));
    ink_fill_cut(view.c, line_path, edge_path, colour);
}

/* ---- The scenes ---- */

/* Each tile, at x, y on the screen (game units). */
static void draw_tile(float x, float y, char c)
{
    switch (c) {
    case '#': draw(P_WALL + theme, x, y, 0); break;
    case '%': draw(P_CRACKED + theme, x, y, 0); break;
    case '=': draw(P_GIRDER + theme, x, y, 0); break;
    case '-': draw(P_LEDGE + theme, x, y, 0); break;
    case 'C': draw(P_CRATE, x, y, 0); break;
    case 'K': draw(P_STEEL, x, y, 0); break;
    case '^': draw(P_SPIKES, x, y, 0); break;
    case '~': draw(P_ACID + (steps / 8) % 3, x, y, 0); break;
    case '<':
    case '>': {                        /* the belt, its arrows sliding along */
        draw(P_BELT, x, y, 0);
        int off = (steps / 3) % 8;
        if (c == '<')
            off = 7 - off;
        clip_to(x, y, T, T);
        for (int k = -1; k < 3; k++)
            draw(P_BELT_ARROW, x + (float)(k * 8 + off), y, c == '<' ? FLIP : 0);
        clip_all();
        break;
    }
    case 'R':
    case 'B':
    case 'Y':
        draw(c == 'R' ? P_DOOR_R : c == 'B' ? P_DOOR_B : P_DOOR_Y, x, y, 0);
        for (int j = 0; j < 16; j += 4)
            shade(x + 2, y + (float)((j + steps / 4) % 16), 12, 2, 0xffffffff, 90);
        break;
    case 'E':                          /* a door two tiles tall, on this tile's floor */
        draw(P_EXIT + (steps / 20) % 2, x - 1, y - 16, 0);
        break;
    case 'M':                          /* the record shop's door, its neon flickering */
        draw(P_SHOP_DOOR + (steps % 97 < 4 ? 0 : 1), x - 1, y - 16.6f, 0);
        break;
    }
}

static void draw_backdrop(void)
{
    draw(P_SKY + theme, 0, 0, 0);
    if (theme == 0 && scene != TITLE && scene != WIN)
        draw(P_MOON, 240 - (float)(cam_x / 16), 14, 0);
    for (int layer = 0; layer < 2; layer++) {
        float off = (float)((cam_x / (layer ? 2 : 4)) % 512);
        draw((layer ? P_NEAR : P_FAR) + theme, -off, 0, 0);
        draw((layer ? P_NEAR : P_FAR) + theme, 512 - off, 0, 0);
    }
    if (theme == 3 && (steps % 400) < 6)  /* lightning */
        shade(0, 0, VW, PLAY_H, 0xffd8d0ff, 70);
}

static void draw_boss(struct thing *t, float x, float y)
{
    int how = (t->face < 0 ? FLIP : 0) | (t->flash > 0 && t->flash % 2 ? WHITE : 0);
    draw(P_MECH + (steps / 8) % 2, x - 8, y, how);
    for (int i = 0; i < 5; i++)          /* its lights, chasing */
        rounded(x + 6 + (float)(i * 7), y + 27, 4, 4, 1.2f, (steps / 6 + i) % 5 == 0 ? 0xffff2f45 : 0xffffcc33);
}

static void draw_hud(void)
{
    box(0, PLAY_H, VW, VH - PLAY_H, 0xff0c0b16);
    box(0, PLAY_H, VW, 0.6f, 0xff3a3a5a);
    text(4, PLAY_H + 4, "HEALTH", 1, 0xff9a98c0);
    for (int i = 0; i < MAX_HP; i++)
        rounded(4 + (float)(i * 8), PLAY_H + 13, 6, 7, 1.5f,
                i < rex.hp ? (rex.hp <= 2 && steps / 15 % 2 ? 0xffffa0a0 : 0xffe0303a) : 0xff2a2838);
    char s[32];
    text(82, PLAY_H + 4, "SCORE", 1, 0xff9a98c0);
    snprintf(s, sizeof s, "%06d", score);
    text(82, PLAY_H + 13, s, 1, 0xffffffff);
    text(136, PLAY_H + 4, "CARDS", 1, 0xff9a98c0);
    static const u32 card_colours[] = {0xffff4050, 0xff40a0ff, 0xffffd030};
    for (int i = 0; i < 3; i++)
        rounded(136 + (float)(i * 11), PLAY_H + 13, 9, 7, 1.5f, rex.keys & (1 << i) ? card_colours[i] : 0xff2a2838);
    /* The weapon in hand, the meter, and the pocket's batteries. */
    rounded(176, PLAY_H + 4, 16, 16, 2, 0xff1e1c2a);
    if (kit.hand >= 0)
        draw(P_WEAPON + kit.hand, 176, PLAY_H + 4, 0);
    text(198, PLAY_H + 4, "CHARGE", 1, 0xff9a98c0);
    rounded(198, PLAY_H + 14, 34, 6, 1.5f, 0xff2a2838);
    if (kit.charge)
        rounded(198, PLAY_H + 14, 34.0f * (float)kit.charge / CHARGE, 6, 1.5f, kit.charge < 30 && steps / 15 % 2 ? 0xffffa0a0 : 0xff40e0ff);
    for (int i = 0; i < kit.pocket; i++) {      /* small batteries */
        rounded(237 + (float)(i * 7), PLAY_H + 12, 5, 8, 1, 0xff3a3e4a);
        box(239 + (float)(i * 7), PLAY_H + 11, 1.4f, 1.2f, 0xffb8c2d0);
        box(237.6f + (float)(i * 7), PLAY_H + 14, 3.8f, 1, 0xff40e0ff);
    }
    snprintf(s, sizeof s, "LEVEL %d", level);
    text(VW - 4 - text_width(s, 1), PLAY_H + 4, s, 1, 0xff9a98c0);
    text(VW - 4 - text_width(level_name, 1), PLAY_H + 13, level_name, 1, 0xffffd447);
}

static void draw_speech(void)
{
    if (!say_time || !say_text)
        return;
    float w = text_width(say_text, 1) + 12, x = (VW - w) / 2, y = 6;
    rounded(x - 0.6f, y - 0.6f, w + 1.2f, 16.2f, 4, 0xff16121c);
    rounded(x, y, w, 15, 3.6f, 0xfff8f4e8);
    rounded(x + 14, y + 13, 5, 5, 1, 0xfff8f4e8);
    text(x + 6, y + 4, say_text, 1, 0xff16121c);
}

/* Maddox's shop: the room, its posters, Maddox behind his counter. He
 * potters (still, then polishing a 7-inch), and does a stiff little dance
 * for a few seconds when a new song starts. */
static void draw_shop(void)
{
    draw(P_SHOP_ROOM, 0, 0, 0);
    draw(P_POSTER_BANDS, 78, 42, 0);
    draw(P_POSTER_REAPERS, 254, 36, 0);
    int since = steps - shop.said;
    int pose = since < 200 ? ((since / 15) % 2 ? 2 : 0) : (steps / 60) % 6 >= 4 ? 1 : 0;
    draw(P_MADDOX + pose, 262, 84, since < 200 && (since / 30) % 2 ? FLIP : 0);
    draw(P_COUNTER, 236, 103, 0);
}

static void draw_play(void)
{
    int sx = shake ? random_between(-2, 2) : 0, sy = shake ? random_between(-2, 2) : 0;
    int ox = cam_x + sx, oy = cam_y + sy;
    if (shop.in)
        draw_shop();
    else
        draw_backdrop();
    /* Tiles that can be seen, and the exit's top half. */
    for (int ty = oy >> 4; ty <= (oy + PLAY_H) >> 4; ty++)
        for (int tx = ox >> 4; tx <= (ox + VW) >> 4; tx++) {
            char c = at(tx, ty);
            if (shop.in && c != 'M')       /* the room is one picture */
                continue;
            if (c == '.' || ty < 0 || ty >= map_h || tx < 0 || tx >= map_w || sliding(tx, ty))
                continue;
            draw_tile((float)(tx * T - ox), (float)(ty * T - oy), c);
        }
    /* Crates on the move, where they are now. */
    for (int i = 0; i < MAX_SLIDES; i++) {
        struct slide *s = &slides[i];
        if (s->on)
            draw_tile((float)(s->tx * T - ox - s->dx * (s->left >> 8)), (float)(s->ty * T - oy - s->dy * (s->left >> 8)),
                      at(s->tx, s->ty));
    }
    if (map_h * T - oy < PLAY_H + 16) {  /* the exit's door can reach into the row below the map */
        for (int tx = ox >> 4; tx <= (ox + VW) >> 4; tx++)
            if (at(tx, (oy + PLAY_H) >> 4) == 'E')
                draw_tile((float)(tx * T - ox), (float)(((oy + PLAY_H) >> 4) * T - oy), 'E');
    }
    /* Things. */
    for (int i = 0; i < thing_count; i++) {
        struct thing *t = &things[i];
        if (t->kind == NOTHING)
            continue;
        float x = (float)((t->x >> 8) - ox), y = (float)((t->y >> 8) - oy);
        if (x < -64 || x > VW + 64 || y < -64 || y > PLAY_H + 64)
            continue;
        int how = (t->face < 0 ? FLIP : 0) | ((t->flash > 0 && t->flash % 2) || (t->frozen && t->frozen < 30 && t->frozen / 3 % 2) ? WHITE : 0);
        int tick = t->frozen ? 0 : steps;
        switch (t->kind) {
        case WALKER:
            draw((tick / 10) % 2 ? P_WALKER1 : P_WALKER2, x - 1, y - 2, how);
            break;
        case DRONE:
            draw((tick / 4) % 2 ? P_DRONE1 : P_DRONE2, x - 1, y - 2, how);
            break;
        case TURRET:
            draw(P_TURRET, x - 2, y - 5, how);
            if (t->state)
                draw(P_FLASH, t->face > 0 ? x + 13 : x - 5, y - 1, 0);
            break;
        case BOSS:
            if (t->state == 2 && (t->timer / 3) % 2)
                break;
            draw_boss(t, x, y);
            break;
        case ITEM: {
            float bob = t->state == 1 ? ((steps / 8 + i) % 4 == 0 ? -1 : 0) : 0;
            int id = t->item == 's' ? P_SODA : t->item == 'p' ? P_PIZZA : t->item == '*' ? P_FLOPPY : t->item == '+' ? P_BATTERY
                   : t->item >= '1' && t->item <= '6' ? P_WEAPON + t->item - '1'
                   : t->item == 'r' ? P_CARD_R : t->item == 'b' ? P_CARD_B : P_CARD_Y;
            draw(id, x - 2, y - 2 + bob, 0);
            break;
        }
        default:
            break;
        }
    }
    /* Rex. */
    if (scene != WIN && !(rex.hurt && (rex.hurt / 3) % 2 && scene == PLAY)) {
        float x = (float)((rex.x >> 8) - ox - 3), y = (float)((rex.y >> 8) - oy - 2);
        int pose = POSE_STAND;
        if (scene == DEAD)
            pose = POSE_JUMP;
        else if (rex.duck) {
            pose = POSE_DUCK;
            y = (float)((rex.y >> 8) - oy - 10);
        } else if (!rex.ground)
            pose = POSE_JUMP;
        else if (rex.vx)
            pose = POSE_RUN + (rex.anim / 4) % 6;  /* six steps, 0.4 s a stride */
        draw(P_REX + (kit.hand + 1) * POSES + pose, x, y, (rex.face < 0 ? FLIP : 0) | (scene == DEAD ? UPSIDE_DOWN : 0));
        if (kit.hand >= 0 && weapons[kit.hand].how == STRAIGHT && rex.cool > weapons[kit.hand].cool - 3 && scene == PLAY)
            draw(P_FLASH, rex.face > 0 ? x + 15 : x - 5, rex.duck ? y + 15 : y + 10, 0);   /* the muzzle flash */
    }
    /* Shots, bolts, sparks, points. */
    for (int i = 0; i < MAX_SHOTS; i++) {
        const struct shot *s = &shots[i];
        if (!s->on)
            continue;
        static const int pics[WEAPONS] = {[KEYTAR] = P_WAVE, [DEBUGGER] = P_BEAM, [GEL] = P_GEL_POT};
        int id = s->timer ? P_GEL_SPLAT : pics[s->weapon];
        int how = (s->vx < 0 ? FLIP : 0) | (s->timer && s->timer < 16 && s->timer / 2 % 2 ? WHITE : 0);
        draw_centred(id, (float)((s->x >> 8) - ox), (float)((s->y >> 8) - oy), 1, how);
    }
    for (int i = 0; i < MAX_ARCS; i++)
        if (arcs[i].life > 0)
            zap(&arcs[i], ox, oy);
    if (ring_time)
        ring((float)(ring_x - ox), (float)(ring_y - oy), (float)(ring_time * RING_REACH / 24), 3,
             (u32)((24 - ring_time) * 9) << 24 | 0xff3fa0);
    for (int i = 0; i < MAX_FX; i++)
        if (fxs[i].life > 0)
            draw_centred(fxs[i].pic, (float)(fxs[i].x >> 8) - (float)ox, (float)(fxs[i].y >> 8) - (float)oy, fxs[i].k, 0);
    for (int i = 0; i < MAX_BOLTS; i++)
        if (bolts[i].on)
            draw(P_BOLT, (float)((bolts[i].x >> 8) - ox - 1), (float)((bolts[i].y >> 8) - oy - 1), 0);
    for (int i = 0; i < MAX_SPARKS; i++)
        if (sparks[i].life > 0) {
            float x = (float)(sparks[i].x - ox * FP) / FP, y = (float)(sparks[i].y - oy * FP) / FP;
            if (y < PLAY_H)
                dot(x, y, sparks[i].life > 20 ? 1.1f : 0.6f, sparks[i].colour);
        }
    for (int i = 0; i < MAX_POPS; i++)
        if (pops[i].life > 0 && pops[i].y - oy < PLAY_H - 8)
            text_shadow((float)(pops[i].x - ox), (float)(pops[i].y - oy), pops[i].text, 1, 0xffffd447);
    /* The boss's health. */
    if (boss && boss->kind == BOSS && boss->state == 1) {
        text_shadow(60, 26, "DR SPROCKET", 1, 0xffff9aa8);
        rounded(130, 26, 130, 7, 2, 0xff16121c);
        rounded(131, 27, (float)(boss->hp * 128 / 40), 5, 1.6f, 0xffff2f45);
    }
    if (flash_time)
        shade(0, 0, VW, PLAY_H, 0xffffffff, flash_time * 18);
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
    if (paused)
        draw_shelf();
}

/* Paused: the trophy shelf, Maddox's gifts so far (docs/rexrocket-spec.md,
 * "Maddox's gifts"). A cabinet of shelves, five gifts to a shelf, as many
 * shelves as the levels need (four for 20 levels). A gift not yet given is
 * a question mark. The arrow keys pick one, and its name shows below. */
#ifndef SHELF_SLOTS
#define SHELF_SLOTS LEVELS              /* one a level; the harness can ask for more, to see the cabinet full */
#endif
enum { SHELF_ROW = 5, SHELF_W = 250, SHELF_STEP = 50, SHELF_ROW_H = 29, GIFT_SIZE = 24 };
static int shelf_pick;

static bool gift_given(int i) { return i < LEVELS && kit.gifts & 1 << i; }

static void draw_shelf(void)
{
    shade(0, 0, VW, PLAY_H, 0xff0a0812, 256);
    centred(4, "PAUSED", 2, 0xffffffff);
    int got = 0;
    for (int i = 0; i < SHELF_SLOTS; i++)
        got += gift_given(i);
    char head[64];
    if (got == SHELF_SLOTS)            /* placeholder: Paul writes Shrapnel's line */
        snprintf(head, sizeof head, "SHRAPNEL: A FULL SHELF. YOU ABSOLUTE NERD.");
    else
        snprintf(head, sizeof head, "MADDOX'S GIFTS   %d OF %d", got, SHELF_SLOTS);
    centred(24, head, 1, got == SHELF_SLOTS ? 0xffffb040 : 0xffffd447);

    int rows = (SHELF_SLOTS + SHELF_ROW - 1) / SHELF_ROW;
    float top = 36 + (4 * SHELF_ROW_H - rows * SHELF_ROW_H) / 2.0f, x0 = (VW - SHELF_W) / 2.0f;
    for (int r = 0; r < rows; r++)
        draw(P_SHELF, x0, top + r * SHELF_ROW_H + GIFT_SIZE + 1, 0);
    for (int i = 0; i < SHELF_SLOTS; i++) {
        float cx = x0 + SHELF_STEP / 2.0f + SHELF_STEP * (i % SHELF_ROW), base = top + (i / SHELF_ROW) * SHELF_ROW_H + GIFT_SIZE + 1;
        if (i == shelf_pick) {                  /* a gold frame round the one picked */
            rounded(cx - 17, base - GIFT_SIZE - 3, 34, GIFT_SIZE + 2, 3, 0xffffd447);
            rounded(cx - 16, base - GIFT_SIZE - 2, 32, GIFT_SIZE, 2.4f, 0xff2a2036);
        }
        if (gift_given(i))
            draw(P_GIFT + i, cx - GIFT_SIZE / 2.0f, base - GIFT_SIZE, 0);
        else
            text_shadow(cx - text_width("?", 2) / 2, base - 17, "?", 2, 0xff6a6890);
    }

    char line[64];
    snprintf(line, sizeof line, "LEVEL %d   %s", shelf_pick + 1, gift_given(shelf_pick) ? gift_names[shelf_pick] : "NOT YET");
    centred(165, line, 1, gift_given(shelf_pick) ? 0xffe0dcf0 : 0xff8a88b0);
}

/* Paused: the arrow keys (or WASD) move along the shelves. */
static bool shelf_key(int k)
{
    int b = GS_KEY_BASE(k), to = shelf_pick;
    if (b == GS_KEY_LEFT || k == 'a' || k == 'A') to--;
    else if (b == GS_KEY_RIGHT || k == 'd' || k == 'D') to++;
    else if (b == GS_KEY_UP || k == 'w' || k == 'W') to -= SHELF_ROW;
    else if (b == GS_KEY_DOWN || k == 's' || k == 'S') to += SHELF_ROW;
    else return false;
    if (to >= 0 && to < SHELF_SLOTS && to != shelf_pick) {
        shelf_pick = to;
        FX(shove);
    }
    return true;
}

/* On pausing, the shelf opens on the newest gift. */
static void shelf_open(void)
{
    shelf_pick = 0;
    for (int i = 0; i < SHELF_SLOTS; i++)
        if (gift_given(i))
            shelf_pick = i;
}

/* The title's words: they change only with the blink. */
static void draw_title_still(void)
{
    centred(52, "RUN AND GUN THROUGH NEON CITY", 1, 0xff7ef9ff);
    centred(73, "NEON CITY, 1993. DR SPROCKET HAS SWITCHED", 1, 0xffe0dcf0);
    centred(84, "EVERY ROBOT IN TOWN TO EVIL.", 1, 0xffe0dcf0);
    centred(98, "GOOD THING REX ROCKET IS IN TOWN.", 1, 0xffffd447);
    centred(152, "ARROWS RUN   Z JUMP   X FIRE", 1, 0xffc0bcd8);
    centred(164, "DOWN DUCKS   UP AT A DOOR LEAVES", 1, 0xffc0bcd8);
    centred(186, "AN ORIGINAL GS/OS 64 GAME", 1, 0xff6a6890);
}
static void draw_title_blink(void) { centred(128, "PRESS SPACE TO ROCK", 2, 0xffffffff); }
static void draw_title_words(void)
{
    draw_title_still();
    if ((steps / 30) % 2)
        draw_title_blink();
}

/* ---- The opening: an 80s TV show's titles (Paul's choice, 8 Dec 2026) ----
 * Over the theme (150 beats a minute, a beat 400 ms, a bar 1.6 s), each
 * star slams in on a bar with a flash and speed lines, and their caption
 * types itself out; then the bad guys, then the logo, and the title
 * screen stays. Timed by the clock from when the theme starts again from
 * the top with it. Space skips to the title. */
enum { BEAT_MS = 400, BAR_MS = 1600, INTRO_BARS = 22 };
static const struct star {
    int look, bar, bars;
    bool right;                        /* the picture on the right, the words on the left */
    const char *over, *as1, *as2;
    u32 tint;
} stars[] = {
    { P_STAR_REX, 2, 4, false, "STARRING", "REX ROCKET", "AS HIMSELF", 0xffff4fd8 },
    { P_STAR_SHRAPNEL, 6, 4, true, "CO-STARRING", "SHRAPNEL", "THE COMPUTER ON HIS WRIST", 0xff7ef9ff },
    { P_STAR_MADDOX, 10, 4, false, "WITH", "MADDOX GRIM", "AS THE MAN IN THE RECORD SHOP", 0xffffd447 },
    { P_STAR_REAPERS, 14, 4, true, "MUSIC BY", "MADDOX AND", "THE REAPERS (PROBABLY)", 0xffff7a3c },
    { P_MECH, 18, 4, false, "AND INTRODUCING", "DR SPROCKET'S", "ROBOTS, AS THEMSELVES", 0xffff3030 },
};
static struct { u64 at; int frames; bool done; u64 flash; } intro;

/* Some of s, the first n letters, at the biggest size (1 or 2) that fits w. */
static void typed(float x, float y, const char *s, int n, float w, u32 c, bool right_align)
{
    char cut[48];
    strlcpy(cut, s, sizeof cut);
    if (n < (int)strlen(cut))
        cut[n < 0 ? 0 : n] = '\0';
    int size = text_width(s, 2) <= w ? 2 : 1;
    text_shadow(right_align ? x + w - text_width(s, size) : x, y, cut, size, c);
}

static void draw_star(const struct star *st, int ms)
{
    float e = ms < 160 ? (float)ms / 160 : 1, slide = (1 - e) * (1 - e) * (1 - e);
    float dir = st->right ? 1 : -1;
    float fx = st->right ? VW - 22 - STAR_W : 22, fy = (VH - STAR_H) / 2 - 4;
    float px = fx + dir * slide * 240 - dir * (float)ms / 800;   /* then a slow drift, while it holds */
    box(0, 0, VW, VH, 0xff0a0812);
    for (int i = 0; i < 14; i++) {                   /* speed lines, racing the way it came from */
        float len = 30 + (float)((i * 37) % 60), y = (float)((i * 53) % (VH - 4)) + 2;
        float x = (float)((i * 71 + ms / 4) % (VW + 120)) - 60;
        if (!st->right)
            x = VW - x;
        shade(x - len / 2, y, len, i % 3 ? 1 : 2, st->tint, i % 2 ? 70 : 40);
    }
    shade(0, fy + 34, VW, 70, st->tint, 26);         /* a band of the star's colour behind the words */
    shade(px + 4, fy + 5, STAR_W, STAR_H, 0xff000000, 150);
    box(px - 2, fy - 2, STAR_W + 4, STAR_H + 4, st->tint);
    if (st->look == P_MECH) {                         /* the bad guys: a mech, lit red */
        box(px, fy, STAR_W, STAR_H, 0xff2a0608);
        shade(px, fy, STAR_W, STAR_H, 0xffff3030, (ms / 100) % 2 ? 40 : 20);
        draw_at(P_MECH + (ms / 133) % 2, px + (STAR_W - 120) / 2 + 16, fy + 30, 2, 0);
        draw_at(P_WALKER1 + (ms / 200) % 2, px + 6, fy + STAR_H - looks[P_WALKER1].h - 4, 1, 0);
        draw_at(P_DRONE1 + (ms / 150) % 2, px + STAR_W - looks[P_DRONE1].w - 6, fy + 10, 1, FLIP);
    } else
        draw_at(st->look, px, fy, 1, 0);
    /* the words, typed out once it has landed */
    float wx = st->right ? 18 : fx + STAR_W + 14, ww = VW - STAR_W - 54;
    int n = (ms - BEAT_MS * 2) / 55;
    typed(wx, fy + 26, st->over, n, ww, st->tint, st->right);
    typed(wx, fy + 50, st->as1, n - (int)strlen(st->over) - 2, ww, 0xffffffff, st->right);
    typed(wx, fy + 76, st->as2, n - (int)strlen(st->over) - (int)strlen(st->as1) - 4, ww, 0xffe0dcf0, st->right);
    if (ms < 220)                                     /* the flash as it lands */
        shade(0, 0, VW, VH, 0xffffffff, 230 - ms);
}

/* The opening at ms since it began: false once it's over. */
static bool draw_intro(int ms)
{
    if (ms >= INTRO_BARS * BAR_MS)
        return false;
    int bar = ms / BAR_MS;
    if (bar < 2) {                                    /* the city, then where and when */
        cam_x = ms / 30;
        draw_backdrop();
        box(0, PLAY_H, VW, VH - PLAY_H, 0xff16121c);
        shade(0, 0, VW, VH, 0xff000000, 140);
        typed((VW - text_width("NEON CITY, 1993", 2)) / 2, 84, "NEON CITY, 1993", (ms - 400) / 90, VW, 0xffff4fd8, false);
        if (ms > 5 * BEAT_MS)
            centred(110, "A GS/OS 64 PRODUCTION", 1, 0xff7ef9ff);
        return true;
    }
    for (int i = (int)(sizeof stars / sizeof stars[0]) - 1; i >= 0; i--)
        if (bar >= stars[i].bar) {
            draw_star(&stars[i], ms - stars[i].bar * BAR_MS);
            return true;
        }
    return true;
}

static void draw_title(void)
{
    if (!intro.done) {
        /* The second frame starts the clock, and the theme again from the
         * top with it (the first can be slow: its pictures are drawn). */
        u64 now = gs_uptime();
        if (++intro.frames == 2) {
            intro.at = now;
            theme_stop();
        }
        if (intro.frames < 2 || draw_intro((int)(now - intro.at)))
            return;
        intro.done = true;
        intro.flash = now;
    }
    cam_x = steps / 2;
    draw_backdrop();
    shade(0, 0, VW, VH, 0xff000000, 60);
    draw(P_LOGO, (VW - looks[P_LOGO].w) / 2, 14, 0);
    shade(14, 68, VW - 28, 44, 0xff0a0812, 170);
    /* Rex, big, and a walker for him to sort out. */
    draw_at(P_REX + (1 + KEYTAR) * POSES + POSE_STAND, 6, 124, 2, 0);
    draw_at((steps / 10) % 2 ? P_WALKER1 : P_WALKER2, 276, 156, 2, FLIP);
    box(0, PLAY_H, VW, VH - PLAY_H, 0xff16121c);
    draw_title_words();
    int flash = (int)(gs_uptime() - intro.flash);
    if (intro.flash && flash < 300)                   /* the logo lands with a flash */
        shade(0, 0, VW, VH, 0xffffffff, 240 - flash * 4 / 5);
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
    centred(76, "REX HAS GONE FOR P_PIZZA.", 1, 0xffe0dcf0);
    char s[32];
    snprintf(s, sizeof s, "FINAL SCORE %06d", score);
    centred(100, s, 2, 0xffffffff);
    draw_at(P_PIZZA, 144, 122, 2, 0);
    if ((steps / 30) % 2)
        centred(170, "PRESS SPACE TO PLAY AGAIN", 1, 0xffc0bcd8);
}

static void draw_bad_file(void)
{
    box(0, 0, VW, VH, 0xff10101a);
    centred(70, bad_what, 2, 0xffff4050);
    centred(96, bad_file, 1, 0xffffffff);
    centred(110, bad_line, 1, 0xffffd447);
    centred(140, "SPACE FOR THE TITLE", 1, 0xffc0bcd8);
}

/* Draw the game into the window's canvas, as big as fits, keeping its
 * shape, black round it. */
static void paint(ink_canvas *c)
{
    view.c = c;
    view.s = (float)c->width / VW < (float)c->height / VH ? (float)c->width / VW : (float)c->height / VH;
    view.ox = (c->width - (int)floorf(VW * view.s + 0.5f)) / 2;
    view.oy = (c->height - (int)floorf(VH * view.s + 0.5f)) / 2;
    clip_all();
    switch (scene) {
    case TITLE: draw_title(); break;
    case WIN: draw_win(); break;
    case BAD_FILE: draw_bad_file(); break;
    default: draw_play(); break;
    }
    /* Black round it: anything drawn past the edges goes too. */
    int x1 = dot_x(VW), y1 = dot_y(VH);
    for (int y = 0; y < c->height; y++) {
        u32 *row = c->pixels + (usize)y * (usize)c->stride;
        if (y < view.oy || y >= y1) {
            for (int x = 0; x < c->width; x++)
                row[x] = 0xff000000;
            continue;
        }
        for (int x = 0; x < view.ox; x++)
            row[x] = 0xff000000;
        for (int x = x1; x < c->width; x++)
            row[x] = 0xff000000;
    }
    c->changed_x0 = c->changed_y0 = 0;
    c->changed_x1 = c->width;
    c->changed_y1 = c->height;
}

/* The same with the GPU ("Drawing with the GPU", above): the room round
 * the game is one black fill under everything, and the GPU draws only
 * inside the game, as paint's black edges cut it. */
static void paint_gpu(const struct tb_gpu_frame *f)
{
    view.s = (float)f->width / VW < (float)f->height / VH ? (float)f->width / VW : (float)f->height / VH;
    view.ox = ((int)f->width - (int)floorf(VW * view.s + 0.5f)) / 2;
    view.oy = ((int)f->height - (int)floorf(VH * view.s + 0.5f)) / 2;
    static float kept_s;
    static int kept_theme;
    if (view.s != kept_s) {              /* a new size: every picture is kept again */
        forget_looks();
        foundry_forget_ink();
        kept_s = view.s;
    }
    if (theme != kept_theme) {           /* the old backdrop's big pictures go */
        drop_own();
        kept_theme = theme;
    }
    view.c = f->ink;
    struct gs_rect all = { 0, 0, f->width, f->height };
    foundry_premultiplied(false);
    foundry_fill(&all, 0xff000000);
    foundry_premultiplied(true);         /* kept pictures; fills are made to match */
    g.on = g.gpu = true;
    clip_all();
    switch (scene) {
    case TITLE: draw_title(); break;
    case WIN: draw_win(); break;
    case BAD_FILE: draw_bad_file(); break;
    default: draw_play(); break;
    }
    g.on = g.gpu = false;
    foundry_clip(NULL);
    foundry_premultiplied(false);
}

/* ---- Keys and the main loop ---- */

static void new_game(void)
{
    score = 0;
    level = 1;
    paused = false;
    kit = (struct kit){0, -1, CHARGE, 0, 0};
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
        if (paused)
            shelf_open();
        chip_silence();
        return;
    }
    if (paused) {
        shelf_key(k);
        return;
    }
    /* 1 to 6 take a weapon in hand, if found; Tab goes to the next one. */
    if (scene == PLAY && ((k >= '1' && k < '1' + WEAPONS) || k == GS_KEY_TAB) && kit.found) {
        int w = k == GS_KEY_TAB ? kit.hand : k - '1';
        if (k == GS_KEY_TAB)
            do
                w = (w + 1) % WEAPONS;
            while (!(kit.found & 1 << w));
        if (kit.found & 1 << w && w != kit.hand) {
            kit.hand = w;
            FX(shove);
        }
        return;
    }
    bool go = k == ' ' || k == GS_KEY_RETURN || k == 'z' || k == 'Z';
    if (scene == TITLE && go && !intro.done) {        /* skip the opening */
        intro.done = true;
        intro.flash = gs_uptime();
    } else if (scene == TITLE && go)
        new_game();
    else if ((scene == WIN || (scene == BAD_FILE && pictures_ok)) && go) {
        scene = TITLE;
        theme_pick("Rex Rocket", "Theme");
        theme = 0;
        level = 1;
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
    pictures_ok = load_pictures();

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
    /* With a GPU, the same picture through it (paint_gpu). */
    tb_set_gpu_painter(window, paint_gpu);

    /* The title has the city behind it. */
    scene = TITLE;
    if (!pictures_ok) {                  /* says which, and stays there */
        scene = BAD_FILE;
        bad_what = "BAD PICTURE FILE";
    }
    level = 1;
    theme = 0;
    chip_start();
    chip_tune(NULL, 0, RR_TICK_MS);      /* no parts: the jingles' tick */
    theme_start("Rex Rocket");          /* the theme: Music/Theme.mid (common/theme.h) */

    /* Frames as fast as the screen takes them (tb_want_frames); the game
     * still steps 60 times a second by real time, however many frames
     * there are. A 16 ms timer only where there's no desktop. */
    bool paced = tb_want_frames(window, true);
    int timer = paced ? 0 : tb_set_timer(16, true);
    if (!paced && !timer) {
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
        if (paced ? event.kind != TB_EVENT_FRAME || event.window != window : event.kind != TB_EVENT_TIMER)
            continue;
        u64 now = gs_uptime();
        int delta = (int)(now - last);
        last = now;
        if (tb_window_background(window)) {
            if (!background) {
                chip_silence();          /* the effects stop; the theme is held */
                theme_wanted(false);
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
            chip_tick(now, false);
        }
        theme_wanted(music && !paused && (scene == PLAY || scene == TITLE));
        tb_redraw_window(window);
    }
    gs_sound_quiet();
    tb_end();
    return 0;
}
