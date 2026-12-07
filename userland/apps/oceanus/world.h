/* Oceanus: the colony itself. The map (made from one seed number, the
 * same way as the design pack, so a seed gives the same map in both), the
 * buildings, the simulation, and saving. Nothing here draws or reads keys,
 * apart from painting the terrain picture once a map is made. Phase 1 of
 * docs/titan-spec.md made Titan's life support; phase 2 adds industry
 * (hydrogen, carbon, plastics, ammonia and parts from methane), storage
 * by kind, seasons with storms, dangers (cold, leaks, blasts), morale
 * and the history the reports chart. */

enum { MW = 128, MH = 128, MAX_B = 4000 };

static u8 map[MW * MH];
static u8 *terr;                     /* the terrain picture: MW*T by MH*T, one palette byte a point */
static short occ[MW * MH];             /* the building on each tile, or -1 */

/* ---- Resources ---- */

/* Saves keep these numbers: add new ones at the end. */
enum { R_AIR, R_WATER, R_ICE, R_CH4, R_FOOD, R_PARTS, R_H2, R_CARBON, R_PLASTIC, R_NH3, RES };
static const char *const res_name[RES] = {"AIR", "WATER", "ICE", "CH4", "FOOD", "PARTS", "H2", "CARBON", "PLASTIC",
                                          "NH3"};
static const u32 res_colour[RES] = {0xefe6d8, 0x6cc0dc, 0xc9d3dc, 0xf5821f, 0x61bb46, 0xefe6d8, 0xa8d2e0, 0xa8998a,
                                    0xf4f1e8, 0x8fd47a};

/* Where each is kept: tanks hold gases and liquids, silos solids, sheds
 * goods. The hull keeps HULL_STORE of everything. */
enum { S_NONE, S_TANK, S_SILO, S_SHED, S_ALL };
static const u8 res_store[RES] = {S_TANK, S_TANK, S_SILO, S_TANK, S_SILO, S_SHED, S_TANK, S_SILO, S_SHED, S_TANK};
enum { HULL_STORE = 400 };

/* ---- Kinds of building ---- */

enum { G_LIVING, G_LIFE, G_POWER, G_FOOD, G_INDUSTRY, G_SPACE, G_MOVE, G_STORE };
static const u32 group_colour[] = {0x009ddc, 0x6cc0dc, 0xfdb827, 0x61bb46, 0xf5821f, 0x963d97, 0xa8998a, 0xc9a66b};

struct kind {
    const char *name;
    int w, h, cost, group;
    float power;                     /* made (+) or used (-), a second */
    float fx[RES];                   /* each resource made (+) or used (-), a second */
    int beds, store, store_kind;     /* store: how much more of each S_ kind it keeps */
    bool shore, dune;                /* must sit on a lake's shore; on dune sand */
    bool danger;                     /* can blow up near a burner's flame */
    bool leaks;                      /* can spring a leak */
    float heat;                      /* waste heat it gives off, for homes nearby */
};
#define K(n, ww, hh, c, g, p) .name = n, .w = ww, .h = hh, .cost = c, .group = g, .power = p
static const struct kind kinds[KINDS] = {
    [HULL]     = {K("OCEANUS HULL", 3, 2, 0, G_LIVING, 6), .fx = {[R_AIR] = .1f}, .beds = 12, .store = HULL_STORE,
                  .store_kind = S_ALL},
    [DOME]     = {K("HABITAT", 2, 2, 30, G_LIVING, -2), .beds = 20, .leaks = true},
    [MINE]     = {K("ICE MINE", 1, 1, 10, G_LIFE, -1), .fx = {[R_ICE] = 1.2f}},
    [MELTER]   = {K("MELTER", 1, 1, 10, G_LIFE, -1), .fx = {[R_WATER] = 1, [R_ICE] = -1}},
    [SPLITTER] = {K("SPLITTER", 1, 1, 15, G_LIFE, -3), .fx = {[R_AIR] = .45f, [R_WATER] = -.5f, [R_H2] = .1f},
                  .danger = true},
    [GREEN]    = {K("GREENHOUSE", 2, 2, 25, G_FOOD, -4), .fx = {[R_WATER] = -.3f, [R_FOOD] = 1}},
    [BURNER]   = {K("BURNER", 1, 1, 15, G_POWER, 9), .fx = {[R_AIR] = -.8f, [R_WATER] = .2f, [R_CH4] = -.4f},
                  .heat = 2},
    [WIND]     = {K("TURBINE", 1, 1, 6, G_POWER, 1)},
    [REACTOR]  = {K("REACTOR", 2, 2, 80, G_POWER, 30), .heat = 3},
    [SCRUBBER] = {K("SCRUBBER", 1, 1, 12, G_INDUSTRY, -1), .fx = {[R_CH4] = .3f}},
    [PUMP]     = {K("LAKE PUMP", 1, 1, 12, G_INDUSTRY, -1), .fx = {[R_CH4] = 1}, .shore = true},
    [TANK]     = {K("TANK", 1, 1, 5, G_STORE, 0), .store = 300, .store_kind = S_TANK, .leaks = true},
    [PAD]      = {K("LANDING PAD", 2, 2, 20, G_SPACE, 0)},
    [TUNNEL]   = {K("TUNNEL", 1, 1, 1, G_MOVE, 0)},
    /* Phase 2. Pyrolysis splits methane into carbon and hydrogen. */
    [PYRO]     = {K("PYROLYSER", 1, 1, 20, G_INDUSTRY, -3), .fx = {[R_CH4] = -.4f, [R_CARBON] = .2f, [R_H2] = .2f},
                  .heat = 1},
    [HARVEST]  = {K("HARVESTER", 1, 1, 15, G_INDUSTRY, -2), .fx = {[R_CARBON] = .3f}, .dune = true},
    /* Methane to ethylene, then polythene. */
    [PLASTICS] = {K("PLASTICS", 2, 2, 30, G_INDUSTRY, -4), .fx = {[R_CH4] = -.6f, [R_PLASTIC] = .2f},
                  .danger = true, .heat = 1},
    /* Hydrogen with nitrogen, which the air has plenty of. */
    [AMMONIA]  = {K("AMMONIA", 2, 2, 30, G_INDUSTRY, -5), .fx = {[R_H2] = -.3f, [R_NH3] = .2f}, .danger = true,
                  .heat = 1},
    [WORKSHOP] = {K("WORKSHOP", 2, 2, 40, G_INDUSTRY, -3),
                  .fx = {[R_PLASTIC] = -.2f, [R_CARBON] = -.1f, [R_PARTS] = .1f}, .heat = 1},
    [SILO]     = {K("SILO", 1, 1, 8, G_STORE, 0), .store = 300, .store_kind = S_SILO},
    [SHED]     = {K("SHED", 1, 1, 8, G_STORE, 0), .store = 200, .store_kind = S_SHED},
};
#undef K
/* A greenhouse fed ammonia, as fertiliser, grows half as much again. */
#define FERT_USE .05f
#define FERT_BOOST .5f

