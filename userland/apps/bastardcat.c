/* Bastard Cat (docs/bastard-cat-spec.md): a stealth game where you're not
 * saving the world, you're making it worse, one glass at a time.
 *
 * One day in the house, 7 in the morning to 11 at night, then 4 a.m. for
 * the human's face. Push things off things, unroll things, sit on things,
 * scream at a full bowl, and defend the windows from intruders. Freeze in
 * the INNOCENT pose when the human looks. Three catches and you're out.
 *
 * The house is isometric: a cell is a diamond 32 game units by 16, the
 * game 448 by 272, fitted to the window. The art is SVG
 * (tools/bastardcat/sprites.py), drawn by the GPU where there is one and
 * by Ink where there isn't, the same picture, the way Ratbags does it.
 * Music: MIDI (tools/bastardcat/music.py); effects: WAVs built from
 * sounds/bastardcat/ by tools/build-sounds.py. */
#include "gs.h"
#include "ink.h"
#include "foundry.h"
#include "math.h"
#include "toolbox.h"
#include "keyboard.h"
#include "common/theme.h"
#include "common/letters.h"

/* ---- The house's shape: the same numbers as tools/bastardcat/sprites.py ---- */
enum { GAME_W = 448, GAME_H = 272, HW = 16, HH = 8, GW = 14, GH = 10, OX = 192, OY = 58, WALL = 44,
       WIN_LO = 12, WIN_HI = 34 };
#define PANE_MARGIN 0.5f
static const struct { char wall; float a, b; } windows[3] = {{'x', 1.0f, 3.5f}, {'y', 9.0f, 12.0f}, {'x', 7.6f, 9.8f}};
/* Where the cat stands to see out of each window. */
static const float window_spot[3][2] = {{0.5f, 2.3f}, {10.5f, 0.6f}, {0.5f, 8.7f}};

/* ---- Pictures ---- */
#define PICTURE_LIST(X) \
    X(P_COUNTER, "counter") X(P_FRIDGE, "fridge") X(P_TV, "tv") X(P_TV_ON, "tv-on") X(P_SOFA, "sofa") \
    X(P_SOFA_TORN, "sofa-torn") X(P_COFFEE, "coffee") X(P_PLINTH, "plinth") X(P_PLANT, "plant") \
    X(P_MESS_PLANT, "mess-plant") X(P_DESK, "desk") X(P_CHAIR, "chair") X(P_LAPTOP, "laptop") \
    X(P_LAPTOP_CALL, "laptop-call") X(P_SHELF, "shelf") X(P_VASE, "vase") X(P_TOILET, "toilet") \
    X(P_ROLL, "roll") X(P_MESS_PAPER, "mess-paper") X(P_BATH, "bath") X(P_BED, "bed") X(P_BED_SLEEP, "bed-sleep") \
    X(P_BEDSIDE, "bedside") X(P_BOWL, "bowl") X(P_WALL_Y, "wall-y") X(P_WALL_X, "wall-x") X(P_DOOR_Y, "door-y") \
    X(P_DOOR_X, "door-x") X(P_GLASS, "glass") X(P_GLASS_FALL, "glass-fall") X(P_MESS_GLASS, "mess-glass") \
    X(P_BURST, "burst") X(P_SEEN, "seen") X(P_ALERT, "alert") X(P_QUERY, "query") X(P_HALO, "halo") \
    X(P_ZZZ, "zzz") X(P_HEART, "heart") X(P_ANGRY, "angry") \
    X(P_CAT, "cat-stand") X(P_CAT_WALK1, "cat-walk1") X(P_CAT_WALK2, "cat-walk2") X(P_CAT_RUN, "cat-run") \
    X(P_CAT_SIT, "cat-sit") X(P_CAT_PUSH, "cat-push") X(P_CAT_INNOCENT, "cat-innocent") X(P_CAT_HISS, "cat-hiss") \
    X(P_CAT_SCREAM, "cat-scream") X(P_CAT_SCRATCH, "cat-scratch") X(P_CAT_SLEEP, "cat-sleep") X(P_CAT_STARE, "cat-stare") \
    X(P_CATB, "catb-stand") X(P_CATB_WALK1, "catb-walk1") X(P_CATB_WALK2, "catb-walk2") X(P_CATB_RUN, "catb-run") \
    X(P_HUMAN, "human-stand") X(P_HUMAN_WALK1, "human-walk1") X(P_HUMAN_WALK2, "human-walk2") X(P_HUMAN_SIT, "human-sit") \
    X(P_HUMAN_CROUCH, "human-crouch") X(P_HUMAN_CARRY, "human-carry") \
    X(P_HUMANB, "humanb-stand") X(P_HUMANB_WALK1, "humanb-walk1") X(P_HUMANB_WALK2, "humanb-walk2") \
    X(P_HUMANB_SIT, "humanb-sit") X(P_HUMANB_CARRY, "humanb-carry") \
    X(P_DAVE, "intruder-dave") X(P_STARE, "intruder-stare") X(P_KING, "intruder-king") X(P_FLIRT, "intruder-flirt") \
    X(P_MIRROR, "intruder-mirror") \
    X(P_PANE, "pane-0-day") X(P_PANE01, "pane-0-eve") X(P_PANE02, "pane-0-night") X(P_PANE10, "pane-1-day") \
    X(P_PANE11, "pane-1-eve") X(P_PANE12, "pane-1-night") X(P_PANE20, "pane-2-day") X(P_PANE21, "pane-2-eve") \
    X(P_PANE22, "pane-2-night") \
    X(P_TITLE_CAT, "title-cat") X(P_TITLE_PUSH, "title-push") X(P_TITLE_GLASS, "title-glass") \
    X(P_HOUSE, "house-day") X(P_HOUSE_EVE, "house-eve") X(P_HOUSE_NIGHT, "house-night") X(P_TITLE, "title")
#define AS_ENUM(id, name) id,
#define AS_NAME(id, name) name,
enum { PICTURE_LIST(AS_ENUM) LOOKS, SMALL = P_HOUSE };
static const char *const look_names[LOOKS] = {PICTURE_LIST(AS_NAME)};

static struct {
    ink_picture *pic;
    float w, h;                        /* its own size, in game units */
    u32 *px[2];                        /* drawn, facing right and left; NULL: not yet */
    int dw, dh;                        /* in dots */
    foundry_kept k[2];
    bool kept[2];                      /* on the GPU */
    int share, gpic;                   /* a big one: its dots are a share, and a GPU picture */
} looks[LOOKS];
static float drawn_at;
static bool pictures_ok;
static char bad_picture[48];
static tb_window *window;

/* ---- Small helpers ---- */
static u32 rnd(void)
{
    u32 r;
    gs_random(&r, sizeof r);
    return r;
}
static float frand(void) { return (float)(rnd() % 10000) / 10000.0f; }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float dist(float ax, float ay, float bx, float by)
{
    return sqrtf((ax - bx) * (ax - bx) + (ay - by) * (ay - by));
}

/* ---- Sound ---- */
static char sounds_at[200];
static bool music = true;
static void play(const char *name)
{
    char path[240];
    snprintf(path, sizeof path, "%s/%s.wav", sounds_at, name);
    gs_play_sound(path, NULL);
}
static void audio_init(void)
{
    struct gs_volume_info volume;
    gs_volume(&volume);
    snprintf(sounds_at, sizeof sounds_at, "/%s/Apps/Games/Bastard Cat/Sounds", volume.name);
}
static void silence(void)
{
    theme_stop();
    gs_sound_quiet();
}

/* =====================================================================
 * The house
 * ===================================================================== */

enum { SOLID = 1, CATONLY = 2 };       /* a cell's furniture: nobody, or only the cat (on it, lifted) */
static u8 cell_flags[GH][GW];
static float cell_lift[GH][GW];        /* how high the cat stands on a CATONLY cell */
static bool wall_w[GH][GW + 1];        /* a wall on the west edge of cell (x, y): between x-1 and x */
static bool wall_n[GH + 1][GW];        /* a wall on the north edge: between y-1 and y */

enum room { KITCHEN, LIVING, STUDY, BATHROOM, BEDROOM };
static const char *const room_names[] = {"KITCHEN", "LIVING ROOM", "STUDY", "BATHROOM", "BEDROOM"};
static enum room room_of(float x, float y)
{
    if (y < 5)
        return x < 5 ? KITCHEN : LIVING;
    return x < 5 ? STUDY : x < 8 ? BATHROOM : BEDROOM;
}

/* Doors: on an edge, x-edge (along y) or y-edge (along x). */
enum { DOOR_KL, DOOR_KS, DOOR_LB, DOOR_LR, DOORS };
static const struct { bool on_x; int x, y; } doors[DOORS] = {
    {true, 5, 2}, {false, 2, 5}, {false, 6, 5}, {false, 11, 5}};
static bool door_shut[DOORS];

struct furniture { int pic; int x0, y0, w, h; u8 flags; float lift; };
static const struct furniture furniture[] = {
    {P_COUNTER, 0, 0, 4, 1, SOLID, 0}, {P_FRIDGE, 4, 0, 1, 1, SOLID, 0}, {P_TV, 6, 0, 2, 1, SOLID, 0},
    {P_COFFEE, 7, 2, 2, 1, SOLID, 0}, {P_PLINTH, 13, 0, 1, 1, SOLID, 0}, {P_SOFA, 6, 3, 3, 1, CATONLY, 9},
    {P_DESK, 0, 5, 1, 2, SOLID, 0}, {P_CHAIR, 1, 6, 1, 1, 0, 0}, {P_SHELF, 2, 9, 2, 1, SOLID, 0},
    {P_TOILET, 5, 5, 1, 1, SOLID, 0}, {P_BATH, 5, 9, 3, 1, SOLID, 0}, {P_BED, 10, 6, 2, 3, CATONLY, 12},
    {P_BEDSIDE, 12, 6, 1, 1, SOLID, 0},
};
enum { FURNITURE = sizeof furniture / sizeof furniture[0], F_SOFA = 5, F_BED = 11, F_TV = 2 };

static void build_house(void)
{
    memset(cell_flags, 0, sizeof cell_flags);
    memset(wall_w, 0, sizeof wall_w);
    memset(wall_n, 0, sizeof wall_n);
    for (int i = 0; i < (int)FURNITURE; i++)
        for (int y = furniture[i].y0; y < furniture[i].y0 + furniture[i].h; y++)
            for (int x = furniture[i].x0; x < furniture[i].x0 + furniture[i].w; x++) {
                cell_flags[y][x] = furniture[i].flags;
                cell_lift[y][x] = furniture[i].lift;
            }
    cell_flags[5][6] = SOLID;          /* the toilet roll */
    for (int y = 0; y < GH; y++) {
        wall_w[y][0] = wall_w[y][GW] = true;
        if (y != 2)
            wall_w[y][5] = true;       /* kitchen and study | living room and bathroom */
        if (y >= 5)
            wall_w[y][8] = true;       /* bathroom | bedroom */
    }
    for (int x = 0; x < GW; x++) {
        wall_n[0][x] = wall_n[GH][x] = true;
        if (x != 2 && x != 6 && x != 11)
            wall_n[5][x] = true;
    }
}
static bool in_house(int x, int y) { return x >= 0 && y >= 0 && x < GW && y < GH; }
/* Can you go from cell a to the cell next to it, b? Walls and shut doors stop you. */
static bool edge_open(int ax, int ay, int bx, int by, bool doors_block)
{
    if (!in_house(bx, by))
        return false;
    if (bx != ax) {
        int ex = bx > ax ? bx : ax;
        if (wall_w[ay][ex])
            return false;
        for (int i = 0; i < DOORS; i++)
            if (doors_block && door_shut[i] && doors[i].on_x && doors[i].x == ex && doors[i].y == ay)
                return false;
    } else if (by != ay) {
        int ey = by > ay ? by : ay;
        if (wall_n[ey][ax])
            return false;
        for (int i = 0; i < DOORS; i++)
            if (doors_block && door_shut[i] && !doors[i].on_x && doors[i].x == ax && doors[i].y == ey)
                return false;
    }
    return true;
}
/* Which door is on the edge between two cells next to each other, or -1. */
static int door_between(int ax, int ay, int bx, int by)
{
    for (int i = 0; i < DOORS; i++) {
        if (doors[i].on_x && ay == by && ay == doors[i].y && (ax > bx ? ax : bx) == doors[i].x && ax != bx)
            return i;
        if (!doors[i].on_x && ax == bx && ax == doors[i].x && (ay > by ? ay : by) == doors[i].y && ay != by)
            return i;
    }
    return -1;
}
/* Can the human see the point (bx, by) from (ax, ay)? Walls and shut doors
 * block the view; furniture doesn't (they're tall). */
