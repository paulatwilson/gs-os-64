/* Oceanus: the colony itself. The map (made from one seed number, the
 * same way as the design pack, so a seed gives the same map in both), the
 * buildings, the simulation, and saving. Nothing here draws or reads keys,
 * apart from painting the terrain picture once a map is made. Phase 1 of
 * docs/titan-spec.md: Titan only. */

enum { MW = 128, MH = 128, MAX_B = 4000 };

static u8 map[MW * MH];
static u8 *terr;                     /* the terrain picture: MW*T by MH*T, one palette byte a point */
static short occ[MW * MH];             /* the building on each tile, or -1 */

/* ---- Resources ---- */

enum { R_AIR, R_WATER, R_ICE, R_CH4, R_FOOD, R_PARTS, RES };
static const char *const res_name[RES] = {"AIR", "WATER", "ICE", "CH4", "FOOD", "PARTS"};

/* ---- Kinds of building ---- */

enum { G_LIVING, G_LIFE, G_POWER, G_FOOD, G_INDUSTRY, G_SPACE, G_MOVE };
static const u32 group_colour[] = {0x009ddc, 0x6cc0dc, 0xfdb827, 0x61bb46, 0xf5821f, 0x963d97, 0xa8998a};

struct kind {
    const char *name, *about;
    int w, h, cost, group;
    float power;                     /* made (+) or used (-), a second */
    float fx[R_PARTS];               /* air, water, ice, methane, food: made or used, a second */
    int beds, store;
    bool shore;                      /* must sit on the shore of a lake */
};
static const struct kind kinds[KINDS] = {
    [HULL]     = {"OCEANUS HULL", "THE SHIP. HOME FOR THE FIRST TWELVE", 3, 2, 0, G_LIVING, 6, {.1f}, 12, 400, false},
    [DOME]     = {"HABITAT", "HABITAT DOME: 20 BEDS", 2, 2, 30, G_LIVING, -2, {0}, 20, 0, false},
    [MINE]     = {"ICE MINE", "ICE MINE: DIGS ICE", 1, 1, 10, G_LIFE, -1, {0, 0, 1.2f}, 0, 0, false},
    [MELTER]   = {"MELTER", "MELTER: ICE INTO WATER", 1, 1, 10, G_LIFE, -1, {0, 1, -1}, 0, 0, false},
    [SPLITTER] = {"SPLITTER", "SPLITTER: WATER INTO AIR", 1, 1, 15, G_LIFE, -3, {.45f, -.5f}, 0, 0, false},
    [GREEN]    = {"GREENHOUSE", "GREENHOUSE: WATER INTO FOOD", 2, 2, 25, G_FOOD, -4, {0, -.3f, 0, 0, 1}, 0, 0, false},
    [BURNER]   = {"BURNER", "BURNER: BIG POWER, BURNS AIR", 1, 1, 15, G_POWER, 9, {-.8f, .2f, 0, -.4f}, 0, 0, false},
    [WIND]     = {"TURBINE", "WIND TURBINE: A LITTLE POWER", 1, 1, 6, G_POWER, 1, {0}, 0, 0, false},
    [REACTOR]  = {"REACTOR", "FISSION REACTOR: CLEAN POWER", 2, 2, 80, G_POWER, 30, {0}, 0, 0, false},
    [SCRUBBER] = {"SCRUBBER", "SCRUBBER: METHANE FROM THE AIR", 1, 1, 12, G_INDUSTRY, -1, {0, 0, 0, .3f}, 0, 0, false},
    [PUMP]     = {"LAKE PUMP", "LAKE PUMP: ON A SHORE ONLY", 1, 1, 12, G_INDUSTRY, -1, {0, 0, 0, 1}, 0, 0, true},
    [TANK]     = {"TANK", "TANK: STORES 300 MORE OF ALL", 1, 1, 5, G_INDUSTRY, 0, {0}, 0, 300, false},
    [PAD]      = {"LANDING PAD", "LANDING PAD: FOR SHIPS LATER", 2, 2, 20, G_SPACE, 0, {0}, 0, 0, false},
    [TUNNEL]   = {"TUNNEL", "TUNNEL: LINKS BUILDINGS UP", 1, 1, 1, G_MOVE, 0, {0}, 0, 0, false},
};
/* The build panel's order. */
static const int build_list[] = {DOME, MINE, MELTER, SPLITTER, GREEN, BURNER, WIND, REACTOR, SCRUBBER, PUMP, TANK,
                                 PAD, TUNNEL};
enum { BUILDS = (int)(sizeof build_list / sizeof build_list[0]) };

/* Why a building isn't working. */
enum { OK, UNLINKED, NO_INPUT, LOW_POWER };

struct building {
    u8 kind, x, y, why;
    bool on, linked;
};

/* ---- The colony ---- */