/* The build panel: a tab for each group, then its buildings. */
struct tab {
    const char *name;
    char letter;
    u32 colour;
    int kinds[8];                    /* -1 ends */
};
static const struct tab tabs[] = {
    {"LIVING", 'L', 0x009ddc, {DOME, -1}},
    {"LIFE", 'A', 0x6cc0dc, {MINE, MELTER, SPLITTER, SCRUBBER, PUMP, -1}},
    {"POWER", 'P', 0xfdb827, {BURNER, WIND, REACTOR, -1}},
    {"FOOD", 'F', 0x61bb46, {GREEN, -1}},
    {"INDUSTRY", 'I', 0xf5821f, {PYRO, HARVEST, PLASTICS, AMMONIA, WORKSHOP, -1}},
    {"STORAGE", 'S', 0xc9a66b, {TANK, SILO, SHED, -1}},
    {"MOVE", 'M', 0xa8998a, {TUNNEL, PAD, -1}},
};
enum { TABS = (int)(sizeof tabs / sizeof tabs[0]) };
static int tab_size(int t)
{
    int n = 0;
    while (n < 8 && tabs[t].kinds[n] >= 0)
        n++;
    return n;
}

/* Why a building isn't working (or is, but badly). */
enum { OK, UNLINKED, NO_INPUT, LOW_POWER, FROZEN, LEAKING, STORM };
static const char *const why_name[] = {"WORKING", "NOT LINKED", "NO SUPPLY", "LOW POWER", "FROZEN", "LEAKING",
                                       "STORM"};
static const u32 why_colour[] = {0x61bb46, 0xe03a3e, 0xfdb827, 0xf5821f, 0x6cc0dc, 0xd060c0, 0xa8998a};

/* Trouble that stays until someone fixes it: saved with the building. */
enum { F_FROZEN = 1, F_LEAK = 2 };
#define FIX_COST 5

struct building {
    u8 kind, x, y, why, flags;
    bool on, linked;
};

/* ---- The colony ---- */

enum { SPEEDS = 4 };
static const float speed_factor[SPEEDS] = {0, .5f, 1, 4};
static const char *const speed_name[SPEEDS] = {"PAUSED", "SLOW", "NORMAL", "FAST"};

#define DAY_SECONDS 120.0          /* one Titan day (16 Earth days) at normal speed */
/* Game licence: a real Titan season is 7 years; here it's 4 Titan days. */
#define SEASON_DAYS 4
#define SEASON_SECONDS (DAY_SECONDS * SEASON_DAYS)
enum { SPRING, SUMMER, AUTUMN, WINTER };
static const char *const season_name[] = {"SPRING", "SUMMER", "AUTUMN", "WINTER"};
#define COLD_SECONDS 20.0f         /* short of power this long, and buildings start to freeze */
#define FREEZE_GAP 5.0f            /* then one more every this long */
#define LEAK_SECONDS (3 * DAY_SECONDS)   /* a leak somewhere, about this often */
#define BLAST_SECONDS 600.0f      /* each risky building by a flame: a blast about this often */

/* The reports' history: four samples a day, for the last four seasons. */
enum { HIST = SEASON_DAYS * 4 * 4, H_POP = RES, H_MORALE, H_POWER, HSER };
#define GROW_SECONDS 25.0f
#define STARVE_SECONDS 30.0f

static struct colony {
    char name[32];
    u32 seed;
    struct building b[MAX_B];
    int nb;
    float res[RES];
    int pop;
    float grow;                       /* towards the next settler; below 0 towards a death */
    double t;                         /* game seconds since landing */
    int speed;
    float supply, demand;             /* power, last step */
    int beds;
    float cap[RES];                   /* how much of each can be kept */
    int short_of;                     /* -1, or the R_ people are short of */
    double saved_day;                 /* the autosave last done, in days */
    int season_saved;                 /* the season (counted from landing) last saved */
    float morale;                     /* 0 to 100 */
    float cold, freeze;               /* seconds short of power; towards the next freeze */
    bool freezing;
    float hist[HIST][HSER];
    u32 hist_n;                       /* samples taken; the last HIST are kept */
    double hist_next;                 /* when the next is due */
} C;

/* What happened this step, for the sounds and the pictures. */
static int ev_blast, ev_leak, ev_freeze;
static struct { int x, y, w, h, left_ms; } blasts[8];

/* Worked out again when the buildings change (see neighbours()). */
static u8 heat[MW * MH];              /* waste heat reaching each tile */
static bool near_flame[MAX_B];        /* a risky building within reach of a burner */
static bool near_home[MAX_B];         /* within reach of a home: a blast there hurts people */
static float home_mood[MAX_B];        /* each home's own morale, for the overlay */
static int homes_by_industry;         /* homes with industry next door */
static float homes_mood = 80;         /* the homes' own morale, on average */