static bool line_of_sight(float ax, float ay, float bx, float by)
{
    int cx = (int)floorf(ax), cy = (int)floorf(ay);
    float d = dist(ax, ay, bx, by);
    int steps = (int)(d * 8) + 1;
    for (int i = 1; i <= steps; i++) {
        float t = (float)i / (float)steps;
        int nx = (int)floorf(ax + (bx - ax) * t), ny = (int)floorf(ay + (by - ay) * t);
        if (nx == cx && ny == cy)
            continue;
        if (nx != cx && ny != cy) {    /* through a corner: either way round will do */
            if (!(edge_open(cx, cy, nx, cy, true) && edge_open(nx, cy, nx, ny, true)) &&
                !(edge_open(cx, cy, cx, ny, true) && edge_open(cx, ny, nx, ny, true)))
                return false;
        } else if (!edge_open(cx, cy, nx, ny, true))
            return false;
        cx = nx, cy = ny;
    }
    return true;
}

/* =====================================================================
 * The game's state
 * ===================================================================== */

enum scene { TITLE, INTRO, PLAY, NIGHTFALL, NIGHT, RESULTS };
static enum scene scene;
static float scene_t;                  /* seconds in this scene */
static bool paused;
static float clock_min;                /* minutes since midnight */
static u32 elapsed;                    /* ms, for animation */
static float shake;

/* The score. */
static int chaos, territory, naps, nap_points, blamed, blame_points, acting, strikes, tricks_done;
static float acting_frac;
static bool face_done, garden_ending;

/* ---- The cat ---- */
enum cat_state { C_FREE, C_DOING, C_NAP, C_CARRIED, C_LAPTOP };
static struct {
    float x, y, z;                     /* z: lifted onto the sofa or the bed */
    float vx, vy;
    int face;                          /* 0 +x, 1 +y, 2 -x, 3 -y */
    enum cat_state state;
    int obj;                           /* what it's doing to */
    float progress, still, nap_t, zoomie, hold_h, frightened_window, busted;
    bool moving, running, innocent, eye_contact;
    float anim;
} cat;

/* ---- Things to ruin ---- */
enum obj_kind { O_GLASS, O_VASE, O_PLANT, O_ROLL, O_LAPTOP, O_BOWL, O_SOFA };
struct thing {
    enum obj_kind kind;
    int x, y;                          /* its cell */
    float z;                           /* glasses: how high their table is */
    float hold;                        /* seconds of E */
    int points;
    const char *verb;                  /* shown with [E] */
    bool gone;
};
static struct thing things[] = {
    {O_GLASS, 2, 0, 22, 1.8f, 50, "JUST ONE LITTLE PUSH", false},
    {O_GLASS, 8, 2, 12, 1.8f, 50, "JUST ONE LITTLE PUSH", false},
    {O_GLASS, 12, 6, 12, 1.8f, 50, "THEIR WATER. MY GLASS.", false},
    {O_VASE, 3, 9, 0, 1.8f, 60, "A FRAGILE OBJECT. ON MY SHELF.", false},
    {O_PLANT, 13, 0, 0, 1.2f, 60, "IT LOOKED AT ME FUNNY", false},
    {O_ROLL, 6, 5, 0, 3.5f, 40, "UNROLL. ALL OF IT.", false},
    {O_LAPTOP, 0, 6, 0, 0.8f, 80, "SIT ON THE IMPORTANT CALL", false},
    {O_BOWL, 3, 3, 0, 1.0f, 20, "SCREAM. BOWL IS ONLY 87% FULL.", false},
    {O_SOFA, 8, 3, 0, 2.5f, 30, "SHARPEN CLAWS ON THE SOFA", false},
};
enum { THINGS = sizeof things / sizeof things[0], T_LAPTOP = 6, T_BOWL = 7, T_SOFA = 8 };
static bool sofa_torn;
static float bowl_cooldown, hiss_flash;

/* ---- Mess ---- */
enum { MAX_MESS = 12 };
struct mess { int pic, thing; float x, y; bool found, live; };
static struct mess messes[MAX_MESS];
/* Something falling: a glass or a vase going over. */
struct faller { int pic, thing; float x, y, z, vz, tx, ty; bool live; };
static struct faller fallers[4];
static struct { float x, y, t; bool live; } bursts[4];

/* ---- The human ---- */
enum act { A_KITCHEN, A_DESK, A_CALL, A_SOFA, A_BATH, A_BED };
static const struct { int at; enum act act; float x, y; int face; } schedule[] = {
    {420, A_KITCHEN, 2.5f, 1.5f, 3}, {480, A_DESK, 1.5f, 6.5f, 2}, {600, A_CALL, 1.5f, 6.5f, 2},
    {645, A_DESK, 1.5f, 6.5f, 2}, {750, A_KITCHEN, 2.5f, 1.5f, 3}, {800, A_SOFA, 7.5f, 3.5f, 3},
    {860, A_DESK, 1.5f, 6.5f, 2}, {900, A_CALL, 1.5f, 6.5f, 2}, {945, A_DESK, 1.5f, 6.5f, 2},
    {1000, A_BATH, 6.5f, 7.5f, 1}, {1020, A_SOFA, 7.5f, 3.5f, 3}, {1140, A_KITCHEN, 2.5f, 1.5f, 3},
    {1200, A_SOFA, 7.5f, 3.5f, 3}, {1350, A_BATH, 6.5f, 7.5f, 1}, {1370, A_BED, 12.5f, 7.5f, 1},
};
enum { SCHEDULE = sizeof schedule / sizeof schedule[0] };
enum task { T_ROUTINE, T_INVEST, T_CLEAN, T_CARRY, T_FEED, T_FETCH, T_LETIN };
static struct {
    float x, y;
    int face;
    int act;                           /* which line of the schedule */
    enum task task;
    bool walking, hidden, asleep;
    float t;                           /* seconds into what they're doing */
    float tx, ty;                      /* where they're going */
    int path[GW * GH], plen, pi;
    float susp;                        /* how suspicious, 0 to 1: at 1, caught */
    int mess;                          /* cleaning */
    float say_t;                       /* the speech mark over their head */
    int say_pic;
    float step_t;
    int carry_to_room;
    int meows;
} hu;

/* ---- Intruders ---- */
enum ikind { I_DAVE, I_STARE, I_KING, I_FLIRT, I_MIRROR };
static const char *const intruder_names[] = {"ORANGE DAVE", "THE STARE MERCHANT", "THE GARDEN KING", "THE FLIRT", "AN INTRUDER"};
enum iphase { I_NONE, I_WARN, I_HERE, I_SMUG, I_GONE };
static struct {
    enum ikind kind;
    enum iphase phase;
    int win;
    float t, comfort, stare, rise, visit_t;
    int hits, visits;
    bool visit_hit, mirror_done;
} in;
static float next_intruder;

/* ---- Words on screen ---- */
enum { POPUPS = 8 };
static struct { char text[40]; float x, y, t; u32 colour; } popups[POPUPS];
static char thought[96], thought_next[4][96];
static int thoughts_queued;
static float thought_t, idle_thought_t;
static char label[64], label2[64];

static void say(const char *s)
{
    if (!thought[0] || thought_t > 2.5f) {
        strlcpy(thought, s, sizeof thought);
        thought_t = 0;
    } else if (thoughts_queued < 4)
        strlcpy(thought_next[thoughts_queued++], s, sizeof thought_next[0]);
    idle_thought_t = 0;
}
static void popup(float x, float y, u32 colour, const char *fmt, int n)
{
    for (int i = 0; i < POPUPS; i++)
        if (popups[i].t <= 0) {
            snprintf(popups[i].text, sizeof popups[i].text, fmt, n);
            popups[i].x = x, popups[i].y = y, popups[i].t = 1.6f, popups[i].colour = colour;
            return;
        }
}

/* =====================================================================
 * Drawing: the same on the GPU and with Ink (from Ratbags)
 * ===================================================================== */

static struct {
    bool gpu;
    ink_canvas *c;
    float s;
    int ox, oy;
    float dots;                        /* the window's dots per Ink point: its scale and Text Size (ink_dots) */
    float shx, shy;                    /* the screen shaking */
} d;
static int dot_x(float x) { return d.ox + (int)floorf((x + d.shx) * d.s + 0.5f); }
static int dot_y(float y) { return d.oy + (int)floorf((y + d.shy) * d.s + 0.5f); }
static void fit(int width, int height, float dots)
{
    d.s = (float)width / GAME_W < (float)height / GAME_H ? (float)width / GAME_W : (float)height / GAME_H;
    d.ox = (width - (int)floorf(GAME_W * d.s + 0.5f)) / 2;
    d.oy = (height - (int)floorf(GAME_H * d.s + 0.5f)) / 2;
    d.dots = dots;
    if (shake > 0) {
        d.shx = sinf((float)elapsed * 0.09f) * shake * 3.0f;
        d.shy = cosf((float)elapsed * 0.13f) * shake * 2.0f;
    } else
        d.shx = d.shy = 0;
}
static bool load_pictures(void)
{
    struct gs_volume_info volume;
    char path[240], why[80];
    gs_volume(&volume);
    for (int i = 0; i < LOOKS; i++) {
        snprintf(path, sizeof path, "/%s/Apps/Games/Bastard Cat/Pictures/%s.svg", volume.name, look_names[i]);
        if (!(looks[i].pic = ink_open_picture(path, why, sizeof why))) {
            snprintf(bad_picture, sizeof bad_picture, "PICTURES/%s.SVG", look_names[i]);
            for (char *c = bad_picture; *c; c++)
                if (*c >= 'a' && *c <= 'z')
                    *c -= 32;
            return false;
        }
        ink_picture_size(looks[i].pic, &looks[i].w, &looks[i].h);
    }
    return true;
}
static void let_go(int id)
{
    for (int f = 0; f < 2; f++) {
        if (looks[id].share) {
            if (looks[id].gpic)
                foundry_drop(looks[id].gpic);
            gs_share_drop(looks[id].share);
        } else
            free(looks[id].px[f]);
        looks[id].px[f] = NULL;
        looks[id].kept[f] = false;
        looks[id].share = looks[id].gpic = 0;
    }
}
static void forget_looks(void)
{
    for (int i = 0; i < LOOKS; i++)
        let_go(i);
    foundry_forget_kept();
    if (d.gpu)
        foundry_forget_ink();
}
static u32 *drawn(int id, int flip)
{
    if (drawn_at != d.s) {
        forget_looks();
        drawn_at = d.s;
    }
    if (looks[id].px[flip] || !looks[id].pic)
        return looks[id].px[flip];
    int w = (int)ceilf(looks[id].w * d.s), h = (int)ceilf(looks[id].h * d.s);
    u32 *px;
    if (id >= SMALL) {
        struct gs_share_info info;
        if (flip || gs_share_make((usize)w * (usize)h * 4, &info) < 0)
            return NULL;
        px = (u32 *)info.address;
        memset(px, 0, (usize)w * (usize)h * 4);
        looks[id].share = info.number;
    } else if (!(px = calloc((usize)w * (usize)h, 4)))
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
static void rect(float x, float y, float w, float h, u32 c)
{
    int x0 = dot_x(x), y0 = dot_y(y), x1 = dot_x(x + w), y1 = dot_y(y + h);
    if (x1 <= x0 || y1 <= y0)
        return;
    if (d.gpu)
        foundry_fill(&(struct gs_rect){(u32)x0, (u32)y0, (u32)(x1 - x0), (u32)(y1 - y0)}, 0xff000000u | c);
    else {
        float k = d.dots;
        ink_rect(d.c, (float)x0 / k, (float)y0 / k, (float)(x1 - x0) / k, (float)(y1 - y0) / k, INK_HEX(c));
    }
}
/* Picture id with its top left at (x, y), in game units. */
static void pic(int id, float x, float y, bool flip)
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
            float k = d.dots;
            ink_draw_picture(d.c, looks[id].pic, (float)dot_x(x) / k, (float)dot_y(y) / k,
                             looks[id].w * d.s / k, looks[id].h * d.s / k, 1);
            return;
        }
        for (int j = 0; j < h; j++)
            memcpy(to + (usize)j * row, px + (usize)j * (usize)w, (usize)w * 4);
        foundry_kept_done(&looks[id].k[flip]);
        looks[id].kept[flip] = true;
    }
    int x0 = dot_x(x), y0 = dot_y(y);
    foundry_draw_kept(&looks[id].k[flip], &(struct gs_rect){(u32)x0, (u32)y0, (u32)w, (u32)h}, 1.0f);
}
static void backdrop(int id)
{
    u32 *px = drawn(id, 0);
    if (!px)
        return;
    int w = looks[id].dw, h = looks[id].dh;
    int x = dot_x(0), y = dot_y(0);
    if (!d.gpu) {
        copy_over(px, w, h, x, y, true);
        return;
    }
    if (!looks[id].gpic) {
        int g = foundry_new_picture(looks[id].share, 0, (u32)w, (u32)h, (u32)w * 4, GS_GPU_BGRA, GS_GPU_DRAW_FROM);
        if (g <= 0)
            return;
        if (foundry_upload(g, NULL) != GS_OK) {
            foundry_drop(g);
            return;
        }
        looks[id].gpic = g;
    }
    foundry_picture(looks[id].gpic, NULL, &(struct gs_rect){(u32)x, (u32)y, (u32)w, (u32)h}, 1.0f);
}
static void let_go_of_backdrops(int keep)
{
    for (int i = SMALL; i < LOOKS; i++)
        if (i != keep && looks[i].px[0])
            let_go(i);
}
static void words(float x, float y, const char *s, float size, u32 c)
{
    while (*s) {
        const char *g = game_letter((u8)*s++);
        if (g)
            for (int i = 0; i < 35; i++)
                if (g[i] == '#')
                    rect(x + (float)(i % 5) * size, y + (float)(i / 5) * size, size, size, c);
        x += 6 * size;
    }
}
static float words_w(const char *s, float size) { return (float)strlen(s) * 6 * size - size; }
static void centered(float y, const char *s, float size, u32 c)
{
    words((GAME_W - words_w(s, size)) / 2, y, s, size, c);
}

