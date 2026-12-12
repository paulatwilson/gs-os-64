/* Little Foxcroft: "The Unmaking of Little Foxcroft", a graphical
 * adventure in the Sierra way (Paul's idea, 8 Dec 2026): walk Evelyn
 * Highblossom about with the arrow keys or the mouse, and type what she
 * should do. The first piece of our own AGI-like engine.
 *
 * The world (rooms, words, ground, exits) is read from the package's
 * Rooms folder (foxcroft/world.h), the parser is foxcroft/parser.h and
 * the puzzles foxcroft/puzzles.h. Pictures are SVG (tools/foxcroft/),
 * people as frames: eight views, eight steps each (figures, below);
 * drawn by Ink once at the window's size; on the GPU (paint_gpu) they're
 * kept pictures and a kept layer, as in Ratbags, and everything else
 * (words, boxes, smoke, ripples, the pub's sign) is Ink, drawn by the GPU
 * through the frame's canvas. With no GPU, paint draws the same picture
 * with Ink. Music and sounds through Music Shop. All words in Ada.64.
 * docs/foxcroft-spec.md. */
#include "gs.h"
#include "ink.h"
#include "foundry.h"
#include "math.h"
#include "toolbox.h"
#include "keyboard.h"
#include "musicshop.h"
#include "common/theme.h"
#include "foxcroft/world.h"
#include "foxcroft/parser.h"
#include "foxcroft/puzzles.h"

#define GAME "Little Foxcroft"
enum { GAME_W = 384, GAME_H = 216, STATUS_H = 12, PIC_Y = 12, PIC_H = 192 };
enum scene { TITLE, PLAY, ENDING, BROKEN };
enum arrow { RIGHT, LEFT, DOWN, UP };

static enum scene scene = TITLE;
static tb_window *window;
static ink_font *font;
static bool sound_on = true;
static u32 elapsed;                       /* ms the game has run */
static char typed[64];                    /* the parser line */
static int typed_len;
static char message[1200];                /* the narrator's box; empty: none */
static u32 message_at;
static int view;                          /* which way she faces: 0 towards us, then round by the right (view_names) */
static bool walking;
static float walked;                      /* room units walked: picks the frame */
static int key_dir = -1;                  /* AGI-style: an arrow tapped keeps her going */
static u64 key_down_at;
static bool target_on;                    /* clicked somewhere: she walks there */
static int route_len, route_at;
static float target_x, target_y;
static int fade;                          /* ms left of a fade between rooms */
static int pending_room = -1;
static bool visited[ROOMS + 1];
static float pending_x, pending_y;
static bool pending_door;                 /* going through the door: she comes out facing us */
static bool wait_release;                 /* through the door with an arrow held: let go first, or she'd walk straight back */
static float door_at;                     /* the door's swing: 0 shut to DOOR_STEPS - 1 open */
static u32 next_bird, next_fish;
static ink_picture *title_pic;

/* ---- figures: people (and the hound) as frames ----
 * tools/foxcroft/cast/frames.py draws each in eight views, standing
 * (frame 0) and eight steps of a walk (1 to 8): Pictures/KEY-VIEW-N.svg;
 * and for the people, eight frames each of idling, talking and taking:
 * KEY-ACT-VIEW-N.svg, N 1 to 8. A frame is read when it's first wanted,
 * not all at the start. */
enum { VIEWS = 8, STEPS = 8, ACTS = 4, FISH = 12, FISH_AIR = 7, FIGURES = 8 };
enum act { WALK, IDLE, TALK, TAKE };
static const char *const act_names[ACTS] = {"", "idle", "talk", "take"};
#define STEP_LENGTH 5.625f                /* room units a step frame, at full size: 45 a whole cycle */
static const char *const view_names[VIEWS] = {"front", "front-right", "right", "back-right",
                                              "back", "back-left", "left", "front-left"};
struct figure {
    char key[16];
    float w, h, foot_x, foot_y;           /* the frame in room units at full size, and where its feet are */
    ink_picture *frame[ACTS][VIEWS][STEPS + 1];
    bool tried[ACTS][VIEWS][STEPS + 1];
};
static struct figure evelyn = {.key = "evelyn", .w = 48, .h = 72, .foot_x = 24, .foot_y = 67.5f};
static struct figure hound = {.key = "hound", .w = 72, .h = 72, .foot_x = 36, .foot_y = 67.5f};
static struct figure people_figs[FIGURES];   /* the people in rooms, by key, as they're met */
static int talker = -1;                   /* the person in this room who's talking (room's people[]) */
static u32 talk_until;
static ink_picture *fish[FISH];
static void move_people(int dt);
static void drop_soot(void);
static int soot_count;
static bool fish_tried;

/* ---- small things the world needs ---- */
static u32 hash(u32 n)
{
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    return n ^ (n >> 16);
}
static unsigned random_below(unsigned n)
{
    u32 r;
    gs_random(&r, sizeof r);
    return n ? r % n : 0;
}
static void tell(const char *text)
{
    strlcpy(message, text, sizeof message);
    message_at = elapsed;
    talk_until = elapsed + 600 + (u32)strlen(text) * 35;   /* about as long as it takes to say */
    walking = target_on = false;
    key_dir = -1;
}
static void play(const char *name)
{
    if (!sound_on)
        return;
    char path[260];
    snprintf(path, sizeof path, "%s/Sounds/%s.wav", package, name);
    gs_play_sound(path, NULL);
}
static void points(int n)
{
    score += n;
    if (score > MAX_SCORE)
        score = MAX_SCORE;
    play("chime");
}

/* ---- rooms ---- */
static void place_evelyn(float x, float y)
{
    struct room *r = &rooms[room_now];
    ev_x = x, ev_y = y;
    if (walkable(r, x, y))
        return;
    for (int ring = 1; ring < 80; ring++)          /* the nearest ground, spiralling out */
        for (int k = 0; k < 16; k++) {
            float a = (float)k * 0.3927f;
            float nx = x + cosf(a) * (float)ring * 2, ny = y + sinf(a) * (float)ring * 1.2f;
            if (walkable(r, nx, ny)) {
                ev_x = nx, ev_y = ny;
                return;
            }
        }
}
static void enter_room(int n, float x, float y)
{
    if (n > ROOMS) {                                /* off the end of the demo */
        scene = ENDING;
        theme_pick(GAME, "Theme");
        return;
    }
    if (!load_room(n)) {
        scene = BROKEN;
        return;
    }
    room_now = n;
    talker = -1;
    struct room *r = &rooms[n];
    for (int i = 0; i < r->person_count; i++)
        r->people[i].placed = false;
    place_evelyn(x < 0 ? ev_x : x, y < 0 ? ev_y : y);
    target_on = false;
    theme_pick(GAME, r->music[0] ? r->music : "Village");
    next_bird = elapsed + 2000 + random_below(4000);
    next_fish = elapsed + 1500 + random_below(3000);
    if (!visited[n]) {
        visited[n] = true;
        arrived_first(n);
    }
}
static void new_game(void)
{
    memset(flags, 0, sizeof flags);
    memset(carrying, 0, sizeof carrying);
    memset(visited, 0, sizeof visited);
    carrying[ITEM_KIT] = carrying[ITEM_PENCIL] = true;
    score = 0;
    soot_count = 0;
    typed_len = 0;
    typed[0] = 0;
    view = 0;
    door_at = 0;
    if (!load_room(1)) {
        scene = BROKEN;
        return;
    }
    scene = PLAY;
    visited[1] = true;
    enter_room(1, rooms[1].start_x, rooms[1].start_y);
    tell("On an unremarkable Tuesday in late October, the names began slipping off things. You, Evelyn "
         "Highblossom, mender of maps and keeper of a very particular sewing kit, woke to find your garden gate "
         "had wandered across the lane in the night. Somewhere in the village, something has started unpicking "
         "the seams.   (Arrow keys or the mouse to walk. Type what to do, and press Return. HELP for help.)");
}

