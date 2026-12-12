/* Little Foxcroft: the demo's puzzles, and what the narrator says.
 *
 * The thread through the five rooms (30 points):
 *   lift the flowerpot by the door: a silver sixpence      3
 *   buy a ginger biscuit at the post office hatch          5
 *   put an ear to the Old Oak: it gossips (a hint)         3
 *   take the pocket watch glinting in the reeds            4
 *   wind the watch: it runs backwards                      3
 *   read the toll-stone                                    2
 *   give the biscuit to the briars: the toll is paid      10
 * Then the path east opens, and the demo ends. */
#ifndef FOXCROFT_PUZZLES_H
#define FOXCROFT_PUZZLES_H

enum { F_POT, F_OAK, F_WOUND, F_STONE, F_TOLL, F_BELL, F_GLINT, F_DOOR, FLAGS };
static const char *const flag_names[FLAGS] = {"pot", "oak", "wound", "stone", "toll", "bell", "glint", "door"};
static bool flags[FLAGS];
static bool carrying[ITEMS];
static int score;
#define MAX_SCORE 30

static bool flag_set(const char *name)
{
    for (int i = 0; i < FLAGS; i++)
        if (!strcmp(name, flag_names[i]))
            return flags[i];
    return false;
}

/* Provided by foxcroft.c */
static void tell(const char *text);
static void play(const char *name);
static void points(int n);
static int room_now;
static float ev_x, ev_y;

static bool near(float x, float y, float d)
{
    float dx = ev_x - x, dy = (ev_y - y) * 1.6f;
    return dx * dx + dy * dy < d * d;
}
static bool is_thing(const struct command *c, int k, const char *noun)
{
    if (c->thing[k] < 0)
        return false;
    return match_noun(rooms[room_now].things[c->thing[k]].nouns, noun, (char[32]){0}, 32) == (int)strlen(noun);
}
static bool is_item(const struct command *c, int k, int item) { return c->item[k] == item; }
static bool mentions(const struct command *c, const char *word) { return has_word(c->rest, word); }

static const char *const too_far = "You'll need to get a bit closer.";

