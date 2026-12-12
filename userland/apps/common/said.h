/* said.h: an SCI-style parser for adventure games (Paul's choice,
 * 12 Dec 2026: Sierra's SCI parser, grammar file and all, so it can serve
 * other games too). docs/said-spec.md.
 *
 * Three text files, as SCI kept VOCAB.000, VOCAB.901 and VOCAB.900:
 *
 *   Words     every word the game knows: its classes and its group
 *             (synonyms share a group, named by its first word).
 *               verb: take, get, grab, pick
 *               prep: at | to | in, into | under, beneath
 *             '|' starts another group on the same line; a word can be in
 *             more than one line ("light": a verb and a noun).
 *   Endings   what to do with a word that isn't there: take its ending
 *             off (and put another on), and look again.
 *               ies > y : noun          ing > e : verb
 *   Grammar   how words make a sentence: rules over word classes, which
 *             say what's the verb, the direct object and the indirect one.
 *               command = verb^:verb thing:direct place:indirect
 *               thing   = [article] {adjective} {noun} noun^
 *               place   = prep thing^
 *
 * said_parse cuts a typed line into words, looks each up (multi-word ones
 * like "pillar box" first, then with endings off), puts "it" and "him"
 * back to what they stood for, and parses it by the grammar into a tree:
 * a verb, a direct object and an indirect object, each a word with the
 * words that modify it hanging off it ("look under the old pot": look,
 * with under; pot, with old).
 *
 * said() then asks whether the tree says what a Said spec says:
 *   look              just "look", nothing else
 *   look[/oak]        "look", or "look at the oak"
 *   look/oak          about the oak (old oak, at the oak: still the oak)
 *   look<under/pot    "look under the pot"
 *   give/biscuit/hob  "give the biscuit to the hob", "give the hob the biscuit"
 *   take,lift/pot     either verb
 *   look/*            look at anything;   look>  look, and anything after
 *   give//hob         give anything (or nothing) to the hob
 *   hit/tree[<small]  the tree, small or not
 * A word in a spec stands for its group: any word of the group matches.
 * Articles ("the", "a") are parsed but don't hang off anything.
 *
 * As SCI, three ways to fail: a word it doesn't know (SAID_NO_WORD), words
 * that don't make a sentence (SAID_NO_SENSE), and a sentence nothing
 * answers (for the game to say, when no spec matched). */
#ifndef SAID_H
#define SAID_H

#include "gs.h"

enum {
    SAID_VERB = 1, SAID_NOUN = 2, SAID_ADJ = 4, SAID_PREP = 8, SAID_ADVERB = 16, SAID_PRONOUN = 32,
    SAID_ARTICLE = 64, SAID_NUMBER = 128, SAID_CONJ = 256, SAID_IGNORE = 512,
};
enum { SAID_OK, SAID_NO_WORD, SAID_NO_SENSE, SAID_NO_REFERENT, SAID_EMPTY };
enum { SAID_TOKENS = 24, SAID_NODES = 48, SAID_LOG = 160, SAID_ITEMS = 12, SAID_WORD = 32 };

struct said_entry { char *text; u16 cls, group; u8 parts; };        /* parts: words in it ("pillar box": 2) */
struct said_ending { char from[12], to[12]; u16 cls; };
struct said_item { u16 what; u8 rule, opt, many, head, slot; };     /* slot: 1 verb, 2 direct, 3 indirect */
struct said_alt { u16 rule; u8 n; struct said_item item[SAID_ITEMS]; };
struct said_vocab {
    struct said_entry *entry;
    int entries, entry_room;
    char (*name)[SAID_WORD];                       /* group names, and rule names after them */
    int names, name_room;
    struct said_ending ending[48];
    int endings;
    struct said_alt *alt;
    int alts, alt_room;
    int start;                                     /* the rule "sentence" (a name) */
    int it, him;                                   /* the pronoun groups, if the Words file has them */
    int last_direct, last_indirect;                /* what "it" and "him" stand for */
};
struct said_node { u16 group, cls; short token, mod, next; };         /* mod: first modifier; next: its sibling */
struct said_tree {
    struct said_node node[SAID_NODES];
    int nodes;
    short verb, direct, indirect;                    /* nodes, or -1 */
    char word[SAID_TOKENS][SAID_WORD];             /* the words as typed (a multi-word one joined) */
    int number[SAID_TOKENS];
    char bad[SAID_WORD];                           /* the word it didn't know */
};

