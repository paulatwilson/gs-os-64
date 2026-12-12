/* Little Foxcroft: the demo's puzzles, and what the narrator says.
 *
 * The thread through the six rooms (45 points):
 *   lift the flowerpot by the door: a silver sixpence      3
 *   buy a ginger biscuit at the post office hatch          5
 *   put an ear to the Old Oak: it gossips (a hint)         3
 *   take the pocket watch glinting in the reeds            4
 *   wind the watch: it runs backwards                      3
 *   read the toll-stone: ONE TRUE THING                    2
 *   home is cold: take logs from the beechwood             3
 *   sit in the armchair, search the cushions: matches      3
 *   light the fire: a Chimney-Hob shoots out, furious      4
 *   give him the ginger biscuit: he tells a true thing     5
 *   tell the briars the true thing: the toll is paid      10
 * Then the path east opens, and the demo ends. (The Hob's part: Paul's
 * idea, 12 Dec 2026; the true thing pays the toll, not the biscuit.) */
#ifndef FOXCROFT_PUZZLES_H
#define FOXCROFT_PUZZLES_H

enum { F_POT, F_OAK, F_WOUND, F_STONE, F_TOLL, F_BELL, F_GLINT, F_DOOR, F_LOGS, F_LAID, F_SAT, F_MATCHES, F_FIRE,
       F_CALM, FLAGS };
static const char *const flag_names[FLAGS] = {"pot", "oak", "wound", "stone", "toll", "bell", "glint", "door", "logs", "laid",
                                          "sat", "matches", "fire", "calm"};
static bool flags[FLAGS];
static bool carrying[ITEMS];
static int score;
#define MAX_SCORE 45