/* ---- Isometric placing ---- */
static float sx_of(float x, float y) { return OX + (x - y) * HW; }
static float sy_of(float x, float y, float z) { return OY + (x + y) * HH - z; }
/* A picture on a footprint: its left at the footprint's left corner, its
 * bottom at the front corner (sprites.py, `sprite`). */
static void place_foot(int id, float x0, float y0, int w, int h)
{
    pic(id, sx_of(x0, y0) - (float)h * HW, sy_of(x0, y0, 0) + (float)(w + h) * HH - looks[id].h, false);
}
/* A picture standing on a point (sprites.py, `standing`). */
static void place_stand(int id, float x, float y, float z, bool flip)
{
    pic(id, sx_of(x, y) - looks[id].w / 2, sy_of(x, y, z) - (looks[id].h - HH), flip);
}

/* ---- Drawing in order: the painter's way ---- */
enum { MAX_DRAW = 128 };
struct drawable {
    float x0, y0, x1, y1;              /* its box on the floor, in cells */
    int layer;                         /* when boxes overlap: higher goes on top */
    int kind;                          /* 0 foot, 1 stand, 2 wall */
    int id, w, h;
    float px, py, pz;
    bool flip;
};
static struct drawable dl[MAX_DRAW];
static int dn;
static void add(struct drawable it)
{
    if (dn < MAX_DRAW)
        dl[dn++] = it;
}
static void add_foot(int id, int x0, int y0, int w, int h, int layer)
{
    add((struct drawable){(float)x0, (float)y0, (float)(x0 + w), (float)(y0 + h), layer, 0, id, w, h, (float)x0, (float)y0, 0, false});
}
static void add_stand(int id, float x, float y, float z, bool flip, float r, int layer)
{
    add((struct drawable){x - r, y - r, x + r, y + r, layer, 1, id, 0, 0, x, y, z, flip});
}
/* Must a be drawn before b? */
static bool before(const struct drawable *a, const struct drawable *b)
{
    const float e = 0.02f;
    if (a->x1 <= b->x0 + e || a->y1 <= b->y0 + e)
        return true;
    if (b->x1 <= a->x0 + e || b->y1 <= a->y0 + e)
        return false;
    if (a->layer != b->layer)
        return a->layer < b->layer;
    return a->x0 + a->x1 + a->y0 + a->y1 < b->x0 + b->x1 + b->y0 + b->y1;
}
static void draw_list(void)
{
    static bool done[MAX_DRAW];
    memset(done, 0, sizeof done);
    for (int k = 0; k < dn; k++) {
        int pick = -1;
        for (int i = 0; i < dn && pick < 0; i++) {
            if (done[i])
                continue;
            bool free_ = true;
            for (int j = 0; j < dn && free_; j++)
                if (j != i && !done[j] && before(&dl[j], &dl[i]) && !before(&dl[i], &dl[j]))
                    free_ = false;
            if (free_)
                pick = i;
        }
        if (pick < 0) {                /* a loop: the one furthest back goes first */
            float best = 1e9f;
            for (int i = 0; i < dn; i++)
                if (!done[i] && dl[i].x0 + dl[i].y0 < best)
                    best = dl[i].x0 + dl[i].y0, pick = i;
        }
        done[pick] = true;
        struct drawable *it = &dl[pick];
        if (it->kind == 0)
            place_foot(it->id, it->px, it->py, it->w, it->h);
        else if (it->kind == 1)
            place_stand(it->id, it->px, it->py, it->pz, it->flip);
        else
            pic(it->id, sx_of(it->px, it->py) - 16, sy_of(it->px, it->py, 0) - 32, false);
    }
    dn = 0;
}

/* =====================================================================
 * The human's eyes
 * ===================================================================== */

static const float face_dx[4] = {1, 0, -1, 0}, face_dy[4] = {0, 1, 0, -1};
static bool human_sees(float x, float y)
{
    if (hu.hidden || hu.asleep || scene != PLAY)
        return false;
    float dx = x - hu.x, dy = y - hu.y, dd = sqrtf(dx * dx + dy * dy);
    if (dd > 6.5f)
        return false;
    if (dd > 0.9f && (dx * face_dx[hu.face] + dy * face_dy[hu.face]) / dd < 0.62f)
        return false;
    return line_of_sight(hu.x, hu.y, x, y);
}
static bool cat_seen(void)
{
    return cat.state != C_CARRIED && human_sees(cat.x, cat.y);
}

/* =====================================================================
 * The human's feet
 * ===================================================================== */