static char note[64];                 /* the line along the top: news and warnings */
static int note_ms;
static bool note_warn;
static void tell(const char *s, bool warn)
{
    strlcpy(note, s, sizeof note);
    note_ms = 5000;
    note_warn = warn;
}

/* ---- Making a map ---- */

static u32 rng_state;
static float rnd(void)
{
    u32 t = rng_state += 0x6D2B79F5u;
    t = (t ^ (t >> 15)) * (t | 1);
    t = (t + (t ^ (t >> 7)) * (t | 61)) ^ t;
    return (float)(t ^ (t >> 14)) / 4294967296.0f;
}
static float smooth(float v) { return v * v * (3 - 2 * v); }
static float vnoise(int sd, float x, float y, float sc)
{
    float fx = x / sc, fy = y / sc;
    int x0 = (int)floorf(fx), y0 = (int)floorf(fy);
    float u = smooth(fx - (float)x0), w = smooth(fy - (float)y0);
    float a = hf(x0, y0, sd), b = hf(x0 + 1, y0, sd), c = hf(x0, y0 + 1, sd), d = hf(x0 + 1, y0 + 1, sd);
    return a + (b - a) * u + (c - a) * w + (a - b - c + d) * u * w;
}
static float fbm(int sd, int x, int y, float sc)
{
    return vnoise(sd, (float)x, (float)y, sc) * .6f + vnoise(sd + 7, (float)x, (float)y, sc / 2) * .28f +
           vnoise(sd + 13, (float)x, (float)y, sc / 4) * .12f;
}
static int at(int x, int y) { return x < 0 || y < 0 || x >= MW || y >= MH ? MTN : map[y * MW + x]; }
static bool by_lake(int x, int y)
{
    return at(x + 1, y) == LAKE || at(x - 1, y) == LAKE || at(x, y + 1) == LAKE || at(x, y - 1) == LAKE;
}

static void make_map(u32 seed)
{
    int sd = (int)seed;
    rng_state = seed;
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++) {
            float lat = (float)y / MH;
            int t = ICE;
            if (fbm(sd + 300, x, y, 12) > .69f)
                t = MTN;
            float dd = fabsf(lat - .6f) / .14f;
            if (t == ICE && dd < 1 && fbm(sd + 200, x, y, 9) > .42f + dd * .18f)
                t = DUNE;
            map[y * MW + x] = (u8)t;
        }
    int craters = 4 + (int)(rnd() * 2);
    for (int i = 0; i < craters; i++) {
        int cx = (int)(8 + rnd() * (MW - 16)), cy = (int)(20 + rnd() * (MH - 30)), rad = (int)(4 + rnd() * 5);
        for (int y = -rad - 1; y <= rad + 1; y++)
            for (int x = -rad - 1; x <= rad + 1; x++) {
                float d = dist((float)x, (float)y);
                int X = cx + x, Y = cy + y;
                if (X < 0 || Y < 0 || X >= MW || Y >= MH)
                    continue;
                if (d < (float)rad - .6f)
                    map[Y * MW + X] = CRATER;
                else if (d < (float)rad + .8f && hf(X, Y, sd) < .85f)
                    map[Y * MW + X] = MTN;
            }
    }
    for (int i = 0; i < 5; i++) {
        int x = (int)(10 + rnd() * (MW - 20)), y = (int)(60 + rnd() * 50);
        for (int s = 0; s < 140 && y > 0; s++) {
            int t = map[y * MW + x];
            if (t == ICE || t == DUNE || t == CRATER)
                map[y * MW + x] = CHAN;
            int nx = x + (rnd() < .5f ? -1 : 1);
            if (rnd() < .45f && nx > 0 && nx < MW - 1 && at(nx, y) != MTN)
                x = nx;
            else if (at(x, y - 1) != MTN)
                y--;
            else
                x = nx < 1 ? 1 : nx > MW - 2 ? MW - 2 : nx;
        }
    }
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++) {
            float lat = (float)y / MH, n = fbm(sd + 100, x, y, 14);
            float bonus = lat < .38f ? (.38f - lat) * 1.4f : 0;
            if (n + bonus > .85f || (lat > .86f && n > .74f))
                map[y * MW + x] = LAKE;
        }
    static u8 shore[MW * MH];
    for (int i = 0; i < MW * MH; i++)
        shore[i] = map[i] != LAKE && map[i] != MTN && by_lake(i % MW, i / MW);
    for (int i = 0; i < MW * MH; i++)
        if (shore[i])
            map[i] = SHORE;
}

static void dot(int px, int py, int c)
{
    if (px >= 0 && py >= 0 && px < MW * T && py < MH * T)
        terr[(usize)py * MW * T + px] = (u8)c;
}
static void block(int px, int py, int w, int h, int c)
{
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            if (px + i < MW * T && py + j < MH * T)
                dot(px + i, py + j, c);
}

