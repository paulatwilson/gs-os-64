/* Little Foxcroft: the parser, in the spirit of King's Quest's. A line
 * typed at the prompt is cut into words, small words dropped, the verb
 * found (with its synonyms and two-word verbs: "pick up", "look under"),
 * then the nouns: the things in this room, what Evelyn carries, and a
 * few that are everywhere. The puzzles get first say (puzzles.h), then
 * the room file's own `say` lines, then its `thing` descriptions, then a
 * reply for the verb.
 *
 * Every reply is in the narrator's voice: dry, British, fond of her. */
#ifndef FOXCROFT_PARSER_H
#define FOXCROFT_PARSER_H

/* Verbs and their other words. The first is the one room files use. */
static const char *const verbs[][10] = {
    {"look", "l", "examine", "x", "inspect", "check", "view", "study", "observe", "search"},
    {"lift", "raise", "tip", "tilt", "move", "shift"},
    {"take", "get", "grab", "pick", "collect", "steal", "fetch", "pocket"},
    {"open", "unlock"},
    {"close", "shut", "lock"},
    {"read"},
    {"listen", "hear"},
    {"smell", "sniff"},
    {"touch", "feel", "stroke", "pat", "rub"},
    {"talk", "speak", "chat", "ask", "greet", "hello", "hi", "call", "shout"},
    {"give", "offer", "pay", "hand", "feed"},
    {"buy", "purchase"},
    {"eat", "taste", "bite", "nibble"},
    {"drink", "sip"},
    {"climb", "scale"},
    {"push", "pull", "shove", "kick", "shake"},
    {"knock", "rap", "ring"},
    {"sit", "rest"},
    {"swim", "wade", "paddle", "dive"},
    {"enter", "go", "walk", "visit", "goto"},
    {"catch", "fish", "net", "tickle"},
    {"wind"},
    {"cut", "snip", "trim", "break"},
    {"turn", "rotate", "spin"},
    {"ride"},
    {"post", "send"},
    {"use", "try"},
    {"kiss", "hug"},
    {"wait", "z"},
    {"sleep", "nap"},
    {"inventory", "i", "inv", "items", "pockets"},
    {"score", "points"},
    {"help", "hint", "hints", "about"},
    {"sound", "music"},
    {"save", "restore", "load"},
    {"quit", "exit", "bye"},
    {"restart"},
    {"tell", "confess", "say", "admit"},
    {"light", "strike", "kindle", "ignite", "burn", "start"},
};
enum { V_LOOK, V_LIFT, V_TAKE, V_OPEN, V_CLOSE, V_READ, V_LISTEN, V_SMELL, V_TOUCH, V_TALK, V_GIVE, V_BUY,
       V_EAT, V_DRINK, V_CLIMB, V_PUSH, V_KNOCK, V_SIT, V_SWIM, V_ENTER, V_CATCH, V_WIND, V_CUT, V_TURN,
       V_RIDE, V_POST, V_USE, V_KISS, V_WAIT, V_SLEEP, V_INVENTORY, V_SCORE, V_HELP, V_SOUND, V_SAVE,
       V_QUIT, V_RESTART, V_TELL, V_LIGHT, VERBS };

static const char *const small_words[] = {"the", "a", "an", "at", "to", "with", "on", "in", "into", "my",
                                          "some", "of", "for", "from", "up", "please", "then", "and",
                                          "that", "this", "it", "around", "round", "about", "over", "inside", NULL};

/* Things Evelyn carries: what they're called and how they look. */
enum { ITEM_KIT, ITEM_PENCIL, ITEM_SIXPENCE, ITEM_BISCUIT, ITEM_WATCH, ITEM_LOGS, ITEM_MATCHES, ITEMS };
static const struct { const char *nouns, *name, *look; } items[ITEMS] = {
    {"mending kit,kit,sewing kit,scissors,needle,thread", "a mending kit",
     "Your mending kit: needles, three colours of thread, a thimble that belonged to your grandmother, and a tiny pair "
     "of scissors with storks for handles. You never go anywhere without it. Things come undone."},
    {"pencil,pencil stub,stub", "a pencil stub",
     "A pencil, sharpened down to a stub, for writing in the margins of maps."},
    {"sixpence,coin,silver,money,silver sixpence", "a silver sixpence",
     "A silver sixpence, the old kind, with a wren on the back. It's warm, as if somebody has just been holding it."},
    {"biscuit,ginger biscuit,gingernut,ginger", "a ginger biscuit",
     "One of Mrs Pettigrew's ginger biscuits: thick, dark, and so fiercely spiced it makes your eyes water through the "
     "paper bag. A really good biscuit. Possibly the best in the parish."},
    {"watch,pocket watch,pocketwatch,silver watch", "a pocket watch",
     "A silver pocket watch, its glass cracked. The inside of the lid is engraved: H.W., 1888, FOR THE QUIET. Its "
     "hands are going round backwards, very slowly, as if they're trying to remember something."},
    {"logs,log,firewood,beech logs,kindling", "an armful of beech logs",
     "Beech logs, dry and silver-barked, sawn by somebody tidy and left for anyone who needed them. You need them."},
    {"matches,matchbox,match,box of matches", "a box of matches",
     "A box of matches, squashed flat from a week down the side of an armchair. Eleven left. You count them twice."},
};

