/* Rex Rocket level checker.
 *
 *     levelcheck LEVELS-FOLDER [LEVEL...]      (all four when none given)
 *
 * It explores a level the way a player could, using the game's own code
 * for every move, so it checks the physics Paul actually plays. A state
 * is where Rex stands (a tile), which key cards he has, and the map as it
 * is then (crates move, doors open). From each state it tries a set of
 * moves: walks, jumps of every height and length, running jumps and
 * dropping through ledges, and pushing crates. Each move is played with the real step code
 * until Rex is standing still again, and gives the next state. Robots are
 * left out.
 *
 * It then reports:
 *   - anything Rex can never reach: items, the exit, the record shop's door;
 *   - dead ends: any state Rex can get into from which the exit can no
 *     longer be reached. Dying starts the level again, but having to die
 *     to get out still counts as stuck. A level must have none.
 * Exit status 0 if the level passes. */
#include "game.h"
#include <stddef.h>

enum { MAX_STATES = 1 << 22, MAX_MAPS = 1 << 15, MAX_EDGES = 1 << 25, SETTLE = 600 };

struct state { int map, keys, tx, ty; };
struct target { int x, y, w, h; char what; bool reached; };

static char (*maps)[MAX_H][MAX_W];     /* every distinct map seen */
static int map_count;
static struct state *states;
static int state_count;
static int *edge_from, *edge_to, edge_count;
static struct target targets[MAX_THINGS + 1];
static int target_count;
static char start_map[MAX_H][MAX_W];
static int start_tx, start_ty;

/* ---- Hash tables, by open addressing ---- */

static u64 hash_bytes(const void *p, usize n, u64 h)
{
    const u8 *b = p;
    while (n--)
        h = (h ^ *b++) * 0x100000001b3ull;
    return h;
}

static int *map_slots, *state_slots;
enum { MAP_SLOTS = MAX_MAPS * 2, STATE_SLOTS = MAX_STATES * 2 };

static int find_map(void)
{
    u64 h = hash_bytes(map, sizeof map, 0xcbf29ce484222325ull);
    for (u64 i = h % MAP_SLOTS;; i = (i + 1) % MAP_SLOTS) {
        int m = map_slots[i];
        if (m < 0) {
            if (map_count == MAX_MAPS) {
                fprintf(stderr, "too many maps\n");
                exit(2);
            }
            memcpy(maps[map_count], map, sizeof map);
            return map_slots[i] = map_count++;
        }
        if (!memcmp(maps[m], map, sizeof map))
            return m;
    }
}

static int find_state(struct state s)
{
    u64 h = hash_bytes(&s, sizeof s, 0xcbf29ce484222325ull);
    for (u64 i = h % STATE_SLOTS;; i = (i + 1) % STATE_SLOTS) {
        int k = state_slots[i];
        if (k < 0) {
            if (state_count == MAX_STATES) {
                fprintf(stderr, "too many states\n");
                exit(2);
            }
            states[state_count] = s;
            return state_slots[i] = state_count++;
        }
        if (!memcmp(&states[k], &s, sizeof s))
            return k;
    }
}

static void add_edge(int from, int to)
{
    if (edge_count == MAX_EDGES) {
        fprintf(stderr, "too many moves\n");
        exit(2);
    }
    edge_from[edge_count] = from;
    edge_to[edge_count++] = to;
}

/* ---- Moves ---- */

/* A move: hold jump for `jump` steps and the direction for `run` steps,
 * after `lead` steps of running first; then let go and wait. Down with
 * jump (`drop`) falls through a ledge. */
struct move { int dir, lead, jump, run; bool drop; };
static struct move moves[512];
static int move_count;

static void make_moves(void)
{
    static const int walks[] = {6, 12, 24, 48};
    static const int jumps[] = {1, 4, 8, 16, 40};
    static const int runs[] = {0, 4, 8, 12, 16, 20, 24, 32, 40, 60};
    for (int d = -1; d <= 1; d += 2) {
        for (unsigned i = 0; i < sizeof walks / sizeof *walks; i++)
            moves[move_count++] = (struct move){d, 0, 0, walks[i], false};
        for (unsigned j = 0; j < sizeof jumps / sizeof *jumps; j++)
            for (unsigned r = 0; r < sizeof runs / sizeof *runs; r++)
                moves[move_count++] = (struct move){d, 0, jumps[j], runs[r], false};
        for (unsigned r = 4; r < sizeof runs / sizeof *runs; r++)   /* running jumps */
            moves[move_count++] = (struct move){d, 10, 40, runs[r], false};
    }
    moves[move_count++] = (struct move){0, 0, 0, 0, true};
}