/* ---- what she does: the typed line ---- */
static void respond(void)
{
    struct command c;
    struct room *r = &rooms[room_now];
    parse(typed, r, carrying, &c);
    /* Spoken to: someone in the room answers through her noun (TALK TO
     * THE HATCH, KNOCK ON IT, BUY, GIVE). They talk while the box is up. */
    talker = -1;
    for (int i = 0; i < r->person_count; i++) {
        struct person *o = &r->people[i];
        if (o->flag[0] && !flag_set(o->flag))
            continue;
        bool theirs = o->noun[0] && is_thing(&c, 0, o->noun);
        if ((theirs && (c.verb == V_TALK || c.verb == V_KNOCK || c.verb == V_OPEN || c.verb == V_TELL)) ||
            ((theirs || r->person_count == 1) && (c.verb == V_BUY || c.verb == V_GIVE)))
            talker = i;
    }
    static char out[1200];
    if (c.verb < 0) {
        if (!c.verb_word[0])
            return;
        if (!strcmp(c.verb_word, "gpu"))                  /* a tester's question: which painter? */
            return tell(tb_window_on_gpu(window) ? "Drawing with the GPU (Foundry)." : "Drawing with Ink, on the CPU.");
        snprintf(out, sizeof out, "I don't understand \"%s\". Neither, frankly, does Evelyn.", c.verb_word);
        return tell(out);
    }
    switch (c.verb) {
    case V_INVENTORY: {
        strlcpy(out, "You are carrying ", sizeof out);
        int n = 0, total = 0;
        for (int i = 0; i < ITEMS; i++)
            total += carrying[i];
        for (int i = 0; i < ITEMS; i++)
            if (carrying[i]) {
                if (n)
                    strlcat(out, n == total - 1 ? " and " : ", ", sizeof out);
                strlcat(out, items[i].name, sizeof out);
                n++;
            }
        strlcat(out, n ? "." : "nothing at all, which is unusual for you.", sizeof out);
        return tell(out);
    }
    case V_SCORE:
        snprintf(out, sizeof out, "Your score is %d of %d. The narrator is quietly impressed. Quietly.", score, MAX_SCORE);
        return tell(out);
    case V_HELP:
        return tell("Walk with the arrow keys (tap one and she keeps going; tap it again to stop), or click where "
                    "she should go. Type what to do and press Return: LOOK, LOOK AT THE GATE, TAKE, OPEN, READ, "
                    "LISTEN, SMELL, TALK TO, GIVE THE X TO THE Y, BUY, INVENTORY, SCORE. Esc clears the line.");
    case V_SOUND:
        sound_on = !sound_on;
        if (!sound_on)
            gs_sound_quiet();
        return tell(sound_on ? "Sound on. The birds are relieved." : "Sound off. The birds carry on regardless; you just can't hear them.");
    case V_SAVE:
        return tell("The Wisse's ledger isn't written yet: saving and restoring come in a later version. Your place "
                    "is safe as long as the window's open.");
    case V_QUIT:
        return tell("To leave Little Foxcroft, close the window, or choose Quit from the Game menu. The village will "
                    "keep your place. It's good at that.");
    case V_ENTER:
        if (!strcmp(c.verb_word, "goto") && c.rest[0] >= '1' && c.rest[0] <= '0' + ROOMS) {   /* a tester's shortcut */
            int n = c.rest[0] - '0';
            if (load_room(n)) {
                room_now = n;
                enter_room(n, rooms[n].start_x ? rooms[n].start_x : 190, rooms[n].start_y ? rooms[n].start_y : 170);
            }
            return;
        }
        break;
    case V_RESTART:
        new_game();
        return;
    case V_WAIT:
        return tell("You wait. A leaf comes down. Another leaf comes down. Time passes, though, round here, not "
                    "always forwards.");
    case V_SLEEP:
        return tell("It's the middle of the afternoon and the village is coming undone. Later.");
    default:
        break;
    }
    if (puzzle(&c))
        return;
    /* A door that opens (the room's `door =` line). */
    if (r->has_door && (c.verb == V_OPEN || c.verb == V_CLOSE) && is_thing(&c, 0, "door")) {
        if (!near(r->door.x + r->door.w / 2, r->door.y + r->door.h, 48))
            return tell(too_far);
        bool open = c.verb == V_OPEN;
        if (flags[F_DOOR] == open)
            return tell(open ? "It's already open." : "It's already shut.");
        flags[F_DOOR] = open;
        play("hatch");
        if (!open)
            place_evelyn(ev_x, ev_y);                     /* not left standing in the doorway */
        return;
    }
    /* The room's own replies: `say = VERB NOUN`. */
    const char *const vname = verbs[c.verb][0];
    for (int i = 0; i < r->say_count; i++) {
        struct say *y = &r->says[i];
        if (strcmp(y->verb, vname))
            continue;
        bool same = false;
        if (c.thing[0] >= 0)
            same = match_noun(r->things[c.thing[0]].nouns, y->noun, (char[32]){0}, 32) == (int)strlen(y->noun);
        if (!same && c.rest[0])
            same = has_word(c.rest, y->noun) || !strcmp(c.rest, y->noun);
        if (!same && c.item[0] >= 0)
            same = match_noun(items[c.item[0]].nouns, y->noun, (char[32]){0}, 32) == (int)strlen(y->noun);
        if (same)
            return tell(y->text);
    }
    /* Looking. */
    if (c.verb == V_LOOK || c.verb == V_READ) {
        if (!c.nouns && !c.rest[0])
            return tell(r->look ? r->look : "You look round.");
        if (c.thing[0] >= 0)
            return tell(r->things[c.thing[0]].text);
        if (c.item[0] >= 0)
            return tell(items[c.item[0]].look);
        if (has_word(c.rest, "me") || has_word(c.rest, "myself") || has_word(c.rest, "evelyn") || has_word(c.rest, "self"))
            return tell("Evelyn Highblossom: stout boots, a sensible coat, a skirt with a mended hem you're quietly "
                        "proud of, and hair that does what it likes. You look like someone who notices when a "
                        "hedgerow has moved three paces overnight. You are.");
        snprintf(out, sizeof out, "You don't see any %s here.", c.noun[0][0] ? c.noun[0] : "such thing");
        return tell(out);
    }
    /* Nothing she can see or carry by that name. */
    if (!c.nouns && c.rest[0]) {
        if (c.verb == V_TALK)
            return tell("There's nobody here to talk to but yourself, and you've heard all your opinions before.");
        snprintf(out, sizeof out, "You don't see any %s here.", c.noun[0][0] ? c.noun[0] : "such thing");
        return tell(out);
    }
    /* A reply for the verb. */
    const char *name = c.noun[0];
    switch (c.verb) {
    case V_TAKE:
        if (c.item[0] >= 0)
            return tell("You've already got it. You check. Yes.");
        snprintf(out, sizeof out, "You can't take the %s. Little Foxcroft is quite attached to it, in every sense.", name);
        return tell(out);
    case V_LIFT:
        snprintf(out, sizeof out, "You look under the %s and find nothing but more of Little Foxcroft.", name[0] ? name : "nearest thing");
        return tell(out);
    case V_OPEN: case V_CLOSE:
        return tell("It doesn't open, close, or otherwise oblige you.");
    case V_LISTEN:
        if (!c.nouns)
            return tell(room_now == 4 ? "Kloop, as a fish rises. Birds in the willow. The mill wheel, not turning, "
                                         "but creaking as if it remembers how."
                        : room_now == 5 ? "Leaves falling. Something large breathing, slow and soft, somewhere in the "
                                          "mist between the trees. The briars, rustling when there's no wind."
                                        : "Birdsong, rooks a long way off, and the hush of a village minding its own business.");
        return tell("You listen. It doesn't say anything. Not everything in Little Foxcroft does.");
    case V_SMELL:
        return tell(room_now == 5 ? "Leaf mould, cold stone, blackberries going over, and very faintly, ginger."
                                  : "Woodsmoke, wet leaves and apples. It smells like October, which is what it is.");
    case V_TOUCH:
        return tell("It feels exactly as you'd expect, which in Little Foxcroft today is almost a comfort.");
    case V_TALK:
        snprintf(out, sizeof out, "You say good afternoon to the %s. The %s, wisely, keeps its counsel.", name, name);
        return tell(out);
    case V_GIVE:
        return tell("Nobody here wants that. Or nobody here is admitting to it.");
    case V_BUY:
        return tell("There's nothing for sale here. You'd want the post office.");
    case V_EAT:
        return tell("Your grandmother had firm views about eating things you find in villages that are coming undone.");
    case V_DRINK:
        return tell("You're not thirsty enough for that.");
    case V_CLIMB:
        return tell("You're a map-mender, not a mountaineer.");
    case V_PUSH:
        return tell("It doesn't budge. You get the feeling it could, if it wanted to.");
    case V_KNOCK:
        return tell("Knock knock. Nobody's there. Or somebody is, and they're not saying.");
    case V_SIT:
        return tell("You sit for a moment. The ground is cold, the afternoon is short, and nothing comes to you. You get up.");
    case V_SWIM:
        return tell("Not in October, and not in those boots.");
    case V_ENTER:
        return tell("Walk her there with the arrow keys or the mouse. She's quite capable.");
    case V_CATCH:
        return tell("It's quicker than you, and it knows it.");
    case V_WIND: case V_TURN:
        return tell("It doesn't turn. Not everything in Little Foxcroft does, thank goodness.");
    case V_CUT:
        return tell("Your scissors are for thread, not for things that might take it personally.");
    case V_KISS:
        return tell("You're fond of it, but not that fond.");
    case V_TELL:
        return tell("You say it out loud. Nothing happens, but you feel better.");
    case V_LIGHT:
        return tell(carrying[ITEM_MATCHES] ? "A fire in the right place is a comfort. Anywhere else, it's a story in the "
                                             "parish magazine."
                                           : "You've nothing to light it with.");
    case V_USE:
        return tell("Try saying what you'd like to do with it.");
    default:
        return tell("Nothing much happens. Little Foxcroft has seen stranger things today.");
    }
}

/* ---- finding a way: a click walks her round the fence, not into it ----
 * The room's ground as a grid of 4 by 2.5 unit cells; a breadth-first
 * search from her cell to the clicked one (or the nearest ground to it),
 * then straightened: a waypoint is skipped while the straight line to the
 * next is all ground. */
enum { GRID_W = 96, GRID_H = 77, ROUTE = 48 };
static float route_x[ROUTE], route_y[ROUTE];
static bool clear_line(const struct room *r, float x0, float y0, float x1, float y1)
{
    int steps = (int)(sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0)) / 1.5f) + 1;
    for (int i = 1; i <= steps; i++) {
        float t = (float)i / (float)steps;
        if (!walkable(r, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t))
            return false;
    }
    return true;
}
static void find_route(float tx, float ty)
{
    struct room *r = &rooms[room_now];
    static u8 open_[GRID_H][GRID_W];
    static short from[GRID_H * GRID_W];
    static short queue[GRID_H * GRID_W];
    route_len = route_at = 0;
    for (int y = 0; y < GRID_H; y++)
        for (int x = 0; x < GRID_W; x++)
            open_[y][x] = walkable(r, (float)x * 4 + 2, (float)y * 2.5f + 1.25f);
    int sx = (int)(ev_x / 4), sy = (int)(ev_y / 2.5f);
    int gx = (int)(tx / 4), gy = (int)(ty / 2.5f);
    if (sx < 0 || sx >= GRID_W || sy < 0 || sy >= GRID_H)
        return;
    if (gx < 0) gx = 0;
    if (gx >= GRID_W) gx = GRID_W - 1;
    if (gy < 0) gy = 0;
    if (gy >= GRID_H) gy = GRID_H - 1;
    if (!open_[gy][gx]) {                       /* the nearest ground to the click */
        int best = 1 << 30;
        for (int y = 0; y < GRID_H; y++)
            for (int x = 0; x < GRID_W; x++)
                if (open_[y][x]) {
                    int dd = (x - gx) * (x - gx) * 16 + (y - gy) * (y - gy) * 6;
                    if (dd < best)
                        best = dd, tx = (float)x * 4 + 2, ty = (float)y * 2.5f + 1.25f;
                }
        gx = (int)(tx / 4), gy = (int)(ty / 2.5f);
    }
    if (clear_line(r, ev_x, ev_y, tx, ty)) {
        route_x[0] = tx, route_y[0] = ty, route_len = 1;
        return;
    }
    for (int i = 0; i < GRID_W * GRID_H; i++)
        from[i] = -1;
    int head = 0, tail = 0, start = sy * GRID_W + sx, goal = gy * GRID_W + gx;
    queue[tail++] = (short)start;
    from[start] = (short)start;
    open_[sy][sx] = 1;
    while (head < tail && from[goal] < 0) {
        int c = queue[head++], cx = c % GRID_W, cy = c / GRID_W;
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++) {
                int nx = cx + dx, ny = cy + dy;
                if ((dx || dy) && nx >= 0 && nx < GRID_W && ny >= 0 && ny < GRID_H && open_[ny][nx] &&
                    from[ny * GRID_W + nx] < 0) {
                    from[ny * GRID_W + nx] = (short)c;
                    queue[tail++] = (short)(ny * GRID_W + nx);
                }
            }
    }
    if (from[goal] < 0)
        return;
    static short cells[GRID_W * GRID_H];
    int n = 0;
    for (int c = goal; c != start && n < GRID_W * GRID_H; c = from[c])
        cells[n++] = (short)c;
    /* cells run goal to start: straighten from her position */
    float px = ev_x, py = ev_y;
    int i = n - 1;
    while (i >= 0 && route_len < ROUTE) {
        int j = 0;                              /* the furthest cell in a clear line */
        for (j = 0; j < i; j++) {
            float cx = (float)(cells[j] % GRID_W) * 4 + 2, cy = (float)(cells[j] / GRID_W) * 2.5f + 1.25f;
            if (clear_line(r, px, py, cx, cy))
                break;
        }
        px = (float)(cells[j] % GRID_W) * 4 + 2, py = (float)(cells[j] / GRID_W) * 2.5f + 1.25f;
        route_x[route_len] = px, route_y[route_len] = py, route_len++;
        i = j - 1;
    }
    if (route_len && route_len < ROUTE)
        route_x[route_len - 1] = tx, route_y[route_len - 1] = ty;
}