struct command {
    int verb;                       /* V_, or -1 */
    char verb_word[24];             /* as typed */
    int thing[2];                   /* a thing in this room, or -1 */
    int item[2];                    /* something she carries, or -1 */
    char noun[2][32];               /* the nouns as matched */
    int nouns;
    bool under;                     /* "look under" */
    char rest[96];                  /* the words after the verb */
};

/* Does the noun list (commas between) hold a phrase starting at words? */
static int match_noun(const char *list, const char *words, char *found, int size)
{
    int best = 0;
    const char *p = list;
    while (*p) {
        const char *e = strchr(p, ',');
        int n = e ? (int)(e - p) : (int)strlen(p);
        if (n > best && !strncmp(words, p, (usize)n) && (!words[n] || words[n] == ' ')) {
            best = n;
            if (n < size) {
                memcpy(found, p, (usize)n);
                found[n] = 0;
            }
        }
        if (!e)
            break;
        p = e + 1;
    }
    return best;
}

static void parse(const char *typed, const struct room *r, const bool *carrying, struct command *c)
{
    memset(c, 0, sizeof *c);
    c->verb = -1;
    c->thing[0] = c->thing[1] = c->item[0] = c->item[1] = -1;
    /* Lower case, punctuation off, small words out. */
    char words[160], clean[160];
    int n = 0;
    for (const char *s = typed; *s && n < 158; s++) {
        char ch = lower(*s);
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '\'' || ch == '-')
            words[n++] = ch;
        else if (n && words[n - 1] != ' ')
            words[n++] = ' ';
    }
    while (n && words[n - 1] == ' ')
        n--;
    words[n] = 0;
    /* The verb: the first word (look under, pick up). */
    char *rest = words;
    char first[24];
    int k = 0;
    while (rest[k] && rest[k] != ' ' && k < 23)
        first[k] = rest[k], k++;
    first[k] = 0;
    strlcpy(c->verb_word, first, sizeof c->verb_word);
    rest += k;
    if (*rest == ' ')
        rest++;
    for (int v = 0; v < VERBS && c->verb < 0; v++)
        for (int i = 0; i < 10 && verbs[v][i]; i++)
            if (!strcmp(first, verbs[v][i]))
                c->verb = v;
    if (c->verb == V_LOOK && (starts_with_word(rest, "under") || starts_with_word(rest, "beneath") ||
                              starts_with_word(rest, "behind"))) {
        c->verb = V_LIFT;
        c->under = true;
    }
    if (c->verb == V_TAKE && starts_with_word(rest, "up"))
        rest += 2;
    if (c->verb == V_PUSH && !strcmp(first, "pull") && starts_with_word(rest, "up"))
        rest += 2;
    if (c->verb == V_LIFT && !strcmp(first, "move") && !*rest)
        c->verb = -1;
    if (!strcmp(first, "put") && has_word(rest, "ear"))
        c->verb = V_LISTEN;
    if (!strcmp(first, "put") && c->verb < 0)
        c->verb = V_GIVE;
    /* The rest, small words out. */
    int m = 0;
    for (const char *s = rest; *s;) {
        while (*s == ' ')
            s++;
        const char *e = s;
        while (*e && *e != ' ')
            e++;
        bool small = false;
        for (int i = 0; small_words[i]; i++)
            if ((usize)(e - s) == strlen(small_words[i]) && !strncmp(s, small_words[i], (usize)(e - s)))
                small = true;
        if (!strncmp(s, "ear", 3) && e - s == 3 && c->verb == V_LISTEN)
            small = true;
        if (!small && e > s && m + (e - s) + 1 < 158) {
            if (m)
                clean[m++] = ' ';
            memcpy(clean + m, s, (usize)(e - s));
            m += (int)(e - s);
        }
        s = e;
    }
    clean[m] = 0;
    strlcpy(c->rest, clean, sizeof c->rest);
    /* Nouns, in the order typed: room things, then what she carries. */
    for (const char *s = clean; *s && c->nouns < 2;) {
        char found[32];
        int best = 0, thing = -1, item = -1;
        for (int i = 0; i < r->thing_count; i++) {
            int got = match_noun(r->things[i].nouns, s, found, sizeof found);
            if (got > best)
                best = got, thing = i, item = -1, strlcpy(c->noun[c->nouns], found, 32);
        }
        for (int i = 0; i < ITEMS; i++) {
            if (!carrying[i])
                continue;
            int got = match_noun(items[i].nouns, s, found, sizeof found);
            if (got > best || (got && got == best && thing >= 0 && c->verb != V_LOOK))
                best = got, item = i, thing = -1, strlcpy(c->noun[c->nouns], found, 32);
        }
        if (best) {
            c->thing[c->nouns] = thing;
            c->item[c->nouns] = item;
            c->nouns++;
            s += best;
        } else {
            if (!c->nouns && !c->noun[0][0]) {           /* the first unknown word, for the reply */
                int i = 0;
                while (s[i] && s[i] != ' ' && i < 31)
                    c->noun[0][i] = s[i], i++;
                c->noun[0][i] = 0;
            }
            while (*s && *s != ' ')
                s++;
        }
        while (*s == ' ')
            s++;
    }
}

#endif