/* ---- small helpers ---- */
static char said_lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static bool said_space(char c) { return c == ' ' || c == '\t' || c == '\r'; }
static int said_find_name(const struct said_vocab *v, const char *name)
{
    for (int i = 0; i < v->names; i++)
        if (!strcmp(v->name[i], name))
            return i;
    return -1;
}
static int said_name(struct said_vocab *v, const char *name)
{
    int i = said_find_name(v, name);
    if (i >= 0)
        return i;
    if (v->names == v->name_room) {
        int room = v->name_room ? v->name_room * 2 : 128;
        void *more = realloc(v->name, (usize)room * SAID_WORD);
        if (!more)
            return -1;
        v->name = more, v->name_room = room;
    }
    strlcpy(v->name[v->names], name, SAID_WORD);
    return v->names++;
}
/* A group's name, for a spec or a message. */
static const char *said_group_name(const struct said_vocab *v, int g) { return g >= 0 && g < v->names ? v->name[g] : ""; }

/* Add a word (one or more words, lower case, single spaces) to a group. */
static bool said_add(struct said_vocab *v, const char *text, u16 cls, int group)
{
    if (group < 0)
        return false;
    for (int i = 0; i < v->entries; i++)
        if (v->entry[i].cls == cls && v->entry[i].group == group && !strcmp(v->entry[i].text, text))
            return true;
    if (v->entries == v->entry_room) {
        int room = v->entry_room ? v->entry_room * 2 : 256;
        void *more = realloc(v->entry, (usize)room * sizeof *v->entry);
        if (!more)
            return false;
        v->entry = more, v->entry_room = room;
    }
    usize n = strlen(text) + 1;
    char *t = malloc(n);
    if (!t)
        return false;
    memcpy(t, text, n);
    u8 parts = 1;
    for (const char *p = text; *p; p++)
        parts += *p == ' ';
    v->entry[v->entries++] = (struct said_entry){t, cls, (u16)group, parts};
    return true;
}
/* Tidy a word or phrase: lower case, single spaces, ends trimmed. */
static void said_tidy(const char *s, usize n, char *out, usize size)
{
    usize o = 0;
    for (usize i = 0; i < n && o + 1 < size; i++) {
        char c = said_lower(s[i]);
        if (said_space(c)) {
            if (o && out[o - 1] != ' ')
                out[o++] = ' ';
        } else
            out[o++] = c;
    }
    while (o && out[o - 1] == ' ')
        o--;
    out[o] = 0;
}
/* A noun the game adds as it reads its rooms ("thing = pond, millpond"):
 * if it isn't a noun yet, it joins `group` (made if new). The group the
 * word is in, or -1. */
static int said_noun(struct said_vocab *v, const char *text, const char *group)
{
    char t[64];
    said_tidy(text, strlen(text), t, sizeof t);
    if (!t[0])
        return -1;
    for (int i = 0; i < v->entries; i++)
        if ((v->entry[i].cls & SAID_NOUN) && !strcmp(v->entry[i].text, t))
            return v->entry[i].group;
    int g = said_name(v, group);
    return said_add(v, t, SAID_NOUN, g) ? g : -1;
}

