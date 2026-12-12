/* Little Foxcroft: the world. Rooms are read from text files in the
 * package's Rooms folder (disk/foxcroft/rooms), so a room's words, its
 * walkable ground, its exits and the things in it live outside the
 * program, as AGI kept its logic and pictures in resources. The puzzles
 * (flags and points) are here, in puzzles.h. docs/foxcroft-spec.md.
 *
 * A room file is `name = value` lines:
 *   name, picture, music       its name, its background SVG, its song
 *   scale = Y0 S0 Y1 S1        Evelyn's size at two heights (perspective)
 *   start = X Y                where a new game starts her (room 1)
 *   walk = [FLAG] x,y x,y ...  ground she can walk on (any number, joined)
 *   block = x,y ...            ground she can't (a pot, a post, a trunk)
 *   exit = [FLAG] X Y W H ROOM TX TY   step in the box: off to ROOM at
 *                              (TX, TY); -1 keeps that coordinate
 *   front = [FLAG] NAME X Y W H BASE   a piece: drawn over her when her
 *                              feet are above BASE (she's behind it);
 *                              BASE 0: always behind her (light on a floor)
 *   person = [FLAG] KEY X Y VIEW [NOUN]   someone standing there, feet at
 *                              (X, Y), facing VIEW (front, front-right ...)
 *                              when Evelyn's far off, turning to her when
 *                              she's near; idling, and talking when she's
 *                              spoken to through NOUN (a thing's noun)
 *   run = [FLAG] KEY x,y x,y ...   while FLAG holds, the person KEY runs
 *                              round and round these points; when it
 *                              stops, they walk back to their own place
 *   shout = KEY TEXT | TEXT ...   what they shout, a line every 2 s, as
 *                              they run (after their person line)
 *   door = NAME X Y W H        a door that opens: pictures NAME-0 (shut)
 *                              to NAME-3 (open), swapped as it swings.
 *                              OPEN DOOR sets the flag `door`
 *   look = TEXT                the room, when she looks round
 *   thing = NOUNS | X Y | TEXT nouns (commas between), where it is, how it looks
 *   say = VERB NOUN | TEXT     what happens when she does that to it
 * A FLAG word in front of walk, block, exit, front, person and run lines
 * (toll, door) means: only once that flag is set; !FLAG: only until it is. Room units are 384 by 192. */
#ifndef FOXCROFT_WORLD_H
#define FOXCROFT_WORLD_H

#include "gs.h"
#include "ink.h"

enum { ROOMS = 6, MAX_POLY = 24, MAX_WALKS = 6, MAX_BLOCKS = 8, MAX_EXITS = 6, MAX_FRONTS = 8, MAX_PEOPLE = 4, MAX_RUNS = 2, DOOR_STEPS = 4,
       MAX_THINGS = 28, MAX_SAYS = 48 };

struct poly { int n; float x[MAX_POLY], y[MAX_POLY]; char flag[12]; };
struct exit_ { float x, y, w, h, tx, ty; int room; char flag[12]; };
struct front { char name[32]; float x, y, w, h, base; char flag[12]; ink_picture *pic; };
struct person {
    char key[16], view[16], noun[24], flag[12];
    float x, y;                           /* their own place */
    char *shouts;                         /* shout =, | between; or NULL */
    /* as the game goes: */
    float at_x, at_y, walked;             /* where they are, how far they've walked */
    int route_at, view_now;
    bool placed, moving;
};
struct run { char key[16], flag[12]; struct poly path; };
struct door { char name[32]; float x, y, w, h; ink_picture *pic[DOOR_STEPS]; };
struct thing { char *nouns; float x, y; char *text; };
struct say { char verb[16]; char noun[32]; char *text; };