static bool flag_set(const char *name)
{
    if (name[0] == '!')
        return !flag_set(name + 1);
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
                    "and the briars by the beechwood are taking a toll again. One true thing, they say. And who knows "
                    "true things, in this village? Them up the chimneys. Not that they'll tell you for nothing. Sweet "
                    "tooth, a Hob. Ginger, if they can get it...' The murmur sinks back into the wood."), true;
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
    /* Room 5: logs from the beechwood, for the cold grate at home. */
    if (room_now == 5 && is_thing(c, 0, "logs") && (v == V_TAKE || v == V_LIFT || v == V_USE)) {
        if (flags[F_LOGS])
            return tell("You've taken all you can carry. The rest went with you."), true;
        if (!near(117, 158, 46))
            return tell(too_far), true;
        flags[F_LOGS] = true;
        carrying[ITEM_LOGS] = true;
        play("crunch");
        points(3);
        return tell("You gather up an armful of the beech logs. They're dry, silver-barked and sawn to just the right "
                    "length, as if somebody tidy had been expecting you. Something in the wood watches you go, and "
                    "decides it doesn't mind."), true;
    }
    if (room_now == 5 && flags[F_LOGS] && is_thing(c, 0, "logs"))
        return tell("Just a few chips of bark, where the pile was."), true;
    /* Room 1: the chimney, smoking only once she's lit the fire. */
    if (room_now == 1 && is_thing(c, 0, "chimney") && v == V_LOOK)
        return tell(flags[F_FIRE] ? "Smoke from your chimney at last, curling up gold against the sky. Somewhere up "
                                    "there, something small is grumbling."
                                  : "Your chimney. Not a wisp of smoke. The fire's out, and the house will be cold."), true;
    /* Room 6: home. Cold, then the logs, the matches, the fire, and the Hob. */
    if (room_now == 6) {
        bool hob = flags[F_FIRE];
        if (v == V_LOOK && !c->nouns && !c->rest[0] && hob)
            return tell(flags[F_CALM]
                        ? "Your own front room, warm at last: the fire crackling, the kettle beginning to think about "
                          "singing, and a Chimney-Hob sitting on your hearth licking ginger off his fingers. There's "
                          "soot on nearly everything. It feels like home."
                        : "Your own front room, warm at last, and black with soot, and getting blacker: a furious "
                          "Chimney-Hob is running round and round it, shrieking."), true;
        if (is_thing(c, 0, "hob") && !hob)
            return tell("You don't see any hob here. Your grandmother always said every chimney has one, though."), true;
        if (is_thing(c, 0, "fire") && !hob && (v == V_LOOK || v == V_TOUCH))
            return tell(flags[F_LAID] ? "Beech logs, laid in the grate, waiting for a match."
                                      : "The inglenook, big enough to sit in. Cold ash in the grate, and not a stick to "
                                        "burn. The house has that hollow chill of a fire that went out days ago."), true;
        if (is_thing(c, 0, "fire") && hob && v == V_LOOK)
            return tell("A good fire, roaring up the chimney. The beech crackles and spits. Whoever lives up there has "
                        "made their feelings about it plain."), true;
        /* the logs, in the grate */
        if (!flags[F_LAID] && carrying[ITEM_LOGS] && (v == V_GIVE || v == V_USE) && is_item(c, 0, ITEM_LOGS)) {
            if (!near(256, 126, 64))
                return tell("You'll need to be at the hearth."), true;
            flags[F_LAID] = true;
            carrying[ITEM_LOGS] = false;
            play("crunch");
            return tell("You kneel at the hearth, sweep the old ash aside and lay the logs in the grate, the way your "
                        "grandmother showed you: two across, one over, room for the fire to breathe."), true;
        }
        /* the armchair, and the cushions */
        if (v == V_SIT && (!c->rest[0] || is_thing(c, 0, "armchair") || is_thing(c, 0, "cushions"))) {
            if (!near(185, 140, 54))
                return tell("You'd have to get to the armchair first."), true;
            flags[F_SAT] = true;
            return tell(flags[F_MATCHES]
                        ? "You sit for a moment. Nothing digs into you this time. It's almost disappointing. You get up."
                        : "You sink into the armchair. It's cold, like everything else in here, and something small "
                          "and hard digs into you from between the cushions."), true;
        }
        if (is_thing(c, 0, "cushions") && !flags[F_MATCHES] &&
            (v == V_LOOK || v == V_LIFT || v == V_TOUCH || v == V_TAKE || v == V_PUSH || v == V_USE)) {
            if (!flags[F_SAT])
                return tell("Plump, mustard-coloured and keeping themselves to themselves. Nothing you can see. You'd "
                            "have to sit on them to know for sure."), true;
            flags[F_MATCHES] = true;
            carrying[ITEM_MATCHES] = true;
            play("coin");
            points(3);
            return tell("You dig a hand down between the cushions: a hairpin, a button, a toffee of great age, and the "
                        "box of matches you've been blaming the cat for all week. You apologise to the cat, in your "
                        "head."), true;
        }
        /* the fire */
        if (!hob && (v == V_LIGHT || (v == V_USE && is_item(c, 0, ITEM_MATCHES))) &&
            (!c->rest[0] || is_thing(c, 0, "fire") || is_item(c, 0, ITEM_LOGS) || is_item(c, 0, ITEM_MATCHES))) {
            if (!near(256, 126, 64))
                return tell("You'll need to be at the hearth."), true;
            if (!flags[F_LAID] && !carrying[ITEM_LOGS])
                return tell("There's nothing in the grate but ash. You'll want logs, and there's fallen beech in the "
                            "wood past the green."), true;
            if (!carrying[ITEM_MATCHES])
                return tell("The matches live on the mantelpiece, by the clock. They aren't there. They aren't by the "
                            "kettle, or in the dresser. The last time you had them you were sitting by this fire, in "
                            "that armchair, with your feet up."), true;
            if (!flags[F_LAID]) {
                flags[F_LAID] = true;
                carrying[ITEM_LOGS] = false;
            }
            flags[F_FIRE] = true;
            play("magic");
            points(4);
            return tell("You strike a match. The kindling catches, then the beech, and the fire takes hold with a "
                        "roar. Then, with a WHUMPH and a great shower of soot, something small and black shoots out of "
                        "the flames, bounces off the rug and goes tearing round your front room. A Chimney-Hob, and a "
                        "very cross one. 'FIRE!' he shrieks. 'In MY chimney! Without so much as a KNOCK!'"), true;
        }
        if (hob && v == V_LIGHT)
            return tell("It's lit. Ask the Hob."), true;
        /* the Hob: furious, then calm */
        if (hob && !flags[F_CALM] && (v == V_GIVE || v == V_USE) && is_item(c, 0, ITEM_BISCUIT)) {
            carrying[ITEM_BISCUIT] = false;
            flags[F_CALM] = true;
            play("crunch");
            points(5);
            return tell("You hold out the ginger biscuit. The Hob skids to a stop, nose first. He sniffs. He takes it in "
                        "both hands, bites, and his whole sooty face goes soft. 'Pettigrew's,' he says, through crumbs. "
                        "'Her mother's recipe.' He sits on your hearth. 'Right. A true thing, for a true biscuit. "
                        "Everyone's fussing about the names coming off things. They're not coming off, Miss "
                        "Highblossom. They're being called in. And the first one taken was the village's own. Nobody's "
                        "said Little Foxcroft out loud since Sunday. You try it.'"), true;
        }
        if (hob && !flags[F_CALM] && (v == V_GIVE || v == V_USE) && c->item[0] >= 0)
            return tell("The Hob snatches it, sniffs it, and flings it back at you without breaking stride. 'NOT "
                        "GINGER!'"), true;
        if (hob && !flags[F_CALM] && is_thing(c, 0, "hob")) {
            if (v == V_CATCH || v == V_TAKE)
                return tell("You make a grab. He goes under your arm, over the armchair and round the rug, leaving a "
                            "sooty handprint on your skirt to show where he's been."), true;
            if (v == V_TALK || v == V_TELL || v == V_LOOK)
                return tell("A Chimney-Hob: knee-high, black as the inside of a flue, ember-eyed and absolutely livid. "
                            "'Don't you good-afternoon ME!' he shrieks, dropping soot as he goes. Your grandmother "
                            "always said a Hob can be bought: a saucer of milk, or anything with ginger in it."), true;
        }
        if (hob && flags[F_CALM] && is_thing(c, 0, "hob") && (v == V_TALK || v == V_LOOK || v == V_TELL))
            return tell("The Hob is sitting on your hearth, licking ginger off his fingers. 'Names aren't falling off, "
                        "they're being called in,' he says. 'And Little Foxcroft went first. Tell that to your briars. "
                        "It's the truest thing you'll hear all week.'"), true;
    }
    /* Room 5: the toll-stone, and the toll. */
    if (room_now == 5 && is_thing(c, 0, "stone") && (v == V_READ || v == V_LOOK)) {
        if (!flags[F_STONE]) {
            flags[F_STONE] = true;
            points(2);
        }
        return tell("Cut deep into the mossy stone, in old square letters: TOLL. And underneath, smaller, as if "
                    "added later by someone with better manners: ONE TRUE THING."), true;
    }
    if (room_now == 5 && !flags[F_TOLL] && (v == V_GIVE || v == V_USE || v == V_TELL) &&
        (is_item(c, 0, ITEM_BISCUIT) || is_thing(c, 0, "briars") || is_thing(c, 1, "briars") || v == V_TELL)) {
        if (v != V_TELL && is_item(c, 0, ITEM_BISCUIT))
            return tell("You hold out the ginger biscuit. A thorny tendril uncurls, sniffs at the paper bag, and draws "
                        "back, offended. ONE TRUE THING, says the stone. Not one nice thing."), true;
        if (v != V_TELL)
            return tell("You have nothing the briars want. They rustle, patiently. They have all the time in the world."), true;
        if (!flags[F_CALM])
            return tell("You clear your throat and tell the briars one true thing: you are frightened of geese, and "
                        "always have been. The briars consider this for a long, rustling moment. True, they seem to "
                        "say, but small. They want something truer than that."), true;
        if (!near(300, 170, 70))
            return tell("You'll need to go right up to the briars."), true;
        flags[F_TOLL] = true;
        play("rustle");
        play("magic");
        points(10);
        return tell("You go right up to the briars and tell them the Hob's true thing: that the names aren't falling "
                    "off, they're being called in, and the first one taken was the village's own. Nobody has said "
                    "Little Foxcroft out loud since Sunday. You say it now. The briars go very still. Then, with a "
                    "sound like a great many people tidying up at once, they draw back to either side of the path. "
                    "The way to the Whispering Downs lies open, golden and very quiet."), true;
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
    if (n == 6 && !flags[F_FIRE])
        tell("It's cold in here. Properly cold: the sort that gets into the flagstones and stays. The grate is full of "
             "grey ash, and there isn't a log in the house. A fire, then. Logs first, and then the matches, wherever "
             "they've got to.");
    if (n == 3 && !flags[F_BELL]) {
        flags[F_BELL] = true;
        play("bell");
        tell("As you come on to the green, the church bell begins to toll, though it's nowhere near the hour. You "
             "count without meaning to. It tolls thirteen times. The bell rope, you notice through the open belfry, "
             "isn't moving.");
    }
}

#endif