static const struct { const char *name; u16 cls; } said_classes[] = {
    {"verb", SAID_VERB}, {"noun", SAID_NOUN}, {"adjective", SAID_ADJ}, {"adj", SAID_ADJ},
    {"prep", SAID_PREP}, {"preposition", SAID_PREP}, {"adverb", SAID_ADVERB}, {"pronoun", SAID_PRONOUN},
    {"article", SAID_ARTICLE}, {"number", SAID_NUMBER}, {"conj", SAID_CONJ}, {"conjunction", SAID_CONJ},
    {"ignore", SAID_IGNORE},
};
static u16 said_class(const char *s, usize n)
{
    for (usize i = 0; i < sizeof said_classes / sizeof said_classes[0]; i++)
        if (strlen(said_classes[i].name) == n && !strncmp(said_classes[i].name, s, n))
            return said_classes[i].cls;
    return 0;
}
/* "noun verb" (spaces between) -> a class mask; 0 if one isn't a class. */
static u16 said_classes_of(const char *s, const char *end, int *bad)
{
    u16 mask = 0;
    while (s < end) {
        while (s < end && said_space(*s))
            s++;
        const char *e = s;
        while (e < end && !said_space(*e))
            e++;
        if (e > s) {
            u16 c = said_class(s, (usize)(e - s));
            if (!c)
                (*bad)++;
            mask |= c;
        }
        s = e;
    }
    return mask;
}

/* ---- reading the three files ---- */
/* Each line of a file, # to the end of a line a comment; f(line, ctx)
 * false: stop, with *why set. */