/* Stand Rex still in tile tx,ty. False if he doesn't fit there. */
static bool place_rex(int tx, int ty)
{
    memset(&rex, 0, sizeof rex);
    rex.x = (tx * T + (T - REX_W) / 2) * FP;
    rex.y = ((ty + 1) * T - REX_H) * FP;
    rex.hp = MAX_HP;
    rex.face = 1;
    rex.ground = true;
    was_jump = was_up = false;
    return !blocked(rex.x >> 8, rex.y >> 8, REX_W, REX_H, false);
}

static int rex_tx(void) { return ((rex.x >> 8) + REX_W / 2) >> 4; }
static int rex_ty(void) { return ((rex.y >> 8) + REX_H - 1) >> 4; }


/* What one move does. Moves that only depend on the map near Rex, and
 * don't change it, are kept in a cache and reused: a crate far away
 * moving makes no difference to them. */
enum { NEAR = 12, MAX_TOUCH = 8, CACHE = 1 << 17 };
enum outcome { NEVER, DIES, ENDS };
struct result {
    u8 outcome, keys, touch_count;
    bool reuse;                        /* near Rex only, map unchanged */
    short tx, ty;
    short touched[MAX_TOUCH];
};
struct cached { int tx, ty, keys; u64 h1, h2; struct result *results; };
static struct cached *cache;
static int cache_count;
static struct result *result_pool;
static int *cache_slots;

static int touches[MAX_TOUCH + 1], touch_count;

/* Mark targets Rex is touching; pick up key cards. */
static void touch(void)
{
    int x = rex.x >> 8, y = rex.y >> 8;
    for (int i = 0; i < target_count; i++) {
        struct target *t = &targets[i];
        if (!overlap(x, y, REX_W, REX_H, t->x, t->y, t->w, t->h))
            continue;
        bool seen = false;
        for (int k = 0; k < touch_count && k < MAX_TOUCH; k++)
            seen |= touches[k] == i;
        if (!seen && touch_count <= MAX_TOUCH)
            touches[touch_count++] = i;
        if (t->what == 'r' || t->what == 'b' || t->what == 'y')
            rex.keys |= t->what == 'r' ? 1 : t->what == 'b' ? 2 : 4;
    }
}

/* Play one move from a state, with the game's own code. */
static void play(const struct state *from, const struct move *m, struct result *r)
{
    memset(r, 0, sizeof *r);
    memcpy(map, maps[from->map], sizeof map);
    memset(slides, 0, sizeof slides);
    if (!place_rex(from->tx, from->ty))
        return;
    rex.keys = from->keys;
    scene = PLAY;
    touch_count = 0;
    bool near = true;
    int quiet = 0;
    for (int t = 0; t < SETTLE; t++) {
        int u = t - m->lead;
        bool dir = t < m->lead || (u >= 0 && u < m->run);
        memset(rr_keys, 0, sizeof rr_keys);
        if (dir && m->dir)
            rr_keys[m->dir < 0 ? GS_USB_LEFT_ARROW : GS_USB_RIGHT_ARROW] = true;
        if (u >= 0 && u < m->jump)
            rr_keys[K_Z] = true;
        if (m->drop) {
            rr_keys[GS_USB_DOWN_ARROW] = t < 2;
            rr_keys[K_Z] = t == 1;
        }
        step_rex();
        step_crates();
        if (scene == DEAD) {
            r->outcome = DIES;
            r->reuse = near && touch_count <= MAX_TOUCH;
            break;
        }
        touch();
        bool busy = u < m->run || u < m->jump || t < m->lead;
        bool moving = false;
        for (int i = 0; i < MAX_SLIDES; i++)
            if (slides[i].on) {
                moving = true;
                near &= iabs(slides[i].tx - from->tx) < NEAR;
            }
        near &= iabs(rex_tx() - from->tx) < NEAR - 2;
        quiet = !busy && !moving && rex.ground && !rex.vx && !rex.duck ? quiet + 1 : 0;
        if (quiet >= 2) {
            r->outcome = ENDS;
            r->tx = (short)rex_tx();
            r->ty = (short)rex_ty();
            r->keys = (u8)rex.keys;
            r->reuse = near && touch_count <= MAX_TOUCH && !memcmp(map, maps[from->map], sizeof map);
            break;
        }
    }
    r->touch_count = (u8)(touch_count < MAX_TOUCH ? touch_count : MAX_TOUCH);
    for (int k = 0; k < r->touch_count; k++)
        r->touched[k] = (short)touches[k];
}