/* ---- moving her ---- */
static void walk_by(float dx, float dy, int dt)
{
    struct room *r = &rooms[room_now];
    float sc = depth_scale(r, ev_y);
    float speed = 44.0f * sc * (float)dt / 1000.0f;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.001f) {
        walking = false;
        return;
    }
    float mx = dx / len * speed, my = dy / len * speed * 0.55f;
    /* Her view: 0 walking towards us, 2 to the right, 4 away, 6 to the left. */
    view = ((int)floorf(atan2f(dx, dy) / 0.7853982f + 0.5f) + VIEWS) % VIEWS;
    float nx = ev_x + mx, ny = ev_y + my;
    bool moved = true;
    if (walkable(r, nx, ny))
        ev_x = nx, ev_y = ny;
    else if (mx != 0 && walkable(r, ev_x + mx, ev_y))
        ev_x += mx;                               /* slide along the edge */
    else if (my != 0 && walkable(r, ev_x, ev_y + my))
        ev_y += my;
    else
        moved = false;
    walking = moved;
    if (moved)
        flags[F_SAT] = false;                     /* up out of the armchair */
    if (!moved) {
        if (target_on && route_at + 1 < route_len)
            route_at++;
        else
            target_on = false;
        key_dir = -1;
    }
    if (moved) {
        float before = walked;
        walked += speed / sc;
        int a = (int)(before / STEP_LENGTH) % STEPS, b = (int)(walked / STEP_LENGTH) % STEPS;
        if (a != b && (b == 0 || b == STEPS / 2))
            play(b ? "step1" : "step2");
    }
    /* Exits: step into one and off she goes. */
    for (int i = 0; i < r->exit_count; i++) {
        struct exit_ *e = &r->exits[i];
        if (e->flag[0] && !flag_set(e->flag))
            continue;
        if (ev_x >= e->x && ev_x < e->x + e->w && ev_y >= e->y && ev_y < e->y + e->h && pending_room < 0) {
            pending_room = e->room;
            pending_x = e->tx, pending_y = e->ty;
            pending_door = !strcmp(e->flag, "door");
            fade = 500;
        }
    }
}

static void tick(int dt)
{
    elapsed += (u32)dt;
    if (fade > 0) {
        int was = fade;
        fade -= dt;
        if (was > 250 && fade <= 250 && pending_room >= 0) {
            enter_room(pending_room, pending_x, pending_y);
            pending_room = -1;
            if (pending_door) {
                view = 0;
                key_dir = -1;
                wait_release = true;
            }
        }
        if (fade < 0)
            fade = 0;
    }
    /* The door swings to where its flag says, a picture every 110 ms. */
    float door_to = flags[F_DOOR] ? DOOR_STEPS - 1 : 0, swing = (float)dt / 110.0f;
    if (door_at < door_to)
        door_at = door_at + swing > door_to ? door_to : door_at + swing;
    else
        door_at = door_at - swing < door_to ? door_to : door_at - swing;
    if (scene == PLAY) {
        move_people(dt);
        drop_soot();
    }
    if (scene != PLAY || message[0])
        return;
    /* Ambient sounds: birds where there are birds, fish in the pond. */
    if (elapsed > next_bird) {
        static const char *const birds[3] = {"bird1", "bird2", "bird3"};
        if (room_now != 6 && (room_now != 2 || random_below(3) == 0))
            play(birds[random_below(3)]);
        next_bird = elapsed + 3500 + random_below(7000);
    }
    /* Walking: held arrows, a tapped arrow, or a click. */
    float dx = 0, dy = 0;
    bool held = false;
    if (tb_key_held(GS_USB_LEFT_ARROW)) dx -= 1, held = true;
    if (tb_key_held(GS_USB_RIGHT_ARROW)) dx += 1, held = true;
    if (tb_key_held(GS_USB_UP_ARROW)) dy -= 1, held = true;
    if (tb_key_held(GS_USB_DOWN_ARROW)) dy += 1, held = true;
    if (!held)
        wait_release = false;
    else if (wait_release)
        dx = dy = 0, held = false;
    static bool was_held;
    if (!held && was_held && gs_uptime() - key_down_at > 350)
        key_dir = -1;                     /* held a while and let go: she stops (a tap keeps her going) */
    was_held = held;
    if (held)
        target_on = false;
    else if (key_dir >= 0) {
        dx = key_dir == LEFT ? -1 : key_dir == RIGHT ? 1 : 0;
        dy = key_dir == UP ? -1 : key_dir == DOWN ? 1 : 0;
    } else if (target_on && route_at < route_len) {
        float wx = route_x[route_at], wy = route_y[route_at];
        dx = wx - ev_x, dy = (wy - ev_y) / 0.55f;
        if (fabsf(wx - ev_x) < 1.6f && fabsf(wy - ev_y) < 1.2f) {
            if (++route_at >= route_len)
                target_on = false;
            dx = dy = 0;
        }
    } else
        target_on = false;
    if (dx != 0 || dy != 0)
        walk_by(dx, dy, dt);
    else
        walking = false;
}

/* ================================================================ drawing */

/* Where drawing goes. The game's 384 by 216 is fitted into the window,
 * keeping its shape, black round it: s dots a game unit, (ox, oy) the
 * dot at its top left, dots the window's dots an Ink point (its scale
 * and Text Size, ink_dots). On the GPU, c is
 * the frame's Ink canvas; with Ink alone, the window's. */
static struct {
    bool gpu, fresh;
    ink_canvas *c;
    float s;
    int ox, oy;
    float dots;
} d;
static float dots_x(float x) { return (float)d.ox + x * d.s; }
static float dots_y(float y) { return (float)d.oy + y * d.s; }
static float pt_x(float x) { return dots_x(x) / d.dots; }       /* game units to Ink points */
static float pt_y(float y) { return dots_y(y) / d.dots; }
static float pt(float v) { return v * d.s / d.dots; }
static void fit(int width, int height, float dots)
{
    float sx = (float)width / GAME_W, sy = (float)height / GAME_H;
    d.s = sx < sy ? sx : sy;
    d.ox = (width - (int)floorf(GAME_W * d.s + 0.5f)) / 2;
    d.oy = (height - (int)floorf(GAME_H * d.s + 0.5f)) / 2;
    d.dots = dots;
}

/* ---- pictures drawn once into dots, at the window's size ----
 * The background (in the ground layer on the GPU), front pieces and
 * Evelyn's frames (kept pictures on the GPU, at their biggest; the GPU
 * shrinks them as she walks away). */
struct drawn {
    const void *pic;                   /* what it was drawn from */
    bool flip;
    float s;                           /* at what size */
    int w, h;
    u32 *px;
    foundry_kept k[16];                /* kept in tiles: a big piece (the briars at 4K) is more than a sheet */
    int tiles_x, tiles_y;
    bool kept;
};
enum { DRAWN = 256, TILE = 960, TILES = 16 };                    /* a figure is 72 frames, and there are the room's pieces */
static struct drawn cache[DRAWN];
static int cache_used;
static bool short_of_room;
static float cached_s;
static int cached_room;                /* the room the kept pictures are for */
static bool forget_next;               /* the sheets filled up: start them again next frame */
static u32 forgot_at;
static tb_layer *ground;

static void forget_drawn(void)
{
    for (int i = 0; i < cache_used; i++)
        free(cache[i].px);
    cache_used = 0;
    foundry_forget_kept();
    short_of_room = false;
}
/* pic drawn w by h dots (flipped for facing left). */
static struct drawn *drawn(const ink_picture *pic, int w, int h, bool flip)
{
    if (cached_s != d.s) {
        forget_drawn();
        cached_s = d.s;
    }
    for (int i = 0; i < cache_used; i++)
        if (cache[i].pic == pic && cache[i].flip == flip && cache[i].w == w && cache[i].h == h)
            return &cache[i];
    if (cache_used == DRAWN) {                     /* full: start again (rooms change) */
        forget_drawn();
        cached_s = d.s;
    }
    u32 *px = calloc((usize)w * (usize)h, 4);
    if (!px)
        return NULL;
    ink_canvas c;
    ink_canvas_init(&c, px, w, h, w, 1);
    ink_draw_picture(&c, pic, 0, 0, (float)w, (float)h, 1);
    if (flip)
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w / 2; x++) {
                u32 t = px[y * w + x];
                px[y * w + x] = px[y * w + w - 1 - x];
                px[y * w + w - 1 - x] = t;
            }
    struct drawn *e = &cache[cache_used++];
    *e = (struct drawn){.pic = pic, .flip = flip, .s = d.s, .w = w, .h = h, .px = px};
    return e;
}
static void copy_over(ink_canvas *c, const u32 *px, int w, int h, int x, int y, bool solid)
{
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > c->width ? c->width : x + w, y1 = y + h > c->height ? c->height : y + h;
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
}
/* A kept picture drawn at dots (x, y), w by h, which may hang off the
 * top or left of the window (Evelyn stepping in at a room's edge): the
 * part off it is cut from the kept picture first, as a rectangle on the
 * GPU can't start before 0. Ink drawing her instead, each frame, was slow
 * and left her gradients out. */