/* One tile of the terrain picture, as the design pack draws it. */
static void paint_tile(int x, int y)
{
    int t = map[y * MW + x], px = x * T, py = y * T;
#define H(k) hf(x, y, k)
    if (t == ICE || t == CRATER || t == CHAN) {
        block(px, py, 16, 16, t == ICE ? P_ICE : t == CRATER ? P_CRATER : P_CHAN);
        int n = t == CRATER ? 4 : 10;
        for (int k = 0; k < n; k++) {
            int sx = (int)(H(k) * 16), sy = (int)(H(k + 20) * 16), w = 1 + (int)(H(k + 40) * 2);
            int c = H(k + 60) < .5f ? (t == CHAN ? P_CHAN_D : t == CRATER ? P_ICE_D : P_ICE_D)
                                    : (t == CHAN ? P_CHAN_L : t == CRATER ? P_CRATER_L : P_ICE_L);
            block(px + sx, py + sy, sx + w > 16 ? 16 - sx : w, 1, c);
        }
        if (t == ICE && H(90) < .18f) {
            int cx = (int)(H(91) * 10), cy = (int)(H(92) * 10);
            for (int i = 0; i < 7; i++)
            {
                int cy2 = cy + (int)((float)i * H(93) * 2);
                dot(px + cx + i, py + (cy2 < 16 ? cy2 : 15), P_CRACK);   /* stays in its own tile */
            }
        }
        if (t == CHAN)
            for (int i = 0; i < 3; i++) {
                int sx = 3 + i * 5 + (int)(H(100 + i) * 2), sy = (int)(H(110 + i) * 6), h = 6 + (int)(H(120 + i) * 5);
                block(px + sx, py + sy, 1, h, P_CHAN_L);
            }
    } else if (t == DUNE) {
        block(px, py, 16, 16, P_DUNE);
        for (int r = 0; r < 16; r += 5)
            for (int i = 0; i < 16; i++) {
                float wx = (float)(x * 16 + i);
                int yy = r + (int)floorf(sinf(wx / 3.2f + (float)y * 1.7f) * 1.2f + .5f) + 1;
                if (yy >= 0 && yy < 15) {
                    dot(px + i, py + yy, P_DUNE_C);
                    dot(px + i, py + yy + 1, P_DUNE_S);
                }
            }
    } else if (t == LAKE) {
        block(px, py, 16, 16, P_LAKE);
        for (int k = 0; k < 3; k++) {
            int sy = (int)(H(k) * 16), sx = (int)(H(k + 5) * 10), w = 3 + (int)(H(k + 9) * 5);
            block(px + sx, py + sy, w, 1, P_LAKE_B);
        }
    } else if (t == SHORE) {
        block(px, py, 16, 16, P_SHORE);
        for (int k = 0; k < 14; k++) {
            int sx = (int)(H(k) * 16), w = 1 + (int)(H(k + 50) * 2);
            block(px + sx, py + (int)(H(k + 30) * 16), sx + w > 16 ? 16 - sx : w, 1,
                  H(k + 70) < .5f ? P_SHORE_L : P_SHORE_D);
        }
        if (at(x, y - 1) == LAKE) block(px, py, 16, 3, P_WET);
        if (at(x, y + 1) == LAKE) block(px, py + 13, 16, 3, P_WET);
        if (at(x - 1, y) == LAKE) block(px, py, 3, 16, P_WET);
        if (at(x + 1, y) == LAKE) block(px + 13, py, 3, 16, P_WET);
    } else {
        int off = (int)(H(1) * 4);
        for (int j = 0; j < 16; j++)
            for (int i = 0; i < 16; i++) {
                int s = i + j + off;
                dot(px + i, py + j, s < 12 ? P_MTN_HI : s < 15 ? P_MTN_M : s < 22 ? P_MTN : P_MTN_D);
            }
        for (int k = 0; k < 4; k++)
            block(px + (int)(H(k + 5) * 14), py + (int)(H(k + 9) * 14), 2, 2, P_ROCK);
    }
#undef H
}

static void paint_terrain(void)
{
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++)
            paint_tile(x, y);
}

/* ---- Buildings ---- */

static bool land_ok(int t) { return t != LAKE && t != MTN; }

static bool can_place(int k, int x, int y)
{
    const struct kind *d = &kinds[k];
    bool shore = false;
    for (int j = 0; j < d->h; j++)
        for (int i = 0; i < d->w; i++) {
            int X = x + i, Y = y + j;
            if (X < 0 || Y < 0 || X >= MW || Y >= MH)
                return false;
            int t = map[Y * MW + X];
            if (!land_ok(t) || occ[Y * MW + X] >= 0)
                return false;
            if (t == SHORE && by_lake(X, Y))
                shore = true;
            if (d->dune && t != DUNE)
                return false;
        }
    return !d->shore || shore;
}

static void reindex(void)
{
    for (int i = 0; i < MW * MH; i++)
        occ[i] = -1;
    for (int n = 0; n < C.nb; n++) {
        const struct building *b = &C.b[n];
        const struct kind *d = &kinds[b->kind];
        for (int j = 0; j < d->h; j++)
            for (int i = 0; i < d->w; i++)
                occ[(b->y + j) * MW + b->x + i] = (short)n;
    }
}

/* Linked: joined to the hull through tunnels, or by touching. */
static void relink(void)
{
    static u8 seen[MW * MH];
    static int queue[MW * MH];
    memset(seen, 0, sizeof seen);
    int head = 0, tail = 0;
    for (int n = 0; n < C.nb; n++)
        C.b[n].linked = false;
    for (int i = 0; i < MW * MH; i++)
        if (occ[i] >= 0 && C.b[occ[i]].kind == HULL) {
            seen[i] = 1;
            queue[tail++] = i;
        }
    while (head < tail) {
        int i = queue[head++], x = i % MW, y = i / MW;
        C.b[occ[i]].linked = true;
        static const int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};
        for (int k = 0; k < 4; k++) {
            int X = x + dx[k], Y = y + dy[k];
            if (X < 0 || Y < 0 || X >= MW || Y >= MH)
                continue;
            int q = Y * MW + X;
            if (occ[q] < 0 || seen[q])
                continue;
            seen[q] = 1;
            queue[tail++] = q;
        }
    }
}

static void totals(void)
{
    C.beds = 0;
    for (int k = 0; k < RES; k++)
        C.cap[k] = 0;
    for (int n = 0; n < C.nb; n++) {
        const struct kind *d = &kinds[C.b[n].kind];
        C.beds += d->beds;
        for (int k = 0; k < RES; k++)
            if (d->store_kind == S_ALL || d->store_kind == res_store[k])
                C.cap[k] += (float)d->store;
    }
}

/* Tiles between two buildings' edges: 0 if they touch. */
static int gap(const struct building *a, const struct building *b)
{
    const struct kind *p = &kinds[a->kind], *q = &kinds[b->kind];
    int dx = b->x - (a->x + p->w - 1), dx2 = a->x - (b->x + q->w - 1);
    int dy = b->y - (a->y + p->h - 1), dy2 = a->y - (b->y + q->h - 1);
    dx = dx > dx2 ? dx : dx2;
    dy = dy > dy2 ? dy : dy2;
    dx = dx < 0 ? 0 : dx;
    dy = dy < 0 ? 0 : dy;
    return dx > dy ? dx : dy;
}
static bool is_home(int k) { return k == HULL || k == DOME; }
static bool is_industry(int k) { return kinds[k].group == G_INDUSTRY || k == BURNER || k == REACTOR; }
enum { FLAME_REACH = 2, HOME_REACH = 3, HEAT_REACH = 3, NOISE_REACH = 2 };