/* The state a move leads to, given the map it was played on. */
static int follow(const struct state *from, const struct result *r)
{
    for (int k = 0; k < r->touch_count; k++)
        targets[r->touched[k]].reached = true;
    if (r->outcome != ENDS)
        return -1;
    /* The map is still the one the move was played on when it's reused. */
    int to_map = r->reuse || !memcmp(map, maps[from->map], sizeof map) ? from->map : find_map();
    return find_state((struct state){to_map, r->keys, r->tx, r->ty});
}

/* Every move from state i. */
static void moves_from(int i)
{
    struct state s = states[i];
    /* The map near Rex: NEAR tiles either side, every row. */
    u64 h1 = 0xcbf29ce484222325ull, h2 = 0x84222325cbf29ce4ull;
    for (int x = s.tx - NEAR; x <= s.tx + NEAR; x++)
        for (int y = 0; y < map_h; y++) {
            u8 c = (u8)(x < 0 || x >= map_w ? '#' : maps[s.map][y][x]);
            h1 = (h1 ^ c) * 0x100000001b3ull;
            h2 = (h2 ^ c) * 0x9e3779b97f4a7c15ull;
        }
    struct cached key = {s.tx, s.ty, s.keys, h1, h2, NULL};
    u64 h = hash_bytes(&key, offsetof(struct cached, results), 0xcbf29ce484222325ull);
    struct cached *c = NULL;
    u64 slot = h % (CACHE * 2);
    for (;; slot = (slot + 1) % (CACHE * 2)) {
        int k = cache_slots[slot];
        if (k < 0)
            break;
        if (!memcmp(&cache[k], &key, offsetof(struct cached, results))) {
            c = &cache[k];
            break;
        }
    }
    static struct result fresh[512];
    static int seen[512];
    int seen_count = 0;
    for (int k = 0; k < move_count; k++) {
        struct result *r = &fresh[k];
        if (c && c->results[k].reuse)
            r = &c->results[k];
        else
            play(&s, &moves[k], r);
        int to = follow(&s, r);
        bool again = to < 0 || to == i;
        for (int j = 0; j < seen_count && !again; j++)
            again = seen[j] == to;
        if (!again) {
            seen[seen_count++] = to;
            add_edge(i, to);
        }
    }
    if (!c && cache_count < CACHE) {
        key.results = result_pool + (usize)cache_count * (usize)move_count;
        memcpy(key.results, fresh, sizeof *fresh * (usize)move_count);
        cache[cache_count] = key;
        cache_slots[slot] = cache_count++;
    }
}

/* ---- Checking a level ---- */