static void kept_cut(const foundry_kept *k, int x, int y, int w, int h, float opacity)
{
    if (w <= 0 || h <= 0 || x + w <= 0 || y + h <= 0)
        return;
    foundry_kept cut = *k;
    if (x < 0) {
        float per = (float)w / (float)cut.at.width;        /* dots on screen a dot kept */
        u32 off = (u32)ceilf((float)-x / per);
        if (off >= cut.at.width)
            return;
        int moved = (int)floorf((float)off * per + .5f);
        cut.at.x += off, cut.at.width -= off;
        x += moved, w -= moved;
    }
    if (y < 0) {
        float per = (float)h / (float)cut.at.height;
        u32 off = (u32)ceilf((float)-y / per);
        if (off >= cut.at.height)
            return;
        int moved = (int)floorf((float)off * per + .5f);
        cut.at.y += off, cut.at.height -= off;
        y += moved, h -= moved;
    }
    if (w > 0 && h > 0)
        foundry_draw_kept(&cut, &(struct gs_rect){(u32)x, (u32)y, (u32)w, (u32)h}, opacity);
}

/* A picture over game units (x, y, w, h). On the GPU it's kept and
 * stretched to its place; with Ink it's drawn at its own size. opacity
 * 1 is solid (less: a ghost fading in). */
static void picture(const ink_picture *pic, float x, float y, float w, float h, bool flip, float keep_w, float keep_h,
                    float opacity)
{
    int x0 = (int)floorf(dots_x(x) + .5f), y0 = (int)floorf(dots_y(y) + .5f);
    int x1 = (int)floorf(dots_x(x + w) + .5f), y1 = (int)floorf(dots_y(y + h) + .5f);
    if (x1 <= x0 || y1 <= y0)
        return;
    if (!d.gpu && (keep_w != w || opacity < 1)) {
        /* With Ink, a picture whose size changes as she walks (or that's
         * fading) is drawn fresh each frame, at its own size, not kept. */
        int pw = x1 - x0, ph = y1 - y0;
        static u32 *px;
        static usize room;
        if ((usize)pw * (usize)ph > room) {
            free(px);
            room = (usize)pw * (usize)ph;
            if (!(px = malloc(room * 4))) {
                room = 0;
                return;
            }
        }
        memset(px, 0, (usize)pw * (usize)ph * 4);
        ink_canvas c;
        ink_canvas_init(&c, px, pw, ph, pw, 1);
        ink_draw_picture(&c, pic, 0, 0, (float)pw, (float)ph, opacity);
        if (flip)
            for (int j = 0; j < ph; j++)
                for (int i = 0; i < pw / 2; i++) {
                    u32 t = px[j * pw + i];
                    px[j * pw + i] = px[j * pw + pw - 1 - i];
                    px[j * pw + pw - 1 - i] = t;
                }
        copy_over(d.c, px, pw, ph, x0, y0, false);
        return;
    }
    if (!d.gpu) {
        struct drawn *e = drawn(pic, x1 - x0, y1 - y0, flip);
        if (e && e->px)
            copy_over(d.c, e->px, e->w, e->h, x0, y0, false);
        return;
    }
    /* On the GPU: drawn once at its keeping size and kept, in tiles of up
     * to TILE dots (a sheet is 1024), then stretched to its place. No room
     * left: Ink draws its shapes on the GPU instead, for this frame only.
     * That's slow for painted art, and Ink's own GPU sheets (6) run out
     * on a painted figure, leaving its gradient fills out; so the kept
     * pictures are let go at each new room, and again whenever they fill
     * up (Evelyn's 72 frames at a big window size don't all fit), and
     * just what's on screen is kept again (draw_play). */
    int kw = (int)ceilf(keep_w * d.s), kh = (int)ceilf(keep_h * d.s);
    int tx = (kw + TILE - 1) / TILE, ty = (kh + TILE - 1) / TILE;
    struct drawn *e = tx * ty <= TILES ? drawn(pic, kw, kh, flip) : NULL;
    if (e && !e->kept && !short_of_room && e->px) {   /* once out of room, don't ask each frame */
        int n = 0;
        for (int j = 0; j < ty && n >= 0; j++)
            for (int i = 0; i < tx && n >= 0; i++) {
                int tw = kw - i * TILE < TILE ? kw - i * TILE : TILE, th = kh - j * TILE < TILE ? kh - j * TILE : TILE;
                u32 row, *to = foundry_keep((u32)tw, (u32)th, &e->k[n], &row);
                if (!to) {
                    while (n > 0)
                        foundry_drop_kept(&e->k[--n]);
                    short_of_room = true;          /* until forget_drawn makes room again */
                    forget_next = true;            /* next frame: only what's on screen is kept again */
                    n = -1;
                    break;
                }
                for (int r = 0; r < th; r++)
                    memcpy(to + (usize)r * row, e->px + (usize)(j * TILE + r) * (usize)kw + (usize)(i * TILE), (usize)tw * 4);
                foundry_kept_done(&e->k[n++]);
            }
        if (n > 0) {
            e->kept = true;
            e->tiles_x = tx, e->tiles_y = ty;
            free(e->px);                           /* on the GPU now: the dots aren't needed */
            e->px = NULL;
        }
    }
    if (e && e->kept) {
        float fx = (float)(x1 - x0) / (float)kw, fy = (float)(y1 - y0) / (float)kh;
        for (int j = 0, n = 0; j < e->tiles_y; j++)
            for (int i = 0; i < e->tiles_x; i++, n++) {
                int a = (int)floorf((float)(i * TILE) * fx + .5f), b = (int)floorf((float)(j * TILE) * fy + .5f);
                int c = i + 1 < e->tiles_x ? (int)floorf((float)((i + 1) * TILE) * fx + .5f) : x1 - x0;
                int g = j + 1 < e->tiles_y ? (int)floorf((float)((j + 1) * TILE) * fy + .5f) : y1 - y0;
                kept_cut(&e->k[n], x0 + a, y0 + b, c - a, g - b, opacity);
            }
    } else if (!flip)
        ink_draw_picture(d.c, pic, pt_x(x), pt_y(y), pt(w), pt(h), opacity);
}

/* ---- Ink helpers, in game units ---- */
static void box(float x, float y, float w, float h, u32 colour)
{
    ink_rect(d.c, pt_x(x), pt_y(y), pt(w), pt(h), colour);
}
static void rbox(float x, float y, float w, float h, float r, u32 colour)
{
    ink_round_rect(d.c, pt_x(x), pt_y(y), pt(w), pt(h), pt(r), colour);
}
static void dot(float x, float y, float r, u32 colour) { ink_circle(d.c, pt_x(x), pt_y(y), pt(r), colour); }
static float text_w(const char *s, float size) { return font ? ink_text_width(font, pt(size), s) / pt(1) : 0; }
static void text(float x, float y, const char *s, float size, u32 colour)
{
    if (font)
        ink_text(d.c, font, pt(size), pt_x(x), pt_y(y), s, colour);
}
static ink_path *path;
static void ellipse_path(ink_path *p, float cx, float cy, float rx, float ry)
{
    const float k = 0.5523f;
    ink_move_to(p, pt_x(cx + rx), pt_y(cy));
    ink_cubic_to(p, pt_x(cx + rx), pt_y(cy + ry * k), pt_x(cx + rx * k), pt_y(cy + ry), pt_x(cx), pt_y(cy + ry));
    ink_cubic_to(p, pt_x(cx - rx * k), pt_y(cy + ry), pt_x(cx - rx), pt_y(cy + ry * k), pt_x(cx - rx), pt_y(cy));
    ink_cubic_to(p, pt_x(cx - rx), pt_y(cy - ry * k), pt_x(cx - rx * k), pt_y(cy - ry), pt_x(cx), pt_y(cy - ry));
    ink_cubic_to(p, pt_x(cx + rx * k), pt_y(cy - ry), pt_x(cx + rx), pt_y(cy - ry * k), pt_x(cx + rx), pt_y(cy));
    ink_close(p);
}
static void ellipse(float cx, float cy, float rx, float ry, u32 colour)
{
    if (!path)
        return;
    ink_clear_path(path);
    ellipse_path(path, cx, cy, rx, ry);
    ink_fill_path(d.c, path, colour);
}
static void ring(float cx, float cy, float rx, float ry, float width, u32 colour)
{
    static ink_path *line;
    if (!path || (!line && !(line = ink_new_path())))
        return;
    ink_clear_path(line);
    ink_clear_path(path);
    ellipse_path(line, cx, cy, rx, ry);
    ink_stroke(path, line, pt(width), INK_CAP_ROUND, INK_JOIN_ROUND, 4);
    ink_fill_path(d.c, path, colour);
}
static void line(float x0, float y0, float x1, float y1, float width, u32 colour)
{
    static ink_path *l;
    if (!path || (!l && !(l = ink_new_path())))
        return;
    ink_clear_path(l);
    ink_clear_path(path);
    ink_move_to(l, pt_x(x0), pt_y(y0));
    ink_line_to(l, pt_x(x1), pt_y(y1));
    ink_stroke(path, l, pt(width), INK_CAP_ROUND, INK_JOIN_ROUND, 4);
    ink_fill_path(d.c, path, colour);
}
static u32 alpha(u32 colour, float a)
{
    if (a < 0) a = 0;
    if (a > 1) a = 1;
    return (colour & 0xffffff) | ((u32)(a * 255.0f) << 24);
}