/* Who is near whom: the heat each tile gets, the risky buildings by a
 * flame, the homes by industry. */
static void neighbours(void)
{
    static int burners[MAX_B], homes[MAX_B], works[MAX_B];   /* only these matter: not tunnels */
    int nburn = 0, nhome = 0, nwork = 0;
    memset(heat, 0, sizeof heat);
    homes_by_industry = 0;
    float mood_sum = 0;
    for (int n = 0; n < C.nb; n++) {
        const struct building *b = &C.b[n];
        const struct kind *d = &kinds[b->kind];
        if (b->kind == BURNER)
            burners[nburn++] = n;
        if (is_home(b->kind))
            homes[nhome++] = n;
        if (is_industry(b->kind))
            works[nwork++] = n;
        if (d->heat > 0)
            for (int y = b->y - HEAT_REACH; y < b->y + d->h + HEAT_REACH; y++)
                for (int x = b->x - HEAT_REACH; x < b->x + d->w + HEAT_REACH; x++)
                    if (x >= 0 && y >= 0 && x < MW && y < MH && heat[y * MW + x] < 200)
                        heat[y * MW + x] += (u8)d->heat;
    }
    for (int n = 0; n < C.nb; n++) {
        const struct building *b = &C.b[n];
        near_flame[n] = near_home[n] = false;
        if (b->kind == TUNNEL)
            continue;
        if (kinds[b->kind].danger)
            for (int i = 0; i < nburn && !near_flame[n]; i++)
                near_flame[n] = gap(b, &C.b[burners[i]]) <= FLAME_REACH;
        for (int i = 0; i < nhome && !near_home[n]; i++)
            near_home[n] = homes[i] != n && gap(b, &C.b[homes[i]]) <= HOME_REACH;
        if (is_home(b->kind)) {
            int noisy = 0;
            for (int i = 0; i < nwork; i++)
                noisy += gap(b, &C.b[works[i]]) <= NOISE_REACH;
            home_mood[n] = 80 - (float)noisy * 12;
            if (home_mood[n] < 20)
                home_mood[n] = 20;
            homes_by_industry += noisy > 0;
            mood_sum += home_mood[n];
        }
    }
    homes_mood = nhome ? mood_sum / (float)nhome : 80;
}

/* Waste heat warms a habitat enough to halve its heating. */
static bool heated(const struct building *b)
{
    const struct kind *d = &kinds[b->kind];
    int most = 0;
    for (int j = 0; j < d->h; j++)
        for (int i = 0; i < d->w; i++)
            if (heat[(b->y + j) * MW + b->x + i] > most)
                most = heat[(b->y + j) * MW + b->x + i];
    return most >= 2;
}

static void changed(void)
{
    reindex();
    relink();
    totals();
    neighbours();
}

/* Adds a building with no checks (loading, landing). */
static bool add(int k, int x, int y)
{
    if (C.nb == MAX_B)
        return false;
    C.b[C.nb++] = (struct building){.kind = (u8)k, .x = (u8)x, .y = (u8)y, .on = true};
    near_flame[C.nb - 1] = near_home[C.nb - 1] = false;
    return true;
}

/* 0 placed; or why not, for the note: 1 can't go there, 2 not enough parts, 3 full. */
static int place(int k, int x, int y)
{
    if (!can_place(k, x, y))
        return 1;
    if (C.res[R_PARTS] < (float)kinds[k].cost)
        return 2;
    if (!add(k, x, y))
        return 3;
    C.res[R_PARTS] -= (float)kinds[k].cost;
    changed();
    return 0;
}

/* 0 removed (half the parts back), 1 nothing there, 2 the hull stays. */
static int demolish(int x, int y)
{
    if (x < 0 || y < 0 || x >= MW || y >= MH || occ[y * MW + x] < 0)
        return 1;
    int n = occ[y * MW + x];
    if (C.b[n].kind == HULL)
        return 2;
    C.res[R_PARTS] += (float)(kinds[C.b[n].kind].cost / 2);
    C.b[n] = C.b[--C.nb];
    changed();
    return 0;
}

/* The flat, dry spot nearest the middle with room round it. */
static void landing_site(int *hx, int *hy)
{
    for (int rad = 0; rad < 60; rad++)
        for (int dy = -rad; dy <= rad; dy++)
            for (int dx = -rad; dx <= rad; dx++) {
                if ((dx < 0 ? -dx : dx) != rad && (dy < 0 ? -dy : dy) != rad)
                    continue;
                int x0 = 64 + dx - 3, y0 = 72 + dy - 3;
                bool ok = true;
                for (int y = y0; y < y0 + 7 && ok; y++)
                    for (int x = x0; x < x0 + 8 && ok; x++) {
                        int t = at(x, y);
                        if (t != ICE && t != CRATER && t != CHAN && t != DUNE)
                            ok = false;
                    }
                if (ok) {
                    *hx = x0 + 2;
                    *hy = y0 + 2;
                    return;
                }
            }
    *hx = 62;
    *hy = 70;
}

static bool new_colony(u32 seed, const char *name, int *hx, int *hy)
{
    memset(&C, 0, sizeof C);
    strlcpy(C.name, name, sizeof C.name);
    C.seed = seed;
    C.res[R_AIR] = 200;
    C.res[R_WATER] = 200;
    C.res[R_ICE] = 40;
    C.res[R_FOOD] = 300;
    C.res[R_PARTS] = 200;
    C.pop = 12;
    C.morale = 75;
    C.speed = 2;
    C.short_of = -1;
    make_map(seed);
    paint_terrain();
    landing_site(hx, hy);
    add(HULL, *hx, *hy);
    changed();
    tell("THE OCEANUS HAS LANDED", false);
    return true;
}

