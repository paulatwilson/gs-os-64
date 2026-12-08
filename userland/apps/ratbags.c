/* Ratbags: tile coordinates stay independent of the display scale. */
#include "gs.h"
#include "ink.h"
#include "toolbox.h"
#include "ratbags/audio.h"
#include "ratbags/art.h"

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
static int scene_time, cat_timer, cat_phase, cat_hide, command_key, zoom;
static u32 elapsed;
static bool paused, music;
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
                cat_hide = q;
                break;
            }
            if (!cat_phase)
                cat_timer = 400;
        } else if (cat_phase == 1) {
            cat_phase = 2;
            cat_timer = 1800;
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
static ink_canvas *canvas;
static void rect(int x, int y, int w, int h, u32 c)
{
    ink_rect(canvas, x * zoom, y * zoom, w * zoom, h * zoom, INK_HEX(c));
}
static void words(int x, int y, const char *s, int size, u32 c)
{
    while (*s) {
        unsigned ch = (u8)*s++;
        const char *g = ch < 128 ? glyph[ch] : NULL;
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
static void sprite(int x, int y, const char *const *frame, bool rat, bool flip)
{
    static const char keys[] = "kwgpomebst";
    static const u32 colors[][10] = {
        {0x1c1418, 0xefe4cc, 0xc8b894, 0xf08c8c, 0xcdbf9f, 0x2b2440, 0xffffff, 0x2b2440, 0xf3f2ec, 0xffffff},
        {0x1c1418, 0x8a7b90, 0x5e5066, 0xd77f8f, 0, 0x8a7b90, 0xff4a3d, 0x3a3150, 0x463c5e, 0xffffff}};
    for (int j = 0; j < 16; j++)
        for (int i = 0; i < 16; i++) {
            const char *p = strchr(keys, frame[j][i]);
            if (p && colors[rat][p - keys])
                rect(x + (flip ? 15 - i : i), y + j, 1, 1, colors[rat][p - keys]);
        }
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
    const char *const *f = stand;
    bool odd = (elapsed / 120) % 2;
    static const char *const *const runs[] = {run1, run2, run3, run4};
    if (a == &mouse && scene == CAUGHT)
        f = dead;
    else if (a->trap || a->motion == SHIMMY || (a->motion == STILL && tiles[a->at] == '-'))
        f = odd ? hang1 : hang2;
    else if (a->motion == CLIMB)
        f = odd ? climb1 : climb2;
    else if (a->motion == DIG)
        f = odd ? gnaw1 : gnaw2;
    else if (a->motion == DROP)
        f = fall;
    else if (a->motion == WALK)
        f = runs[elapsed / 90 % 4];
    sprite(x, y, f, a != &mouse, a->face < 0);
    if (a->carrying)
        rect(x + 2, y + 6, 3, 3, 0xfdb827);
}
static void tile(int x, int y, char t, int hole)
{
    const struct palette *p = &palettes[theme];
    if (t == '#' || t == 'W' || t == 'T') {
        for (int j = 0; j < 2; j++) {
            int b = y + j * 8;
            rect(x, b, 16, 8, p->mortar);
            rect(x, b, 16, 7, p->brick);
            rect(x, b, 16, 1, p->hi);
            rect(x, b + 6, 16, 1, p->lo);
            rect(x + (j ? 3 : 11), b, 1, 7, t == 'T' ? p->lo : p->mortar);
        }
        if (t == 'W') {
            rect(x, y + 7, 16, 1, p->cable);
            rect(x + 2 + (elapsed / 180 % 4) * 3, y + 7, 2, 1, 0xffefac);
        }
        if (hole) {
            int h = hole > 5700 ? (6020 - hole) * 16 / 320 : hole < 700 ? hole * 16 / 700 : 16;
            rect(x, y, 16, h, 0x080910);
            if (t == 'W' && hole <= 5700) {
                rect(x, y + 7, 4, 1, p->cable);
                rect(x + 12, y + 7, 4, 1, p->cable);
                if (elapsed / 100 % 3 == 0)
                    rect(x + 4, y + 5, 1, 3, 0xfff6c8);
            }
        }
    } else if (t == 'X') {
        rect(x, y, 16, 16, p->beam);
        rect(x, y, 16, 2, p->steel);
        rect(x + 15, y + 2, 1, 14, p->bg);
        for (int j = 5; j <= 10; j += 5)
            for (int i = 3; i < 16; i += 8)
                rect(x + i, y + j, 2, 2, p->steel);
    } else if (t == 'H' || (t == 'S' && !wedges)) {
        u32 c = t == 'S' ? 0x61bb46 : p->rail;
        rect(x + 3, y, 2, 16, c);
        rect(x + 11, y, 2, 16, c);
        for (int j = 1; j < 16; j += 4)
            rect(x + 4, y + j, 7, 1, c);
    } else if (t == '-') {
        rect(x, y + 3, 16, 2, p->cable);
        for (int i = 1; i < 16; i += 4)
            rect(x + i, y + 3, 1, 1, p->hi);
    } else if (t == 'E') {
        rect(x + 1, y + 2, 14, 14, p->beam);
        rect(x + 3, y + 4, 10, 12, 0x090e12);
        if (wedges)
            for (int j = 5; j < 16; j += 3)
                rect(x + 3, y + j, 10, 2, p->steel);
        else {
            rect(x + 7, y + 6, 2, 8, 0x61bb46);
            rect(x + 5, y + 8, 6, 2, 0x61bb46);
        }
    } else if (t == 'U') {
        rect(x + 1, y + 2, 14, 14, p->stud);
        rect(x + 3, y + 4, 10, 12, 0x050709);
        rect(x + 1, y + 3, 1, 13, p->rail);
        rect(x + 14, y + 3, 1, 13, p->rail);
    }
}
static void wedge(int x, int y)
{
    for (int i = 0; i < 6; i++)
        rect(x + 2 + i * 2, y + 13 - i, 2, 2 + i, 0xfdb827);
    rect(x + 2, y + 14, 12, 2, 0xc9781a);
    rect(x + 10, y + 10, 2, 2, 0xd9921f);
}
static void title_screen(void)
{
    rect(0, 0, 448, 272, 0x0d1529);
    for (int i = 0; i < 60; i++)
        rect(i * 97 % 448, i * 53 % 120, 1, 1, 0xadb2c7);
    ink_circle(canvas, 404 * zoom, 44 * zoom, 22 * zoom, INK_HEX(0xffd76a));
    for (int i = 0; i < 4; i++)
        ink_circle(canvas, (395 + i * 5) * zoom, (38 + i % 2 * 14) * zoom, 3 * zoom, INK_HEX(0xe8ab2e));
    for (int j = 0; j < 54; j++)
        rect(224 - j * 4, 97 + j, 1 + j * 8, 1, 0x24181a);
    rect(24, 150, 400, 122, 0x1a1210);
    for (int x = 24; x < 424; x += 16) {
        tile(x, 256, '#', 0);
        if (x < 200 || x > 232)
            tile(x, 206, '#', 0);
    }
    for (int y = 160; y < 256; y += 16)
        tile(208, y, 'H', 0);
    for (int i = 0; i < 5; i++) {
        int x = 42 + i * 78, y = i % 2 ? 222 : 170;
        rect(x, y, 28, 22, 0x090d14);
        if ((elapsed / 420 + i) % 5) {
            rect(x + 8, y + 9, 2, 1, 0xff4a3d);
            rect(x + 14, y + 9, 2, 1, 0xff4a3d);
        }
    }
    wedge(330, 186);
    rect(30, 151, 388, 2, 0xe48b4c);
    sprite(30 + elapsed / 28 % 373, 149, elapsed / 140 % 2 ? hang1 : hang2, false, false);
    centered(32, "RATBAGS", 6, 0xc9781a);
    centered(29, "RATBAGS", 6, 0xffdb80);
    centered(83, "A CHEESE HEIST IN SIX HOUSES", 1, 0xc9d1e0);
    centered(121, "PRESS SPACE TO RAID", 2, 0xffffff);
}
static void paint(ink_canvas *c)
{
    canvas = c;
    if (scene == TITLE) {
        title_screen();
        return;
    }
    const struct palette *p = &palettes[theme];
    ink_fill(c, INK_HEX(p->bg));
    for (int x = 40; x < 448; x += 64)
        rect(x, 0, 2, 256, p->stud);
    for (int i = 0; i < CELLS; i++) {
        int x = i % COLS * 16, y = i / COLS * 16;
        tile(x, y, tiles[i], holes[i]);
        if (cheese[i])
            wedge(x, y);
    }
    for (int i = 0; i < rat_count; i++)
        draw_actor(&rats[i]);
    if (mouse.at >= 0)
        draw_actor(&mouse);
    if (cat_phase == 2) {
        int x = cat_hide % COLS * 16 - 10, y = cat_hide / COLS * 16 - 27;
        rect(x, y, 37, 22, 0x08080e);
        for (int i = 0; i < 2; i++) {
            rect(x + i * 28, y - 5, 7, 8, 0x08080e);
            rect(x + 6 + i * 17, y + 8, 7, 3, 0xcad775);
            rect(x + 9 + i * 17, y + 8, 1, 3, 0x090a08);
        }
    }
    char hud[80];
    snprintf(hud, sizeof hud, "CHEESE %d/%d  SCORE %06d", total - wedges, total, score);
    rect(0, 256, 448, 16, 0x06090c);
    words(6, 261, hud, 1, 0xf2e4c9);
    sprite(182, 256, stand, false, false);
    snprintf(hud, sizeof hud, "X%d   %02d %s", lives, house, title);
    words(201, 261, hud, 1, 0xf2e4c9);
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
        rect(64, 103, 320, 50, 0x080d13);
        centered(115, label, 2, 0xffdb80);
        if (scene == OVER || scene == FINISH || scene == BAD_FILE)
            centered(139, "SPACE TO RESTART", 1, 0xffffff);
    } else if (cat_phase == 1) {
        rect(100, 0, 248, 13, 0x090d12);
        centered(3, "RATS ARE FLEEING - HIDE IN A RECESS", 1, 0xffdb80);
    }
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
        chip_silence();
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
    zoom = gs_display_size(&screen) == GS_OK && screen.scale && screen.width / screen.scale >= 960 &&
                   screen.height / screen.scale >= 640
               ? 2
               : 1;
    window = tb_new_window("Ratbags", 17 * zoom - 2, 56 * zoom - 4, TB_WINDOW_CLOSE | TB_WINDOW_FIXED_SIZE);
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
    audio_init();
    int timer = tb_set_timer(32, true);
    if (!timer) {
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
        if (event.kind != TB_EVENT_TIMER)
            continue;
        u64 now = gs_uptime(), delta = now - last;
        last = now;
        if (tb_window_background(window)) {
            if (!background) {
                chip_silence();          /* the effects stop; the theme is held */
                theme_wanted(false);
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
            audio_tick(now, scene == TITLE || (music && scene == RAID));
        }
        tb_redraw_window(window);
    }
    gs_sound_quiet();
    tb_end();
    return 0;
}