static bool said_lines(const char *text, bool (*f)(struct said_vocab *, const char *, int, char *, int),
                       struct said_vocab *v, char *why, int why_size)
{
    int number = 0;
    while (*text) {
        const char *e = text;
        while (*e && *e != '\n')
            e++;
        char line[400];
        usize n = (usize)(e - text) < sizeof line - 1 ? (usize)(e - text) : sizeof line - 1;
        memcpy(line, text, n);
        line[n] = 0;
        char *hash = strchr(line, '#');
        if (hash)
            *hash = 0;
        number++;
        bool blank = true;
        for (char *p = line; *p; p++)
            if (!said_space(*p))
                blank = false;
        if (!blank && !f(v, line, number, why, why_size))
            return false;
        text = *e ? e + 1 : e;
    }
    return true;
}
static bool said_words_line(struct said_vocab *v, const char *line, int number, char *why, int why_size)
{
    const char *colon = strchr(line, ':');
    int bad = 0;
    u16 cls = colon ? said_classes_of(line, colon, &bad) : 0;
    if (!colon || !cls || bad) {
        snprintf(why, (usize)why_size, "Words, line %d: start with its classes and a colon (verb: take, get)", number);
        return false;
    }
    const char *p = colon + 1;
    while (*p) {                                   /* groups, | between */
        const char *gend = p;
        while (*gend && *gend != '|')
            gend++;
        int group = -1;
        const char *w = p;
        while (w < gend) {                         /* words, , between */
            const char *wend = w;
            while (wend < gend && *wend != ',')
                wend++;
            char t[SAID_WORD];
            said_tidy(w, (usize)(wend - w), t, sizeof t);
            if (t[0]) {
                if (group < 0)
                    group = said_name(v, t);
                if (!said_add(v, t, cls, group)) {
                    snprintf(why, (usize)why_size, "Words, line %d: out of memory", number);
                    return false;
                }
            }
            w = wend < gend ? wend + 1 : wend;
        }
        p = *gend ? gend + 1 : gend;
    }
    return true;
}
static bool said_endings_line(struct said_vocab *v, const char *line, int number, char *why, int why_size)
{
    const char *gt = strchr(line, '>'), *colon = strchr(line, ':');
    int bad = 0;
    if (!gt || !colon || colon < gt || v->endings == 48) {
        snprintf(why, (usize)why_size, "Endings, line %d: write it as  ies > y : noun", number);
        return false;
    }
    struct said_ending *e = &v->ending[v->endings];
    said_tidy(line, (usize)(gt - line), e->from, sizeof e->from);
    said_tidy(gt + 1, (usize)(colon - gt - 1), e->to, sizeof e->to);
    e->cls = said_classes_of(colon + 1, colon + 1 + strlen(colon + 1), &bad);
    if (!e->from[0] || !e->cls || bad) {
        snprintf(why, (usize)why_size, "Endings, line %d: an ending, then > and what replaces it, then : and classes", number);
        return false;
    }
    v->endings++;
    return true;
}
static bool said_grammar_line(struct said_vocab *v, const char *line, int number, char *why, int why_size)
{
    const char *eq = strchr(line, '=');
    char name[SAID_WORD];
    if (!eq) {
        snprintf(why, (usize)why_size, "Grammar, line %d: write it as  rule = items", number);
        return false;
    }
    said_tidy(line, (usize)(eq - line), name, sizeof name);
    if (v->alts == v->alt_room) {
        int room = v->alt_room ? v->alt_room * 2 : 32;
        void *more = realloc(v->alt, (usize)room * sizeof *v->alt);
        if (!more)
            return false;
        v->alt = more, v->alt_room = room;
    }
    struct said_alt *a = &v->alt[v->alts];
    memset(a, 0, sizeof *a);
    a->rule = (u16)said_name(v, name);
    for (const char *p = eq + 1; *p;) {
        while (said_space(*p))
            p++;
        if (!*p)
            break;
        if (a->n == SAID_ITEMS) {
            snprintf(why, (usize)why_size, "Grammar, line %d: too many items", number);
            return false;
        }
        struct said_item *it = &a->item[a->n];
        memset(it, 0, sizeof *it);
        if (*p == '[')
            it->opt = 1, p++;
        else if (*p == '{')
            it->opt = it->many = 1, p++;
        const char *s = p;
        while (*p && !said_space(*p) && *p != '^' && *p != ':' && *p != ']' && *p != '}')
            p++;
        u16 c = said_class(s, (usize)(p - s));
        if (c)
            it->what = c;
        else {
            char rule[SAID_WORD];
            said_tidy(s, (usize)(p - s), rule, sizeof rule);
            it->rule = 1;
            it->what = (u16)said_name(v, rule);
        }
        if (*p == ']' || *p == '}')
            p++;
        if (*p == '^')
            it->head = 1, p++;
        if (*p == ':') {
            p++;
            const char *t = p;
            while (*p && !said_space(*p))
                p++;
            usize n = (usize)(p - t);
            it->slot = n == 4 && !strncmp(t, "verb", 4) ? 1 : n == 6 && !strncmp(t, "direct", 6) ? 2
                     : n == 8 && !strncmp(t, "indirect", 8) ? 3 : 0;
            if (!it->slot) {
                snprintf(why, (usize)why_size, "Grammar, line %d: a role is :verb, :direct or :indirect", number);
                return false;
            }
        }
        if (it->many && it->rule) {
            snprintf(why, (usize)why_size, "Grammar, line %d: { } repeats a word class, not a rule", number);
            return false;
        }
        a->n++;
    }
    v->alts++;
    return true;
}
/* Read the three files' text. False, with why, if one has a mistake. */
static bool said_load(struct said_vocab *v, const char *words, const char *endings, const char *grammar, char *why,
                      int why_size)
{
    memset(v, 0, sizeof *v);
    v->last_direct = v->last_indirect = -1;
    if (!said_lines(words, said_words_line, v, why, why_size) ||
        !said_lines(endings, said_endings_line, v, why, why_size) ||
        !said_lines(grammar, said_grammar_line, v, why, why_size))
        return false;
    v->start = said_find_name(v, "sentence");
    v->it = said_find_name(v, "it");
    v->him = said_find_name(v, "him");
    bool any = false;
    for (int i = 0; i < v->alts; i++)
        any |= v->alt[i].rule == v->start;
    if (v->start < 0 || !any) {
        snprintf(why, (usize)why_size, "Grammar: there's no rule called sentence");
        return false;
    }
    for (int i = 0; i < v->alts; i++)              /* every rule used is written */
        for (int k = 0; k < v->alt[i].n; k++)
            if (v->alt[i].item[k].rule) {
                bool found = false;
                for (int j = 0; j < v->alts && !found; j++)
                    found = v->alt[j].rule == v->alt[i].item[k].what;
                if (!found) {
                    snprintf(why, (usize)why_size, "Grammar: no rule called %s", v->name[v->alt[i].item[k].what]);
                    return false;
                }
            }
    return true;
}