static bool human_can_stand(int x, int y, int gx, int gy)
{
    if (!in_house(x, y))
        return false;
    if (x == gx && y == gy)
        return true;
    return !(cell_flags[y][x] & (SOLID | CATONLY));
}
/* A path from where the human is to (tx, ty), cell by cell. */
static bool route(float tx, float ty)
{
    int sx = (int)floorf(hu.x), sy = (int)floorf(hu.y), gx = (int)floorf(tx), gy = (int)floorf(ty);
    gx = gx < 0 ? 0 : gx >= GW ? GW - 1 : gx;
    gy = gy < 0 ? 0 : gy >= GH ? GH - 1 : gy;
    int from[GW * GH], queue[GW * GH], head = 0, tail = 0;
    for (int i = 0; i < GW * GH; i++)
        from[i] = -1;
    from[sy * GW + sx] = sy * GW + sx;
    queue[tail++] = sy * GW + sx;
    static const int ds[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    while (head < tail) {
        int p = queue[head++], px = p % GW, py = p / GW;
        if (px == gx && py == gy)
            break;
        for (int k = 0; k < 4; k++) {
            int nx = px + ds[k][0], ny = py + ds[k][1];
            if (!human_can_stand(nx, ny, gx, gy) || from[ny * GW + nx] >= 0 || !edge_open(px, py, nx, ny, false))
                continue;
            from[ny * GW + nx] = p;
            queue[tail++] = ny * GW + nx;
        }
    }
    if (from[gy * GW + gx] < 0)
        return false;
    int rev[GW * GH], n = 0;
    for (int p = gy * GW + gx; p != sy * GW + sx; p = from[p])
        rev[n++] = p;
    hu.plen = n;
    for (int i = 0; i < n; i++)
        hu.path[i] = rev[n - 1 - i];
    hu.pi = 0;
    hu.tx = tx, hu.ty = ty;
    hu.walking = true;
    return true;
}
static void set_task(enum task t, float tx, float ty)
{
    hu.task = t;
    hu.t = 0;
    if (!route(tx, ty)) {
        hu.walking = false;
        hu.tx = hu.x, hu.ty = hu.y;
    }
}
static int current_act(void)
{
    int a = 0;
    for (int i = 0; i < SCHEDULE; i++)
        if (clock_min >= (float)schedule[i].at)
            a = i;
    return a;
}
static bool sitting(void)
{
    enum act a = schedule[hu.act].act;
    return hu.task == T_ROUTINE && !hu.walking && (a == A_DESK || a == A_CALL || a == A_SOFA);
}
static bool on_call(void)
{
    return hu.task == T_ROUTINE && !hu.walking && schedule[hu.act].act == A_CALL;
}
static bool interruptible(void)
{
    if (hu.asleep || hu.hidden || hu.task == T_CARRY || hu.task == T_FETCH)
        return false;
    enum act a = schedule[hu.act].act;
    return !(hu.task == T_ROUTINE && !hu.walking && (a == A_CALL || a == A_BATH));
}
static void human_says(int pic_id, float t)
{
    hu.say_pic = pic_id;
    hu.say_t = t;
}
/* A noise at (x, y): the human comes to look, if they can. */
static void noise(float x, float y, bool loud)
{
    if (scene != PLAY || !interruptible())
        return;
    if (!loud && dist(x, y, hu.x, hu.y) > 5)
        return;
    if (hu.task == T_CLEAN)
        return;
    human_says(P_QUERY, 1.2f);
    play("huh");
    set_task(T_INVEST, x, y);
}

/* =====================================================================
 * Caught
 * ===================================================================== */

static enum room banned_room;
static float banned_t;
static float timeout_t;

static void caught(const char *why)
{
    if (cat.state == C_CARRIED || scene != PLAY)
        return;
    strikes++;
    play("caught");
    shake = 0.6f;
    human_says(P_ANGRY, 2.5f);
    hu.susp = 0;
    cat.state = C_CARRIED;
    cat.innocent = false;
    banned_room = room_of(cat.x, cat.y);
    banned_t = 45;
    char line[96];
    snprintf(line, sizeof line, "%s. CAUGHT %d OF 3.", why, strikes);
    say(line);
    /* Off to the bathroom for a think about what you've done; or, if it
     * was the bathroom, the kitchen. */
    hu.carry_to_room = banned_room == BATHROOM ? KITCHEN : BATHROOM;
    set_task(T_CARRY, hu.carry_to_room == BATHROOM ? 6.5f : 2.5f, hu.carry_to_room == BATHROOM ? 7.5f : 3.5f);
}

/* =====================================================================
 * Things happening
 * ===================================================================== */

static void points(int *bucket, int n, const char *fmt)
{
    *bucket += n;
    popup(sx_of(cat.x, cat.y), sy_of(cat.x, cat.y, cat.z) - 30, 0xffd84a, fmt, n);
    play("ding");
}
static int add_mess(int pic_id, int thing, float x, float y)
{
    for (int i = 0; i < MAX_MESS; i++)
        if (!messes[i].live) {
            messes[i] = (struct mess){pic_id, thing, x, y, false, true};
            return i;
        }
    return -1;
}
static void smash_at(float x, float y)
{
    for (int i = 0; i < 4; i++)
        if (!bursts[i].live) {
            bursts[i].x = x, bursts[i].y = y, bursts[i].t = 0.35f, bursts[i].live = true;
            break;
        }
    shake = 0.5f;
}
/* Where something knocked off cell (x, y) lands: a little toward the cat,
 * on the floor. */
static void landing(int x, int y, float *lx, float *ly)
{
    float cx = (float)x + 0.5f, cy = (float)y + 0.5f;
    float dx = cat.x - cx, dy = cat.y - cy, dd = sqrtf(dx * dx + dy * dy);
    if (dd < 0.01f)
        dd = 1;
    *lx = cx + dx / dd * 0.8f;
    *ly = cy + dy / dd * 0.8f;
}
static void finish_trick(void)
{
    struct thing *t = &things[cat.obj];
    bool seen = cat_seen();
    int mult = seen ? 2 : 1;
    tricks_done++;
    switch (t->kind) {
    case O_GLASS:
    case O_VASE: {
        t->gone = true;
        for (int i = 0; i < 4; i++)
            if (!fallers[i].live) {
                float lx, ly;
                landing(t->x, t->y, &lx, &ly);
                fallers[i] = (struct faller){t->kind == O_GLASS ? P_GLASS_FALL : P_VASE, cat.obj,
                                             (float)t->x + 0.5f, (float)t->y + 0.5f, t->kind == O_GLASS ? t->z : 0, 0, lx, ly, true};
                break;
            }
        say(t->kind == O_GLASS ? (seen ? "EYE CONTACT. MAINTAINED. MAGNIFICENT." : "GRAVITY: STILL WORKING. GOOD.")
                               : "IT WAS ON MY SHELF. IT KNEW THE RISKS.");
        break;
    }
    case O_PLANT: {
        t->gone = true;
        play("crash");
        smash_at(12.6f, 0.9f);
        add_mess(P_MESS_PLANT, cat.obj, 12.5f, 1.0f);
        noise(12.5f, 1.0f, true);
        cat.frightened_window = 1.6f;
        say("WHAT WAS THAT NOISE. I AM SO FRIGHTENED. (PRESS SPACE)");
        break;
    }
    case O_ROLL:
        t->gone = true;
        add_mess(P_MESS_PAPER, cat.obj, 6.5f, 6.5f);
        say("ART.");
        break;
    case O_LAPTOP:
        cat.state = C_LAPTOP;
        cat.x = 0.5f, cat.y = 6.5f, cat.z = 18;
        play("laptop");
        say("I AM ON THE CALL NOW. HELLO, TEAM.");
        human_says(P_ANGRY, 2);
        points(&chaos, t->points, "+%d PRESENTING");
        hu.task = T_FETCH;
        hu.t = 0;
        return;
    case O_BOWL:
        play("scream");
        noise(3.5f, 3.5f, true);
        bowl_cooldown = 25;
        say("FOOD BOWL: ONLY 87% FULL. THIS IS NEGLECT.");
        if (interruptible()) {
            set_task(T_FEED, 2.5f, 3.5f);
            human_says(P_QUERY, 1.5f);
        }
        points(&chaos, t->points, "+%d DRAMA");
        cat.state = C_FREE;
        return;
    case O_SOFA:
        sofa_torn = true;
        add_mess(-1, T_SOFA, 8.5f, 3.5f);
        say("THE SOFA HAD IT COMING.");
        noise(8.5f, 3.5f, false);
        break;
    }
    points(&chaos, t->points * mult, seen ? "+%d EYE CONTACT X2" : "+%d CHAOS");
    if (seen) {
        cat.busted = 0.8f;             /* you have a moment to look innocent */
        hu.susp = 0.85f;
    }
    cat.state = C_FREE;
}

/* The nearest thing the cat can ruin from where it is, or -1. */
static int reachable(void)
{
    int best = -1;
    float bd = 1.0f;
    for (int i = 0; i < THINGS; i++) {
        struct thing *t = &things[i];
        if (t->gone)
            continue;
        if (t->kind == O_LAPTOP && !(on_call() && !hu.hidden))
            continue;
        if (t->kind == O_BOWL && bowl_cooldown > 0)
            continue;
        if (t->kind == O_SOFA && sofa_torn)
            continue;
        if (scene == NIGHT && t->kind == O_LAPTOP)
            continue;
        /* distance from the cat to the thing's cell */
        float nx = clampf(cat.x, (float)t->x, (float)t->x + 1), ny = clampf(cat.y, (float)t->y, (float)t->y + 1);
        float dd = dist(cat.x, cat.y, nx, ny);
        if (t->kind == O_SOFA && cat.z > 0)
            dd = 9;
        if (dd < bd)
            bd = dd, best = i;
    }
    return best;
}
/* A shut door the cat is next to, or -1. */
static int door_near(void)
{
    for (int i = 0; i < DOORS; i++) {
        if (!door_shut[i])
            continue;
        float x = (float)doors[i].x, y = (float)doors[i].y;
        float mx = doors[i].on_x ? x : x + 0.5f, my = doors[i].on_x ? y + 0.5f : y;
        if (dist(cat.x, cat.y, mx, my) < 0.9f)
            return i;
    }
    return -1;
}
static int window_near(void)
{
    for (int i = 0; i < 3; i++)
        if (dist(cat.x, cat.y, window_spot[i][0], window_spot[i][1]) < 1.2f)
            return i;
    return -1;
}

/* ---- Intruders ---- */
static void intruder_gone(bool won, const char *line)
{
    in.phase = I_GONE;
    in.t = 0;
    next_intruder = 45 + frand() * 35;
    if (won) {
        territory += in.kind == I_MIRROR ? 100 : 150;
        popup(sx_of(cat.x, cat.y), sy_of(cat.x, cat.y, 0) - 34, 0x7ae0d0, "+%d TERRITORY", in.kind == I_MIRROR ? 100 : 150);
        play("victory");
        cat.zoomie = 3.5f;
    }
    say(line);
}
static void intruder_start(void)
{
    if (scene == NIGHT) {
        in.kind = I_MIRROR;
        in.mirror_done = true;
    } else
        in.kind = (enum ikind)(rnd() % 4);
    in.win = (int)(rnd() % 3);
    in.phase = I_WARN;
    in.t = in.comfort = in.stare = in.rise = 0;
    in.hits = in.visits = 0;
    in.visit_hit = false;
    in.visit_t = 0;
    play("alert");
    static const char *const warn[] = {"SOMETHING ORANGE MOVED OUTSIDE. OH NO. NOT DAVE.",
                                       "A SILHOUETTE. SITTING. STARING. INTO MY HOUSE.",
                                       "SOMEONE IS STROLLING THROUGH MY GARDEN LIKE THEY OWN IT.",
                                       "WHAT IS THAT. WHY IS IT ROLLING AROUND.",
                                       "A CAT. AT THE WINDOW. AT NIGHT. HE LOOKS... FAMILIAR."};
    say(warn[in.kind]);
}
static void intruder_hit(bool war_cry, bool smack)
{
    if (in.phase != I_HERE || window_near() != in.win)
        return;
    int n = war_cry ? 2 : 1;
    switch (in.kind) {
    case I_FLIRT:
        if (smack) {
            say("SHE LIKED THAT. WHY DID SHE LIKE THAT.");
            human_says(P_HEART, 0);
            return;
        }
        in.hits += n;
        if (in.hits >= 4)
            intruder_gone(true, "DEEPLY CONFUSING. BUT GONE. HISS ANYWAY, ALWAYS.");
        break;
    case I_STARE:
        in.stare = 0;
        say("NO. NEVER BLINK FIRST. JUST STARE.");
        break;
    case I_KING:
        if (!in.visit_hit) {
            in.visit_hit = true;
            in.hits++;
            if (in.hits >= 3)
                intruder_gone(true, "THE KING IS DEAD. LONG LIVE ME.");
            else
                say("HE'S MOVING TO ANOTHER WINDOW. FOLLOW HIM. YELL.");
        }
        break;
    case I_DAVE:
        in.hits += n;
        if (in.hits >= 3)
            intruder_gone(true, "DAVE HAS LEFT. DAVE HAD NO PLAN. NOR DID I. I WON.");
        break;
    case I_MIRROR:
        in.hits += n;
        if (in.hits >= 2)
            intruder_gone(true, "I HAVE DEFEATED HIM. HE WAS VERY HANDSOME.");
        break;
    }
}
static void tick_intruder(float dt)
{
    if (in.phase == I_NONE || in.phase == I_GONE) {
        if (scene == PLAY && cat.state != C_CARRIED && (next_intruder -= dt) <= 0)
            intruder_start();
        if (scene == NIGHT && !in.mirror_done && scene_t > 12 && in.phase != I_WARN)
            intruder_start();
        return;
    }
    in.t += dt;
    if (in.phase == I_WARN) {
        if (in.t > 2.5f) {
            in.phase = I_HERE;
            in.t = 0;
        }
        return;
    }
    in.rise = clampf(in.rise + dt * 2.5f, 0, 1);
    if (in.phase == I_SMUG) {
        if (in.t > 7)
            intruder_gone(false, "THEY HAVE GONE. I WILL NEVER RECOVER.");
        return;
    }
    bool here = window_near() == in.win && cat.state == C_FREE;
    if (in.kind == I_STARE && here && !cat.moving && cat.hold_h <= 0) {
        in.stare += dt / 4.0f;
        if (in.stare >= 1)
            intruder_gone(true, "THEY BLINKED. I DID NOT. I NEVER WILL.");
        return;
    }
    if (in.kind == I_STARE && here)
        in.stare = clampf(in.stare - dt / 2, 0, 1);
    if (in.kind == I_KING) {
        in.visit_t += dt;
        if (in.visit_t > 5.5f) {
            if (!in.visit_hit)
                in.comfort += 0.34f;
            in.visit_t = 0;
            in.visit_hit = false;
            in.win = (in.win + 2) % 3;
            in.rise = 0;
            in.visits++;
        }
    }
    if (in.kind == I_DAVE && in.t > 8 && frand() < dt * 0.06f) {
        intruder_gone(false, "DAVE WANDERED OFF ON HIS OWN. COINCIDENCE? NO.");
        territory += 40;
        return;
    }
    if (!here)
        in.comfort += dt / 22.0f;
    if (in.comfort >= 1) {
        in.phase = I_SMUG;
        in.t = 0;
        territory -= 50;
        play("meow");
        static const char *const smug[] = {"DAVE LIVES HERE NOW. I AM SICK.", "THEY OUT-STARED ME. FROM MY OWN SILL.",
                                           "THE KING HAS CLAIMED MY GARDEN.", "SHE IS STILL ROLLING. ON MY PATH.",
                                           "HE IS STILL THERE. HE IS STILL HANDSOME."};
        say(smug[in.kind]);
    }
}

/* =====================================================================
 * The day
 * ===================================================================== */

static void reset_day(void)
{
    build_house();
    memset(door_shut, 0, sizeof door_shut);
    memset(messes, 0, sizeof messes);
    memset(fallers, 0, sizeof fallers);
    memset(bursts, 0, sizeof bursts);
    memset(popups, 0, sizeof popups);
    for (int i = 0; i < THINGS; i++)
        things[i].gone = false;
    sofa_torn = false;
    chaos = territory = naps = nap_points = blamed = blame_points = acting = strikes = tricks_done = 0;
    acting_frac = 0;
    face_done = garden_ending = false;
    memset(&cat, 0, sizeof cat);
    cat.x = 3.5f, cat.y = 2.5f, cat.face = 0;
    memset(&hu, 0, sizeof hu);
    hu.x = 2.5f, hu.y = 1.5f, hu.face = 3;
    hu.act = 0;
    hu.task = T_ROUTINE;
    clock_min = 420;
    in.phase = I_NONE;
    in.mirror_done = false;
    next_intruder = 35;
    banned_t = timeout_t = 0;
    bowl_cooldown = 0;
    thought[0] = 0;
    thoughts_queued = 0;
    idle_thought_t = 0;
    shake = 0;
}
static void start_night(void)
{
    scene = NIGHTFALL;
    scene_t = 0;
    silence();
    play("jingle-night");
    hu.hidden = true;
    hu.asleep = true;
    hu.task = T_ROUTINE;
    hu.walking = false;
    hu.x = 12.5f, hu.y = 7.5f;
    door_shut[DOOR_LR] = true;
    door_shut[DOOR_LB] = false;
    if (cat.state == C_CARRIED || cat.state == C_LAPTOP || room_of(cat.x, cat.y) == BEDROOM) {
        cat.state = C_FREE;
        cat.x = 8.5f, cat.y = 2.5f, cat.z = 0;
    }
    in.phase = I_NONE;
    strlcpy(label, "11 PM. THE HUMAN IS IN BED.", sizeof label);
    strlcpy(label2, "THEY THINK THEY'RE SAFE.", sizeof label2);
}
static void end_day(void)
{
    scene = RESULTS;
    scene_t = 0;
    silence();
    play("jingle-end");
}

static const char *const idle_lines[5][4] = {
    {"THE COUNTER. FORBIDDEN PARADISE.", "THE FRIDGE HUMS. IT KNOWS THINGS.", "I SMELL HAM. SOMEWHERE. LATENT HAM.",
     "THE BOWL IS FULL. FULL OF DISAPPOINTMENT."},
    {"THE HUMAN HAS PLACED A FRAGILE OBJECT ON MY TABLE AGAIN.", "THE SUN SPOT. MY SUN SPOT.",
     "LIVE LAUGH LOVE. I DO NONE OF THESE.", "THE SOFA. A MOUNTAIN. MY MOUNTAIN."},
    {"THE LAPTOP IS WARM. THE LAPTOP IS FOR ME.", "SO MANY BOOKS. NONE ABOUT ME.",
     "A PICTURE OF A DOG. ON MY WALL. WHY.", "THE CHAIR SPINS. I RESPECT THE CHAIR."},
    {"THE ROLL. IT HANGS THERE. TAUNTING.", "WATER IN A BOWL THEY SIT IN. MADNESS.",
     "A DUCK. IN THE BATH. I WILL DEAL WITH HIM LATER.", "THIS ROOM ECHOES. EXCELLENT FOR SCREAMING."},
    {"THE BED. A PLACE OF POWER.", "4 AM CANNOT COME SOON ENOUGH.", "THEIR PILLOW SMELLS OF FEAR. GOOD.",
     "A GLASS OF WATER. BY THE BED. FOR ME, OBVIOUSLY."}};

static void human_arrived(void)
{
    hu.walking = false;
    hu.t = 0;
    switch (hu.task) {
    case T_ROUTINE: {
        enum act a = schedule[hu.act].act;
        hu.face = schedule[hu.act].face;
        if (a == A_BATH)
            door_shut[DOOR_LB] = true;
        if (a == A_CALL) {
            play("ring");
            say("THE HUMAN IS ON AN IMPORTANT CALL. HOW INTERESTING.");
        }
        if (a == A_BED) {
            hu.hidden = true;
            hu.asleep = true;
        }
        break;
    }
    case T_INVEST:
        break;
    case T_CARRY:
        break;
    default:
        break;
    }
}
static void human_reroute(void)
{
    set_task(T_ROUTINE, schedule[hu.act].x, schedule[hu.act].y);
    if (!hu.walking)
        human_arrived();
}
static void tick_human(float dt)
{
    if (hu.say_t > 0)
        hu.say_t -= dt;
    if (hu.asleep)
        return;
    int a = current_act();
    if (a != hu.act) {
        enum act old = schedule[hu.act].act;
        hu.act = a;
        if (old == A_BATH)
            door_shut[DOOR_LB] = false;
        if (hu.task == T_ROUTINE)
            human_reroute();
    }
    if (hu.walking) {
        if (hu.pi >= hu.plen) {
            float dx = hu.tx - hu.x, dy = hu.ty - hu.y, dd = sqrtf(dx * dx + dy * dy);
            float sp = 2.3f * dt;
            if (dd <= sp) {
                hu.x = hu.tx, hu.y = hu.ty;
                human_arrived();
            } else
                hu.x += dx / dd * sp, hu.y += dy / dd * sp;
        } else {
            int p = hu.path[hu.pi];
            float tx = (float)(p % GW) + 0.5f, ty = (float)(p / GW) + 0.5f;
            int cx = (int)floorf(hu.x), cy = (int)floorf(hu.y);
            int door = door_between(cx, cy, p % GW, p / GW);
            if (door >= 0 && door_shut[door]) {
                door_shut[door] = false;
                play("door");
            }
            float dx = tx - hu.x, dy = ty - hu.y, dd = sqrtf(dx * dx + dy * dy);
            float sp = (hu.task == T_INVEST ? 3.0f : 2.3f) * dt;
            if (fabsf(dx) > fabsf(dy))
                hu.face = dx > 0 ? 0 : 2;
            else if (dd > 0.01f)
                hu.face = dy > 0 ? 1 : 3;
            if (dd <= sp) {
                hu.x = tx, hu.y = ty;
                hu.pi++;
            } else
                hu.x += dx / dd * sp, hu.y += dy / dd * sp;
        }
        if ((hu.step_t -= dt) <= 0) {
            hu.step_t = 0.42f;
            play("step");
        }
        return;
    }
    hu.t += dt;
    switch (hu.task) {
    case T_ROUTINE:
        if (schedule[hu.act].act == A_BED && clock_min >= 1380)
            hu.asleep = true;
        break;
    case T_INVEST:
        if ((int)(hu.t / 0.7f) != (int)((hu.t - dt) / 0.7f))
            hu.face = (hu.face + 1) % 4;
        if (hu.t > 2.6f) {
            for (int i = 0; i < MAX_MESS; i++)
                if (messes[i].live && messes[i].found && messes[i].pic >= 0) {
                    hu.mess = i;
                    set_task(T_CLEAN, messes[i].x, messes[i].y);
                    return;
                }
            human_reroute();
        }
        break;
    case T_CLEAN:
        if (hu.t > 2.4f) {
            struct mess *m = &messes[hu.mess];
            if (m->live) {
                m->live = false;
                if (m->thing >= 0)
                    things[m->thing].gone = false;
                static const char *const sighs[] = {"HUMAN: 'HOW DO THESE KEEP FALLING?'", "HUMAN: 'I MUST HAVE LEFT IT ON THE EDGE.'",
                                                    "HUMAN: 'THIS HOUSE IS HAUNTED.'", "HUMAN: 'NOT AGAIN.'"};
                say(sighs[rnd() % 4]);
            }
            for (int i = 0; i < MAX_MESS; i++)
                if (messes[i].live && messes[i].found && messes[i].pic >= 0) {
                    hu.mess = i;
                    set_task(T_CLEAN, messes[i].x, messes[i].y);
                    return;
                }
            human_reroute();
        }
        break;
    case T_CARRY:
        if (hu.t > 0.5f) {
            cat.state = C_FREE;
            cat.x = hu.x + (hu.carry_to_room == BATHROOM ? 0 : 0.6f);
            cat.y = hu.y + (hu.carry_to_room == BATHROOM ? -0.6f : 0);
            cat.z = 0;
            if (hu.carry_to_room == BATHROOM) {
                set_task(T_ROUTINE, 6.5f, 3.5f);   /* out, and the door shut behind */
                hu.task = T_LETIN;
                timeout_t = 12;
            } else
                human_reroute();
            if (strikes >= 3) {
                garden_ending = true;
                strlcpy(label, "THE HUMAN HAS HAD ENOUGH.", sizeof label);
                strlcpy(label2, "YOU ARE SPENDING THE NIGHT IN THE GARDEN.", sizeof label2);
                scene = NIGHTFALL;
                scene_t = 0;
                silence();
                play("jingle-night");
            }
        }
        break;
    case T_LETIN:                      /* they've left the cat in the bathroom: shut the door */
        door_shut[DOOR_LB] = true;
        play("door");
        human_reroute();
        break;
    case T_FEED:
        if (hu.t > 2.0f) {
            say("HUMAN: 'IT'S ALREADY FULL! ...FINE.' VICTORY.");
            points(&chaos, 25, "+%d MANIPULATION");
            human_reroute();
        }
        break;
    case T_FETCH:
        /* the cat's on the laptop: walk round, pick it up, and put it on the floor */
        if (hu.t > 1.8f) {
            cat.state = C_FREE;
            cat.x = 1.5f, cat.y = 8.0f, cat.z = 0;
            say("HUMAN: 'SORRY, THE CAT...' THE TEAM LOVED ME.");
            human_reroute();
        }
        break;
    }
}

/* The human can see a mess they hadn't seen: blame. */
static void tick_messes(void)
{
    for (int i = 0; i < MAX_MESS; i++) {
        struct mess *m = &messes[i];
        if (!m->live || m->found || !human_sees(m->x, m->y))
            continue;
        m->found = true;
        bool near = dist(cat.x, cat.y, m->x, m->y) < 2.8f && cat_seen();
        if (near && !cat.innocent && cat.state != C_NAP) {
            caught("CAUGHT RED-PAWED");
            return;
        }
        if (near) {
            acting += 40;
            popup(sx_of(cat.x, cat.y), sy_of(cat.x, cat.y, 0) - 30, 0xf98ba9, "+%d THEY BOUGHT IT", 40);
            say("HUMAN: 'NOT YOU, SWEETIE. YOU'RE AN ANGEL.' I AM.");
        } else {
            static const char *const lines[] = {"THEY THINK IT WAS THEIR FAULT. IT WAS. FOR OWNING THINGS.",
                                                "HUMAN: 'DID I DO THAT?' YES. YES YOU DID.",
                                                "THEY BLAME THE WIND. I AM THE WIND."};
            say(lines[rnd() % 3]);
        }
        blamed++;
        blame_points += 25;
        play("ding");
        if (interruptible() && hu.task != T_CLEAN && m->pic >= 0) {
            hu.mess = i;
            set_task(T_CLEAN, m->x, m->y);
        }
    }
}

/* ---- The cat ---- */
static bool cat_cell_ok(int x, int y) { return in_house(x, y) && !(cell_flags[y][x] & SOLID); }
static void cat_move_axis(float *p, float other, float delta, bool along_x)
{
    const float R = 0.24f;
    if (delta == 0)
        return;
    float np = *p + delta, probe = np + (delta > 0 ? R : -R);
    int c0 = (int)floorf(*p + (delta > 0 ? R : -R) * 0.999f), c1 = (int)floorf(probe);
    if (c1 != c0) {
        for (int k = -1; k <= 1; k += 2) {
            int o = (int)floorf(other + (float)k * (R - 0.02f));
            int ax = along_x ? c0 : o, ay = along_x ? o : c0, bx = along_x ? c1 : o, by = along_x ? o : c1;
            if (!cat_cell_ok(bx, by) || !edge_open(ax, ay, bx, by, true)) {
                *p = delta > 0 ? (float)c1 - R - 0.001f : (float)c0 + R + 0.001f;
                return;
            }
        }
    }
    *p = np;
}
static void cat_room_check(void)
{
    if (banned_t > 0 && room_of(cat.x, cat.y) == banned_room && cat_seen() && !cat.innocent)
        caught("BANISHED MEANS BANISHED");
}
static void tick_cat(float dt)
{
    cat.anim += dt;
    if (hiss_flash > 0)
        hiss_flash -= dt;
    if (cat.busted > 0) {
        cat.busted -= dt;
        if (cat.innocent) {
            cat.busted = 0;
            hu.susp = 0.3f;
            acting += 50;
            popup(sx_of(cat.x, cat.y), sy_of(cat.x, cat.y, 0) - 40, 0xf98ba9, "+%d THEY BOUGHT IT", 50);
            say("HUMAN: '...DID IT JUST FALL?' YES. IT FELL. AT ME.");
        } else if (cat.busted <= 0)
            caught("CAUGHT IN THE ACT");
    }
    if (cat.frightened_window > 0) {
        cat.frightened_window -= dt;
        if (cat.innocent) {
            cat.frightened_window = 0;
            points(&acting, 60, "+%d ACTED FRIGHTENED");
        }
    }
    if (cat.state == C_CARRIED) {
        cat.x = hu.x, cat.y = hu.y;
        return;
    }
    if (cat.state == C_LAPTOP)
        return;
    bool held_e = tb_key_held(0x08), held_space = tb_key_held(GS_USB_SPACE), held_h = tb_key_held(0x0b);
    bool shift = tb_key_held(GS_USB_LEFT_SHIFT) || tb_key_held(GS_USB_RIGHT_SHIFT);
    float ix = 0, iy = 0;
    if (tb_key_held(GS_USB_UP_ARROW) || tb_key_held(0x1a)) ix -= 1, iy -= 1;
    if (tb_key_held(GS_USB_DOWN_ARROW) || tb_key_held(0x16)) ix += 1, iy += 1;
    if (tb_key_held(GS_USB_LEFT_ARROW) || tb_key_held(0x04)) ix -= 1, iy += 1;
    if (tb_key_held(GS_USB_RIGHT_ARROW) || tb_key_held(0x07)) ix += 1, iy -= 1;

    cat.innocent = held_space && cat.state != C_NAP;
    if (cat.state == C_NAP) {
        cat.nap_t += dt;
        if (ix || iy || held_e || held_h) {
            cat.state = C_FREE;
            say("I WAS NOT ASLEEP. I WAS RESTING MY EYES. FOR AN HOUR.");
        }
        return;
    }
    /* War cry: H held. */
    if (held_h && cat.state == C_FREE) {
        float before_h = cat.hold_h;
        cat.hold_h += dt;
        if (before_h < 0.8f && cat.hold_h >= 0.8f) {
            play("warcry");
            shake = 0.4f;
            noise(cat.x, cat.y, true);
            intruder_hit(true, false);
        }
    } else
        cat.hold_h = 0;

    if (cat.state == C_DOING) {
        if (!held_e || cat.innocent) {
            cat.state = C_FREE;
            cat.progress = 0;
        } else {
            struct thing *t = &things[cat.obj];
            cat.progress += dt / t->hold;
            if (t->kind == O_ROLL && (int)(cat.progress * 6) != (int)((cat.progress - dt / t->hold) * 6))
                play("unroll");
            if (t->kind == O_SOFA && (int)(cat.progress * 5) != (int)((cat.progress - dt / t->hold) * 5))
                play("scratch");
            if (cat_seen() && t->kind != O_LAPTOP && t->kind != O_BOWL)
                hu.susp += dt * 1.4f;
            if (cat.progress >= 1)
                finish_trick();
        }
        cat.moving = false;
        return;
    }
    if (cat.innocent) {
        cat.moving = false;
        cat.still += dt;
        if (cat_seen()) {
            acting_frac += dt * 10;
            while (acting_frac >= 1) {
                acting++;
                acting_frac -= 1;
            }
        }
        return;
    }
    if (held_e && cat.state == C_FREE) {
        int w = window_near();
        if (in.phase == I_HERE && w == in.win) {
            /* E at a window is a smack, handled on the key press */
        } else {
            int t = reachable();
            if (t >= 0) {
                cat.state = C_DOING;
                cat.obj = t;
                cat.progress = 0;
                struct thing *th = &things[t];
                float dx = (float)th->x + 0.5f - cat.x, dy = (float)th->y + 0.5f - cat.y;
                if (fabsf(fabsf(dx) - fabsf(dy)) < 0.2f)
                    cat.face = dx > 0 ? 0 : 1;
                else if (fabsf(dx) > fabsf(dy))
                    cat.face = dx > 0 ? 0 : 2;
                else
                    cat.face = dy > 0 ? 1 : 3;
                return;
            }
        }
    }
    float len = sqrtf(ix * ix + iy * iy);
    cat.moving = len > 0;
    cat.running = shift || cat.zoomie > 0;
    if (cat.zoomie > 0)
        cat.zoomie -= dt;
    if (cat.moving) {
        cat.still = 0;
        float sp = (cat.zoomie > 0 ? 7.0f : shift ? 5.4f : 3.0f) * dt / len;
        float dx = ix * sp, dy = iy * sp;
        cat_move_axis(&cat.x, cat.y, dx, true);
        cat_move_axis(&cat.y, cat.x, dy, false);
        if (fabsf(fabsf(ix) - fabsf(iy)) < 0.1f)
            cat.face = ix > 0 ? 0 : 1;
        else if (fabsf(ix) > fabsf(iy))
            cat.face = ix > 0 ? 0 : 2;
        else
            cat.face = iy > 0 ? 1 : 3;
    } else
        cat.still += dt;
    int cx = (int)floorf(cat.x), cy = (int)floorf(cat.y);
    float want = in_house(cx, cy) && (cell_flags[cy][cx] & CATONLY) ? cell_lift[cy][cx] : 0;
    cat.z += clampf(want - cat.z, -dt * 60, dt * 60);
    /* The 4 a.m. face sprint. */
    if (scene == NIGHT && !face_done && cat.running && cat.moving && (cx == 10 || cx == 11) && cy == 6) {
        face_done = true;
        play("scream");
        shake = 0.8f;
        points(&chaos, 150, "+%d 4 A.M. FACE SPRINT");
        say("HUMAN: 'AAARGH! IT'S FOUR IN THE MORNING!' YES. IT IS.");
        scene_t = 0;
    }
}

static void tick_suspicion(float dt)
{
    if (cat.state == C_CARRIED || cat.state == C_LAPTOP || scene != PLAY)
        return;
    bool seen = cat_seen();
    if (seen && cat.state != C_DOING) {
        if (cat.innocent || cat.state == C_NAP)
            hu.susp -= dt * 0.8f;
        else
            hu.susp -= dt * 0.25f;
    } else if (!seen)
        hu.susp -= dt * 0.5f;
    hu.susp = clampf(hu.susp, 0, 1.2f);
    if (hu.susp >= 1 && cat.busted <= 0)
        caught("CAUGHT IN THE ACT");
    cat_room_check();
}

static void tick_fallers(float dt)
{
    for (int i = 0; i < 4; i++) {
        struct faller *f = &fallers[i];
        if (!f->live)
            continue;
        f->vz -= 260 * dt;
        f->z += f->vz * dt;
        f->x += (f->tx - f->x) * clampf(dt * 6, 0, 1);
        f->y += (f->ty - f->y) * clampf(dt * 6, 0, 1);
        if (f->z <= 0) {
            f->live = false;
            play("smash");
            smash_at(f->tx, f->ty);
            add_mess(P_MESS_GLASS, f->thing, f->tx, f->ty);
            noise(f->tx, f->ty, true);
            if (!cat_seen())
                cat.frightened_window = 1.5f;
        }
    }
    for (int i = 0; i < 4; i++)
        if (bursts[i].live && (bursts[i].t -= dt) <= 0)
            bursts[i].live = false;
}

static void tick_play(float dt)
{
    float rate = cat.state == C_NAP ? 7.0f : 1.0f;
    if (scene == PLAY)
        clock_min += dt * rate / 0.42f;
    else
        clock_min += dt * rate / 0.5f;
    if (cat.state == C_NAP && (int)(cat.nap_t / 6) != (int)((cat.nap_t - dt) / 6)) {
        int cx = (int)floorf(cat.x), cy = (int)floorf(cat.y);
        bool luxury = (cell_flags[cy][cx] & CATONLY) || (cx >= 9 && cx <= 12 && cy <= 2 && scene == PLAY && clock_min < 1080);
        naps++;
        nap_points += luxury ? 60 : 30;
        popup(sx_of(cat.x, cat.y), sy_of(cat.x, cat.y, cat.z) - 24, 0xc9c9ff, luxury ? "+%d LUXURY NAP" : "+%d NAP", luxury ? 60 : 30);
    }
    if (banned_t > 0)
        banned_t -= dt;
    if (timeout_t > 0 && (timeout_t -= dt) <= 0 && door_shut[DOOR_LB] && schedule[hu.act].act != A_BATH) {
        door_shut[DOOR_LB] = false;
        play("door");
        say("THE DOOR. IT OPENS. THEY COULDN'T LIVE WITHOUT ME.");
    }
    if (bowl_cooldown > 0)
        bowl_cooldown -= dt;
    tick_human(dt);
    tick_cat(dt);
    tick_fallers(dt);
    tick_messes();
    tick_suspicion(dt);
    tick_intruder(dt);
    if (scene == PLAY && clock_min >= 1380 && cat.state != C_CARRIED)
        start_night();
    if (scene == NIGHT && ((face_done && scene_t > 3.5f) || clock_min >= 330))
        end_day();
    /* the next thought */
    thought_t += dt;
    if (thought_t > 3.5f && thoughts_queued) {
        strlcpy(thought, thought_next[0], sizeof thought);
        for (int i = 1; i < thoughts_queued; i++)
            strlcpy(thought_next[i - 1], thought_next[i], sizeof thought_next[0]);
        thoughts_queued--;
        thought_t = 0;
    }
    if ((idle_thought_t += dt) > 16 && cat.state == C_FREE) {
        say(idle_lines[room_of(cat.x, cat.y)][rnd() % 4]);
    }
}

static void tick(float dt)
{
    elapsed += (u32)(dt * 1000);
    scene_t += dt;
    if (shake > 0)
        shake -= dt;
    for (int i = 0; i < POPUPS; i++)
        if (popups[i].t > 0) {
            popups[i].t -= dt;
            popups[i].y -= dt * 14;
        }
    switch (scene) {
    case TITLE:
        break;
    case INTRO:
        if (scene_t > 3.2f) {
            scene = PLAY;
            scene_t = 0;
            say("A NEW DAY. THE HUMAN HAS PLACED FRAGILE OBJECTS EVERYWHERE. AGAIN.");
        }
        break;
    case NIGHTFALL:
        if (scene_t > 4.0f) {
            if (garden_ending) {
                end_day();
                return;
            }
            scene = NIGHT;
            scene_t = 0;
            clock_min = 240;
            cat.state = C_FREE;
            say("4:00 AM. THE HOUSE SLEEPS. THE HUMAN'S FACE IS UNGUARDED.");
            say("(RUN ACROSS THE PILLOWS. HOLD SHIFT.)");
        }
        break;
    case PLAY:
    case NIGHT:
        tick_play(dt);
        break;
    case RESULTS:
        break;
    }
}

/* =====================================================================
 * Drawing the scenes
 * ===================================================================== */

static int time_of_day(void)
{
    if (scene == NIGHT || scene == NIGHTFALL)
        return 2;
    return clock_min >= 1050 ? 1 : 0;
}
static int cat_picture(bool *flip)
{
    bool back = cat.face >= 2;
    *flip = cat.face == 1 || cat.face == 2;
    int step = (int)(cat.anim * (cat.running ? 12 : 7)) % 2;
    if (cat.state == C_NAP)
        return P_CAT_SLEEP;
    if (cat.state == C_LAPTOP)
        return P_CAT_SIT;
    if (cat.innocent)
        return P_CAT_INNOCENT;
    if (cat.hold_h > 0 || hiss_flash > 0)
        return P_CAT_HISS;
    if (cat.state == C_DOING) {
        switch (things[cat.obj].kind) {
        case O_BOWL: return P_CAT_SCREAM;
        case O_SOFA: return P_CAT_SCRATCH;
        case O_ROLL: return step ? P_CAT_PUSH : P_CAT_SIT;
        default: return P_CAT_PUSH;
        }
    }
    if (cat.moving) {
        if (cat.running)
            return back ? P_CATB_RUN : (step ? P_CAT_RUN : P_CAT_WALK1);
        return back ? (step ? P_CATB_WALK1 : P_CATB_WALK2) : (step ? P_CAT_WALK1 : P_CAT_WALK2);
    }
    if (in.phase == I_HERE && window_near() == in.win && in.kind == I_STARE)
        return P_CAT_STARE;
    if (cat.still > 2.5f)
        return P_CAT_SIT;
    return back ? P_CATB : P_CAT;
}
static void draw_house_layer(void)
{
    int tod = time_of_day();
    backdrop(P_HOUSE + tod);
    /* the intruder, behind the wall round its window */
    if ((in.phase == I_HERE || in.phase == I_SMUG) && in.kind <= I_MIRROR) {
        int w = in.win;
        float t = (windows[w].a + windows[w].b) / 2;
        float bob = sinf((float)elapsed * 0.004f) * 1.2f;
        float sink = (1 - in.rise) * 26;
        if (in.kind == I_FLIRT)
            bob = sinf((float)elapsed * 0.008f) * 3;
        float sx = windows[w].wall == 'x' ? OX - t * HW : OX + t * HW;
        float sy = OY + t * HH - (WIN_LO - 14 + bob) + sink;
        pic(P_DAVE + in.kind, sx - looks[P_DAVE + in.kind].w / 2, sy - (looks[P_DAVE + in.kind].h - 8), windows[w].wall == 'y');
    }
    for (int k = 0; k < 3; k++) {
        float a = windows[k].a - PANE_MARGIN, b = windows[k].b + PANE_MARGIN;
        float xs[2], ys[4];
        if (windows[k].wall == 'x')
            xs[0] = OX - b * HW, xs[1] = OX - a * HW;
        else
            xs[0] = OX + a * HW, xs[1] = OX + b * HW;
        ys[0] = OY + a * HH - WALL, ys[1] = OY + b * HH - WALL;
        float x0 = floorf(xs[0]), y0 = floorf(ys[0] < ys[1] ? ys[0] : ys[1]);
        pic(P_PANE + k * 3 + tod, x0, y0, false);
    }
    if (in.phase == I_WARN && (elapsed / 200) % 2) {
        int w = in.win;
        float t = (windows[w].a + windows[w].b) / 2;
        float sx = windows[w].wall == 'x' ? OX - t * HW : OX + t * HW;
        pic(P_ALERT, sx - 16, OY + t * HH - WIN_HI - 18, false);
    }
}
static void draw_world(void)
{
    draw_house_layer();
    /* what the human can see */
    if (scene == PLAY && !hu.hidden && !hu.asleep)
        for (int y = 0; y < GH; y++)
            for (int x = 0; x < GW; x++)
                if (human_sees((float)x + 0.5f, (float)y + 0.5f))
                    pic(P_SEEN, sx_of((float)x + 0.5f, (float)y + 0.5f) - 16, sy_of((float)x + 0.5f, (float)y + 0.5f, 0) - 8, false);
    /* furniture */
    for (int i = 0; i < (int)FURNITURE; i++) {
        const struct furniture *f = &furniture[i];
        int id = f->pic;
        if (i == F_SOFA && sofa_torn)
            id = P_SOFA_TORN;
        if (i == F_BED && hu.asleep)
            id = P_BED_SLEEP;
        if (i == F_TV && sitting() && schedule[hu.act].act == A_SOFA)
            id = P_TV_ON;
        add_foot(id, f->x0, f->y0, f->w, f->h, 0);
    }
    /* inside walls and doors */
    for (int y = 0; y < GH; y++)
        for (int x = 1; x < GW; x++)
            if (wall_w[y][x])
                add((struct drawable){(float)x, (float)y, (float)x, (float)y + 1, 0, 2, P_WALL_Y, 0, 0, (float)x, (float)y, 0, false});
    for (int y = 1; y < GH; y++)
        for (int x = 0; x < GW; x++)
            if (wall_n[y][x])
                add((struct drawable){(float)x, (float)y, (float)x + 1, (float)y, 0, 2, P_WALL_X, 0, 0, (float)x, (float)y, 0, false});
    for (int i = 0; i < DOORS; i++)
        if (door_shut[i]) {
            float x = (float)doors[i].x, y = (float)doors[i].y;
            add((struct drawable){x, y, doors[i].on_x ? x : x + 1, doors[i].on_x ? y + 1 : y, 0, 2,
                                  doors[i].on_x ? P_DOOR_Y : P_DOOR_X, 0, 0, x, y, 0, false});
        }
    /* things */
    for (int i = 0; i < THINGS; i++) {
        struct thing *t = &things[i];
        float wob = 0;
        if (cat.state == C_DOING && cat.obj == i)
            wob = cat.progress * 0.35f + sinf((float)elapsed * 0.03f) * 0.03f;
        switch (t->kind) {
        case O_GLASS:
            if (!t->gone) {
                float gx = (float)t->x + 0.5f, gy = (float)t->y + 0.5f;
                float dx = cat.x - gx, dy = cat.y - gy, dd = sqrtf(dx * dx + dy * dy);
                if (dd > 0.01f)
                    gx += dx / dd * wob, gy += dy / dd * wob;
                add_stand(P_GLASS, gx, gy, t->z, false, 0.2f, 2);
                dl[dn - 1].x0 = (float)t->x, dl[dn - 1].x1 = (float)t->x + 1;
                dl[dn - 1].y0 = (float)t->y, dl[dn - 1].y1 = (float)t->y + 1;
            }
            break;
        case O_VASE:
            if (!t->gone)
                add_foot(P_VASE, t->x, t->y, 1, 1, 2);
            break;
        case O_PLANT:
            if (!t->gone)
                add_foot(P_PLANT, t->x, t->y, 1, 1, 2);
            break;
        case O_ROLL:
            add_foot(P_ROLL, t->x, t->y, 1, 1, 1);
            break;
        case O_LAPTOP:
            add_foot(on_call() ? P_LAPTOP_CALL : P_LAPTOP, t->x, t->y, 1, 1, 2);
            break;
        case O_BOWL:
            add_foot(P_BOWL, t->x, t->y, 1, 1, -1);
            break;
        default:
            break;
        }
    }
    for (int i = 0; i < MAX_MESS; i++)
        if (messes[i].live && messes[i].pic >= 0) {
            if (messes[i].pic == P_MESS_PAPER)
                add_foot(P_MESS_PAPER, 6, 5, 1, 3, -2);
            else if (messes[i].pic == P_MESS_PLANT)
                add_foot(P_MESS_PLANT, 12, 0, 1, 1, 3);
            else
                add_stand(messes[i].pic, messes[i].x, messes[i].y, 0, false, 0.3f, -2);
        }
    for (int i = 0; i < 4; i++)
        if (fallers[i].live)
            add_stand(fallers[i].pic == P_VASE ? P_GLASS_FALL : P_GLASS_FALL, fallers[i].x, fallers[i].y, fallers[i].z, false, 0.2f, 4);
    /* the human */
    if (!hu.hidden) {
        bool back = hu.face >= 2, flip = hu.face == 1 || hu.face == 2;
        int step = (int)(hu.x * 3 + hu.y * 3) % 2;
        int id;
        if (hu.task == T_CARRY && cat.state == C_CARRIED)
            id = back ? P_HUMANB_CARRY : P_HUMAN_CARRY;
        else if (hu.walking)
            id = back ? (step ? P_HUMANB_WALK1 : P_HUMANB_WALK2) : (step ? P_HUMAN_WALK1 : P_HUMAN_WALK2);
        else if (hu.task == T_CLEAN || hu.task == T_FEED)
            id = P_HUMAN_CROUCH;
        else if (sitting())
            id = back ? P_HUMANB_SIT : P_HUMAN_SIT;
        else
            id = back ? P_HUMANB : P_HUMAN;
        float lift = sitting() && schedule[hu.act].act == A_SOFA ? 4 : 0;
        add_stand(id, hu.x, hu.y, lift, flip, 0.3f, 5);
    }
    /* the cat */
    if (cat.state != C_CARRIED) {
        bool flip;
        int id = cat_picture(&flip);
        add_stand(id, cat.x, cat.y, cat.z, flip, 0.25f, cat.z > 0 || cat.state == C_LAPTOP ? 6 : 4);
    }
    draw_list();
    /* over everything in the house */
    for (int i = 0; i < 4; i++)
        if (bursts[i].live)
            place_stand(P_BURST, bursts[i].x, bursts[i].y, 2, (elapsed / 60) % 2);
    if (cat.state != C_CARRIED) {
        float cx = sx_of(cat.x, cat.y), cy = sy_of(cat.x, cat.y, cat.z);
        if (cat.innocent)
            place_stand(P_HALO, cat.x, cat.y, cat.z + 26, false);
        if (cat.state == C_NAP)
            place_stand(P_ZZZ, cat.x + 0.2f, cat.y - 0.2f, cat.z + 6 + (float)((elapsed / 300) % 3), false);
        if (cat.state == C_DOING) {
            rect(cx - 12, cy - 34, 24, 4, 0x0b0b16);
            rect(cx - 11, cy - 33, 22 * clampf(cat.progress, 0, 1), 2, 0xf98ba9);
        }
        if (cat.zoomie > 0 && cat.moving)
            for (int i = 0; i < 4; i++)
                rect(cx - 10 + (float)((elapsed / 40 + (u32)i * 7) % 20), cy - 4 - (float)(i * 3), 1.5f, 1.5f, 0xfff4a0);
        if (in.phase == I_HERE && in.kind == I_STARE && window_near() == in.win) {
            rect(cx - 12, cy - 34, 24, 4, 0x0b0b16);
            rect(cx - 11, cy - 33, 22 * clampf(in.stare, 0, 1), 2, 0x7ae0d0);
        }
    }
    if (!hu.hidden) {
        float hx = sx_of(hu.x, hu.y), hy = sy_of(hu.x, hu.y, 0) - 72;
        if (hu.say_t > 0)
            pic(hu.say_pic, hx - 16, hy - 26, false);
        else if (hu.susp > 0.05f && scene == PLAY) {
            pic(P_QUERY, hx - 16, hy - 26, false);
            rect(hx - 10, hy + 1, 20, 3, 0x0b0b16);
            rect(hx - 9, hy + 1.5f, 18 * clampf(hu.susp, 0, 1), 2, hu.susp > 0.6f ? 0xff5a5a : 0xffd84a);
        }
    }
    /* the intruder's comfort */
    if (in.phase == I_HERE) {
        int w = in.win;
        float t = (windows[w].a + windows[w].b) / 2;
        float sx = windows[w].wall == 'x' ? OX - t * HW : OX + t * HW;
        float sy = OY + t * HH - WIN_HI - 8;
        rect(sx - 14, sy, 28, 4, 0x0b0b16);
        rect(sx - 13, sy + 1, 26 * clampf(in.comfort, 0, 1), 2, 0xff8a5a);
    }
    for (int i = 0; i < POPUPS; i++)
        if (popups[i].t > 0) {
            float w = words_w(popups[i].text, 1);
            rect(popups[i].x - w / 2 - 2, popups[i].y - 2, w + 4, 11, 0x0b0b16);
            words(popups[i].x - w / 2, popups[i].y, popups[i].text, 1, popups[i].colour);
        }
}
/* What the cat could do right now: shown over it. */
static void draw_prompt(void)
{
    if (cat.state != C_FREE || scene == NIGHTFALL)
        return;
    char p[64] = "";
    int w = window_near();
    if ((in.phase == I_HERE) && w == in.win) {
        if (in.kind == I_STARE)
            strlcpy(p, "DON'T MOVE. DON'T BLINK. STARE.", sizeof p);
        else if (in.kind == I_FLIRT)
            strlcpy(p, "[H] HISS ANYWAY", sizeof p);
        else
            strlcpy(p, "[H] HISS  [E] SMACK GLASS  HOLD H: WAR CRY", sizeof p);
    } else if (cat.frightened_window > 0) {
        strlcpy(p, "[SPACE] ACT FRIGHTENED!", sizeof p);
    } else if (cat.busted > 0) {
        strlcpy(p, "[SPACE] LOOK INNOCENT! NOW!", sizeof p);
    } else {
        int t = reachable();
        if (t >= 0)
            snprintf(p, sizeof p, "[E] %s", things[t].verb);
        else if (door_near() >= 0)
            strlcpy(p, "[E] DEMAND THE DOOR", sizeof p);
    }
    if (!p[0])
        return;
    float cx = sx_of(cat.x, cat.y), cy = sy_of(cat.x, cat.y, cat.z) - 44;
    float tw = words_w(p, 1);
    float x = clampf(cx - tw / 2, 4, GAME_W - tw - 4);
    rect(x - 3, cy - 3, tw + 6, 13, 0xf98ba9);
    rect(x - 2, cy - 2, tw + 4, 11, 0x191c31);
    words(x, cy, p, 1, 0xf5f3ff);
}
static void draw_hud(void)
{
    rect(0, 0, GAME_W, 14, 0x191c31);
    int h = (int)(clock_min / 60) % 24, m = (int)clock_min % 60;
    char s[64];
    snprintf(s, sizeof s, "%02d:%02d %s  %s", h % 12 ? h % 12 : 12, m, h < 12 ? "AM" : "PM", room_names[room_of(cat.x, cat.y)]);
    words(6, 4, s, 1, 0xb9f4ed);
    int total = chaos + territory + nap_points + blame_points + acting;
    snprintf(s, sizeof s, "%d PTS", total);
    words(GAME_W - 6 - words_w(s, 1), 4, s, 1, 0xe1d9fd);
    if (strikes) {
        snprintf(s, sizeof s, "CAUGHT %d/3", strikes);
        words(GAME_W / 2 - words_w(s, 1) / 2, 4, s, 1, 0xf98ba9);
    } else if (scene == PLAY && on_call())
        words(GAME_W / 2 - words_w("HUMAN ON A CALL", 1) / 2, 4, "HUMAN ON A CALL", 1, 0xffd84a);
    if (banned_t > 0 && scene == PLAY) {
        snprintf(s, sizeof s, "BANISHED FROM THE %s %d", room_names[banned_room], (int)banned_t);
        words(GAME_W - 6 - words_w(s, 1), 17, s, 1, 0xf98ba9);
    }
    if (in.phase == I_WARN || in.phase == I_HERE) {
        snprintf(s, sizeof s, "INTRUDER: %s", intruder_names[in.kind]);
        words(6, 17, s, 1, (elapsed / 250) % 2 ? 0xff8a5a : 0xffd84a);
    }
    rect(0, GAME_H - 16, GAME_W, 16, 0x191c31);
    rect(4, GAME_H - 12, 2, 9, 0xf98ba9);
    if (thought[0]) {
        char shown[96];
        int n = (int)(thought_t * 45);
        int len = (int)strlen(thought);
        if (n > len)
            n = len;
        memcpy(shown, thought, (usize)n);
        shown[n] = 0;
        words(11, GAME_H - 11, shown, 1, 0xf5f3ff);
    }
}
static void draw_label(const char *a, const char *b)
{
    float w = words_w(a, 2);
    float wb = b ? words_w(b, 1) : 0;
    if (wb > w)
        w = wb;
    rect((GAME_W - w) / 2 - 12, 104, w + 24, 56, 0xf98ba9);
    rect((GAME_W - w) / 2 - 10, 106, w + 20, 52, 0x191c31);
    centered(116, a, 2, 0xffd84a);
    if (b)
        centered(140, b, 1, 0xf5f3ff);
}

/* The title: the cat on the shelf, and every few seconds, the glass. */
enum { TITLE_EDGE = 300 };
static void draw_title(void)
{
    backdrop(P_TITLE);
    float t = scene_t - 6.5f * floorf(scene_t / 6.5f);
    bool push = t > 2.6f && t < 3.6f;
    float gx = 288, gy = 176;
    float paw = 0;
    if (t > 2.6f && t < 3.4f)
        paw = (t - 2.6f) / 0.8f;
    if (t >= 3.4f && t < 4.4f) {           /* over the edge, and down */
        float f = t - 3.4f;
        gx = 288 + 14 + f * 30;
        gy = 176 + 300 * f * f;
        if (gy > 240)
            gy = 240;
    } else
        gx = 288 + paw * 14;
    static bool smashed;
    if (t >= 3.86f && !smashed) {
        smashed = true;
        play("smash");
        shake = 0.5f;
    }
    if (t < 1)
        smashed = false;
    pic(push ? P_TITLE_PUSH : P_TITLE_CAT, 252 - looks[P_TITLE_CAT].w / 2, 176 - (looks[P_TITLE_CAT].h - 8), false);
    if (t < 3.86f)
        pic(P_TITLE_GLASS, gx - looks[P_TITLE_GLASS].w / 2, gy - (looks[P_TITLE_GLASS].h - 8), false);
    else if (t < 6.2f) {
        if (t < 4.2f)
            pic(P_BURST, gx - 16, 240 - 16, false);
        pic(P_MESS_GLASS, gx - 16, 242 - 8, false);
    }
    if ((elapsed / 500) % 2)
        centered(226, "PRESS SPACE TO BE A MENACE", 2, 0xffd84a);
    centered(250, "ARROWS: SNEAK  SHIFT: RUN  E: MISCHIEF  SPACE: INNOCENT  H: HISS  Z: NAP", 1, 0xb9b1d5);
}

static const char *rank(int total)
{
    if (garden_ending)
        return "GARDEN CAT";
    if (total < 300) return "SUSPICIOUSLY GOOD BOY";
    if (total < 700) return "MINOR MENACE";
    if (total < 1200) return "AGENT OF GRAVITY";
    if (total < 2000) return "CHAOS GOBLIN";
    return "ABSOLUTE BASTARD";
}
static void draw_results(void)
{
    backdrop(P_HOUSE_NIGHT);
    rect(40, 20, GAME_W - 80, GAME_H - 40, 0xf98ba9);
    rect(42, 22, GAME_W - 84, GAME_H - 44, 0x191c31);
    centered(32, garden_ending ? "A NIGHT IN THE GARDEN" : "THE DAY IS DONE", 2, 0xffd84a);
    int total = chaos + territory + nap_points + blame_points + acting;
    char s[64];
    struct { const char *what; int n; } lines[] = {
        {"CHAOS CAUSED", chaos}, {"TERRITORY", territory}, {"NAPS", nap_points},
        {"THEY BLAMED THEMSELVES", blame_points}, {"ACTING", acting}};
    int shown = (int)(scene_t / 0.6f);
    for (int i = 0; i < 5 && i < shown; i++) {
        words(70, 60 + (float)i * 16, lines[i].what, 1, 0xf5f3ff);
        snprintf(s, sizeof s, "%d", lines[i].n);
        words(GAME_W - 70 - words_w(s, 1), 60 + (float)i * 16, s, 1, 0xb9f4ed);
        if (i == 2) {
            snprintf(s, sizeof s, "(%d)", naps);
            words(130, 60 + 32, s, 1, 0x85818c);
        }
        if (i == 3) {
            snprintf(s, sizeof s, "(%d TIMES)", blamed);
            words(214, 60 + 48, s, 1, 0x85818c);
        }
    }
    static int dinged;
    if (scene_t < 0.1f)
        dinged = 0;
    if (shown > dinged && shown <= 6) {
        dinged = shown;
        play(shown == 6 ? "victory" : "ding");
    }
    if (shown >= 5) {
        rect(70, 144, GAME_W - 140, 1, 0x85818c);
        snprintf(s, sizeof s, "TOTAL  %d", total);
        centered(152, s, 2, 0xffd84a);
        snprintf(s, sizeof s, "CAUGHT %d TIME%s", strikes, strikes == 1 ? "" : "S");
        centered(172, s, 1, strikes ? 0xf98ba9 : 0xb9f4ed);
    }
    if (shown >= 6) {
        centered(190, "YOU ARE", 1, 0xb9b1d5);
        centered(202, rank(total), 3, 0xf98ba9);
        pic(P_CAT_INNOCENT, 372 - looks[P_CAT_INNOCENT].w / 2, 196 - looks[P_CAT_INNOCENT].h + 8, false);
        pic(P_HALO, 372 - looks[P_HALO].w / 2, 196 - 26 - looks[P_HALO].h + 8, false);
    }
    if (shown >= 7 && (elapsed / 500) % 2)
        centered(GAME_H - 34, "SPACE: ANOTHER DAY", 1, 0xf5f3ff);
}
static void draw_bad_pictures(void)
{
    rect(0, 0, GAME_W, GAME_H, 0x191c31);
    centered(110, "BAD PICTURE FILE", 2, 0xffd84a);
    centered(136, bad_picture, 1, 0xffffff);
}
static void draw(void)
{
    if (!pictures_ok) {
        draw_bad_pictures();
        return;
    }
    if (scene == TITLE) {
        let_go_of_backdrops(P_TITLE);
        draw_title();
        return;
    }
    if (scene == RESULTS) {
        let_go_of_backdrops(P_HOUSE_NIGHT);
        draw_results();
        return;
    }
    let_go_of_backdrops(P_HOUSE + time_of_day());
    draw_world();
    draw_hud();
    draw_prompt();
    if (scene == INTRO)
        draw_label("7:00 AM. THE HUMAN IS AWAKE.", "MAKE TODAY WORSE. ONE GLASS AT A TIME.");
    else if (scene == NIGHTFALL)
        draw_label(label, label2);
    if (paused)
        draw_label("PAUSED", "P TO CARRY ON BEING A MENACE");
}

static void paint(ink_canvas *c)
{
    d.gpu = false;
    d.c = c;
    fit(c->width, c->height, ink_dots(c));
    draw();
    int x1 = d.ox + (int)floorf(GAME_W * d.s + 0.5f), y1 = d.oy + (int)floorf(GAME_H * d.s + 0.5f);
    for (int y = 0; y < c->height; y++) {
        u32 *row = c->pixels + (usize)y * (usize)c->stride;
        for (int x = 0; x < c->width; x++)
            if (y < d.oy || y >= y1 || x < d.ox || x >= x1)
                row[x] = 0xff000000;
            else
                x = x1 - 1;
    }
    c->changed_x0 = c->changed_y0 = 0;
    c->changed_x1 = c->width;
    c->changed_y1 = c->height;
}
static void paint_gpu(const struct tb_gpu_frame *f)
{
    d.gpu = true;
    d.c = f->ink;
    fit((int)f->width, (int)f->height, ink_dots(f->ink));
    foundry_fill(&(struct gs_rect){0, 0, f->width, f->height}, 0xff000000);
    foundry_premultiplied(true);
    foundry_clip(&(struct gs_rect){(u32)d.ox, (u32)d.oy, (u32)floorf(GAME_W * d.s + 0.5f), (u32)floorf(GAME_H * d.s + 0.5f)});
    draw();
    d.gpu = false;
    foundry_clip(NULL);
    foundry_premultiplied(false);
}

/* =====================================================================
 * Keys and music
 * ===================================================================== */

static void input(int k)
{
    if (k >= 'A' && k <= 'Z')
        k += 32;
    if (k == 'm') {
        music = !music;
        silence();
        return;
    }
    if (k == 'p' && (scene == PLAY || scene == NIGHT)) {
        paused = !paused;
        theme_wanted(!paused && music);
        return;
    }
    if (paused)
        return;
    if (scene == TITLE || (scene == RESULTS && scene_t > 4)) {
        if (k == ' ' || k == '\r') {
            silence();
            reset_day();
            scene = INTRO;
            scene_t = 0;
            play("jingle-start");
        }
        return;
    }
    if (scene != PLAY && scene != NIGHT)
        return;
    if (cat.state == C_CARRIED || cat.state == C_LAPTOP)
        return;
    if (k == ' ' && (cat.state == C_FREE || cat.state == C_DOING)) {
        play("innocent");
        return;
    }
    if (k == 'z' && cat.state == C_FREE) {
        cat.state = C_NAP;
        cat.nap_t = 0;
        play("purr");
        say("A NAP. THE DAY CAN WAIT. THE DAY ALWAYS WAITS.");
        return;
    }
    int w = window_near();
    bool at_intruder = in.phase == I_HERE && w == in.win;
    if (k == 'h' && cat.state == C_FREE) {
        play("hiss");
        hiss_flash = 0.5f;
        noise(cat.x, cat.y, false);
        if (at_intruder)
            intruder_hit(false, false);
        else if (in.phase == I_NONE || in.phase == I_GONE)
            say("I HISSED AT NOTHING. NOTHING KNOWS WHAT IT DID.");
        return;
    }
    if (k == 'e' && cat.state == C_FREE) {
        if (at_intruder) {
            play("smack");
            hiss_flash = 0.3f;
            shake = 0.2f;
            noise(cat.x, cat.y, true);
            intruder_hit(false, true);
            return;
        }
        int dn_ = door_near();
        if (dn_ >= 0 && reachable() < 0) {
            play("meow");
            noise(cat.x, cat.y, false);
            if (scene == NIGHT && dn_ == DOOR_LR) {
                if (++hu.meows >= 3) {
                    door_shut[DOOR_LR] = false;
                    play("door");
                    say("HUMAN: 'FINE! FINE. COME IN.' THEY WILL REGRET THIS.");
                    hu.meows = 0;
                } else
                    say(hu.meows == 1 ? "THEY HAVE CLOSED A DOOR. UNACCEPTABLE." : "LOUDER. THEY CAN HEAR ME. THEY ARE PRETENDING.");
            } else
                say("THEY HAVE CLOSED A DOOR. UNACCEPTABLE.");
        }
    }
}
static void audio_tick(void)
{
    const char *song = "Theme";
    bool want = music;
    switch (scene) {
    case TITLE: song = "Theme"; want = true; break;
    case INTRO: case NIGHTFALL: want = false; break;
    case PLAY: song = (in.phase == I_WARN || in.phase == I_HERE) ? "Turf" : clock_min >= 1050 ? "Evening" : "Day"; break;
    case NIGHT: song = (in.phase == I_WARN || in.phase == I_HERE) ? "Turf" : "Night"; break;
    case RESULTS: song = "Results"; want = scene_t > 1.2f; break;
    }
    theme_pick("Bastard Cat", song);
    theme_wanted(want && !paused);
}

int main(void)
{
    if (!tb_start())
        return 1;
    if (!tb_has(TB_FEATURE_PICTURES)) {
        tb_end();
        printf("Bastard Cat needs the desktop.\n");
        return 1;
    }
    int screen_rows, screen_columns;
    tb_screen_size(&screen_rows, &screen_columns);   /* the Toolbox's cells (8 by 16 of its points), Text Size and all */
    int zoom = screen_columns * 8 >= 960 && screen_rows * 16 >= 640 ? 2 : 1;
    window = tb_new_window("Bastard Cat", 17 * zoom - 2, 56 * zoom - 4, TB_WINDOW_CLOSE);
    if (!window) {
        tb_end();
        return 1;
    }
    tb_set_key_bar(window, "Arrows: sneak  Shift: run  E: mischief  Space: innocent  H: hiss  Z: nap  P: pause  M: music");
    tb_menu *game = tb_new_menu("Game");
    if (!game) {
        tb_end();
        return 1;
    }
    int new_item = tb_add_item(game, "New Day", 0, 0);
    int pause_item = tb_add_item(game, "Pause", 'P', 0);
    int music_item = tb_add_item(game, "Music", 0, 0);
    tb_set_menu_bar(window, &game, 1);
    tb_set_painter(window, paint);
    pictures_ok = load_pictures();
    tb_set_gpu_painter(window, paint_gpu);
    audio_init();
    build_house();
    reset_day();
    scene = TITLE;
    theme_start("Bastard Cat");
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
        int pause_flags = scene != PLAY && scene != NIGHT ? TB_ITEM_DISABLED : paused ? TB_ITEM_TICKED : 0;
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
                theme_wanted(false);
                background = true;
            }
            continue;
        }
        background = false;
        if (!paused) {
            tick((float)(delta > 100 ? 100 : delta) / 1000.0f);
            audio_tick();
        }
        tb_redraw_window(window);
    }
    gs_sound_quiet();
    tb_end();
    return 0;
}