struct room {
    bool loaded;
    char name[48], picture[32], music[24];
    float y0, s0, y1, s1, start_x, start_y;
    struct poly walk[MAX_WALKS], block[MAX_BLOCKS];
    int walks, blocks;
    struct exit_ exits[MAX_EXITS];
    int exit_count;
    struct front fronts[MAX_FRONTS];
    int front_count;
    struct person people[MAX_PEOPLE];
    int person_count;
    struct run runs[MAX_RUNS];
    int run_count;
    bool has_door;
    struct door door;
    char *look;
    struct thing things[MAX_THINGS];
    int thing_count;
    struct say says[MAX_SAYS];
    int say_count;
    ink_picture *background;
};
static struct room rooms[ROOMS + 1];
static char package[200];             /* /Volume/Apps/Games/Little Foxcroft */
static char bad_file[96];             /* the first file that wouldn't load */

/* ---- small string helpers (libgs keeps to the essentials) ---- */
static char *copy_text(const char *s)
{
    usize n = strlen(s) + 1;
    char *c = malloc(n);
    if (c)
        memcpy(c, s, n);
    return c;
}
static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static bool space(char c) { return c == ' ' || c == '\t'; }
static const char *skip_space(const char *s)
{
    while (space(*s))
        s++;
    return s;
}
static float number(const char **s)
{
    const char *p = skip_space(*s);
    bool neg = *p == '-';
    if (neg || *p == '+')
        p++;
    float v = 0, scale = 0;
    for (; (*p >= '0' && *p <= '9') || *p == '.'; p++) {
        if (*p == '.')
            scale = 1;
        else if (scale)
            v += (float)(*p - '0') * (scale /= 10);
        else
            v = v * 10 + (float)(*p - '0');
    }
    *s = p;
    return neg ? -v : v;
}
static bool starts_with_word(const char *s, const char *w)
{
    usize n = strlen(w);
    return !strncmp(s, w, n) && (!s[n] || s[n] == ' ' || s[n] == ',' || s[n] == '|');
}
static bool has_word(const char *s, const char *w)
{
    usize n = strlen(w);
    for (const char *p = s; *p; p++)
        if ((p == s || p[-1] == ' ') && !strncmp(p, w, n) && (!p[n] || p[n] == ' '))
            return true;
    return false;
}
/* A flag word at the front of a line: letters only, or ! and letters
 * (only until the flag is set). */
static const char *flag_word(const char *s, char *flag, int size)
{
    s = skip_space(s);
    int n = s[0] == '!' ? 1 : 0;
    while (s[n] >= 'a' && s[n] <= 'z')
        n++;
    if (n == 1 && s[0] == '!')
        n = 0;
    flag[0] = 0;
    if (n && n < size && (s[n] == ' ')) {
        memcpy(flag, s, (usize)n);
        flag[n] = 0;
        return s + n;
    }
    return s;
}
static void read_points(const char *s, struct poly *p)
{
    p->n = 0;
    while (p->n < MAX_POLY) {
        s = skip_space(s);
        if (!*s)
            break;
        p->x[p->n] = number(&s);
        if (*s != ',')
            break;
        s++;
        p->y[p->n] = number(&s);
        p->n++;
    }
}

static int read_file(const char *path, char **out)
{
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return fd;
    usize room = 16384, used = 0;
    char *buf = malloc(room);
    while (buf) {
        if (used + 1 >= room) {
            if (room > (1u << 20))
                break;
            char *more = realloc(buf, room * 2);
            if (!more)
                break;
            buf = more;
            room *= 2;
        }
        int n = gs_read(fd, buf + used, room - 1 - used);
        if (n <= 0)
            break;
        used += (usize)n;
    }
    gs_close(fd);
    if (!buf)
        return GS_ERR_NO_MEMORY;
    buf[used] = 0;
    *out = buf;
    return (int)used;
}