static bool check(int n)
{
    if (!rr_start(n)) {
        printf("Level %d: bad level file (%s)\n", n, bad_line);
        return false;
    }
    printf("Level %d, %s: %d by %d\n", n, level_name, map_w, map_h);
    /* Targets: every item, and the exit. Robots out. */
    target_count = 0;
    for (int i = 0; i < thing_count; i++) {
        struct thing *t = &things[i];
        if (t->kind == ITEM)
            targets[target_count++] = (struct target){t->x >> 8, t->y >> 8, t->w, t->h, t->item, false};
        t->kind = NOTHING;
    }
    int exit_x = -1, exit_y = -1, shop_x = -1, shop_y = -1;
    for (int y = 0; y < map_h; y++)
        for (int x = 0; x < map_w; x++) {
            if (map[y][x] == 'E')
                exit_x = x, exit_y = y;
            if (map[y][x] == 'M')
                shop_x = x, shop_y = y;
        }
    start_tx = rex_tx();
    start_ty = rex_ty();
    memcpy(start_map, map, sizeof map);

    map_count = state_count = edge_count = 0;
    memset(map_slots, -1, sizeof(int) * MAP_SLOTS);
    memset(state_slots, -1, sizeof(int) * STATE_SLOTS);
    memcpy(map, start_map, sizeof map);
    find_map();
    find_state((struct state){0, 0, start_tx, start_ty});

    /* Everywhere Rex can get to: each new state, every move. */
    cache_count = 0;
    memset(cache_slots, -1, sizeof(int) * CACHE * 2);
    for (int i = 0; i < state_count; i++)
        moves_from(i);

    /* Which states can still reach the exit: back along the moves. */
    bool *home = calloc((usize)state_count, 1);
    int *queue = malloc(sizeof(int) * (usize)state_count), head = 0, tail = 0;
    int *first = malloc(sizeof(int) * ((usize)state_count + 1)), *by = malloc(sizeof(int) * (usize)(edge_count + 1));
    memset(first, 0, sizeof(int) * ((usize)state_count + 1));
    for (int e = 0; e < edge_count; e++)
        first[edge_to[e] + 1]++;
    for (int i = 0; i < state_count; i++)
        first[i + 1] += first[i];
    int *fill = malloc(sizeof(int) * (usize)state_count);
    memcpy(fill, first, sizeof(int) * (usize)state_count);
    for (int e = 0; e < edge_count; e++)
        by[fill[edge_to[e]]++] = edge_from[e];
    for (int i = 0; i < state_count; i++)
        if (states[i].tx == exit_x && states[i].ty == exit_y)
            home[i] = true, queue[tail++] = i;
    while (head < tail) {
        int i = queue[head++];
        for (int k = first[i]; k < first[i + 1]; k++)
            if (!home[by[k]])
                home[by[k]] = true, queue[tail++] = by[k];
    }

    bool ok = true;
    for (int i = 0; i < target_count; i++)
        if (!targets[i].reached) {
            printf("  can't reach %s at tile %d,%d\n", targets[i].what == 'G' ? "the gun" : "an item",
                   targets[i].x / T, targets[i].y / T);
            ok = false;
        }
    bool shop = shop_x < 0;                  /* no shop: nothing to reach */
    for (int i = 0; i < state_count && !shop; i++)
        shop = states[i].tx == shop_x && states[i].ty == shop_y;
    if (!shop) {
        printf("  can't reach the record shop at tile %d,%d\n", shop_x, shop_y);
        ok = false;
    }
    if (!home[0]) {
        printf("  can't reach the exit\n");
        ok = false;
    } else {
        /* Dead ends, one line for each layout of crates and doors. */
        int dead = 0, shown = 0;
        bool *told = calloc((usize)map_count * 8, 1);
        for (int i = 0; i < state_count; i++) {
            if (home[i])
                continue;
            dead++;
            int m = states[i].map, k = states[i].keys & 7;
            if (told[m * 8 + k] || shown == 12)
                continue;
            told[m * 8 + k] = true;
            shown++;
            int places = 0;
            for (int j = i; j < state_count; j++)
                places += !home[j] && states[j].map == m && (states[j].keys & 7) == k;
            printf("  dead end: Rex at tile %d,%d (and %d more places)", states[i].tx, states[i].ty, places - 1);
            if (k)
                printf(", cards %s%s%s", k & 1 ? "r" : "", k & 2 ? "b" : "", k & 4 ? "y" : "");
            for (int y = 0; y < map_h; y++)
                for (int x = 0; x < map_w; x++)
                    if (maps[m][y][x] != start_map[y][x])
                        printf(", %d,%d now '%c'", x, y, maps[m][y][x]);
            printf("\n");
        }
        free(told);
        if (dead) {
            printf("  %d dead ends in all\n", dead);
            ok = false;
        }
    }
    printf("  %d places, %d layouts, %d moves: %s\n", state_count, map_count, edge_count, ok ? "passes" : "FAILS");
    free(home), free(queue), free(first), free(by), free(fill);
    return ok;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: levelcheck LEVELS-FOLDER [LEVEL...]\n");
        return 2;
    }
    rr_levels = argv[1];
    maps = malloc(sizeof *maps * MAX_MAPS);
    states = malloc(sizeof *states * MAX_STATES);
    edge_from = malloc(sizeof(int) * MAX_EDGES);
    edge_to = malloc(sizeof(int) * MAX_EDGES);
    map_slots = malloc(sizeof(int) * MAP_SLOTS);
    state_slots = malloc(sizeof(int) * STATE_SLOTS);
    cache = malloc(sizeof *cache * CACHE);
    cache_slots = malloc(sizeof(int) * CACHE * 2);
    make_moves();
    result_pool = malloc(sizeof *result_pool * (usize)CACHE * (usize)move_count);
    if (!maps || !states || !edge_from || !edge_to || !map_slots || !state_slots || !cache || !cache_slots || !result_pool) {
        fprintf(stderr, "out of memory\n");
        return 2;
    }
    bool ok = true;
    if (argc == 2)
        for (int n = 1; n <= LEVELS; n++)
            ok &= check(n);
    for (int i = 2; i < argc; i++)
        ok &= check(atoi(argv[i]));
    return !ok;
}