/* ---- figures ---- */
static const ink_picture *read_frame(struct figure *f, int act, int v, int n)
{
    if (!f->tried[act][v][n]) {
        char path[260], why[80];
        f->tried[act][v][n] = true;
        if (act == WALK)
            snprintf(path, sizeof path, "%s/Pictures/%s-%s-%d.svg", package, f->key, view_names[v], n);
        else
            snprintf(path, sizeof path, "%s/Pictures/%s-%s-%s-%d.svg", package, f->key, act_names[act], view_names[v], n);
        f->frame[act][v][n] = ink_open_picture(path, why, sizeof why);
        if (f->frame[act][v][n] && !f->w) {           /* its size from its first frame: 0.375 units a cm */
            float w, h;
            ink_picture_size(f->frame[act][v][n], &w, &h);
            f->w = w * .375f, f->h = h * .375f;
            f->foot_x = f->w / 2, f->foot_y = f->h - 4.5f;   /* feet 12 cm up from the bottom, in the middle */
        }
    }
    return f->frame[act][v][n];
}
/* A frame missing: standing that way, then standing facing us. */
static const ink_picture *figure_frame(struct figure *f, int act, int v, int n)
{
    const ink_picture *p = read_frame(f, act, v, n);
    if (!p && (act != WALK || n))
        p = read_frame(f, WALK, v, 0);
    return p ? p : read_frame(f, WALK, 0, 0);
}
/* A figure, its feet at (x, y) in the room, sc its size there. keep: the
 * biggest it gets in this room (the size kept on the GPU). */
static void draw_figure(struct figure *f, int act, int v, int n, float x, float y, float sc, float keep, float opacity)
{
    const ink_picture *pic = figure_frame(f, act, v, n);
    if (pic)
        picture(pic, x - f->foot_x * sc, PIC_Y + y - f->foot_y * sc, f->w * sc, f->h * sc, false, f->w * keep,
                f->h * keep, opacity);
}

/* ---- the room's own life: smoke, leaves, fish, a sign, the clock ---- */
static void falling_leaves(int count, float x0, float x1, float y0)
{
    static const u32 colours[5] = {0xffb3562a, 0xffcf7a33, 0xffe0a548, 0xff8a3b1c, 0xffefc76a};
    for (int i = 0; i < count; i++) {
        u32 h = hash((u32)(i * 7919 + room_now * 31));
        u32 period = 7000 + h % 6000, t = (elapsed + h % period) % period;
        float f = (float)t / (float)period;
        float x = x0 + (float)(h % 1000) / 1000.0f * (x1 - x0) + sinf(f * 12.0f + (float)(h % 7)) * 6 + f * 20;
        float y = y0 + f * (PIC_H - y0 + 10);
        float w = 1.4f + (float)(h % 3) * .3f, tilt = .5f + .5f * sinf(f * 15.0f + (float)i);
        ellipse(x, PIC_Y + y, w, w * (.3f + tilt * .4f), alpha(colours[h % 5], f > .9f ? (1 - f) * 10 : 1));
    }
}
static void smoke(float x, float y)
{
    for (int i = 0; i < 9; i++) {
        float f = (float)((elapsed + (u32)i * 600) % 5400) / 5400.0f;
        float px = x + f * 22 + sinf(f * 6 + (float)i) * 3;
        ellipse(px, PIC_Y + y - f * 20, 2 + f * 7, 1.6f + f * 5, alpha(0xffe8e2da, .45f * (1 - f)));
    }
}
static void pub_sign(void)
{
    float a = sinf((float)elapsed / 900.0f) * .12f, ca = cosf(a), sa = sinf(a);
    float hx = 248, hy = PIC_Y + 66;                       /* hangs from the bracket */
    line(hx - 6, hy, hx - 6 + sa * 4, hy + ca * 4, .5f, 0xff2a2a2a);
    line(hx + 6, hy, hx + 6 + sa * 4, hy + ca * 4, .5f, 0xff2a2a2a);
    float cx = hx + sa * 16, cy = hy + ca * 16;
    if (!path)
        return;
    ink_clear_path(path);
    float corners[4][2] = {{-11, -12}, {11, -12}, {11, 12}, {-11, 12}};
    for (int k = 0; k < 4; k++) {
        float px = cx + corners[k][0] * ca - corners[k][1] * sa, py = cy + corners[k][0] * sa + corners[k][1] * ca;
        if (k) ink_line_to(path, pt_x(px), pt_y(py)); else ink_move_to(path, pt_x(px), pt_y(py));
    }
    ink_close(path);
    ink_fill_path(d.c, path, 0xff2a211c);
    ink_clear_path(path);
    for (int k = 0; k < 4; k++) {
        float px = cx + corners[k][0] * .85f * ca - corners[k][1] * .85f * sa, py = cy + corners[k][0] * .85f * sa + corners[k][1] * .85f * ca;
        if (k) ink_line_to(path, pt_x(px), pt_y(py)); else ink_move_to(path, pt_x(px), pt_y(py));
    }
    ink_close(path);
    ink_fill_path(d.c, path, 0xff3e5a3a);
    /* the hare: a body, a head, two long ears; half a crown */
    ellipse(cx + sa * 3, cy + ca * 3, 5, 3.4f, 0xfff0e2c0);
    dot(cx + 4 * ca - sa * -1, cy + 4 * sa - 1 * ca, 2.2f, 0xfff0e2c0);
    line(cx + 4 * ca + 1, cy - 2, cx + 3 * ca + 2 + sa * -6, cy - 8, 1.1f, 0xfff0e2c0);
    line(cx + 4 * ca + 2, cy - 2, cx + 5 * ca + 3 + sa * -6, cy - 7, 1.1f, 0xfff0e2c0);
    box(cx - 6, cy - 9, 5, 2, 0xffe0bb62);
    box(cx - 6, cy - 11, 1.2f, 2, 0xffe0bb62);
    box(cx - 3.6f, cy - 11, 1.2f, 2, 0xffe0bb62);
}
static void church_clock(void)
{
    /* Backwards: the minute hand goes round once a minute, anticlockwise. */
    float m = -(float)elapsed / 60000.0f * 6.2832f, h = m / 12.0f + 2.1f;
    float cx = 324, cy = PIC_Y + 44;
    line(cx, cy, cx + sinf(h) * 5, cy - cosf(h) * 5, 1.2f, 0xff2a2a2a);
    line(cx, cy, cx + sinf(m) * 7.6f, cy - cosf(m) * 7.6f, .8f, 0xff2a2a2a);
    dot(cx, cy, .9f, 0xff2a2a2a);
}
/* Fish rising: the carp's twelve frames (tools/foxcroft/fish.py: 48 by
 * 40 units, the water at 28 down, the jump centred on 24 across), then
 * rings going out further than they should. */
static void pond_life(void)
{
    if (!fish_tried) {
        fish_tried = true;
        for (int i = 0; i < FISH; i++) {
            char path[260], why[80];
            snprintf(path, sizeof path, "%s/Pictures/fish-%d.svg", package, i);
            fish[i] = ink_open_picture(path, why, sizeof why);
        }
    }
    for (int i = 0; i < 4; i++) {
        u32 period = 5200 + (u32)i * 1700, t = (elapsed + (u32)i * 2300) % period, round = (elapsed + (u32)i * 2300) / period;
        u32 h = hash(round * 97 + (u32)i);
        float x = 160 + (float)(h % 180), y = 128 + (float)(h / 180 % 34);
        const u32 frame_ms = 75, lands = FISH_AIR * frame_ms;
        if (t < FISH * frame_ms && fish[t / frame_ms])
            picture(fish[t / frame_ms], x - 24, PIC_Y + y - 28, 48, 40, false, 48, 40, 1);
        if (t >= FISH * frame_ms && t < 3600) {            /* after the frames' own rings: the long ones */
            float f = (float)(t - lands) / (float)(3600 - lands);
            for (int k = 0; k < 2; k++) {
                float g = f - (float)k * .12f;
                if (g > 0)
                    ring(x + 11, PIC_Y + y, 3 + g * 26, 1 + g * 7, .5f, alpha(0xfff6efdc, .7f * (1 - g)));
            }
        }
        if (t >= lands && t < lands + 50 && elapsed > next_fish) {
            play(h % 5 ? "kloop" : "splash");
            next_fish = elapsed + 400;
        }
    }
    /* the watch, glinting in the reeds */
    if (!flags[F_GLINT]) {
        float f = (float)(elapsed % 2600) / 2600.0f;
        if (f < .3f) {
            float a = sinf(f / .3f * 3.1416f);
            float x = 142, y = PIC_Y + 172;
            line(x - 3 * a, y, x + 3 * a, y, .5f, alpha(0xffffffff, a));
            line(x, y - 3 * a, x, y + 3 * a, .5f, alpha(0xffffffff, a));
            dot(x, y, .8f, alpha(0xfffff6d0, a));
        }
    }
    /* dragonflies */
    for (int i = 0; i < 2; i++) {
        float t = (float)elapsed / 1000.0f + (float)i * 7;
        float x = 240 + sinf(t * .7f) * 70 + sinf(t * 2.3f) * 10, y = PIC_Y + 120 + sinf(t * 1.1f + 1) * 14;
        line(x - 2.5f, y, x + 2.5f, y, .6f, 0xff3a6a8a);
        float w = (float)((elapsed / 40 + (u32)i) % 2);
        ellipse(x - .5f, y - .8f - w * .3f, 1.6f, .5f, 0xaae6f2ff);
        ellipse(x + .5f, y - .8f - w * .3f, 1.6f, .5f, 0xaae6f2ff);
    }
}
/* The Fog-Hound: not a monster, just a great grey hound made of fog,
 * loping through the beeches from left to right and fading as it goes. */
static void fog_hound(void)
{
    const struct room *r = &rooms[room_now];
    u32 period = 26000;
    float f = (float)(elapsed % period) / (float)period;
    float x = 30 + f * 300, y = 148;
    float sc = depth_scale(r, y);
    float fadein = f < .1f ? f / .1f : f > .85f ? (1 - f) / .15f : 1;
    int step = 1 + (int)(f * 300 / (27.0f * sc / STEPS)) % STEPS;      /* a lope is 27 units at full size */
    draw_figure(&hound, WALK, 2, step, x, y, sc, sc, fadein);
}
static void mist_bands(void)
{
    for (int i = 0; i < 3; i++) {
        float x = fmod((double)elapsed / (70.0 + i * 25) + i * 140, 520) - 70;
        ellipse(x, PIC_Y + 150 + (float)i * 12, 70, 5, alpha(0xfffbf2e6, .10f));
    }
}