/* ---- parsing ---- */
struct said_token { int at, n; u16 entry[8]; int entries; };   /* raw words at..at+n; the entries it could be */
struct said_step { u8 kind, item; u16 alt; short token; u16 entry; };   /* the derivation: 1 open, 2 word, 3 end */
struct said_k { int alt, item; const struct said_k *next; };
struct said_parse {
    const struct said_vocab *v;
    struct said_token tok[SAID_TOKENS];
    int tokens;
    struct said_step log[SAID_LOG];
    int logged, budget;
};

static bool said_push(struct said_parse *p, struct said_step s)
{
    if (p->logged == SAID_LOG)
        return false;
    p->log[p->logged++] = s;
    return true;
}
static bool said_go(struct said_parse *p, int alt, int i, int pos, const struct said_k *k, int depth)
{
    if (--p->budget < 0 || depth > 40)
        return false;
    const struct said_alt *a = &p->v->alt[alt];
    int mark = p->logged;
    if (i == a->n) {                                       /* this rule's done */
        if (!said_push(p, (struct said_step){3, 0, (u16)alt, -1, 0}))
            return false;
        if (k ? said_go(p, k->alt, k->item, pos, k->next, depth + 1) : pos == p->tokens)
            return true;
        p->logged = mark;
        return false;
    }
    const struct said_item *it = &a->item[i];
    if (it->rule) {
        struct said_k next = {alt, i + 1, k};
        for (int b = 0; b < p->v->alts; b++)
            if (p->v->alt[b].rule == it->what) {
                if (!said_push(p, (struct said_step){1, (u8)i, (u16)b, -1, 0}))
                    return false;
                if (said_go(p, b, 0, pos, &next, depth + 1))
                    return true;
                p->logged = mark;
            }
    } else if (pos < p->tokens) {
        const struct said_token *t = &p->tok[pos];
        for (int e = 0; e < t->entries; e++)
            if (p->v->entry[t->entry[e]].cls & it->what) {
                if (!said_push(p, (struct said_step){2, (u8)i, (u16)alt, (short)pos, t->entry[e]}))
                    return false;
                if (said_go(p, alt, it->many ? i : i + 1, pos + 1, k, depth + 1))
                    return true;
                p->logged = mark;
            }
    }
    if (it->opt)                                           /* or without it */
        return said_go(p, alt, i + 1, pos, k, depth + 1);
    return false;
}

/* The tree, from the derivation: each rule's words hang off its head
 * (^, or its first), except those with a role, which fill it. */
static int said_new_node(struct said_tree *t, u16 group, u16 cls, int token)
{
    if (t->nodes == SAID_NODES)
        return -1;
    t->node[t->nodes] = (struct said_node){group, cls, (short)token, -1, -1};
    return t->nodes++;
}
static void said_hang(struct said_tree *t, int head, int mod)
{
    if (head < 0 || mod < 0 || head == mod)
        return;
    short *at = &t->node[head].mod;
    while (*at >= 0)
        at = &t->node[*at].next;
    *at = (short)mod;
}
static bool said_build(struct said_parse *p, struct said_tree *t)
{
    struct frame { int alt, item; int n; int child[SAID_ITEMS * 2], citem[SAID_ITEMS * 2]; int slot[4]; } st[24];
    int depth = 0;
    st[0] = (struct frame){0};
    st[0].alt = -1;
    for (int s = 0; s < 4; s++)
        st[0].slot[s] = -1;
    for (int i = 0; i < p->logged; i++) {
        const struct said_step *s = &p->log[i];
        if (s->kind == 1) {
            if (++depth == 24)
                return false;
            st[depth] = (struct frame){0};
            st[depth].alt = s->alt, st[depth].item = s->item;
            for (int k = 0; k < 4; k++)
                st[depth].slot[k] = -1;
        } else if (s->kind == 2) {
            struct frame *f = &st[depth];
            const struct said_entry *e = &p->v->entry[s->entry];
            int node = said_new_node(t, e->group, e->cls, s->token);
            if (node < 0 || f->n == SAID_ITEMS * 2)
                return false;
            f->child[f->n] = node, f->citem[f->n++] = s->item;
        } else if (s->kind == 3) {
            struct frame *f = &st[depth];
            const struct said_alt *a = &p->v->alt[f->alt];
            int head = -1;
            for (int c = 0; c < f->n && head < 0; c++)
                if (a->item[f->citem[c]].head)
                    head = c;
            if (head < 0)
                head = 0;
            for (int c = 0; c < f->n; c++) {
                int slot = a->item[f->citem[c]].slot;
                if (slot)
                    f->slot[slot] = f->child[c];
                else if (c != head && !(t->node[f->child[c]].cls & SAID_ARTICLE))
                    said_hang(t, f->n ? f->child[head] : -1, f->child[c]);
            }
            int result = f->n ? f->child[head] : -1;
            if (depth == 0)
                return false;
            struct frame *up = &st[depth - 1];
            int item = f->item;
            for (int k = 1; k < 4; k++)                       /* roles found inside pass up */
                if (f->slot[k] >= 0)
                    up->slot[k] = f->slot[k];
            depth--;
            if (depth == 0) {                                  /* the sentence: done */
                t->verb = (short)up->slot[1], t->direct = (short)up->slot[2], t->indirect = (short)up->slot[3];
                if (t->verb < 0 && result >= 0 && (t->node[result].cls & SAID_VERB))
                    t->verb = (short)result;
                return true;
            }
            if (result >= 0 && up->n < SAID_ITEMS * 2)
                up->child[up->n] = result, up->citem[up->n++] = item;
        }
    }
    return false;
}