enum { SPEEDS = 4 };
static const float speed_factor[SPEEDS] = {0, .5f, 1, 4};
static const char *const speed_name[SPEEDS] = {"PAUSED", "SLOW", "NORMAL", "FAST"};

#define DAY_SECONDS 120.0          /* one Titan day (16 Earth days) at normal speed */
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
    int beds, cap;
    int short_of;                     /* -1, or the R_ people are short of */
    double saved_day;                 /* the autosave last done, in days */
} C;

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
    C.beds = C.cap = 0;
    for (int n = 0; n < C.nb; n++) {
        C.beds += kinds[C.b[n].kind].beds;
        C.cap += kinds[C.b[n].kind].store;
    }
}

static void changed(void)
{
    reindex();
    relink();
    totals();
}

/* Adds a building with no checks (loading, landing). */
static bool add(int k, int x, int y)
{
    if (C.nb == MAX_B)
        return false;
    C.b[C.nb++] = (struct building){.kind = (u8)k, .x = (u8)x, .y = (u8)y, .on = true};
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

static void step(float dt)
{
    float *r = C.res;
    float sup = 0, dem = 0;
    for (int n = 0; n < C.nb; n++) {
        struct building *b = &C.b[n];
        const struct kind *d = &kinds[b->kind];
        b->on = b->linked;
        b->why = b->linked ? OK : UNLINKED;
        for (int k = 0; k < R_PARTS && b->on; k++)
            if (d->fx[k] < 0 && r[k] <= 0) {
                b->on = false;
                b->why = NO_INPUT;
            }
        if (d->power > 0 && b->on)
            sup += d->power;
        else if (d->power < 0 && b->on)
            dem -= d->power;
    }
    float ratio = dem > 0 && sup < dem ? sup / dem : 1;
    C.supply = sup;
    C.demand = dem;
    for (int n = 0; n < C.nb; n++) {
        struct building *b = &C.b[n];
        const struct kind *d = &kinds[b->kind];
        if (!b->on)
            continue;
        float e = d->power < 0 ? ratio : 1;
        if (e < 1)
            b->why = LOW_POWER;
        for (int k = 0; k < R_PARTS; k++)
            r[k] += d->fx[k] * e * dt;
    }
    for (int k = R_AIR; k <= R_FOOD; k += (k == R_AIR ? 1 : 3))   /* air, water, food */
        r[k] -= (float)C.pop * .02f * dt;
    int was_short = C.short_of;
    C.short_of = -1;
    for (int k = R_AIR; k <= R_FOOD; k += (k == R_AIR ? 1 : 3))
        if (r[k] <= 0)
            C.short_of = k;
    for (int k = 0; k < R_PARTS; k++)
        r[k] = r[k] < 0 ? 0 : r[k] > (float)C.cap ? (float)C.cap : r[k];
    if (C.short_of >= 0) {
        if (was_short < 0)
            tell(C.short_of == R_AIR ? "AIR IS RUNNING OUT" : C.short_of == R_WATER ? "NO WATER LEFT" : "NO FOOD LEFT",
                 true);
        if (C.grow > 0)
            C.grow = 0;
        C.grow -= dt;
        if (C.grow < -STARVE_SECONDS && C.pop > 0) {
            C.pop--;
            C.grow = 0;
            tell("A COLONIST HAS DIED", true);
        }
    } else if (C.beds > C.pop && r[R_AIR] > 20 && r[R_WATER] > 20 && r[R_FOOD] > 20) {
        if (C.grow < 0)
            C.grow = 0;
        C.grow += dt;
        if (C.grow > GROW_SECONDS) {
            C.grow = 0;
            C.pop++;
            tell("A NEW COLONIST HAS ARRIVED", false);
        }
    } else if (C.grow < 0)
        C.grow = 0;
    C.t += dt;
}

/* ---- Saving: Home/Settings/Oceanus/<name>.colony ----
 * The map isn't saved: its seed makes it again. */

#define SAVE_MAGIC "OCEANUS1"
struct save_head {
    char magic[8];
    u32 version, seed, nb, pop;
    float res[RES];
    double t;
    float grow;
    u32 speed;
    char name[32];
};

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
    h.version = 1;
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
        u8 rec[4] = {C.b[n].kind, C.b[n].x, C.b[n].y, 0};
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
    struct save_head h;
    bool ok = read_all(fd, &h, sizeof h) && !memcmp(h.magic, SAVE_MAGIC, 8) && h.version == 1 &&
              h.nb >= 1 && h.nb <= MAX_B;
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
    make_map(C.seed);
    paint_terrain();
    for (int i = 0; i < MW * MH; i++)
        occ[i] = -1;
    for (u32 n = 0; n < h.nb; n++) {
        int k = recs[n][0], x = recs[n][1], y = recs[n][2];
        if (!can_place(k, x, y))           /* overlapping or on water: a damaged file */
            continue;
        add(k, x, y);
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