/* ---- Evelyn ---- */
static void draw_evelyn(void)
{
    struct room *r = &rooms[room_now];
    float sc = depth_scale(r, ev_y);
    int step = walking ? 1 + (int)(walked / STEP_LENGTH) % STEPS : 0;
    /* her shadow, soft on the ground */
    ellipse(ev_x, PIC_Y + ev_y, 9 * sc, 2.2f * sc, 0x40140c06);
    draw_figure(&evelyn, WALK, view, step, ev_x, ev_y, sc, r->s1 * 1.1f, 1);
}
/* ---- people in the room ---- */
static struct figure *person_figure(const char *key)
{
    for (int i = 0; i < FIGURES; i++)
        if (!strcmp(people_figs[i].key, key))
            return &people_figs[i];
    for (int i = 0; i < FIGURES; i++)
        if (!people_figs[i].key[0]) {
            struct figure *f = &people_figs[i];
            strlcpy(f->key, key, sizeof f->key);       /* its size comes with its first frame */
            return f;
        }
    return NULL;
}
static int view_named(const char *name)
{
    for (int v = 0; v < VIEWS; v++)
        if (!strcmp(view_names[v], name))
            return v;
    return 0;
}
static bool person_here(const struct person *o) { return !o->flag[0] || flag_set(o->flag); }
/* Idling, or talking while she's spoken to; facing their own way, or
 * Evelyn when she's near. */
static const struct run *person_run(const struct room *r, const struct person *o)
{
    for (int k = 0; k < r->run_count; k++)
        if (!strcmp(r->runs[k].key, o->key) && r->runs[k].path.n > 1 && (!r->runs[k].flag[0] || flag_set(r->runs[k].flag)))
            return &r->runs[k];
    return NULL;
}
/* Each frame: someone running round their run, or walking back to their
 * own place when it stops. */
static void move_people(int dt)
{
    struct room *r = &rooms[room_now];
    for (int i = 0; i < r->person_count; i++) {
        struct person *o = &r->people[i];
        if (!person_here(o)) {
            o->placed = false;
            continue;
        }
        const struct run *u = person_run(r, o);
        if (!o->placed) {
            o->placed = true;
            o->at_x = u ? u->path.x[0] : o->x, o->at_y = u ? u->path.y[0] : o->y;
            o->route_at = 1;
            o->view_now = view_named(o->view);
        }
        if (u && o->route_at >= u->path.n)
            o->route_at = 0;
        float tx = u ? u->path.x[o->route_at] : o->x, ty = u ? u->path.y[o->route_at] : o->y;
        float dx = tx - o->at_x, dy = (ty - o->at_y) / 0.55f, len = sqrtf(dx * dx + dy * dy);
        if (len < 1.5f) {
            if (u)
                o->route_at = (o->route_at + 1) % u->path.n;
            else
                o->moving = false, o->at_x = o->x, o->at_y = o->y;
            continue;
        }
        float sc = depth_scale(r, o->at_y), step = (u ? 52.0f : 26.0f) * sc * (float)dt / 1000.0f;
        if (step > len)
            step = len;
        o->at_x += dx / len * step, o->at_y += dy / len * step * 0.55f;
        o->walked += step / sc;
        o->moving = true;
        o->view_now = ((int)floorf(atan2f(dx, dy) / 0.7853982f + 0.5f) + VIEWS) % VIEWS;
    }
}
/* Idling, talking while she's spoken to, or running; facing their own
 * way, or Evelyn when she's near. */
static void draw_person(int i)
{
    struct room *r = &rooms[room_now];
    struct person *o = &r->people[i];
    struct figure *f = person_figure(o->key);
    if (!f || !o->placed)
        return;
    float sc = depth_scale(r, o->at_y), dx = ev_x - o->at_x, dy = ev_y - o->at_y;
    float keep = person_run(r, o) || o->moving ? r->s1 * 1.1f : sc;   /* one size kept, whatever the depth */
    ellipse(o->at_x, PIC_Y + o->at_y, 9 * sc, 2.2f * sc, 0x40140c06);
    if (o->moving) {
        draw_figure(f, WALK, o->view_now, 1 + (int)(elapsed / 60) % STEPS, o->at_x, o->at_y, sc, keep, 1);
        return;
    }
    int v = view_named(o->view);
    if (dx * dx + dy * dy * 4 < 70 * 70)
        v = ((int)floorf(atan2f(dx, dy) / 0.7853982f + 0.5f) + VIEWS) % VIEWS;
    bool talking = i == talker && message[0] && elapsed < talk_until;
    int n = 1 + (int)((elapsed + (u32)i * 470) / (talking ? 110 : 170)) % 8;
    draw_figure(f, talking ? TALK : IDLE, v, n, o->at_x, o->at_y, sc, keep, 1);
}
/* What someone shouts as they run (their shout = line), over their head. */
static void shouting(void)
{
    struct room *r = &rooms[room_now];
    for (int i = 0; i < r->person_count && !message[0]; i++) {
        struct person *o = &r->people[i];
        if (!o->shouts || !o->moving || !person_run(r, o))
            continue;
        int lines = 1;
        for (const char *p = o->shouts; *p; p++)
            lines += *p == '|';
        int pick = (int)(elapsed / 2200) % lines;
        if ((elapsed % 2200) > 1700)
            continue;                              /* a breath between shouts */
        const char *p = o->shouts;
        for (int k = 0; k < pick; k++)
            p = strchr(p, '|') + 1;
        while (*p == ' ')
            p++;
        char line[64];
        int n = 0;
        while (p[n] && p[n] != '|' && n < 63)
            line[n] = p[n], n++;
        while (n && line[n - 1] == ' ')
            n--;
        line[n] = 0;
        float sc = depth_scale(r, o->at_y), w = text_w(line, 6), x = o->at_x - w / 2, y = PIC_Y + o->at_y - 34 * sc;
        if (x < 4)
            x = 4;
        if (x + w > GAME_W - 4)
            x = GAME_W - 4 - w;
        rbox(x - 2.4f, y - 6.2f, w + 4.8f, 8.4f, 1.6f, 0xd81a1412);
        text(x, y, line, 6, 0xffffd890);
    }
}
/* ---- Bramble Cottage: the fire, soot, the room's light ---- */
/* A flame: a tongue from (x, base) up to its tip, h tall, swaying. */
static void flame(float x, float base, float w, float h, float sway, u32 colour)
{
    if (!path || h < .5f)
        return;
    ink_clear_path(path);
    ink_move_to(path, pt_x(x - w), pt_y(base));
    ink_cubic_to(path, pt_x(x - w), pt_y(base - h * .5f), pt_x(x + sway - w * .3f), pt_y(base - h * .82f),
                 pt_x(x + sway), pt_y(base - h));
    ink_cubic_to(path, pt_x(x + sway + w * .3f), pt_y(base - h * .82f), pt_x(x + w), pt_y(base - h * .5f),
                 pt_x(x + w), pt_y(base));
    ink_close(path);
    ink_fill_path(d.c, path, colour);
}
/* The fire in the grate, (x, y) the middle of its floor: a glow, nine
 * tongues of flame in three colours, each flickering to its own beat,
 * and sparks going up the chimney. */
static void hearth_fire(float x, float y)
{
    float t = (float)elapsed / 1000.0f, b = PIC_Y + y - 3;
    ellipse(x, b - 4, 24, 13, alpha(0xffff7a20, .30f + .08f * sinf(t * 13.0f)));
    static const u32 colours[3] = {0xffd8461a, 0xfff08a28, 0xffffde7a};
    for (int layer = 0; layer < 3; layer++)
        for (int i = 0; i < 9; i++) {
            float u = (float)(i - 4) / 4.0f, au = fabsf(u);
            float flick = .74f + .18f * sinf(t * (7.0f + (float)i * 1.3f) + (float)i * 2.1f) + .08f * sinf(t * 19.0f + (float)i);
            float h = (17.0f - au * 8.0f) * flick * (layer == 0 ? 1.0f : layer == 1 ? .66f : .36f);
            float w = (4.4f - au * 1.4f) * (layer == 0 ? 1.0f : layer == 1 ? .7f : .45f);
            float sway = sinf(t * 5.0f + (float)i * 1.7f) * 2.2f * (1 - au * .4f);
            flame(x + u * 13.0f + sinf(t * 3.1f + (float)i) * .8f, b, w, h, sway, colours[layer]);
        }
    for (int i = 0; i < 6; i++) {                                   /* sparks */
        u32 h = hash((u32)i * 131u);
        float f = (float)((elapsed + h % 1500) % 1500) / 1500.0f;
        float sx = x - 10 + (float)(h % 20) + sinf(f * 9 + (float)i) * 2, sy = b - 6 - f * 34;
        dot(sx, sy, .5f, alpha(0xffffd060, 1 - f));
    }
}
/* Soot the Hob drops as he runs: marks on the floor, and a puff from
 * each as it lands. */
enum { SOOT = 48 };
static struct { float x, y, r; u32 at; } soot[SOOT];
static int soot_count;
static u32 soot_next;
static void drop_soot(void)
{
    struct room *r = &rooms[room_now];
    if (room_now != 6 || elapsed < soot_next)
        return;
    for (int i = 0; i < r->person_count; i++) {
        struct person *o = &r->people[i];
        if (person_here(o) && o->moving && person_run(r, o)) {
            int k = soot_count < SOOT ? soot_count++ : (int)(hash(elapsed) % SOOT);
            soot[k].x = o->at_x + (float)(hash(elapsed + 7) % 9) - 4, soot[k].y = o->at_y + 1;
            soot[k].r = 2.2f + (float)(hash(elapsed + 3) % 30) / 10.0f;
            soot[k].at = elapsed;
            soot_next = elapsed + 260;
        }
    }
}
static void soot_marks(void)
{
    for (int i = 0; i < soot_count; i++) {
        float s = depth_scale(&rooms[room_now], soot[i].y);
        ellipse(soot[i].x, PIC_Y + soot[i].y, soot[i].r * s, soot[i].r * .32f * s, 0x501a1416);
        u32 age = elapsed - soot[i].at;
        if (age < 900) {                                            /* the puff */
            float f = (float)age / 900.0f;
            ellipse(soot[i].x + f * 3, PIC_Y + soot[i].y - 3 - f * 14, (2 + f * 4) * s, (1.6f + f * 3) * s, alpha(0xff3a3436, .5f * (1 - f)));
        }
    }
}
/* Cold blue over everything until the fire's lit; then firelight. */
static void room_light(void)
{
    if (!flags[F_FIRE]) {
        box(0, PIC_Y, GAME_W, PIC_H, alpha(0xff2a4670, .16f));
        return;
    }
    float t = (float)elapsed / 1000.0f;
    ellipse(256, PIC_Y + 118, 180, 80, alpha(0xffff9a40, .07f + .025f * sinf(t * 11.0f) + .015f * sinf(t * 23.0f)));
}