/* Is the typed word at raw[i..] this entry's words? */
static bool said_words_are(char raw[][SAID_WORD], int n, int i, const char *text, int parts)
{
    if (i + parts > n)
        return false;
    const char *p = text;
    for (int k = 0; k < parts; k++) {
        usize len = strlen(raw[i + k]);
        if (strncmp(p, raw[i + k], len) || (p[len] != ' ' && p[len] != 0))
            return false;
        p += len + (p[len] == ' ');
    }
    return true;
}
/* Entries for a word not in the Words file, by its endings. */
static int said_by_ending(const struct said_vocab *v, const char *w, u16 *found, int room)
{
    int n = 0;
    usize len = strlen(w);
    for (int r = 0; r < v->endings && !n; r++) {
        const struct said_ending *e = &v->ending[r];
        usize fl = strlen(e->from);
        if (fl >= len || strcmp(w + len - fl, e->from))
            continue;
        char stem[SAID_WORD];
        snprintf(stem, sizeof stem, "%.*s%s", (int)(len - fl), w, e->to);
        for (int i = 0; i < v->entries && n < room; i++)
            if (v->entry[i].parts == 1 && (v->entry[i].cls & e->cls) && !strcmp(v->entry[i].text, stem))
                found[n++] = (u16)i;
    }
    return n;
}
/* Parse a typed line into t. SAID_OK, or why not (t->bad: the word). */
static int said_parse(struct said_vocab *v, const char *line, struct said_tree *t)
{
    static struct said_parse p;
    memset(t, 0, sizeof *t);
    t->verb = t->direct = t->indirect = -1;
    /* Words: lower case, letters, digits, ' and - kept. */
    char raw[SAID_TOKENS * 2][SAID_WORD];
    int n = 0, len = 0;
    for (const char *s = line;; s++) {
        char c = said_lower(*s);
        bool part = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '\'' || c == '-';
        if (part && len < SAID_WORD - 1 && n < SAID_TOKENS * 2)
            raw[n][len++] = c;
        else if (len) {
            raw[n][len] = 0;
            if (n < SAID_TOKENS * 2)
                n++;
            len = 0;
        }
        if (!*s)
            break;
    }
    if (!n)
        return SAID_EMPTY;
    /* Tokens: the longest entries first ("pillar box"), then endings. */
    p.v = v;
    p.tokens = 0;
    for (int i = 0; i < n;) {
        struct said_token tk = {i, 1, {0}, 0};
        int longest = 0;
        for (int e = 0; e < v->entries; e++)
            if (v->entry[e].parts > longest && said_words_are(raw, n, i, v->entry[e].text, v->entry[e].parts))
                longest = v->entry[e].parts;
        for (int e = 0; e < v->entries && tk.entries < 8; e++)
            if (longest && v->entry[e].parts == longest && said_words_are(raw, n, i, v->entry[e].text, longest))
                tk.entry[tk.entries++] = (u16)e;
        bool number = raw[i][0] >= '0' && raw[i][0] <= '9';
        if (!tk.entries && !number)
            tk.entries = said_by_ending(v, raw[i], tk.entry, 8);
        tk.n = longest ? longest : 1;
        if (!tk.entries && !number) {
            strlcpy(t->bad, raw[i], sizeof t->bad);
            return SAID_NO_WORD;
        }
        bool ignored = tk.entries > 0;
        for (int e = 0; e < tk.entries; e++)
            ignored &= (v->entry[tk.entry[e]].cls & SAID_IGNORE) != 0;
        if (!ignored && p.tokens < SAID_TOKENS) {
            char *w = t->word[p.tokens];
            w[0] = 0;
            for (int k = 0; k < tk.n; k++) {
                if (k)
                    strlcat(w, " ", SAID_WORD);
                strlcat(w, raw[i + k], SAID_WORD);
            }
            if (number) {
                int value = 0;
                for (const char *d = raw[i]; *d >= '0' && *d <= '9'; d++)
                    value = value * 10 + (*d - '0');
                t->number[p.tokens] = value;
                tk.entries = 0;
                for (int e = 0; e < v->entries && !tk.entries; e++)
                    if (v->entry[e].cls & SAID_NUMBER)
                        tk.entry[tk.entries++] = (u16)e;     /* the Words file's number entry stands for them all */
                if (!tk.entries) {
                    strlcpy(t->bad, raw[i], sizeof t->bad);
                    return SAID_NO_WORD;
                }
            }
            p.tok[p.tokens++] = tk;
        }
        i += tk.n;
    }
    if (!p.tokens)
        return SAID_NO_SENSE;
    /* The grammar: the first whole parse, in the order the rules are written. */
    p.logged = 0;
    p.budget = 20000;
    bool parsed = false;
    for (int b = 0; b < v->alts && !parsed; b++)
        if (v->alt[b].rule == v->start) {
            p.logged = 0;
            if (said_push(&p, (struct said_step){1, 0, (u16)b, -1, 0}))
                parsed = said_go(&p, b, 0, 0, NULL, 0);
        }
    if (!parsed || !said_build(&p, t))
        return SAID_NO_SENSE;
    /* "it" and "him": what they stood for last time. */
    short *slots[2] = {&t->direct, &t->indirect};
    for (int s = 0; s < 2; s++) {
        int nd = *slots[s];
        if (nd < 0 || !(t->node[nd].cls & SAID_PRONOUN))
            continue;
        int g = t->node[nd].group == v->him ? (v->last_indirect >= 0 ? v->last_indirect : v->last_direct)
                                            : (v->last_direct >= 0 ? v->last_direct : v->last_indirect);
        if (g < 0) {
            strlcpy(t->bad, t->word[t->node[nd].token], sizeof t->bad);
            return SAID_NO_REFERENT;
        }
        t->node[nd].group = (u16)g;
        t->node[nd].cls = SAID_NOUN;
    }
    if (t->direct >= 0 && (t->node[t->direct].cls & SAID_NOUN))
        v->last_direct = t->node[t->direct].group;
    if (t->indirect >= 0 && (t->node[t->indirect].cls & SAID_NOUN))
        v->last_indirect = t->node[t->indirect].group;
    return SAID_OK;
}