/* The puzzles, before anything else. True if one answered. */
static bool puzzle(const struct command *c)
{
    int v = c->verb;
    /* Room 1: the flowerpot and the sixpence under it. */
    if (room_now == 1 && is_thing(c, 0, "flowerpot") && (v == V_LIFT || v == V_TAKE || v == V_PUSH || c->under)) {
        if (!near(96, 128, 48))
            return tell(too_far), true;
        if (flags[F_POT])
            return tell("Underneath, a pale ring on the step where the sixpence was, and a woodlouse who would "
                        "rather you didn't."), true;
        flags[F_POT] = true;
        carrying[ITEM_SIXPENCE] = true;
        play("coin");
        points(3);
        return tell("You heave the pot up an inch. Underneath, in a neat ring of dry stone, lies a silver sixpence. "
                    "You didn't put it there. You take it anyway. Finders keepers is very nearly folklore."), true;
    }
    /* Room 2: the hatch, and a ginger biscuit for sixpence. */
    if (room_now == 2 && (v == V_BUY || (v == V_GIVE && is_item(c, 0, ITEM_SIXPENCE)) ||
                          (v == V_TALK && carrying[ITEM_SIXPENCE] && is_thing(c, 0, "hatch")))) {
        if (!near(84, 134, 60))
            return tell("You'll have to go to the hatch in the post office door."), true;
        if (v == V_BUY && (mentions(c, "onion") || mentions(c, "onions")))
            return tell("'Not for sixpence, dear. Those are prize onions.'"), true;
        if (v == V_BUY && c->rest[0] && !(mentions(c, "biscuit") || mentions(c, "biscuits") ||
                                          mentions(c, "ginger") || mentions(c, "gingernut")))
            return tell("The hatch slides open. 'Stamps, string or onions, dear, and I'm out of string. "
                        "Or a ginger biscuit, for sixpence.' It slides shut."), true;
        if (carrying[ITEM_BISCUIT])
            return tell("'One's plenty, Evelyn. They're strong.'"), true;
        if (!carrying[ITEM_SIXPENCE])
            return tell("The hatch slides open. 'Sixpence for a ginger biscuit, dear.' You turn out your pockets: "
                        "thread, a pencil stub, no sixpence. The hatch slides shut, kindly."), true;
        carrying[ITEM_SIXPENCE] = false;
        carrying[ITEM_BISCUIT] = true;
        play("hatch");
        points(5);
        return tell("The hatch slides open. Mrs Pettigrew takes your sixpence, bites it, and hands out a paper bag. "
                    "'Ginger,' she says. 'My mother's recipe. Mind, they're not for eating, these days. They're for "
                    "paying.' She gives you a long look over her glasses. The hatch slides shut."), true;
    }
    /* Room 3: the Old Oak's gossip. */
    if (room_now == 3 && v == V_LISTEN && (is_thing(c, 0, "oak") || !c->rest[0] || c->thing[0] < 0 || mentions(c, "tree"))) {
        if (c->thing[0] < 0 && c->rest[0] && !mentions(c, "tree"))
            return false;
        if (!c->rest[0] && !near(94, 162, 60))
            return tell("Rooks, a long way off. The church clock, ticking the wrong way. And from the Old Oak, if "
                        "you're not imagining it, a sort of murmur."), true;
        if (!near(94, 162, 52))
            return tell("You'd have to put your ear right up to the bark."), true;
        play("rustle");
        if (!flags[F_OAK]) {
            flags[F_OAK] = true;
            points(3);
        }
        return tell("You put your ear to the bark. Deep inside, slow as sap, the oak is gossiping. '...the Wisse, "
                    "gone, and her teacup humming on the table... the Quiet Tithe, never paid, not since the war... "
                    "and the briars by the beechwood are taking a toll again. One true thing, they say. Though they'll "
                    "take a good biscuit. Ginger, if they can get it...' The murmur sinks back into the wood."), true;
    }
    /* Room 4: the watch glinting in the reeds. */
    if (room_now == 4 && !carrying[ITEM_WATCH] && !flags[F_GLINT] &&
        (is_thing(c, 0, "reeds") || mentions(c, "watch") || mentions(c, "glint") || mentions(c, "shiny") ||
         mentions(c, "sparkle")) && (v == V_TAKE || v == V_LOOK || v == V_LIFT || v == V_TOUCH || v == V_USE)) {
        if (v == V_LOOK && !mentions(c, "watch") && !mentions(c, "glint"))
            return tell("Reeds and bulrushes along the bank. Down among the roots, something small and silver "
                        "catches the light, and lets it go, and catches it again."), true;
        if (!near(140, 176, 46))
            return tell("Something's glinting among the reeds, but you'd need to be down on the bank to reach it."), true;
        flags[F_GLINT] = true;
        carrying[ITEM_WATCH] = true;
        play("tick");
        points(4);
        return tell("You crouch and reach in among the roots. Your fingers close on something cold and round: a "
                    "silver pocket watch on a broken chain. Its glass is cracked. When you hold it to your ear, it "
                    "ticks, very faintly, backwards."), true;
    }
    if (carrying[ITEM_WATCH] && (v == V_WIND || (v == V_USE && is_item(c, 0, ITEM_WATCH)) ||
                                 (v == V_TURN && is_item(c, 0, ITEM_WATCH)))) {
        play("tick");
        if (!flags[F_WOUND]) {
            flags[F_WOUND] = true;
            points(3);
            return tell("You wind the watch. The hands spin backwards a full turn, and for a moment the light goes "
                        "strange: the leaves stop falling, and one or two go back up. Then everything carries on, a "
                        "little more carefully than before."), true;
        }
        return tell("You wind it again. It ticks backwards, contentedly. The leaves stay where they are this time, "
                    "which is probably for the best."), true;
    }
    if (carrying[ITEM_WATCH] && v == V_LISTEN && is_item(c, 0, ITEM_WATCH))
        return play("tick"), tell("Tock-tick. Tock-tick. Backwards, and in no hurry."), true;
    /* Room 5: the toll-stone, and the toll. */
    if (room_now == 5 && is_thing(c, 0, "stone") && (v == V_READ || v == V_LOOK)) {
        if (!flags[F_STONE]) {
            flags[F_STONE] = true;
            points(2);
        }
        return tell("Cut deep into the mossy stone, in old square letters: TOLL. And underneath, smaller, as if "
                    "added later by someone with better manners: ONE TRUE THING, OR ONE GOOD BISCUIT."), true;
    }
    if (room_now == 5 && !flags[F_TOLL] && (v == V_GIVE || v == V_USE || v == V_TELL) &&
        (is_item(c, 0, ITEM_BISCUIT) || is_thing(c, 0, "briars") || is_thing(c, 1, "briars") || v == V_TELL)) {
        if (v == V_TELL || (!carrying[ITEM_BISCUIT] && !is_item(c, 0, ITEM_BISCUIT))) {
            if (v == V_TELL || mentions(c, "truth") || mentions(c, "true") || mentions(c, "memory"))
                return tell("You clear your throat and tell the briars one true thing: you are frightened of geese, "
                            "and always have been. The briars consider this for a long, rustling moment. Then they "
                            "rustle in a way that sounds very much like 'biscuit'."), true;
            return tell("You have nothing the briars want. They rustle, patiently. They have all the time in the world."), true;
        }
        if (!near(300, 170, 70))
            return tell("You'll need to go right up to the briars."), true;
        carrying[ITEM_BISCUIT] = false;
        flags[F_TOLL] = true;
        play("rustle");
        play("magic");
        points(10);
        return tell("You hold out the ginger biscuit. A long, thorny tendril uncurls from the hedge, takes it from your "
                    "fingers with surprising delicacy, and draws it in. There is a pause, and a small crunch. Then, "
                    "with a sound like a great many people tidying up at once, the briars draw back to either side of "
                    "the path. The way to the Whispering Downs lies open, golden and very quiet."), true;
    }
    if (room_now == 5 && flags[F_TOLL] && is_thing(c, 0, "briars"))
        return tell("The briars have drawn back to either side of the path, and are pretending they were always like "
                    "that."), true;
    if (v == V_EAT && is_item(c, 0, ITEM_BISCUIT))
        return tell("You lift it to your mouth and stop. 'They're not for eating, these days,' Mrs Pettigrew said. "
                    "'They're for paying.' You put it back in its bag."), true;
    return false;
}

/* The first time she comes into a room. */
static void arrived_first(int n)
{
    if (n == 3 && !flags[F_BELL]) {
        flags[F_BELL] = true;
        play("bell");
        tell("As you come on to the green, the church bell begins to toll, though it's nowhere near the hour. You "
             "count without meaning to. It tolls thirteen times. The bell rope, you notice through the open belfry, "
             "isn't moving.");
    }
}

#endif