static bool front_shown(const struct front *f)
{
    return !f->flag[0] || flag_set(f->flag);         /* the briars: !toll; the parted briars: toll */
}

/* ---- the frame around it all: status bar, parser line, the box ---- */
static void status_bar(void)
{
    box(0, 0, GAME_W, STATUS_H, 0xff1f3a2e);
    box(0, STATUS_H - .6f, GAME_W, .6f, 0xffc9a24a);
    char s[64];
    snprintf(s, sizeof s, "Score: %d of %d", score, MAX_SCORE);
    text(6, 8.8f, s, 8, 0xfff3e6c4);
    const char *name = scene == PLAY ? rooms[room_now].name : GAME;
    text((GAME_W - text_w(name, 8)) / 2, 8.8f, name, 8, 0xffe0bb62);
    const char *snd = sound_on ? "Sound: on" : "Sound: off";
    text(GAME_W - 6 - text_w(snd, 8), 8.8f, snd, 8, 0xfff3e6c4);
}
static void parser_line(void)
{
    float y = GAME_H - 12;
    box(0, y, GAME_W, 12, 0xd8100c08);
    char s[80];
    snprintf(s, sizeof s, ">%s", typed);
    text(6, y + 8.8f, s, 8, 0xfff3e6c4);
    /* GS/OS's text cursor (toolbox-spec, "The text cursor"), in gold:
     * lit while she types, then blinking with every other cursor. */
    if (font)
        tb_draw_cursor(d.c, pt_x(6 + text_w(s, 8) + .6f), pt_y(y + 8.8f), font, pt(8), 0xffe0bb62);
}
/* The narrator's box: words wrapped to fit, Sierra-style, in the middle. */
static void message_box(const char *msg)
{
    float size = 8, line_h = 10.4f, width = 250;
    char lines[24][120];
    int n = 0;
    const char *p = msg;
    while (*p && n < 24) {
        while (*p == ' ')
            p++;
        int fit = 0, last_space = 0, i = 0;
        char buf[120];
        while (p[i] && i < 118) {
            buf[i] = p[i];
            buf[i + 1] = 0;
            if (text_w(buf, size) > width)
                break;
            if (p[i] == ' ')
                last_space = i;
            i++;
            fit = i;
        }
        if (p[fit] && last_space > 0)
            fit = last_space;
        memcpy(lines[n], p, (usize)fit);
        lines[n][fit] = 0;
        n++;
        p += fit;
    }
    float h = (float)n * line_h + 14, x = (GAME_W - width - 20) / 2, y = PIC_Y + (PIC_H - h) / 2;
    if (y < PIC_Y + 4)
        y = PIC_Y + 4;
    rbox(x - 1.4f, y - 1.4f, width + 22.8f, h + 2.8f, 4, 0x80000000);
    rbox(x, y, width + 20, h, 3, 0xff1f3a2e);
    rbox(x + 1.6f, y + 1.6f, width + 16.8f, h - 3.2f, 2.2f, 0xffc9a24a);
    rbox(x + 2.4f, y + 2.4f, width + 15.2f, h - 4.8f, 1.8f, 0xfff6eedb);
    for (int i = 0; i < n; i++)
        text(x + 10, y + 7 + 7.6f + (float)i * line_h, lines[i], size, 0xff3a2a1e);
}

static void backdrop(const ink_picture *pic, int key, float top, float height);
static void draw_title(void)
{
    if (title_pic)
        backdrop(title_pic, 100, 0, GAME_H);
    else
        box(0, 0, GAME_W, GAME_H, 0xff141a33);
    const char *a = "The Unmaking of", *b = "Little Foxcroft";
    text((GAME_W - text_w(a, 13)) / 2 + 1, 41, a, 13, 0x90000000);
    text((GAME_W - text_w(a, 13)) / 2, 40, a, 13, 0xffe8d8b8);
    text((GAME_W - text_w(b, 30)) / 2 + 1.2f, 71.2f, b, 30, 0x90000000);
    text((GAME_W - text_w(b, 30)) / 2, 70, b, 30, 0xfff0c868);
    const char *c = "A Highblossom Mystery";
    text((GAME_W - text_w(c, 9)) / 2, 86, c, 9, 0xffd8c8e8);
    if ((elapsed / 700) % 2 == 0) {
        const char *e = "Press Return to begin";
        text((GAME_W - text_w(e, 9)) / 2, 206, e, 9, 0xfff3e6c4);
    }
    const char *by = "Paul A.T. Wilson  \xc2\xb7  GS/OS 64";
    text(GAME_W - 6 - text_w(by, 6.5f), 214 - 0, by, 6.5f, 0x90e8d8b8);
}
static void draw_ending(void)
{
    box(0, 0, GAME_W, GAME_H, 0xff120e18);
    if (title_pic)
        backdrop(title_pic, 100, 0, GAME_H);
    box(0, 0, GAME_W, GAME_H, 0x90100c18);
    const char *a = "The path to the Whispering Downs lies open.";
    text((GAME_W - text_w(a, 10)) / 2, 70, a, 10, 0xfff0c868);
    const char *b = "End of the demo. To be continued...";
    text((GAME_W - text_w(b, 9)) / 2, 92, b, 9, 0xffe8d8b8);
    char s[64];
    snprintf(s, sizeof s, "You scored %d of %d.", score, MAX_SCORE);
    text((GAME_W - text_w(s, 9)) / 2, 112, s, 9, 0xffe8d8b8);
    const char *c = "Press Return to play again.";
    if ((elapsed / 700) % 2 == 0)
        text((GAME_W - text_w(c, 8)) / 2, 150, c, 8, 0xfff3e6c4);
}
static void draw_broken(void)
{
    box(0, 0, GAME_W, GAME_H, 0xff1f3a2e);
    text(20, 60, "Little Foxcroft couldn't read one of its files:", 9, 0xfff3e6c4);
    text(20, 80, bad_file[0] ? bad_file : "(no name)", 9, 0xffe0bb62);
}

/* The room's background, filling the picture area. With Ink it's copied
 * from dots each frame; on the GPU it lives in the ground layer, drawn
 * into it only when it's a new room or a new size. */
static void backdrop(const ink_picture *pic, int key, float top, float height)
{
    int x0 = (int)floorf(dots_x(0) + .5f), y0 = (int)floorf(dots_y(top) + .5f);
    int x1 = (int)floorf(dots_x(GAME_W) + .5f), y1 = (int)floorf(dots_y(top + height) + .5f);
    if (!d.gpu) {
        struct drawn *e = drawn(pic, x1 - x0, y1 - y0, false);
        if (e && e->px)
            copy_over(d.c, e->px, e->w, e->h, x0, y0, true);
        return;
    }
    static int in_ground = -1;
    static float ground_s;
    if (!ground) {                                  /* no layer: Ink's shapes, on the GPU */
        ink_draw_picture(d.c, pic, pt_x(0), pt_y(top), pt(GAME_W), pt(height), 1);
        return;
    }
    if (d.fresh || in_ground != key || ground_s != d.s) {
        struct drawn *e = drawn(pic, x1 - x0, y1 - y0, false);
        ink_canvas *c = tb_layer_canvas(ground);
        if (c && d.fresh)
            memset(c->pixels, 0, (usize)c->stride * (usize)c->height * 4);
        if (e && c) {
            copy_over(c, e->px, e->w, e->h, x0, y0, true);
            tb_layer_changed(ground, x0, y0, x1 - x0, y1 - y0);
            free(e->px);                            /* in the layer now: the copy isn't needed */
            e->px = NULL;
            e->pic = NULL;
            e->w = e->h = 0;
        }
        in_ground = key, ground_s = d.s;
    }
    tb_draw_layer(ground, 1.0f);
}