/* ---- The simulation: dt game seconds ---- */

static int season_now(void) { return (int)(C.t / SEASON_SECONDS) % 4; }
static int day_now(void) { return (int)(C.t / DAY_SECONDS); }

/* Methane storms blow at the equinoxes: on about half their days, for the
 * middle of the day. Worked out from the time, so nothing to save. */
static bool storm_now(void)
{
    int s = season_now();
    if (s != SPRING && s != AUTUMN)
        return false;
    double ph = C.t / DAY_SECONDS - floor(C.t / DAY_SECONDS);
    return (hsh((int)C.seed, day_now(), 9) & 1) && ph > .3 && ph < .8;
}

/* A building's power this step: winter's cold needs more heating, waste
 * heat from next door needs less, and storms spin the turbines. */
static float power_of(const struct building *b, bool storm, bool winter)
{
    float p = kinds[b->kind].power;
    if (b->kind == WIND && storm)
        p *= 2;
    if (p < 0 && winter)
        p *= 1.25f;
    if (b->kind == DOME && heated(b))
        p *= .5f;
    return p;
}

static int pick(int n) { int i = (int)(rnd() * (float)n); return i < n ? i : n - 1; }

static void blow_up(int n)
{
    const struct building *b = &C.b[n];
    const struct kind *d = &kinds[b->kind];
    for (int i = 0; i < 8; i++)
        if (blasts[i].left_ms <= 0) {
            blasts[i].x = b->x;
            blasts[i].y = b->y;
            blasts[i].w = d->w;
            blasts[i].h = d->h;
            blasts[i].left_ms = 1200;
            break;
        }
    char m[64];
    if (near_home[n] && C.pop > 0) {
        C.pop--;
        snprintf(m, sizeof m, "BLAST AT THE %s: A COLONIST DIED", d->name);
    } else
        snprintf(m, sizeof m, "BLAST AT THE %s", d->name);
    tell(m, true);
    ev_blast++;
    C.b[n] = C.b[--C.nb];
    changed();
}

static void sample(void)
{
    float *h = C.hist[C.hist_n % HIST];
    for (int k = 0; k < RES; k++)
        h[k] = C.res[k];
    h[H_POP] = (float)C.pop;
    h[H_MORALE] = C.morale;
    h[H_POWER] = C.supply - C.demand;
    C.hist_n++;
}

static void step(float dt)
{
    float *r = C.res, before[RES];
    memcpy(before, r, sizeof before);
    bool storm = storm_now(), winter = season_now() == WINTER;
    float sup = 0, dem = 0;
    for (int n = 0; n < C.nb; n++) {
        struct building *b = &C.b[n];
        const struct kind *d = &kinds[b->kind];
        b->on = b->linked;
        b->why = b->linked ? OK : UNLINKED;
        if (b->on && (b->flags & F_FROZEN)) {
            b->on = false;
            b->why = FROZEN;
        }
        if (b->on && storm && b->kind == HARVEST) {
            b->on = false;
            b->why = STORM;
        }
        for (int k = 0; k < RES && b->on; k++)
            if (d->fx[k] < 0 && r[k] <= 0) {
                b->on = false;
                b->why = NO_INPUT;
            }
        float p = power_of(b, storm, winter);
        if (p > 0 && b->on)
            sup += p;
        else if (p < 0 && b->on)
            dem -= p;
    }
    float ratio = dem > 0 && sup < dem ? sup / dem : 1;
    C.supply = sup;
    C.demand = dem;
    int greenhouses = 0;
    for (int n = 0; n < C.nb; n++) {
        struct building *b = &C.b[n];
        const struct kind *d = &kinds[b->kind];
        if (b->on && (b->flags & F_LEAK))
            b->why = LEAKING;
        if (b->flags & F_LEAK)
            r[b->kind == DOME ? R_AIR : R_CH4] -= .3f * dt;   /* a dome loses air, a tank its methane */
        if (!b->on)
            continue;
        float e = power_of(b, storm, winter) < 0 ? ratio : 1;
        if (e < 1 && b->why == OK)
            b->why = LOW_POWER;
        for (int k = 0; k < RES; k++)
            r[k] += d->fx[k] * e * dt;
        if (b->kind == GREEN) {
            greenhouses++;
            if (r[R_NH3] > 0) {
                r[R_NH3] -= FERT_USE * e * dt;
                r[R_FOOD] += d->fx[R_FOOD] * FERT_BOOST * e * dt;
            }
        }
    }
    for (int k = R_AIR; k <= R_FOOD; k += (k == R_AIR ? 1 : 3))   /* air, water, food */
        r[k] -= (float)C.pop * .02f * dt;
    int was_short = C.short_of;
    C.short_of = -1;
    for (int k = R_AIR; k <= R_FOOD; k += (k == R_AIR ? 1 : 3))
        if (r[k] <= 0)
            C.short_of = k;
    /* Full stores waste what's made, but nothing already kept is lost. */
    for (int k = 0; k < RES; k++) {
        if (r[k] < 0)
            r[k] = 0;
        float most = C.cap[k] > before[k] ? C.cap[k] : before[k];
        if (r[k] > most)
            r[k] = most;
    }

    /* Cold: short of power for a while, and buildings begin to freeze. */
    bool was_freezing = C.freezing;
    C.cold = ratio < 1 ? C.cold + dt : 0;
    C.freezing = C.cold > COLD_SECONDS;
    if (C.freezing) {
        if (!was_freezing)
            tell("POWER IS SHORT: THE COLD IS GETTING IN", true);
        C.freeze += dt;
        if (C.freeze >= FREEZE_GAP) {
            C.freeze = 0;
            static int can[MAX_B];
            int nc = 0;
            for (int n = 0; n < C.nb; n++)
                if (C.b[n].on && kinds[C.b[n].kind].power < 0 && !(C.b[n].flags & F_FROZEN))
                    can[nc++] = n;
            if (nc) {
                struct building *b = &C.b[can[pick(nc)]];
                b->flags |= F_FROZEN;
                char m[64];
                snprintf(m, sizeof m, "THE %s HAS FROZEN", kinds[b->kind].name);
                tell(m, true);
                ev_freeze++;
            }
        }
    } else
        C.freeze = 0;

    /* Leaks, now and then, in a habitat or a tank. */
    if (rnd() < dt / (float)LEAK_SECONDS) {
        static int can[MAX_B];
        int nc = 0;
        for (int n = 0; n < C.nb; n++)
            if (kinds[C.b[n].kind].leaks && !(C.b[n].flags & F_LEAK))
                can[nc++] = n;
        if (nc) {
            struct building *b = &C.b[can[pick(nc)]];
            b->flags |= F_LEAK;
            tell(b->kind == DOME ? "A HABITAT IS LEAKING AIR" : "A TANK IS LEAKING METHANE", true);
            ev_leak++;
        }
    }

    /* People: short of air, water or food, or cold, and they begin to die. */
    float grow_rate = C.morale < 20 ? 0 : C.morale < 40 ? .5f : 1;
    if (C.short_of >= 0 || C.freezing) {
        if (C.short_of >= 0 && was_short < 0)
            tell(C.short_of == R_AIR ? "AIR IS RUNNING OUT" : C.short_of == R_WATER ? "NO WATER LEFT" : "NO FOOD LEFT",
                 true);
        if (C.grow > 0)
            C.grow = 0;
        C.grow -= dt * (C.freezing ? 2 : 1);
        if (C.grow < -STARVE_SECONDS && C.pop > 0) {
            C.pop--;
            C.grow = 0;
            tell("A COLONIST HAS DIED", true);
        }
    } else if (C.beds > C.pop && r[R_AIR] > 20 && r[R_WATER] > 20 && r[R_FOOD] > 20 && grow_rate > 0) {
        if (C.grow < 0)
            C.grow = 0;
        C.grow += dt * grow_rate;
        if (C.grow > GROW_SECONDS) {
            C.grow = 0;
            C.pop++;
            tell("A NEW COLONIST HAS ARRIVED", false);
        }
    } else if (C.grow < 0)
        C.grow = 0;

    /* Morale: homes away from industry, room, greenery, and no trouble. */
    float target = homes_mood;
    if (C.beds > 0 && (float)C.pop > (float)C.beds * .8f)
        target -= 30 * ((float)C.pop / (float)C.beds - .8f) / .2f;
    target += (float)(greenhouses * 2 < 10 ? greenhouses * 2 : 10);
    if (C.short_of >= 0)
        target -= 25;
    if (C.freezing)
        target -= 25;
    if (storm)
        target -= 5;
    target = target < 0 ? 0 : target > 100 ? 100 : target;
    C.morale += (target - C.morale) * (dt / 20 < 1 ? dt / 20 : 1);

    /* Accidents: a risky plant by a flame may blow up. One at most a step. */
    for (int n = 0; n < C.nb; n++)
        if (C.b[n].on && near_flame[n] && rnd() < dt / BLAST_SECONDS) {
            blow_up(n);
            break;
        }

    C.t += dt;
    if (C.t >= C.hist_next) {
        sample();
        C.hist_next = C.t + DAY_SECONDS / 4;
    }
}