/* ---- Said specs ---- */
struct said_sx { const char *s; const struct said_vocab *v; const struct said_tree *t; bool bad; };
static void said_sx_space(struct said_sx *x)
{
    while (said_space(*x->s))
        x->s++;
}
static bool said_expr(struct said_sx *x, int node);
/* A word, *, or ( expr ), then its <modifiers. node -1: just step past it. */
static bool said_atom(struct said_sx *x, int node)
{
    said_sx_space(x);
    bool ok;
    if (*x->s == '(') {
        x->s++;
        ok = said_expr(x, node);
        said_sx_space(x);
        if (*x->s == ')')
            x->s++;
        else
            x->bad = true;
    } else if (*x->s == '*') {
        x->s++;
        ok = node >= 0;
    } else {
        const char *st = x->s;
        while (*x->s && !strchr("/<>,()[]*", *x->s))
            x->s++;
        char w[SAID_WORD];
        said_tidy(st, (usize)(x->s - st), w, sizeof w);
        if (!w[0])
            x->bad = true;
        int g = said_find_name(x->v, w);
        for (int e = 0; g < 0 && e < x->v->entries; e++)      /* not a group's name: any word of one */
            if (!strcmp(x->v->entry[e].text, w))
                g = x->v->entry[e].group;
        ok = node >= 0 && g >= 0 && x->t->node[node].group == g;
    }
    /* modifiers: each must hang off the node, unless [optional] */
    for (;;) {
        said_sx_space(x);
        if (*x->s != '<')
            break;
        x->s++;
        said_sx_space(x);
        bool optional = *x->s == '[';
        if (optional)
            x->s++;
        bool found = false;
        const char *at = x->s;
        if (ok)
            for (int m = x->t->node[node].mod; m >= 0 && !found; m = x->t->node[m].next) {
                x->s = at;
                found = said_atom(x, m);
            }
        x->s = at;
        said_atom(x, -1);                                   /* past it */
        if (optional) {
            said_sx_space(x);
            if (*x->s == ']')
                x->s++;
            else
                x->bad = true;
        }
        if (!found && !optional)
            ok = false;
    }
    return ok;
}
/* atom , atom , ... : any of them */
static bool said_expr(struct said_sx *x, int node)
{
    bool ok = false;
    for (;;) {
        ok |= said_atom(x, node);
        said_sx_space(x);
        if (*x->s != ',')
            return ok;
        x->s++;
    }
}
/* Does the tree say what the spec says? */
static bool said(const struct said_vocab *v, const struct said_tree *t, const char *spec)
{
    struct said_sx x = {spec, v, t, false};
    short slots[3] = {t->verb, t->direct, t->indirect};
    bool seen[3] = {false, false, false}, ok = true, rest = false;
    for (int c = 0; c < 3 && !x.bad; c++) {
        said_sx_space(&x);
        bool optional = false;
        if (c > 0) {                                        /* /clause or [/clause] */
            if (x.s[0] == '[' && x.s[1] == '/')
                optional = true, x.s += 2;
            else if (x.s[0] == '/')
                x.s++;
            else
                break;
        }
        seen[c] = true;
        said_sx_space(&x);
        if (!*x.s || *x.s == '/' || *x.s == ']' || *x.s == '>' || (*x.s == '[' && x.s[1] == '/')) {
            /* an empty clause: anything, or nothing */
        } else if (slots[c] < 0) {
            said_expr(&x, -1);
            if (!optional)
                ok = false;
        } else if (!said_expr(&x, slots[c]))
            ok = false;
        said_sx_space(&x);
        if (optional) {
            if (*x.s == ']')
                x.s++;
            else
                x.bad = true;
        }
    }
    said_sx_space(&x);
    if (*x.s == '>')
        rest = true, x.s++;
    said_sx_space(&x);
    if (*x.s)
        x.bad = true;
    for (int c = 1; c < 3 && !rest; c++)                    /* no more than the spec says */
        if (!seen[c] && slots[c] >= 0)
            ok = false;
    return ok && !x.bad;
}
/* The word typed for a node ("old oak" says oak), for messages. */
static const char *said_word(const struct said_tree *t, int node)
{
    return node >= 0 && t->node[node].token >= 0 ? t->word[t->node[node].token] : "";
}
/* The number typed, for a node of class number. */
static int said_number(const struct said_tree *t, int node)
{
    return node >= 0 && t->node[node].token >= 0 ? t->number[t->node[node].token] : 0;
}

#endif