static void draw_play(void)
{
    struct room *r = &rooms[room_now];
    /* A new room, or the sheets full: let the kept pictures go. Full
     * again within a second: wait, or it would be every frame. */
    if (cached_room != room_now || (forget_next && elapsed - forgot_at > 1000)) {
        forget_drawn();
        cached_room = room_now;
        forget_next = false;
        forgot_at = elapsed;
    }
    backdrop(r->background, room_now, PIC_Y, PIC_H);
    /* Front pieces with baseline 0 lie on the floor or the wall: always
     * behind everyone, and under the room's own life (the fire over the
     * logs in the grate). */
    for (int i = 0; i < r->front_count; i++) {
        struct front *f = &r->fronts[i];
        if (f->base <= 0 && front_shown(f))
            picture(f->pic, f->x, PIC_Y + f->y, f->w, f->h, false, f->w, f->h, 1);
    }
    /* life behind her */
    if (room_now == 1 && flags[F_FIRE])
        smoke(142, 3);
    if (room_now == 6 && flags[F_FIRE])
        hearth_fire(256, 115);
    if (room_now == 6)
        soot_marks();
    if (room_now == 3)
        church_clock();
    if (room_now == 4)
        pond_life();
    if (room_now == 5)
        fog_hound();
    if (r->has_door) {
        const struct door *o = &r->door;
        picture(o->pic[(int)(door_at + .5f)], o->x, PIC_Y + o->y, o->w, o->h, false, o->w, o->h, 1);
    }
    /* Front pieces, people and Evelyn, furthest first: a front piece by
     * its baseline, a person by their feet. */
    struct { float y; int kind, i; } order[MAX_FRONTS + MAX_PEOPLE + 1];
    int n = 0;
    for (int i = 0; i < r->front_count; i++)
        if (r->fronts[i].base > 0 && front_shown(&r->fronts[i]))
            order[n].y = r->fronts[i].base - 0.01f, order[n].kind = 0, order[n++].i = i;
    for (int i = 0; i < r->person_count; i++)
        if (person_here(&r->people[i]))
            order[n].y = r->people[i].at_y, order[n].kind = 1, order[n++].i = i;
    order[n].y = ev_y, order[n].kind = 2, order[n++].i = 0;
    for (int i = 1; i < n; i++)                    /* a handful: insertion sort */
        for (int j = i; j > 0 && order[j].y < order[j - 1].y; j--) {
            __typeof__(order[0]) t = order[j];
            order[j] = order[j - 1], order[j - 1] = t;
        }
    for (int i = 0; i < n; i++) {
        if (order[i].kind == 0) {
            struct front *f = &r->fronts[order[i].i];
            picture(f->pic, f->x, PIC_Y + f->y, f->w, f->h, false, f->w, f->h, 1);
        } else if (order[i].kind == 1)
            draw_person(order[i].i);
        else
            draw_evelyn();
    }
    shouting();
    if (room_now == 2)
        pub_sign();
    if (room_now == 5)
        mist_bands();
    if (room_now == 6)                             /* the room's light: cold blue, or firelight */
        room_light();
    if (room_now != 2 && room_now != 6)
        falling_leaves(room_now == 5 ? 14 : 7, room_now == 3 ? 20 : 0, room_now == 3 ? 200 : GAME_W, 10);
    if (fade > 0) {
        float a = fade > 250 ? (float)(500 - fade) / 250.0f : (float)fade / 250.0f;
        box(0, PIC_Y, GAME_W, PIC_H, alpha(0xff000000, a));
    }
}

static void draw(void)
{
    if (scene == TITLE)
        draw_title();
    else if (scene == ENDING)
        draw_ending();
    else if (scene == BROKEN)
        draw_broken();
    else {
        draw_play();
        status_bar();
        parser_line();
        if (message[0])
            message_box(message);
    }
}

static void paint(ink_canvas *c)
{
    d.gpu = false;
    d.c = c;
    fit(c->width, c->height, ink_dots(c));
    for (int y = 0; y < c->height; y++) {                 /* black round the game */
        u32 *row = c->pixels + (usize)y * (usize)c->stride;
        for (int x = 0; x < c->width; x++)
            row[x] = 0xff000000;
    }
    draw();
    c->changed_x0 = c->changed_y0 = 0;
    c->changed_x1 = c->width;
    c->changed_y1 = c->height;
}
static void paint_gpu(const struct tb_gpu_frame *f)
{
    fit((int)f->width, (int)f->height, ink_dots(f->ink));
    d.fresh = f->fresh;
    d.c = f->ink;
    d.gpu = true;
    foundry_fill(&(struct gs_rect){0, 0, f->width, f->height}, 0xff000000);
    foundry_premultiplied(true);
    foundry_smooth(true);
    foundry_clip(&(struct gs_rect){(u32)d.ox, (u32)d.oy, (u32)(dots_x(GAME_W) - (float)d.ox),
                                   (u32)(dots_y(GAME_H) - (float)d.oy)});
    draw();
    foundry_clip(NULL);
    foundry_smooth(false);
    foundry_premultiplied(false);
    d.gpu = false;
}

/* ================================================================ input */
static void key(int k, int mods)
{
    if (scene == TITLE || scene == ENDING) {
        if (k == GS_KEY_RETURN || k == ' ')
            new_game();
        return;
    }
    if (scene != PLAY)
        return;
    if (k == GS_KEY_UP || k == GS_KEY_DOWN || k == GS_KEY_LEFT || k == GS_KEY_RIGHT) {
        if (message[0])
            message[0] = 0;
        int dir = k == GS_KEY_LEFT ? LEFT : k == GS_KEY_RIGHT ? RIGHT : k == GS_KEY_UP ? UP : DOWN;
        static const int usb[4] = {GS_USB_RIGHT_ARROW, GS_USB_LEFT_ARROW, GS_USB_DOWN_ARROW, GS_USB_UP_ARROW};
        static u64 last_arrow;
        u64 now = gs_uptime();
        bool repeat = key_dir == dir && tb_key_held(usb[dir]) && now - last_arrow < 700;
        last_arrow = now;
        if (repeat)
            return;                                       /* the key repeating while held */
        key_dir = key_dir == dir ? -1 : dir;              /* AGI: the same arrow again stops her */
        key_down_at = now;
        route_len = 0;
        target_on = false;
        return;
    }
    if (message[0]) {                                     /* any key puts the box away */
        if (elapsed - message_at < 250)
            return;
        message[0] = 0;
        if (k == GS_KEY_RETURN || k == GS_KEY_ESCAPE)
            return;
    }
    (void)mods;
    tb_cursor_typed();                                    /* the parser line's cursor stays lit */
    if (k == GS_KEY_RETURN) {
        if (typed_len) {
            respond();
            typed_len = 0;
            typed[0] = 0;
        }
    } else if (k == GS_KEY_BACKSPACE || k == 127) {
        if (typed_len)
            typed[--typed_len] = 0;
    } else if (k == GS_KEY_ESCAPE) {
        typed_len = 0;
        typed[0] = 0;
    } else if (k >= 32 && k < 127 && typed_len < (int)sizeof typed - 1) {
        typed[typed_len++] = (char)k;
        typed[typed_len] = 0;
    }
}
static void click(int x, int y)
{
    if (scene != PLAY) {
        if (scene == TITLE || scene == ENDING)
            new_game();
        return;
    }
    if (message[0]) {
        if (elapsed - message_at > 250)
            message[0] = 0;
        return;
    }
    float gx = ((float)x * d.dots - (float)d.ox) / d.s, gy = ((float)y * d.dots - (float)d.oy) / d.s;
    if (gy < PIC_Y || gy > PIC_Y + PIC_H)
        return;
    target_x = gx, target_y = gy - PIC_Y;
    key_dir = -1;
    find_route(target_x, target_y);
    target_on = route_len > 0;
}

static bool load_pictures(void)
{
    char path[260], why[80];
    snprintf(path, sizeof path, "%s/Pictures/title.svg", package);
    title_pic = ink_open_picture(path, why, sizeof why);
    if (!figure_frame(&evelyn, WALK, 0, 0)) {              /* the rest of her are read as she turns and walks */
        snprintf(bad_file, sizeof bad_file, "Pictures/evelyn-front-0.svg");
        return false;
    }
    return true;
}

int main(void)
{
    if (!tb_start())
        return 1;
    if (!tb_has(TB_FEATURE_PICTURES)) {
        tb_end();
        printf("Little Foxcroft needs the desktop.\n");
        return 1;
    }
    struct gs_volume_info volume;
    gs_volume(&volume);
    snprintf(package, sizeof package, "/%s/Apps/Games/%s", volume.name, GAME);
    char font_path[260], why[80];
    snprintf(font_path, sizeof font_path, "/%s/System/Fonts/Ada.64", volume.name);
    font = ink_open_font(font_path, why, sizeof why);
    path = ink_new_path();
    int screen_rows, screen_columns;
    tb_screen_size(&screen_rows, &screen_columns);   /* the Toolbox's cells (8 by 16 of its points), Text Size and all */
    int zoom = screen_columns * 8 >= 1000 && screen_rows * 16 >= 600 ? 2 : 1;
    window = tb_new_window(GAME, zoom == 2 ? 27 : 14, zoom == 2 ? 96 : 48, TB_WINDOW_CLOSE);
    if (!window) {
        tb_end();
        return 1;
    }
    tb_set_key_bar(window, "Arrows or click: walk    Type, then Return: do    Esc: clear");
    tb_menu *game = tb_new_menu("Game");
    if (!game) {
        tb_end();
        return 1;
    }
    int new_item = tb_add_item(game, "New Game", 0, 0);
    int sound_item = tb_add_item(game, "Sound", 0, TB_ITEM_TICKED);
    tb_set_menu_bar(window, &game, 1);
    tb_set_painter(window, paint);
    if (!load_pictures())
        scene = BROKEN;
    ground = tb_new_layer(window, TB_LAYER_KEPT | TB_LAYER_SOLID);
    if (!ground || !tb_set_gpu_painter(window, paint_gpu)) {
        tb_dispose_layer(ground);
        ground = NULL;
    }
    theme_start(GAME);
    bool paced = tb_want_frames(window, true);
    int timer = paced ? 0 : tb_set_timer(33, true);
    if (!paced && !timer) {
        tb_end();
        return 1;
    }
    u64 last = gs_uptime();
    bool background_ = false;
    tb_event event;
    while (tb_next_event(&event, TB_FOREVER)) {
        if (event.kind == TB_EVENT_CLOSE || event.kind == TB_EVENT_QUIT)
            break;
        if (event.kind == TB_EVENT_MENU && event.menu == game) {
            if (event.item == new_item)
                new_game();
            if (event.item == sound_item) {
                sound_on = !sound_on;
                if (!sound_on)
                    gs_sound_quiet();
                tb_set_item(game, sound_item, sound_on ? TB_ITEM_TICKED : 0);
            }
        }
        if (event.kind == TB_EVENT_KEY) {
            int k = event.key;
            if (!(k & (GS_KEY_CTRL | GS_KEY_ALT)))
                key(GS_KEY_BASE(k), k & ~0xfff);
        }
        if (event.kind == TB_EVENT_MOUSE && event.how == TB_MOUSE_DOWN && event.window == window)
            click(event.x, event.y);
        if (paced ? event.kind != TB_EVENT_FRAME || event.window != window : event.kind != TB_EVENT_TIMER)
            continue;
        u64 now = gs_uptime(), delta = now - last;
        last = now;
        if (tb_window_background(window)) {
            if (!background_) {
                theme_wanted(false);
                background_ = true;
            }
            continue;
        }
        background_ = false;
        tick(delta > 100 ? 100 : (int)delta);
        theme_wanted(sound_on && scene != BROKEN);
        tb_redraw_window(window);
    }
    gs_sound_quiet();
    tb_end();
    return 0;
}