/* Mend a frozen or leaking building: 0 done, 1 nothing to mend, 2 not enough parts. */
static int mend(int n)
{
    struct building *b = &C.b[n];
    if (!(b->flags & (F_FROZEN | F_LEAK)))
        return 1;
    if (C.res[R_PARTS] < FIX_COST)
        return 2;
    C.res[R_PARTS] -= FIX_COST;
    b->flags = 0;
    return 0;
}

/* ---- Saving: Home/Settings/Oceanus/<name>.colony ----
 * The map isn't saved: its seed makes it again. */

/* Phase 2's format. Phase 1's (OCEANUS1) still opens: it had six
 * resources, no morale or history, and a 0 where the flags now go. */
#define SAVE_MAGIC "OCEANUS2"
#define SAVE_MAGIC1 "OCEANUS1"
struct save_head1 {
    char magic[8];
    u32 version, seed, nb, pop;
    float res[6];
    double t;
    float grow;
    u32 speed;
    char name[32];
};
struct save_head {
    char magic[8];
    u32 version, seed, nb, pop;
    float res[RES];
    double t;
    float grow;
    u32 speed;
    char name[32];
    float morale, cold;
    u32 hist_n, season_saved;
    float hist[HIST][HSER];
};
static bool sane(float v) { return v >= -1e9f && v < 1e9f; }   /* false for NaN too */

static bool colony_folder(char *out, usize size)
{
    char home[256];
    if (gs_get_home(home, sizeof home) < 0)
        return false;
    char settings[300];
    path_join(settings, sizeof settings, home, "Settings");
    gs_create_folder(settings);                /* login makes it, but it may have gone */
    path_join(out, size, settings, "Oceanus");
    gs_create_folder(out);                     /* already there is fine */
    return true;
}

static bool colony_path(const char *name, char *out, usize size)
{
    char folder[320], file[48];
    if (!colony_folder(folder, sizeof folder))
        return false;
    snprintf(file, sizeof file, "%s.colony", name);
    path_join(out, size, folder, file);
    return true;
}

static bool write_all(int fd, const void *p, usize n)
{
    const u8 *b = p;
    while (n) {
        i64 put = gs_write(fd, b, n);
        if (put <= 0)
            return false;
        b += put;
        n -= (usize)put;
    }
    return true;
}
static bool read_all(int fd, void *p, usize n)
{
    u8 *b = p;
    while (n) {
        i64 got = gs_read(fd, b, n);
        if (got <= 0)
            return false;
        b += got;
        n -= (usize)got;
    }
    return true;
}