static bool load_room(int n)
{
    struct room *r = &rooms[n];
    if (r->loaded)
        return true;
    char path[260], *file;
    snprintf(path, sizeof path, "%s/Rooms/%d.txt", package, n);
    if (read_file(path, &file) < 0) {
        snprintf(bad_file, sizeof bad_file, "Rooms/%d.txt", n);
        return false;
    }
    memset(r, 0, sizeof *r);
    r->y0 = 120, r->s0 = .6f, r->y1 = 192, r->s1 = .95f;
    for (char *line = file; *line;) {
        char *end = strchr(line, '\n');
        if (end)
            *end = 0;
        for (char *c = line; *c; c++)
            if (*c == '\r')
                *c = 0;
        const char *s = skip_space(line);
        const char *eq = strchr(s, '=');
        if (*s && *s != '#' && eq) {
            char key[16];
            int k = 0;
            while (s + k < eq && !space(s[k]) && k < 15)
                key[k] = s[k], k++;
            key[k] = 0;
            const char *v = skip_space(eq + 1);
            if (!strcmp(key, "name"))
                strlcpy(r->name, v, sizeof r->name);
            else if (!strcmp(key, "picture"))
                strlcpy(r->picture, v, sizeof r->picture);
            else if (!strcmp(key, "music"))
                strlcpy(r->music, v, sizeof r->music);
            else if (!strcmp(key, "scale")) {
                r->y0 = number(&v), r->s0 = number(&v), r->y1 = number(&v), r->s1 = number(&v);
            } else if (!strcmp(key, "start")) {
                r->start_x = number(&v), r->start_y = number(&v);
            } else if (!strcmp(key, "walk") && r->walks < MAX_WALKS) {
                struct poly *p = &r->walk[r->walks++];
                read_points(flag_word(v, p->flag, sizeof p->flag), p);
            } else if (!strcmp(key, "block") && r->blocks < MAX_BLOCKS) {
                struct poly *p = &r->block[r->blocks++];
                read_points(flag_word(v, p->flag, sizeof p->flag), p);
            } else if (!strcmp(key, "run") && r->run_count < MAX_RUNS) {
                struct run *u = &r->runs[r->run_count++];
                v = skip_space(flag_word(v, u->flag, sizeof u->flag));
                int i = 0;
                while (*v && !space(*v) && i < 15)
                    u->key[i++] = *v++;
                u->key[i] = 0;
                read_points(v, &u->path);
            } else if (!strcmp(key, "exit") && r->exit_count < MAX_EXITS) {
                struct exit_ *e = &r->exits[r->exit_count++];
                v = flag_word(v, e->flag, sizeof e->flag);
                e->x = number(&v), e->y = number(&v), e->w = number(&v), e->h = number(&v);
                e->room = (int)number(&v), e->tx = number(&v), e->ty = number(&v);
            } else if (!strcmp(key, "front") && r->front_count < MAX_FRONTS) {
                struct front *f = &r->fronts[r->front_count++];
                v = skip_space(flag_word(v, f->flag, sizeof f->flag));
                int i = 0;
                while (*v && !space(*v) && i < 31)
                    f->name[i++] = *v++;
                f->name[i] = 0;
                f->x = number(&v), f->y = number(&v), f->w = number(&v), f->h = number(&v), f->base = number(&v);
            } else if (!strcmp(key, "person") && r->person_count < MAX_PEOPLE) {
                struct person *o = &r->people[r->person_count++];
                /* A flag only if a word follows it: the key is letters too. */
                const char *after = skip_space(flag_word(v, o->flag, sizeof o->flag));
                if (o->flag[0] && !((*after >= 'a' && *after <= 'z') || (*after >= 'A' && *after <= 'Z')))
                    o->flag[0] = 0;
                else
                    v = after;
                v = skip_space(v);
                int i = 0;
                while (*v && !space(*v) && i < 15)
                    o->key[i++] = *v++;
                o->key[i] = 0;
                o->x = number(&v), o->y = number(&v);
                v = skip_space(v);
                for (i = 0; *v && !space(*v) && i < 15;)
                    o->view[i++] = *v++;
                o->view[i] = 0;
                strlcpy(o->noun, skip_space(v), sizeof o->noun);
            } else if (!strcmp(key, "shout")) {
                char who[16];
                int i = 0;
                while (*v && !space(*v) && i < 15)
                    who[i++] = *v++;
                who[i] = 0;
                for (int k = 0; k < r->person_count; k++)
                    if (!strcmp(r->people[k].key, who) && !r->people[k].shouts)
                        r->people[k].shouts = copy_text(skip_space(v));
            } else if (!strcmp(key, "door")) {
                struct door *o = &r->door;
                int i = 0;
                while (*v && !space(*v) && i < 31)
                    o->name[i++] = *v++;
                o->name[i] = 0;
                o->x = number(&v), o->y = number(&v), o->w = number(&v), o->h = number(&v);
                r->has_door = true;
            } else if (!strcmp(key, "look"))
                r->look = copy_text(v);
            else if (!strcmp(key, "thing") && r->thing_count < MAX_THINGS) {
                char *bar = strchr(v, '|'), *bar2 = bar ? strchr(bar + 1, '|') : NULL;
                if (bar && bar2) {
                    struct thing *t = &r->things[r->thing_count++];
                    *bar = 0;
                    char *e = bar - 1;
                    while (e > v && space(*e))
                        *e-- = 0;
                    t->nouns = copy_text(v);
                    const char *q = bar + 1;
                    t->x = number(&q), t->y = number(&q);
                    t->text = copy_text(skip_space(bar2 + 1));
                }
            } else if (!strcmp(key, "say") && r->say_count < MAX_SAYS) {
                char *bar = strchr(v, '|');
                const char *text = bar ? skip_space(bar + 1) : "";
                if (bar && *text) {
                    struct say *y = &r->says[r->say_count++];
                    *bar = 0;
                    int i = 0;
                    while (*v && !space(*v) && i < 15)
                        y->verb[i++] = *v++;
                    y->verb[i] = 0;
                    v = skip_space(v);
                    strlcpy(y->noun, v, sizeof y->noun);
                    for (char *e = y->noun + strlen(y->noun); e > y->noun && space(e[-1]);)
                        *--e = 0;
                    y->text = copy_text(text);
                }
            }
        }
        if (!end)
            break;
        line = end + 1;
    }
    free(file);
    char why[80];
    snprintf(path, sizeof path, "%s/Pictures/%s.svg", package, r->picture);
    r->background = ink_open_picture(path, why, sizeof why);
    if (!r->background) {
        snprintf(bad_file, sizeof bad_file, "Pictures/%s.svg: %s", r->picture, why);
        return false;
    }
    for (int i = 0; i < r->front_count; i++) {
        snprintf(path, sizeof path, "%s/Pictures/%s.svg", package, r->fronts[i].name);
        r->fronts[i].pic = ink_open_picture(path, why, sizeof why);
        if (!r->fronts[i].pic) {
            snprintf(bad_file, sizeof bad_file, "Pictures/%s.svg: %s", r->fronts[i].name, why);
            return false;
        }
    }
    for (int i = 0; r->has_door && i < DOOR_STEPS; i++) {
        snprintf(path, sizeof path, "%s/Pictures/%s-%d.svg", package, r->door.name, i);
        r->door.pic[i] = ink_open_picture(path, why, sizeof why);
        if (!r->door.pic[i]) {
            snprintf(bad_file, sizeof bad_file, "Pictures/%s-%d.svg: %s", r->door.name, i, why);
            return false;
        }
    }
    r->loaded = true;
    return true;
}

/* ---- the ground: inside any walk, outside every block ---- */
static bool flag_set(const char *name);
static bool inside(const struct poly *p, float x, float y)
{
    bool in = false;
    for (int i = 0, j = p->n - 1; i < p->n; j = i++)
        if ((p->y[i] > y) != (p->y[j] > y) &&
            x < (p->x[j] - p->x[i]) * (y - p->y[i]) / (p->y[j] - p->y[i]) + p->x[i])
            in = !in;
    return in;
}
static bool walkable(const struct room *r, float x, float y)
{
    bool ok = false;
    for (int i = 0; i < r->walks && !ok; i++)
        if (!r->walk[i].flag[0] || flag_set(r->walk[i].flag))
            ok = inside(&r->walk[i], x, y);
    for (int i = 0; i < r->blocks && ok; i++)
        if ((!r->block[i].flag[0] || flag_set(r->block[i].flag)) && inside(&r->block[i], x, y))
            ok = false;
    return ok;
}
static float depth_scale(const struct room *r, float y)
{
    float t = (y - r->y0) / (r->y1 - r->y0);
    if (t < 0)
        t = 0;
    if (t > 1.15f)
        t = 1.15f;
    return r->s0 + (r->s1 - r->s0) * t;
}

#endif