static bool save_colony(void)
{
    char path[400];
    if (!colony_path(C.name, path, sizeof path))
        return false;
    int fd = gs_open(path, GS_OPEN_WRITE, "DAT");
    if (fd < 0)
        return false;
    struct save_head h;
    memset(&h, 0, sizeof h);
    memcpy(h.magic, SAVE_MAGIC, 8);
    h.version = 2;
    h.morale = C.morale;
    h.cold = C.cold;
    h.hist_n = C.hist_n;
    h.season_saved = (u32)C.season_saved;
    memcpy(h.hist, C.hist, sizeof h.hist);
    h.seed = C.seed;
    h.nb = (u32)C.nb;
    h.pop = (u32)C.pop;
    memcpy(h.res, C.res, sizeof h.res);
    h.t = C.t;
    h.grow = C.grow;
    h.speed = (u32)C.speed;
    strlcpy(h.name, C.name, sizeof h.name);
    bool ok = write_all(fd, &h, sizeof h);
    for (int n = 0; n < C.nb && ok; n++) {
        u8 rec[4] = {C.b[n].kind, C.b[n].x, C.b[n].y, C.b[n].flags};
        ok = write_all(fd, rec, 4);
    }
    ok = gs_close(fd) == GS_OK && ok;
    C.saved_day = C.t / DAY_SECONDS;
    return ok;
}

static bool load_colony(const char *name)
{
    char path[400];
    if (!colony_path(name, path, sizeof path))
        return false;
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return false;
    static struct save_head h;
    memset(&h, 0, sizeof h);
    bool ok = read_all(fd, h.magic, 8), old = false;
    if (ok && !memcmp(h.magic, SAVE_MAGIC1, 8)) {
        struct save_head1 h1;
        ok = read_all(fd, (char *)&h1 + 8, sizeof h1 - 8) && h1.version == 1;
        h.version = 2;
        h.seed = h1.seed;
        h.nb = h1.nb;
        h.pop = h1.pop;
        memcpy(h.res, h1.res, sizeof h1.res);
        h.t = h1.t;
        h.speed = h1.speed;
        h.morale = 75;
        old = true;
    } else if (ok && !memcmp(h.magic, SAVE_MAGIC, 8))
        ok = read_all(fd, (char *)&h + 8, sizeof h - 8) && h.version == 2;
    else
        ok = false;
    ok = ok && h.nb >= 1 && h.nb <= MAX_B;
    static u8 recs[MAX_B][4];
    ok = ok && read_all(fd, recs, (usize)h.nb * 4);
    gs_close(fd);
    if (!ok)
        return false;
    for (u32 n = 0; n < h.nb; n++)
        if (recs[n][0] >= KINDS || recs[n][1] >= MW || recs[n][2] >= MH)
            return false;
    memset(&C, 0, sizeof C);
    h.name[31] = 0;
    strlcpy(C.name, name, sizeof C.name);
    C.seed = h.seed;
    memcpy(C.res, h.res, sizeof C.res);
    for (int k = 0; k < RES; k++)
        if (!(C.res[k] >= 0 && C.res[k] < 1e9f))
            C.res[k] = 0;
    C.pop = (int)(h.pop < 100000 ? h.pop : 100000);
    C.t = h.t >= 0 && h.t < 1e12 ? h.t : 0;
    C.grow = 0;
    C.speed = h.speed < SPEEDS ? (int)h.speed : 2;
    C.short_of = -1;
    C.saved_day = C.t / DAY_SECONDS;
    C.morale = sane(h.morale) && h.morale >= 0 && h.morale <= 100 ? h.morale : 75;
    C.cold = sane(h.cold) && h.cold >= 0 ? h.cold : 0;
    C.season_saved = old ? (int)(C.t / SEASON_SECONDS) : (int)(h.season_saved < 1000000 ? h.season_saved : 0);
    C.hist_n = old ? 0 : h.hist_n;
    for (int i = 0; i < HIST; i++)
        for (int k = 0; k < HSER; k++)
            C.hist[i][k] = sane(h.hist[i][k]) ? h.hist[i][k] : 0;
    C.hist_next = C.t;
    make_map(C.seed);
    paint_terrain();
    for (int i = 0; i < MW * MH; i++)
        occ[i] = -1;
    for (u32 n = 0; n < h.nb; n++) {
        int k = recs[n][0], x = recs[n][1], y = recs[n][2];
        if (!can_place(k, x, y))           /* overlapping or on water: a damaged file */
            continue;
        add(k, x, y);
        C.b[C.nb - 1].flags = recs[n][3] & (F_FROZEN | F_LEAK);
        const struct kind *d = &kinds[k];
        for (int j = 0; j < d->h; j++)
            for (int i = 0; i < d->w; i++)
                occ[(y + j) * MW + x + i] = (short)(C.nb - 1);
    }
    changed();
    bool hull = false;
    for (int n = 0; n < C.nb; n++)
        hull |= C.b[n].kind == HULL;
    return hull;
}

/* The colonies saved, newest first: up to max names (without .colony). */
static int list_colonies(char (*names)[32], int max)
{
    char folder[320];
    if (!colony_folder(folder, sizeof folder))
        return 0;
    int fd = gs_open(folder, GS_OPEN_READ, NULL);
    if (fd < 0)
        return 0;
    u64 when[64];
    int n = 0;
    struct gs_file_info info;
    while (n < max && n < 64 && gs_read_folder(fd, &info) == 1) {
        usize len = strlen(info.name);
        if (len <= 7 || len - 7 >= 32 || strcmp(info.name + len - 7, ".colony"))
            continue;
        char name[32];
        memcpy(name, info.name, len - 7);
        name[len - 7] = 0;
        int at = n++;
        while (at > 0 && when[at - 1] < info.modified) {   /* newest first */
            when[at] = when[at - 1];
            memcpy(names[at], names[at - 1], 32);
            at--;
        }
        when[at] = info.modified;
        memcpy(names[at], name, 32);
    }
    gs_close(fd);
    return n;
}
