/* Checking types: see check.h and docs/tinker-spec.md, step 4.
 *
 * Three passes over every file (the program, the built-in Tinkle file and
 * everything imported):
 *   1. collect: each file's top-level names, and its imports, loading
 *      and reading each Tinkle file once;
 *   2. signatures: what every type stands for, and every function's
 *      inputs and outputs, so they can be used from anywhere;
 *   3. bodies: each file from top to bottom, Tinkle files before the
 *      files that import them. A variable is only usable once its let has
 *      been passed, so a function can't read one set below it.
 *
 * After a mistake a value's type is T_BAD, which fits anything, so one
 * slip gives one message. */

#include "check.h"
#include "methods.h"
#include "project.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum sym_kind { S_VAR, S_CONST, S_FUNC, S_TYPE };

struct module;

struct sym {
    enum sym_kind kind;
    const char *name;
    usize len;
    struct tk_type *type;       /* S_VAR, S_CONST: its type; S_TYPE: its T_NAMED */
    struct tk_node *node;       /* N_VAR, N_FUNCTION or N_TYPEDEF */
    struct module *home;
    bool ready;                 /* S_VAR, S_CONST: its let has been passed */
    bool exported;
    struct tk_type **inputs, **outputs;   /* S_FUNC */
    usize input_count, output_count;
    u32 narrowed_line;          /* a copy whose none was checked away, on this line */
    bool infer;                 /* an arrow whose outputs come from its first return */
    struct sym *next;
};

struct link {                   /* a name imported from another file */
    struct sym *sym;
    struct link *next;
};

struct module {
    struct tk_source src;
    struct tk_parse *ps;
    struct sym *top;
    struct link *imports;
    struct module *next;
    enum { M_NEW, M_COLLECTED, M_SIGNED, M_CHECKING, M_CHECKED } state;
};

struct scope {
    struct scope *up;
    struct sym *syms;
};

struct tk_check_impl {
    struct tk_arena *arena;
    struct module *modules, *builtin, *mod;
    struct scope *scope;
    struct sym *func;           /* the function being checked, or NULL in loose code */
    struct tk_node *owner;      /* its N_FUNCTION or N_ARROW, given to each N_VAR made */
    int loops;
    tk_find_fn find;
    void *ctx;
    struct tk_check *out;
    usize error_room;
    bool out_of_memory;
    struct tk_node *printable_at;   /* the one written type where printable may go */
};

typedef struct tk_check_impl C;

/* Memory and words */

static void *alloc(C *c, usize size)
{
    void *p = tk_alloc(c->arena, size);
    if (!p)
        c->out_of_memory = true;
    return p;
}

static char *copy(C *c, const char *s, usize len)
{
    char *p = alloc(c, len + 1);
    if (p) {
        memcpy(p, s, len);
        p[len] = '\0';
    }
    return p ? p : "";
}

static bool same(const char *a, usize alen, const char *b, usize blen)
{
    return alen == blen && memcmp(a, b, alen) == 0;
}

static bool is_word(const char *s, usize len, const char *word)
{
    return same(s, len, word, strlen(word));
}

/* Messages */

static void add_error(C *c, struct module *m, u32 line, u32 col, const char *text)
{
    struct tk_check *o = c->out;
    if (o->error_count == c->error_room) {
        usize room = c->error_room ? c->error_room * 2 : 16;
        struct tk_check_error *e = realloc(o->errors, room * sizeof(*e));
        if (!e) {
            c->out_of_memory = true;
            return;
        }
        o->errors = e;
        c->error_room = room;
    }
    o->errors[o->error_count++] = (struct tk_check_error){ m ? m->src.name : "", line, col, text };
}

static __attribute__((noinline)) void fail(C *c, const struct tk_node *at, const char *fmt, ...)
{
    va_list ap, again;
    va_start(ap, fmt);
    va_copy(again, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    char *text = alloc(c, (usize)n + 1);
    if (text)
        vsnprintf(text, (usize)n + 1, fmt, again);
    va_end(again);
    va_end(ap);
    if (text)
        add_error(c, c->mod, at ? at->line : 1, at ? at->col : 1, text);
}

static const char *name_of(C *c, const struct tk_node *n)
{
    if (n && n->kind == N_ARROW)
        return "this arrow";
    return n && n->text ? copy(c, n->text, n->len) : "?";
}

/* Types */

static struct tk_type basic[] = {
    [T_BAD] = { .kind = T_BAD }, [T_NOTHING] = { .kind = T_NOTHING }, [T_INT] = { .kind = T_INT },
    [T_FLOAT] = { .kind = T_FLOAT }, [T_BOOL] = { .kind = T_BOOL }, [T_STRING] = { .kind = T_STRING },
    [T_ERROR] = { .kind = T_ERROR }, [T_NONE] = { .kind = T_NONE }, [T_PRINTABLE] = { .kind = T_PRINTABLE },
    [T_BYTES] = { .kind = T_BYTES },
};

static struct tk_type *BAD = &basic[T_BAD];

static struct tk_type *new_type(C *c, enum tk_type_kind kind)
{
    struct tk_type *t = alloc(c, sizeof(*t));
    if (!t)
        return BAD;
    t->kind = kind;
    return t;
}

/* What a type stands for, past any names. */
struct tk_type *tk_type_real(struct tk_type *t)
{
    /* sign() breaks any loop of names, so this always ends; the guard
     * only stops a damaged one. */
    for (int guard = 0; t && t->kind == T_NAMED && t->of && guard <= TK_MAX_DEPTH; guard++)
        t = t->of;
    return !t || t->kind == T_NAMED ? BAD : t;      /* a name not worked out yet */
}

static struct tk_type *real(struct tk_type *t)
{
    return tk_type_real(t);
}

struct text_out {
    char *buf;
    usize size, len;
};

static void say(struct text_out *o, const char *s, usize n)
{
    for (usize i = 0; i < n; i++, o->len++)
        if (o->len + 1 < o->size)
            o->buf[o->len] = s[i];
    if (o->size)
        o->buf[o->len < o->size ? o->len : o->size - 1] = '\0';
}

static void name_type(struct text_out *o, const struct tk_type *t, int depth)
{
    static const char *const words[] = {
        [T_BAD] = "?", [T_NOTHING] = "nothing", [T_INT] = "int", [T_FLOAT] = "float",
        [T_BOOL] = "bool", [T_STRING] = "string", [T_ERROR] = "error", [T_NONE] = "none",
        [T_PRINTABLE] = "printable", [T_BYTES] = "bytes",
    };
    if (depth > TK_MAX_DEPTH) {
        say(o, "...", 3);
        return;
    }
    switch (t->kind) {
    case T_TEXT:
        say(o, "\"", 1);
        say(o, t->text, t->len);
        say(o, "\"", 1);
        break;
    case T_NAMED:
    case T_HANDLE:
        say(o, t->text, t->len);
        break;
    case T_LIST:
        if (!t->of) {
            say(o, "[]", 2);
            break;
        }
        if (real(t->of)->kind == T_UNION && t->of->kind != T_NAMED)
            say(o, "(", 1);
        name_type(o, t->of, depth + 1);
        if (real(t->of)->kind == T_UNION && t->of->kind != T_NAMED)
            say(o, ")", 1);
        say(o, "[]", 2);
        break;
    case T_MAP:
        say(o, "Map<", 4);
        name_type(o, t->key, depth + 1);
        say(o, ", ", 2);
        name_type(o, t->of, depth + 1);
        say(o, ">", 1);
        break;
    case T_RECORD:
        say(o, "{ ", 2);
        for (usize i = 0; i < t->field_count; i++) {
            say(o, t->fields[i].name, t->fields[i].len);
            say(o, ": ", 2);
            name_type(o, t->fields[i].type, depth + 1);
            say(o, "; ", 2);
        }
        say(o, "}", 1);
        break;
    case T_FUNCTION:
        say(o, "(", 1);
        for (usize i = 0; i < t->field_count; i++) {
            say(o, i ? ", " : "", i ? 2 : 0);
            say(o, t->fields[i].name, t->fields[i].len);
            say(o, ": ", 2);
            name_type(o, t->fields[i].type, depth + 1);
        }
        say(o, ") => ", 5);
        if (!t->count)
            say(o, "void", 4);
        for (usize i = 0; i < t->count; i++) {
            say(o, i ? ", " : "", i ? 2 : 0);
            name_type(o, t->items[i], depth + 1);
        }
        break;
    case T_UNION:
    case T_RESULTS:
        for (usize i = 0; i < t->count; i++) {
            if (i)
                say(o, t->kind == T_UNION ? " | " : ", ", t->kind == T_UNION ? 3 : 2);
            name_type(o, t->items[i], depth + 1);
        }
        break;
    default:
        say(o, words[t->kind], strlen(words[t->kind]));
    }
}

void tk_type_name(const struct tk_type *t, char *buf, usize size)
{
    struct text_out o = { buf, size, 0 };
    if (size)
        buf[0] = '\0';
    name_type(&o, t ? t : BAD, 0);
}

/* Message helpers are kept out of line: their buffers then sit on the
 * stack only while a message is made, never in every level of a deep
 * value (a GS/OS program has 64 KB of stack; see TK_MAX_DEPTH). */
#define OUT_OF_LINE __attribute__((noinline))

static OUT_OF_LINE const char *type_words(C *c, const struct tk_type *t)
{
    char buf[256];
    tk_type_name(t, buf, sizeof(buf));
    return copy(c, buf, strlen(buf));
}

/* Does a value of type v fit where w is wanted? Named types are compared
 * by what they stand for; a pair already being compared is taken as
 * fitting, so types that hold themselves (a tree of lists) don't loop. */
struct pair {
    const struct tk_type *v, *w;
    const struct pair *up;
};

/* Inside a list or record, a value is kept as it is, so an int doesn't fit
 * where a float is kept (its bits differ): int[] isn't a float[]. A list
 * written out, [1, 2], turns each int into a decimal as it's made. */
static bool fits_in(struct tk_type *v, struct tk_type *w, const struct pair *up, bool inside)
{
    for (const struct pair *p = up; p; p = p->up)
        if (p->v == v && p->w == w)
            return true;
    struct pair here = { v, w, up };
    if (v == w)
        return true;
    struct tk_type *rv = real(v), *rw = real(w);
    if (rv->kind == T_BAD || rw->kind == T_BAD)
        return true;
    if (rv->kind == T_UNION) {
        for (usize i = 0; i < rv->count; i++)
            if (!fits_in(rv->items[i], w, &here, inside))
                return false;
        return true;
    }
    if (rw->kind == T_UNION) {
        for (usize i = 0; i < rw->count; i++)
            if (fits_in(v, rw->items[i], &here, inside))
                return true;
        return false;
    }
    switch (rw->kind) {
    case T_FLOAT:
        return rv->kind == T_FLOAT || (rv->kind == T_INT && !inside);
    case T_PRINTABLE:
        return rv->kind == T_STRING || rv->kind == T_TEXT || rv->kind == T_INT || rv->kind == T_FLOAT ||
               rv->kind == T_BOOL;
    case T_STRING:
        return rv->kind == T_STRING || rv->kind == T_TEXT;
    case T_ERROR:
        return rv->kind == T_ERROR || rv->kind == T_NONE;
    case T_TEXT:
        return rv->kind == T_TEXT && same(rv->text, rv->len, rw->text, rw->len);
    case T_LIST:
        return rv->kind == T_LIST && (!rv->of || fits_in(rv->of, rw->of, &here, true));
    case T_MAP:                         /* kept exactly, as inside a list */
        return rv->kind == T_MAP && fits_in(rv->key, rw->key, &here, true) && fits_in(rw->key, rv->key, &here, true) &&
               fits_in(rv->of, rw->of, &here, true);
    case T_RECORD:
        if (rv->kind != T_RECORD || rv->field_count != rw->field_count)
            return false;
        for (usize i = 0; i < rw->field_count; i++) {
            bool found = false;
            for (usize j = 0; j < rv->field_count && !found; j++)
                if (same(rv->fields[j].name, rv->fields[j].len, rw->fields[i].name, rw->fields[i].len))
                    found = fits_in(rv->fields[j].type, rw->fields[i].type, &here, true);
            if (!found)
                return false;
        }
        return true;
    case T_FUNCTION:
        /* Kept exactly: a function is called with w's inputs and its
         * outputs are read as w's, with no converting on the way. */
        if (rv->kind != T_FUNCTION || rv->field_count != rw->field_count || rv->count != rw->count)
            return false;
        for (usize i = 0; i < rw->field_count; i++)
            if (!fits_in(rw->fields[i].type, rv->fields[i].type, &here, true))
                return false;
        for (usize i = 0; i < rw->count; i++)
            if (!fits_in(rv->items[i], rw->items[i], &here, true))
                return false;
        return true;
    case T_HANDLE:
        return rv == rw;
    case T_RESULTS:
        if (rv->kind != T_RESULTS || rv->count != rw->count)
            return false;
        for (usize i = 0; i < rw->count; i++)
            if (!fits_in(rv->items[i], rw->items[i], &here, inside))
                return false;
        return true;
    default:
        return rv->kind == rw->kind;
    }
}

static bool fits(struct tk_type *v, struct tk_type *w)
{
    return fits_in(v, w, NULL, false);
}

static bool is_number(struct tk_type *t)
{
    enum tk_type_kind k = real(t)->kind;
    return k == T_INT || k == T_FLOAT || k == T_BAD;
}

static bool is_kind(struct tk_type *t, enum tk_type_kind kind)
{
    enum tk_type_kind k = real(t)->kind;
    return k == kind || k == T_BAD;
}

/* A string, a text, or a choice of texts (strings underneath). */
static bool is_text(struct tk_type *t)
{
    struct tk_type *r = real(t);
    if (r->kind == T_UNION) {
        for (usize i = 0; i < r->count; i++)
            if (real(r->items[i])->kind != T_TEXT)
                return false;
        return r->count > 0;
    }
    return is_kind(t, T_STRING) || r->kind == T_TEXT;
}

static bool has_none(struct tk_type *t)
{
    struct tk_type *r = real(t);
    if (r->kind == T_NONE || r->kind == T_ERROR)
        return true;
    if (r->kind == T_UNION)
        for (usize i = 0; i < r->count; i++)
            if (has_none(r->items[i]))
                return true;
    return false;
}

/* The choices of a union, its own unions opened out, without none. */
static void gather(C *c, struct tk_type *t, struct tk_type ***items, usize *count, usize *room, int depth)
{
    struct tk_type *r = real(t);
    if (r->kind == T_UNION && depth < TK_MAX_DEPTH) {
        for (usize i = 0; i < r->count; i++)
            gather(c, r->items[i], items, count, room, depth + 1);
        return;
    }
    if (r->kind == T_NONE)
        return;
    if (*count == *room) {
        usize n = *room ? *room * 2 : 4;
        struct tk_type **p = alloc(c, n * sizeof(*p));
        if (!p)
            return;
        if (*count)
            memcpy(p, *items, *count * sizeof(*p));
        *items = p;
        *room = n;
    }
    (*items)[(*count)++] = t;
}

static struct tk_type *without_none(C *c, struct tk_type *t)
{
    if (real(t)->kind != T_UNION)
        return t;
    struct tk_type **items = NULL;
    usize count = 0, room = 0;
    gather(c, t, &items, &count, &room, 0);
    if (count == 1)
        return items[0];
    struct tk_type *u = new_type(c, T_UNION);
    u->items = items;
    u->count = count;
    return u;
}

/* The type a let takes from its value: an exact string becomes string,
 * all the way down, so let mode = "text"; can be changed later. */
static struct tk_type *widen(C *c, struct tk_type *t, int depth)
{
    if (depth > TK_MAX_DEPTH)
        return t;
    if (t->kind == T_TEXT)
        return &basic[T_STRING];
    if (t->kind == T_LIST && t->of) {
        struct tk_type *of = widen(c, t->of, depth + 1);
        if (of == t->of)
            return t;
        struct tk_type *l = new_type(c, T_LIST);
        l->of = of;
        return l;
    }
    if (t->kind == T_RECORD) {
        struct tk_type *r = new_type(c, T_RECORD);
        r->fields = alloc(c, (t->field_count ? t->field_count : 1) * sizeof(*r->fields));
        if (!r->fields)
            return t;
        r->field_count = t->field_count;
        for (usize i = 0; i < t->field_count; i++) {
            r->fields[i] = t->fields[i];
            r->fields[i].type = widen(c, t->fields[i].type, depth + 1);
        }
        return r;
    }
    return t;
}

/* t, or none: Player | none. */
static struct tk_type *with_none(C *c, struct tk_type *t)
{
    if (has_none(t) || real(t)->kind == T_BAD)
        return t;
    struct tk_type *u = new_type(c, T_UNION);
    u->items = alloc(c, 2 * sizeof(*u->items));
    if (u == BAD || !u->items)
        return BAD;
    u->items[0] = t;
    u->items[1] = &basic[T_NONE];
    u->count = 2;
    return u;
}

static bool fits(struct tk_type *v, struct tk_type *w);
static bool is_number(struct tk_type *t);

/* The one type two choices can both be (a ? b : c, a ?? b): the wider of
 * them, a decimal for an int and a float, or either with none. NULL if
 * there's none. */
static struct tk_type *either(C *c, struct tk_type *a, struct tk_type *b)
{
    if (real(a)->kind == T_BAD)
        return b;
    if (real(b)->kind == T_BAD)
        return a;
    if (real(a)->kind == T_NONE)
        return with_none(c, widen(c, b, 0));
    if (real(b)->kind == T_NONE)
        return with_none(c, widen(c, a, 0));
    if (fits(b, a))
        return a;
    if (fits(a, b))
        return b;
    struct tk_type *wa = widen(c, a, 0), *wb = widen(c, b, 0);
    if (fits(wb, wa))
        return wa;
    if (fits(wa, wb))
        return wb;
    if (is_number(a) && is_number(b))
        return &basic[T_FLOAT];
    return NULL;
}

/* Can a let leave out its starting value? Only if the type has an empty
 * one: 0, 0.0, false, "", [], none, or a record of those. */
static bool has_empty(struct tk_type *t, int depth)
{
    struct tk_type *r = real(t);
    switch (r->kind) {
    case T_INT: case T_FLOAT: case T_BOOL: case T_STRING: case T_LIST: case T_ERROR:
    case T_NONE: case T_BAD: case T_BYTES: case T_MAP:
        return true;
    case T_UNION:
        return has_none(r);
    case T_RECORD:
        if (depth > TK_MAX_DEPTH)
            return false;
        for (usize i = 0; i < r->field_count; i++)
            if (!has_empty(r->fields[i].type, depth + 1))
                return false;
        return true;
    default:
        return false;
    }
}

/* Names */

static struct sym *find_in(struct sym *list, const char *name, usize len)
{
    for (struct sym *s = list; s; s = s->next)
        if (same(s->name, s->len, name, len))
            return s;
    return NULL;
}

/* Where a name is: the { } it's in and those around it, then the file's
 * own top level, its imports, then Tinker's built-ins. */
static struct sym *lookup(C *c, const char *name, usize len)
{
    for (struct scope *s = c->scope; s; s = s->up) {
        struct sym *found = find_in(s->syms, name, len);
        if (found)
            return found;
    }
    struct sym *found = find_in(c->mod->top, name, len);
    if (found)
        return found;
    for (struct link *l = c->mod->imports; l; l = l->next)
        if (same(l->sym->name, l->sym->len, name, len))
            return l->sym;
    if (c->builtin && c->mod != c->builtin) {
        found = find_in(c->builtin->top, name, len);
        if (found && found->exported)
            return found;
    }
    return NULL;
}

static struct sym *new_sym(C *c, enum sym_kind kind, struct tk_node *node)
{
    struct sym *s = alloc(c, sizeof(*s));
    if (!s)
        return NULL;
    s->kind = kind;
    s->node = node;
    s->name = node ? node->text : "";
    s->len = node ? node->len : 0;
    s->home = c->mod;
    return s;
}

static void enter(C *c)
{
    struct scope *s = alloc(c, sizeof(*s));
    if (!s)
        return;
    s->up = c->scope;
    c->scope = s;
}

static void leave(C *c, struct scope *to)
{
    c->scope = to;
}

/* A name made inside { }: refused if the same { } already has it. */
static struct sym *declare(C *c, enum sym_kind kind, struct tk_node *node, struct tk_type *type)
{
    if (!c->scope || !node || !node->text)
        return NULL;
    struct sym *old = find_in(c->scope->syms, node->text, node->len);
    if (old)
        fail(c, node, "%s is already set on line %u, in the same { }", name_of(c, node), old->node->line);
    struct sym *s = new_sym(c, kind, node);
    if (!s)
        return NULL;
    s->type = type;
    s->ready = true;
    s->next = c->scope->syms;
    c->scope->syms = s;
    node->type = type;
    node->owner = c->owner;
    return s;
}

/* Types written in the file */

static struct tk_type *written_type_of(C *c, struct tk_node *n);
static struct tk_type *written_type(C *c, struct tk_node *n);

static bool is_void(const struct tk_node *n)
{
    return n && n->kind == N_TYPE_NAME && is_word(n->text, n->len, "void");
}

/* A function's written outputs: void alone means none. */
static usize output_types(C *c, struct tk_node **written, usize count, struct tk_type ***out)
{
    if (count == 1 && is_void(written[0])) {
        written[0]->type = &basic[T_NOTHING];
        count = 0;
    }
    *out = alloc(c, (count + 1) * sizeof(**out));
    if (!*out)
        return 0;
    for (usize i = 0; i < count; i++)
        (*out)[i] = written_type(c, written[i]);
    return count;
}

/* A function's type, from its inputs (N_VARs, for their names) and outputs. */
static struct tk_type *function_type(C *c, struct tk_node **vars, struct tk_type **inputs, usize count,
                                     struct tk_type **outputs, usize output_count)
{
    struct tk_type *t = new_type(c, T_FUNCTION);
    if (t == BAD || !(t->fields = alloc(c, (count + 1) * sizeof(*t->fields))))
        return BAD;
    for (usize i = 0; i < count; i++)
        t->fields[i] = (struct tk_field){ vars[i]->text, vars[i]->len, inputs[i] };
    t->field_count = count;
    t->items = outputs;
    t->count = output_count;
    return t;
}

/* A type written in the file, worked out and left in its node. */
static struct tk_type *written_type(C *c, struct tk_node *n)
{
    struct tk_type *t = written_type_of(c, n);
    if (n)
        n->type = t;
    return t;
}

/* Map<K, V>: keys are strings or ints (Paul's choice, 12 Dec 2026). A
 * choice of texts ("a" | "b") is strings, so it may be a key too. */
static struct tk_type *map_type(C *c, struct tk_node *n)
{
    if (n->count != 2) {
        fail(c, n, "a Map needs its key and value types, as in Map<string, int>");
        for (usize i = 0; i < n->count; i++)
            written_type(c, n->items[i]);
        return BAD;
    }
    struct tk_type *t = new_type(c, T_MAP);
    t->key = written_type(c, n->items[0]);
    t->of = written_type(c, n->items[1]);
    struct tk_type *k = real(t->key);
    bool texts = k->kind == T_UNION && k->count > 0;
    for (usize i = 0; texts && i < k->count; i++)
        texts = real(k->items[i])->kind == T_TEXT;
    if (k->kind != T_STRING && k->kind != T_INT && k->kind != T_TEXT && k->kind != T_BAD && !texts)
        fail(c, n->items[0], "a map's keys are string or int, not %s", type_words(c, t->key));
    return t;
}

static struct tk_type *written_type_of(C *c, struct tk_node *n)
{
    if (!n)
        return BAD;
    static const struct { const char *word; enum tk_type_kind kind; } basics[] = {
        { "int", T_INT }, { "float", T_FLOAT }, { "bool", T_BOOL }, { "string", T_STRING },
        { "error", T_ERROR }, { "none", T_NONE }, { "bytes", T_BYTES },
    };
    struct tk_type *t;
    switch (n->kind) {
    case N_TYPE_NAME:
        if (is_word(n->text, n->len, "Map"))
            return map_type(c, n);
        if (n->count) {
            fail(c, n, "%s takes no types in < >: only Map does, as in Map<string, int>", name_of(c, n));
            return BAD;
        }
        if (is_word(n->text, n->len, "void")) {
            fail(c, n, "void only goes after =>, or as a function's output, for one that gives back nothing");
            return BAD;
        }
        if (is_word(n->text, n->len, "printable")) {
            if (n == c->printable_at)
                return &basic[T_PRINTABLE];
            fail(c, n, "printable is only for the inputs of a function made in C (written with ;), "
                       "as in print(text: printable);");
            return BAD;
        }
        for (usize i = 0; i < sizeof(basics) / sizeof(basics[0]); i++)
            if (is_word(n->text, n->len, basics[i].word))
                return &basic[basics[i].kind];
        {
            struct sym *s = lookup(c, n->text, n->len);
            if (s && s->kind == S_TYPE)
                return s->type;
            fail(c, n, s ? "%s isn't a type" : "unknown type: %s", name_of(c, n));
        }
        return BAD;
    case N_STRING:
        t = new_type(c, T_TEXT);
        t->text = n->text;
        t->len = n->len;
        return t;
    case N_TYPE_LIST:
        t = new_type(c, T_LIST);
        t->of = written_type(c, n->a);
        return t;
    case N_TYPE_UNION:
        t = new_type(c, T_UNION);
        t->items = alloc(c, (n->count ? n->count : 1) * sizeof(*t->items));
        if (!t->items)
            return BAD;
        t->count = n->count;
        for (usize i = 0; i < n->count; i++)
            t->items[i] = written_type(c, n->items[i]);
        return t;
    case N_TYPE_FUNCTION: {
        struct tk_type **inputs = alloc(c, (n->count + 1) * sizeof(*inputs)), **outputs;
        if (!inputs)
            return BAD;
        for (usize i = 0; i < n->count; i++)
            inputs[i] = n->items[i]->type = written_type(c, n->items[i]->a);
        usize count = output_types(c, &n->a, n->a ? 1 : 0, &outputs);
        return function_type(c, n->items, inputs, n->count, outputs, count);
    }
    case N_TYPE_RECORD:
        t = new_type(c, T_RECORD);
        t->fields = alloc(c, (n->count ? n->count : 1) * sizeof(*t->fields));
        if (!t->fields)
            return BAD;
        for (usize i = 0; i < n->count; i++) {
            struct tk_node *f = n->items[i];
            for (usize j = 0; j < t->field_count; j++)
                if (same(t->fields[j].name, t->fields[j].len, f->text, f->len))
                    fail(c, f, "%s is in this record type twice", name_of(c, f));
            t->fields[t->field_count++] = (struct tk_field){ f->text, f->len, written_type(c, f->a) };
        }
        return t;
    default:
        return BAD;
    }
}

/* Pass 1: collecting names, and loading what's imported */

static struct module *load(C *c, const struct tk_source *src);

static void collect(C *c, struct module *m);

static void add_top(C *c, struct module *m, struct sym *s)
{
    if (!s)
        return;
    struct sym *old = find_in(m->top, s->name, s->len);
    struct module *was = c->mod;
    c->mod = m;
    if (old)
        fail(c, s->node, "%s is already defined on line %u", name_of(c, s->node), old->node->line);
    else if (c->builtin && m != c->builtin && find_in(c->builtin->top, s->name, s->len))
        fail(c, s->node, "%s is one of Tinker's built-in names", name_of(c, s->node));
    c->mod = was;
    s->next = m->top;
    m->top = s;
}

static void collect_import(C *c, struct module *m, struct tk_node *imp)
{
    struct tk_source src = { 0 };
    const char *name = copy(c, imp->text, imp->len);
    if (name && !tk_import_name_ok(name)) {
        fail(c, imp, "%s isn't a name Tinker can import: use names and folders split by /, like ship/ship", name);
        return;
    }
    const char *why = c->find ? c->find(c->ctx, m->src.folder, name, &src) : "no finder";
    if (why) {
        fail(c, imp, "%s", why);
        return;
    }
    if (!src.library) {
        fail(c, imp, "%s is a program (TNKR), not a Tinkle file (TNKL)", src.name);
        return;
    }
    struct module *lib = load(c, &src);
    if (!lib)
        return;
    if (lib->state == M_NEW)
        collect(c, lib);
    for (usize i = 0; i < imp->count; i++) {
        struct tk_node *n = imp->items[i];
        if (!n || !n->text)
            continue;                       /* the parser has said why */
        struct sym *s = find_in(lib->top, n->text, n->len);
        if (!s || !s->exported) {
            fail(c, n, s ? "%s isn't exported by %s" : "%s isn't in %s", name_of(c, n), lib->src.name);
            continue;
        }
        bool twice = find_in(m->top, n->text, n->len) != NULL;
        for (struct link *l = m->imports; l && !twice; l = l->next)
            twice = same(l->sym->name, l->sym->len, n->text, n->len);
        if (twice) {
            fail(c, n, "%s is already defined in this file", name_of(c, n));
            continue;
        }
        struct link *l = alloc(c, sizeof(*l));
        if (!l)
            return;
        l->sym = s;
        l->next = m->imports;
        m->imports = l;
        n->decl = s->node;
    }
}

static void collect(C *c, struct module *m)
{
    m->state = M_COLLECTED;
    struct module *was = c->mod;
    c->mod = m;
    struct tk_node *prog = m->ps->program;
    for (usize i = 0; i < prog->count; i++) {
        struct tk_node *n = prog->items[i];
        if (!n || ((n->kind == N_FUNCTION || n->kind == N_TYPEDEF) && !n->text))
            continue;
        if (n->kind == N_FUNCTION || n->kind == N_TYPEDEF) {
            struct sym *s = new_sym(c, n->kind == N_FUNCTION ? S_FUNC : S_TYPE, n);
            if (s) {
                s->exported = n->exported;
                if (n->kind == N_TYPEDEF) {
                    s->type = new_type(c, T_NAMED);
                    s->type->text = n->text;
                    s->type->len = n->len;
                    s->type->def = n;
                }
            }
            add_top(c, m, s);
        } else if (n->kind == N_LET || n->kind == N_CONST) {
            /* Known from the start, so a use too early gets a clear
             * message; usable only once its let is passed. */
            for (usize j = 0; j < n->count; j++) {
                if (!n->items[j] || !n->items[j]->text)
                    continue;
                struct sym *s = new_sym(c, n->kind == N_LET ? S_VAR : S_CONST, n->items[j]);
                if (s)
                    s->exported = n->exported;
                add_top(c, m, s);
            }
        }
    }
    for (usize i = 0; i < prog->count; i++)
        if (prog->items[i] && prog->items[i]->kind == N_IMPORT && prog->items[i]->text)
            collect_import(c, m, prog->items[i]);
    c->mod = was;
}

/* Pass 2: what each type stands for, and each function's signature */

/* Is this type made of itself with nothing in between, as in
 * type A = B | int; type B = A;? (Inside a list or a record is fine.) */
static bool bare_loop(struct tk_type *t, struct tk_type *start, int depth)
{
    if (depth > TK_MAX_DEPTH)
        return true;
    if (t->kind == T_NAMED)
        return t == start || (t->of && bare_loop(t->of, start, depth + 1));
    if (t->kind == T_UNION)
        for (usize i = 0; i < t->count; i++)
            if (bare_loop(t->items[i], start, depth + 1))
                return true;
    return false;
}

static void sign(C *c, struct module *m)
{
    if (m->state != M_COLLECTED)
        return;
    m->state = M_SIGNED;
    struct module *was = c->mod;
    c->mod = m;
    for (struct sym *s = m->top; s; s = s->next) {
        if (s->kind == S_TYPE && s->node->external) {     /* type Window; made in C */
            s->type->of = new_type(c, T_HANDLE);
            s->type->of->text = s->node->text;
            s->type->of->len = s->node->len;
        } else if (s->kind == S_TYPE) {
            s->type->of = written_type(c, s->node->a);
        }
    }
    for (struct sym *s = m->top; s; s = s->next)
        if (s->kind == S_TYPE && bare_loop(s->type->of, s->type, 0)) {
            fail(c, s->node, "type %s is made of itself: put it inside a list or a record", name_of(c, s->node));
            s->type->of = BAD;
        }
    for (struct sym *s = m->top; s; s = s->next) {
        if (s->kind != S_FUNC)
            continue;
        struct tk_node *f = s->node;
        s->input_count = f->count;
        s->inputs = alloc(c, (f->count + 1) * sizeof(*s->inputs));
        if (!s->inputs)
            break;
        for (usize i = 0; i < f->count; i++) {
            c->printable_at = f->external ? f->items[i]->a : NULL;
            s->inputs[i] = written_type(c, f->items[i]->a);
            c->printable_at = NULL;
            f->items[i]->type = s->inputs[i];
        }
        s->output_count = output_types(c, f->more, f->more_count, &s->outputs);
        f->type = function_type(c, f->items, s->inputs, s->input_count, s->outputs, s->output_count);
    }
    c->mod = was;
}

/* What a call gives back: nothing, one thing, or several. */
static struct tk_type *results(C *c, struct tk_type **outputs, usize count)
{
    if (count == 0)
        return &basic[T_NOTHING];
    if (count == 1)
        return outputs[0];
    struct tk_type *t = new_type(c, T_RESULTS);
    t->items = outputs;
    t->count = count;
    return t;
}

/* Pass 3: values and statements */

static struct tk_type *value(C *c, struct tk_node *n, struct tk_type *want);

/* A value used as one thing: not nothing, not several. */
/* A decimal as written, read exactly into its bits (value), ready for
 * making code. Out of line: it holds the text while strtod reads it. */
static OUT_OF_LINE void decimal_literal(C *c, struct tk_node *n)
{
    char buf[64], *text = n->len < sizeof(buf) ? buf : malloc(n->len + 1);
    if (!text) {
        fail(c, n, "out of memory");
        return;
    }
    memcpy(text, n->text, n->len);
    text[n->len] = '\0';
    double d = strtod(text, NULL);
    if (text != buf)
        free(text);
    if (d > 1.7976931348623157e308)         /* infinity: written without a sign, so never negative */
        fail(c, n, "this decimal is too big for a float (the most is about 1.8e308)");
    memcpy(&n->value, &d, sizeof(d));
}

static OUT_OF_LINE struct tk_type *one_message(C *c, struct tk_node *n, struct tk_type *t)
{
    /* Only called for nothing or several: the slip is said here. */
    if (t->kind == T_RESULTS) {
        fail(c, n, "%s gives back %u things (%s): take them all, as in let a, b = ...; or use try",
             n->kind == N_CALL ? name_of(c, n->a) : "this", (unsigned)t->count, type_words(c, t));
        return BAD;
    }
    if (t->kind == T_NOTHING) {
        fail(c, n, "%s gives back nothing", n->kind == N_CALL ? name_of(c, n->a) : "this");
        return BAD;
    }
    return t;
}

static struct tk_type *one(C *c, struct tk_node *n, struct tk_type *t)
{
    return t->kind == T_RESULTS || t->kind == T_NOTHING ? one_message(c, n, t) : t;
}

static struct tk_type *single(C *c, struct tk_node *n, struct tk_type *want)
{
    return one(c, n, value(c, n, want));
}

/* Why a record doesn't fit, for the message. */
static OUT_OF_LINE const char *record_why(C *c, struct tk_type *v, struct tk_type *w)
{
    struct tk_type *rv = real(v), *rw = real(w);
    if (rv->kind != T_RECORD || rw->kind != T_RECORD)
        return "";
    for (usize i = 0; i < rw->field_count; i++) {
        bool found = false;
        for (usize j = 0; j < rv->field_count; j++)
            found |= same(rv->fields[j].name, rv->fields[j].len, rw->fields[i].name, rw->fields[i].len);
        if (!found)
            return copy(c, rw->fields[i].name, rw->fields[i].len);
    }
    for (usize j = 0; j < rv->field_count; j++) {
        bool found = false;
        for (usize i = 0; i < rw->field_count; i++)
            found |= same(rv->fields[j].name, rv->fields[j].len, rw->fields[i].name, rw->fields[i].len);
        if (!found) {
            const char *name = copy(c, rv->fields[j].name, rv->fields[j].len);
            usize n = strlen(name) + 32;
            char *s = alloc(c, n);
            if (s)
                snprintf(s, n, "-%s", name);
            return s ? s : "";
        }
    }
    return "";
}

/* "save's input text", for messages. */
static OUT_OF_LINE const char *input_words(C *c, const char *name, const struct tk_field *input)
{
    const char *in = copy(c, input->name, input->len);
    usize len = strlen(name) + strlen(in) + 16;
    char *where = alloc(c, len);
    if (where)
        snprintf(where, len, "%s's input %s", name, in);
    return where ? where : "this";
}

/* Check that a value fits where it's going. */
static OUT_OF_LINE void expect(C *c, struct tk_node *at, struct tk_type *v, struct tk_type *w, const char *where)
{
    if (fits(v, w))
        return;
    const char *why = record_why(c, v, w);
    if (why[0] == '-')
        fail(c, at, "%s: %s has no field %s", where, type_words(c, w), why + 1);
    else if (why[0])
        fail(c, at, "%s: field %s is missing (%s needs it)", where, why, type_words(c, w));
    else if (real(v)->kind == T_NONE || (has_none(v) && fits(without_none(c, v), w)))
        fail(c, at, "%s: this may be none, and %s can't be. Check first, as in if (x != none) { ... }",
             where, type_words(c, w));
    else
        fail(c, at, "%s: expected %s, not %s", where, type_words(c, w), type_words(c, v));
}

/* Names whose none has been checked away: if (x != none) and friends.
 * Each becomes a copy of the name, without none, inside the { }. */
static void narrow(C *c, struct tk_node *cond, bool when_true, int depth)
{
    if (!cond || depth > TK_MAX_DEPTH)
        return;
    if (cond->kind == N_UNARY && cond->op == TK_NOT) {
        narrow(c, cond->a, !when_true, depth + 1);
        return;
    }
    if (cond->kind != N_BINARY)
        return;
    if ((cond->op == TK_AND && when_true) || (cond->op == TK_OR && !when_true)) {
        narrow(c, cond->a, when_true, depth + 1);
        narrow(c, cond->b, when_true, depth + 1);
        return;
    }
    if (!(cond->op == TK_NE && when_true) && !(cond->op == TK_EQ && !when_true))
        return;
    struct tk_node *name = cond->a && cond->a->kind == N_NAME ? cond->a : cond->b;
    struct tk_node *other = name == cond->a ? cond->b : cond->a;
    if (!name || name->kind != N_NAME || !other || other->kind != N_NONE)
        return;
    struct sym *s = lookup(c, name->text, name->len);
    if (!s || (s->kind != S_VAR && s->kind != S_CONST) || !s->type || real(s->type)->kind == T_ERROR)
        return;
    struct sym *copy_of = alloc(c, sizeof(*copy_of));
    if (!copy_of || !c->scope)
        return;
    *copy_of = *s;
    copy_of->type = without_none(c, s->type);
    copy_of->narrowed_line = cond->line;
    copy_of->next = c->scope->syms;
    c->scope->syms = copy_of;
}

/* A function handed in, as to filter or toSorted: `fields` are the inputs
 * it's handed (an arrow's untyped inputs take these types, and it may take
 * fewer, as TypeScript allows), `out` what it must give back, or NULL to
 * work it out. Its type, or BAD after saying what's wrong (`words`: what
 * it should be). */
static struct tk_type *function_input(C *c, struct tk_node *arg, const struct tk_field *fields, usize count,
                                      struct tk_type *out, const char *who, const char *words)
{
    struct tk_type *want = new_type(c, T_FUNCTION);
    if (want == BAD || !(want->fields = alloc(c, count * sizeof(*want->fields))))
        return BAD;
    memcpy(want->fields, fields, count * sizeof(*fields));
    want->field_count = arg->kind == N_ARROW && arg->count < count ? arg->count : count;
    if (out) {                                  /* else items NULL: the arrow works its output out */
        if (!(want->items = alloc(c, sizeof(*want->items))))
            return BAD;
        want->items[0] = out;
        want->count = 1;
    }
    struct tk_type *v = single(c, arg, want), *r = real(v);
    if (r->kind == T_BAD)
        return BAD;
    bool ok = r->kind == T_FUNCTION && r->field_count <= count && r->count == 1 &&
              (!out || fits_in(r->items[0], out, NULL, true));
    for (usize i = 0; ok && i < r->field_count; i++)
        ok = fits_in(fields[i].type, r->fields[i].type, NULL, true);
    if (!ok) {
        fail(c, arg, "%s takes %s, and this is %s", who, words, type_words(c, v));
        return BAD;
    }
    return r;
}

/* What filter, map, find and the rest hand their function, as JavaScript
 * does: each item, its index and the list itself (Paul's choice B, 9 Dec
 * 2026). The function may take fewer. `fields` must have room for 3. */
static void item_fields(struct tk_field *fields, struct tk_type *l)
{
    struct tk_type *of = real(l)->of ? real(l)->of : BAD;
    fields[0] = (struct tk_field){ "item", 4, of };
    fields[1] = (struct tk_field){ "index", 5, &basic[T_INT] };
    fields[2] = (struct tk_field){ "list", 4, l };
}

/* Words for such a function, for messages: `before` names any input that
 * comes first (reduce's sum). */
static OUT_OF_LINE const char *test_words(C *c, struct tk_type *l, const char *before, const char *gives)
{
    const char *item = type_words(c, real(l)->of ? real(l)->of : BAD), *list = type_words(c, l);
    usize n = strlen(before) + strlen(item) + strlen(list) + strlen(gives) + 80;
    char *w = alloc(c, n);
    if (w)
        snprintf(w, n, "a function of %san item (%s), its index (int) and the list (%s) giving back %s",
                 before, item, list, gives);
    return w ? w : gives;
}

/* list.filter(f) and list.map(f), as JavaScript's: f is handed each item,
 * its index and the list (item_fields). filter's f gives back
 * a bool, and filter the items it says true to; map gives back a list of
 * what f gives back, its type worked out. */
static struct tk_type *list_walk(C *c, struct tk_node *n, struct tk_type *l, bool map)
{
    const char *name = map ? "map" : "filter";
    struct tk_type *none = map ? BAD : l;
    if (n->count != 1) {
        fail(c, n, "%s takes one function, as in names.%s((name) => { ... })", name, name);
        for (usize i = 0; i < n->count; i++)
            value(c, n->items[i], NULL);
        return none;
    }
    struct tk_field fields[3];
    item_fields(fields, l);
    struct tk_type *r = function_input(c, n->items[0], fields, 3, map ? NULL : &basic[T_BOOL], name,
                                       test_words(c, l, "", map ? "a value" : "a bool"));
    if (r->kind == T_BAD)
        return none;
    if (!map)
        return l;
    struct tk_type *t = new_type(c, T_LIST);
    t->of = r->items[0];
    return t;
}

/* list.reduce(f, start): f(sum, item, index, list) gives each next sum, the
 * first from start, whose type (made wider, as a let's is) is the sum's.
 * start can't be left out (Paul's choice, 9 Dec 2026: one way). */
static struct tk_type *list_reduce(C *c, struct tk_node *n, struct tk_type *l)
{
    if (n->count != 2) {
        fail(c, n, "reduce takes a function and a starting value, as in "
                   "numbers.reduce((sum, n) => { return sum + n; }, 0)");
        for (usize i = 0; i < n->count; i++)
            value(c, n->items[i], NULL);
        return BAD;
    }
    struct tk_type *sum = widen(c, single(c, n->items[1], NULL), 0);
    if (real(sum)->kind == T_NONE) {
        fail(c, n->items[1], "give the starting value a type, as in let start: Player | none = none;");
        sum = BAD;
    }
    struct tk_field fields[4] = { { "sum", 3, sum } };
    item_fields(fields + 1, l);
    const char *s = type_words(c, sum);
    usize len = strlen(s) + 32;
    char *before = alloc(c, len), *gives = alloc(c, len);
    if (before && gives) {
        snprintf(before, len, "the sum so far (%s), ", s);
        snprintf(gives, len, "%s", s);
    }
    function_input(c, n->items[0], fields, 4, sum, "reduce",
                   before && gives ? test_words(c, l, before, gives) : "a function");
    return sum;
}

/* A byte written out must be 0 to 255; one worked out as the program
 * runs is checked then. */
static OUT_OF_LINE void byte_size(C *c, struct tk_node *v)
{
    bool minus = v && v->kind == N_UNARY && v->op == TK_MINUS && v->a && v->a->kind == N_INT;
    if (minus && v->a->value != 0)
        fail(c, v, "a byte is 0 to 255, and this is -%llu", (unsigned long long)v->a->value);
    else if (v && v->kind == N_INT && v->value > 255)
        fail(c, v, "a byte is 0 to 255, and this is %llu", (unsigned long long)v->value);
}

/* No such function: say so, and how to do it instead, for the ones
 * people reach for from other languages. */
static OUT_OF_LINE void no_method(C *c, struct tk_node *f, enum tk_method_on on)
{
    static const struct { enum tk_method_on on; const char *name, *hint; } hints[] = {
        { TK_ON_LIST, "push", ": add an item with list = [...list, x]" },
        { TK_ON_BYTES, "push", ": add a byte with b = [...b, x]" },
        { TK_ON_MAP, "set", ": set a value with m[k] = v" },
        { TK_ON_MAP, "get", ": read a value with m[k], which is none if k isn't there" },
        { TK_ON_MAP, "delete", ": take a key out with m = m.without(k)" },
    };
    static const char *const what[] = {
        [TK_ON_STRING] = "a string has", [TK_ON_LIST] = "a list has", [TK_ON_BYTES] = "bytes have",
        [TK_ON_MAP] = "a map has",
    };
    const char *hint = "";
    for (usize i = 0; i < sizeof(hints) / sizeof(hints[0]); i++)
        if (hints[i].on == on && is_word(f->text, f->len, hints[i].name))
            hint = hints[i].hint;
    fail(c, f, "%s no function %s%s", what[on], name_of(c, f), hint);
}

/* s.NAME(...), list.NAME(...), b.NAME(...) and m.NAME(...) from the table
 * in methods.h. */
static struct tk_type *method_call(C *c, struct tk_node *n, struct tk_type *recv, enum tk_method_on on)
{
    struct tk_node *f = n->a;
    const struct tk_method *m = tk_method_find(on, f->text, f->len);
    struct tk_type *r = real(recv);
    struct tk_type *of = on == TK_ON_BYTES ? &basic[T_INT] : (on == TK_ON_LIST || on == TK_ON_MAP) && r->of ? r->of : BAD;
    struct tk_type *key = on == TK_ON_MAP && r->key ? r->key : BAD;
    if (!m) {
        no_method(c, f, on);
        for (usize i = 0; i < n->count; i++)
            value(c, n->items[i], NULL);
        return BAD;
    }
    usize most = strlen(m->inputs);
    if (m->strings_only && real(of)->kind != T_BAD && !is_text(of))
        fail(c, f, "%s joins a list of strings: turn each into text first, as in "
                   "list.map((n) => { return `${n}`; }).%s(\", \")", m->name, m->name);
    if (n->count < m->required || n->count > most) {
        if (m->required == most)
            fail(c, n, "%s takes %u value%s, not %u", m->name, (unsigned)most, most == 1 ? "" : "s", (unsigned)n->count);
        else
            fail(c, n, "%s takes %u to %u values, not %u", m->name, (unsigned)m->required, (unsigned)most,
                 (unsigned)n->count);
    }
    usize len = strlen(m->name) + 16;
    char *where = alloc(c, len);
    if (where)
        snprintf(where, len, "%s's input", m->name);
    for (usize i = 0; i < n->count; i++) {
        struct tk_node *arg = n->items[i];
        char code = i < most ? m->inputs[i] : 0;
        struct tk_type *want = code == 's' ? &basic[T_STRING] : code == 'i' ? &basic[T_INT] : code == 'T' ? of :
                               code == 'k' ? key : NULL;
        if (code == 'F') {
            struct tk_field fields[3];
            item_fields(fields, recv);
            function_input(c, arg, fields, 3, &basic[T_BOOL], m->name, test_words(c, recv, "", "a bool"));
        } else if (code == 'C') {
            struct tk_field fields[2] = { { "a", 1, of }, { "b", 1, of } };
            function_input(c, arg, fields, 2, &basic[T_INT], m->name,
                           "a function comparing two items, (a, b) => int, below 0 when a goes first");
        } else {
            struct tk_type *v = single(c, arg, want);
            if (want)
                expect(c, arg, v, want, where ? where : "this");
            if (on == TK_ON_BYTES && is_word(m->name, strlen(m->name), "with") && i == 1)
                byte_size(c, arg);
        }
    }
    struct tk_type *t;
    switch (m->output) {
    case 'b': return &basic[T_BOOL];
    case 'i': return &basic[T_INT];
    case 's': return &basic[T_STRING];
    case 'L': return recv;
    case 'N': return with_none(c, of);
    case 'S':
    case 'K':
    case 'V':
        t = new_type(c, T_LIST);
        t->of = m->output == 'S' ? &basic[T_STRING] : m->output == 'K' ? key : of;
        return t;
    default:  return BAD;
    }
}

/* list.with(i, item) and list.toSpliced(start, skip, items...): each
 * gives a new list, as JavaScript's do; the list itself is unchanged. */
static struct tk_type *list_call(C *c, struct tk_node *n, struct tk_type *l)
{
    struct tk_node *f = n->a;
    struct tk_type *of = real(l)->of ? real(l)->of : BAD;
    bool with = is_word(f->text, f->len, "with"), spliced = is_word(f->text, f->len, "toSpliced");
    bool map = is_word(f->text, f->len, "map");
    if (map || is_word(f->text, f->len, "filter"))
        return list_walk(c, n, l, map);
    if (is_word(f->text, f->len, "reduce"))
        return list_reduce(c, n, l);
    if (!with && !spliced)
        return method_call(c, n, l, TK_ON_LIST);
    if ((with && n->count != 2) || (spliced && n->count < 2))
        fail(c, n, with ? "with takes 2 values: a place and an item, as in names.with(0, \"Sam\")"
                        : "toSpliced takes a start, how many to take out, then any items to put in");
    for (usize i = 0; i < n->count; i++) {
        bool place = i < 2 && !(with && i == 1);
        struct tk_type *v = single(c, n->items[i], place ? &basic[T_INT] : of);
        if (place && !is_kind(v, T_INT))
            fail(c, n->items[i], "this is a place in the list, an int, not %s", type_words(c, v));
        else if (!place && !fits(v, of))
            fail(c, n->items[i], "this list holds %s, and this is %s", type_words(c, of), type_words(c, v));
    }
    return l;
}

static struct tk_type *member_of(C *c, struct tk_node *n, struct tk_type *t);

/* f(...), where f's type t is worked out: a named function, or any value
 * holding one (a variable, a field, an item). */
static struct tk_type *call_value(C *c, struct tk_node *n, struct tk_type *t)
{
    struct tk_type *f = real(t);
    const char *name = n->a && n->a->text ? name_of(c, n->a) : "this";
    if (f->kind != T_FUNCTION) {
        if (f->kind != T_BAD)
            fail(c, n, "%s is %s, not a function, so it can't be called", name, type_words(c, t));
        for (usize i = 0; i < n->count; i++)
            value(c, n->items[i], NULL);
        return BAD;
    }
    if (n->count != f->field_count)
        fail(c, n, "%s takes %u value%s, not %u", name, (unsigned)f->field_count,
             f->field_count == 1 ? "" : "s", (unsigned)n->count);
    for (usize i = 0; i < n->count; i++) {
        struct tk_type *want = i < f->field_count ? f->fields[i].type : NULL;
        struct tk_type *v = single(c, n->items[i], want);
        if (want)
            expect(c, n->items[i], v, want, input_words(c, name, &f->fields[i]));
    }
    return results(c, f->items, f->count);
}

static struct tk_type *call(C *c, struct tk_node *n)
{
    struct tk_node *f = n->a;
    if (f && f->kind == N_MEMBER) {
        struct tk_type *l = single(c, f->a, NULL);
        if (real(l)->kind == T_LIST) {
            f->type = l;                        /* what the function belongs to */
            return list_call(c, n, l);
        }
        if (real(l)->kind == T_BYTES || real(l)->kind == T_MAP) {
            f->type = l;
            return method_call(c, n, l, real(l)->kind == T_BYTES ? TK_ON_BYTES : TK_ON_MAP);
        }
        if (real(l)->kind != T_BAD && is_text(l) && !has_none(l)) {
            f->type = l;
            return method_call(c, n, l, TK_ON_STRING);
        }
        return call_value(c, n, f->type = member_of(c, f, l));    /* a field holding a function */
    }
    if (!f || f->kind != N_NAME)
        return call_value(c, n, single(c, f, NULL));
    /* A type's name converts to it: int(2.5), float(2), string(42), error("Not found"). */
    static const struct { const char *word; enum tk_type_kind to; unsigned from; } conversions[] = {
        { "int", T_INT, 1u << T_INT | 1u << T_FLOAT },
        { "float", T_FLOAT, 1u << T_INT | 1u << T_FLOAT },
        { "string", T_STRING, 1u << T_INT | 1u << T_FLOAT | 1u << T_BOOL | 1u << T_STRING | 1u << T_TEXT | 1u << T_ERROR |
                              1u << T_BYTES },
        { "error", T_ERROR, 1u << T_STRING | 1u << T_TEXT },
        { "bytes", T_BYTES, 1u << T_STRING | 1u << T_TEXT },      /* its UTF-8 */
    };
    for (usize k = 0; k < sizeof(conversions) / sizeof(conversions[0]); k++) {
        if (!is_word(f->text, f->len, conversions[k].word))
            continue;
        if (n->count != 1) {
            fail(c, n, "%s(...) takes one value", conversions[k].word);
            return &basic[conversions[k].to];
        }
        struct tk_type *v = single(c, n->items[0], NULL);
        enum tk_type_kind vk = real(v)->kind;
        enum tk_type_kind to = conversions[k].to;
        if ((to == T_INT || to == T_FLOAT) && is_text(v)) {
            /* int("42") reads text, which may not be a number: an error
             * comes with it, as from any call that can go wrong. */
            struct tk_type **two = alloc(c, 2 * sizeof(*two));
            if (!two)
                return BAD;
            two[0] = &basic[to];
            two[1] = &basic[T_ERROR];
            return results(c, two, 2);
        }
        if (vk != T_BAD && !(conversions[k].from & 1u << vk))
            fail(c, n->items[0], "%s(...) can't turn %s into %s%s", conversions[k].word, type_words(c, v),
                 conversions[k].word, to == T_BYTES ? ": bytes(...) gives text's UTF-8; for numbers, write them "
                 "as a list, as in let b: bytes = [72, 105];" : "");
        return &basic[conversions[k].to];
    }
    struct sym *s = lookup(c, f->text, f->len);
    if (!s) {
        fail(c, f, "unknown function: %s", name_of(c, f));
        return call_value(c, n, BAD);
    }
    if (s->kind != S_FUNC)
        return call_value(c, n, single(c, f, NULL));    /* a variable holding a function */
    f->decl = s->node;
    f->type = s->node->type;
    return call_value(c, n, f->type);
}

/* try f(...): f's last result is an error; on an error it goes back to
 * the caller, or in loose code the program stops with it. */
static struct tk_type *try_value(C *c, struct tk_node *n)
{
    struct tk_type *t = n->a && n->a->kind == N_CALL ? value(c, n->a, NULL) : NULL;
    if (!t) {
        fail(c, n, "try goes in front of a call, as in try readFile(\"Notes\")");
        if (n->a)
            value(c, n->a, NULL);
        return BAD;
    }
    if (t->kind == T_BAD)
        return BAD;
    struct tk_type **items = t->kind == T_RESULTS ? t->items : &t;
    usize count = t->kind == T_RESULTS ? t->count : (t->kind == T_NOTHING ? 0 : 1);
    if (!count || real(items[count - 1])->kind != T_ERROR) {
        fail(c, n, "%s doesn't give back an error, so it doesn't need try", name_of(c, n->a->a));
        return t;
    }
    if (c->func && (!c->func->output_count ||
                    real(c->func->outputs[c->func->output_count - 1])->kind != T_ERROR))
        fail(c, n, "try hands the error back, but %s doesn't give back an error: add one to its "
             "results, or take both, as in let text, err = ...", name_of(c, c->func->node));
    return results(c, items, count - 1);
}

static void narrow(C *c, struct tk_node *cond, bool when_true, int depth);

static bool holds_function(struct tk_type *t, int depth)
{
    struct tk_type *r = real(t);
    if (depth > TK_MAX_DEPTH || r->kind == T_FUNCTION)
        return r->kind == T_FUNCTION;
    if (r->kind == T_LIST || r->kind == T_MAP)
        return r->of && holds_function(r->of, depth + 1);
    for (usize i = 0; r->kind == T_RECORD && i < r->field_count; i++)
        if (holds_function(r->fields[i].type, depth + 1))
            return true;
    for (usize i = 0; r->kind == T_UNION && i < r->count; i++)
        if (holds_function(r->items[i], depth + 1))
            return true;
    return false;
}

/* A shift by a number written out must be 0 to 63 places; one worked
 * out as the program runs is checked then. */
static OUT_OF_LINE void shift_size(C *c, struct tk_node *by)
{
    bool minus = by && by->kind == N_UNARY && by->op == TK_MINUS && by->a && by->a->kind == N_INT;
    if (minus && by->a->value != 0)
        fail(c, by, "a shift moves 0 to 63 places, and this is -%llu", (unsigned long long)by->a->value);
    else if (by && by->kind == N_INT && by->value > 63)
        fail(c, by, "a shift moves 0 to 63 places, and this is %llu", (unsigned long long)by->value);
}

/* & | ^ << >> >>> work on ints only: say what to use instead. */
static OUT_OF_LINE struct tk_type *bits(C *c, struct tk_node *n, struct tk_type *a, struct tk_type *b)
{
    const char *op = tk_tok_name(n->op);
    if (is_kind(a, T_INT) && is_kind(b, T_INT)) {
        if (n->op == TK_SHL || n->op == TK_SHR || n->op == TK_USHR)
            shift_size(c, n->b);
        return &basic[T_INT];
    }
    const char *hint = "";
    if (is_kind(a, T_BOOL) && is_kind(b, T_BOOL))
        hint = n->op == TK_AMP ? ": to join two bools, use &&" : n->op == TK_BAR ? ": to join two bools, use ||" :
               n->op == TK_CARET ? ": to ask if two bools differ, use !=" : "";
    else if (is_number(a) && is_number(b))
        hint = ": make a decimal whole first, as in int(x)";
    fail(c, n, "%s works on whole numbers (int), not %s and %s%s", op, type_words(c, a), type_words(c, b), hint);
    return &basic[T_INT];
}

static struct tk_type *binary_of(C *c, struct tk_node *n, struct tk_type *a, struct tk_type *b);

static struct tk_type *binary(C *c, struct tk_node *n)
{
    /* The right of && is only worked out when the left is true, and of
     * || when it's false, so x != none && x.alive is safe. */
    struct tk_type *a = single(c, n->a, NULL), *b;
    if (n->op == TK_AND || n->op == TK_OR) {
        struct scope *was = c->scope;
        enter(c);
        narrow(c, n->a, n->op == TK_AND, 0);
        b = single(c, n->b, NULL);
        leave(c, was);
    } else {
        /* b == [0x7F, 0x45]: the list is read as bytes, as b is. And
         * a ?? [] gives [] a's type, as a let's type would. */
        bool raw = (n->op == TK_EQ || n->op == TK_NE) && real(a)->kind == T_BYTES;
        b = single(c, n->b, raw ? a : n->op == TK_NONE_OR && has_none(a) ? without_none(c, a) : NULL);
    }
    return binary_of(c, n, a, b);
}

/* What a op b gives, a's and b's types worked out (n->a and n->b are
 * only looked at for messages and shifts). */
static struct tk_type *binary_of(C *c, struct tk_node *n, struct tk_type *a, struct tk_type *b)
{
    const char *op = tk_tok_name(n->op);
    bool compares = n->op == TK_AND || n->op == TK_OR || n->op == TK_EQ || n->op == TK_NE ||
                    n->op == TK_LT || n->op == TK_LE || n->op == TK_GT || n->op == TK_GE;
    if (real(a)->kind == T_BAD || real(b)->kind == T_BAD)
        return compares ? &basic[T_BOOL] : BAD;        /* already said */
    switch (n->op) {
    case TK_NONE_OR: {
        /* a ?? b: a, or b when a is none */
        if (!has_none(a)) {
            fail(c, n, "?? gives b when a is none, and this can never be none: it's %s", type_words(c, a));
            return a;
        }
        struct tk_type *t = either(c, without_none(c, a), b);
        if (!t) {
            fail(c, n, "?? gives back %s or %s: they need to be one type", type_words(c, without_none(c, a)),
                 type_words(c, b));
            return BAD;
        }
        return t;
    }
    case TK_AND:
    case TK_OR:
        if (!is_kind(a, T_BOOL) || !is_kind(b, T_BOOL))
            fail(c, n, "%s joins two bools, not %s and %s", op, type_words(c, a), type_words(c, b));
        return &basic[T_BOOL];
    case TK_EQ:
    case TK_NE:
        if (holds_function(a, 0) || holds_function(b, 0))
            fail(c, n, "functions can't be compared, nor lists and records holding them");
        else if (real(b)->kind == T_NONE && !has_none(a))
            fail(c, n, "this can never be none: it's %s", type_words(c, a));
        else if (real(a)->kind == T_NONE && !has_none(b))
            fail(c, n, "this can never be none: it's %s", type_words(c, b));
        else if (!fits(a, b) && !fits(b, a) && !(is_number(a) && is_number(b)))
            fail(c, n, "%s and %s can't be compared", type_words(c, a), type_words(c, b));
        return &basic[T_BOOL];
    case TK_LT: case TK_LE: case TK_GT: case TK_GE:
        if (!(is_number(a) && is_number(b)) && !(is_text(a) && is_text(b)))
            fail(c, n, "%s compares two numbers or two strings, not %s and %s", op, type_words(c, a),
                 type_words(c, b));
        return &basic[T_BOOL];
    case TK_AMP: case TK_BAR: case TK_CARET:
    case TK_SHL: case TK_SHR: case TK_USHR:
        return bits(c, n, a, b);
    case TK_PLUS:
        if (is_text(a) && is_text(b))
            return &basic[T_STRING];
        if (is_text(a) || is_text(b)) {
            fail(c, n, "can't add %s and %s: put values in text with a template, as in `Lives: ${lives}`",
                 type_words(c, widen(c, a, 0)), type_words(c, widen(c, b, 0)));
            return &basic[T_STRING];
        }
        /* fall through */
    default:
        if (!is_number(a) || !is_number(b)) {
            bool joins = n->op == TK_PLUS && (is_kind(a, T_LIST) || is_kind(a, T_BYTES)) && fits(b, a);
            bool maybe = (has_none(a) && is_number(without_none(c, a)) && is_number(b)) ||
                         (has_none(b) && is_number(without_none(c, b)) && is_number(a));
            fail(c, n, "%s works on numbers, not %s and %s%s", op, type_words(c, a), type_words(c, b),
                 joins ? ": to join them, use [...a, ...b]" :
                 maybe ? ": this may be none (as m[k] is, for a key that isn't there): give a value for none "
                         "with ??, as in (x ?? 0)" : "");
            return BAD;
        }
        if (n->op == TK_SLASH)
            return &basic[T_FLOAT];             /* 5 / 2 is 2.5 (Paul's choice) */
        return real(a)->kind == T_INT && real(b)->kind == T_INT ? &basic[T_INT] : &basic[T_FLOAT];
    }
}

/* Bytes written as a list: [0x7F, 0x45], [...b, x] (Paul's choice A, 12
 * Dec 2026). Each item an int, 0 to 255 if written out; each ... bytes. */
static OUT_OF_LINE void byte_item(C *c, struct tk_node *item, struct tk_type *l)
{
    if (item->kind == N_SPREAD) {
        if (real(l)->kind != T_BYTES && real(l)->kind != T_BAD)
            fail(c, item->a, "... in bytes takes bytes, and this is %s", type_words(c, l));
        return;
    }
    struct tk_type *v = single(c, item, &basic[T_INT]);
    if (!is_kind(v, T_INT))
        fail(c, item, "bytes hold whole numbers, 0 to 255 (int), and this is %s", type_words(c, v));
    else
        byte_size(c, item);
}

static struct tk_type *list_value(C *c, struct tk_node *n, struct tk_type *want)
{
    struct tk_type *t = new_type(c, T_LIST);
    struct tk_type *of = want && real(want)->kind == T_LIST ? real(want)->of : NULL;
    t->of = of;                                 /* [] where a string[] is wanted is a string[] */
    bool kept = false;                          /* a ...list's items are in, as they are */
    /* Bytes where bytes are wanted, or starting with ...b where nothing says. */
    bool raw = want && real(without_none(c, want))->kind == T_BYTES;
    for (usize i = 0; i < n->count; i++) {
        struct tk_node *item = n->items[i];
        struct tk_type *v;
        if (raw && item->kind != N_SPREAD) {
            byte_item(c, item, NULL);
            continue;
        }
        if (item->kind == N_SPREAD) {           /* ...list: its items, kept as they are */
            struct tk_type *l = single(c, item->a, raw ? &basic[T_BYTES] : want && real(want)->kind == T_LIST ? want : NULL);
            item->type = l;
            if (!raw && i == 0 && !want && real(l)->kind == T_BYTES)
                raw = true;
            if (raw) {
                byte_item(c, item, l);
                continue;
            }
            if (real(l)->kind == T_BAD)
                continue;
            if (real(l)->kind != T_LIST) {
                fail(c, item->a, "... in a list takes a list, and this is %s", type_words(c, l));
                continue;
            }
            if (!real(l)->of)
                continue;                       /* [] adds nothing */
            kept = true;
            if (!t->of)
                t->of = of ? of : real(l)->of;
            if (!fits_in(real(l)->of, t->of, NULL, true))
                fail(c, item->a, "this list holds %s, and this is %s", type_words(c, t->of), type_words(c, l));
            continue;
        }
        v = single(c, item, of);
        if (!t->of) {
            t->of = of ? of : widen(c, v, 0);
        } else if (!fits(v, t->of)) {
            if (!of && !kept && real(t->of)->kind == T_INT && real(v)->kind == T_FLOAT)
                t->of = &basic[T_FLOAT];
            else
                fail(c, n->items[i], "this list holds %s, and this is %s", type_words(c, t->of), type_words(c, v));
        }
    }
    return raw ? &basic[T_BYTES] : t;
}

static struct tk_type *record_value(C *c, struct tk_node *n, struct tk_type *want)
{
    struct tk_type *w = want ? real(want) : NULL;
    usize room = n->count;
    for (usize i = 0; i < n->count; i++) {
        struct tk_node *f = n->items[i];
        if (f->kind == N_SPREAD) {
            struct tk_type *v = real(single(c, f->a, NULL));
            f->a->type = v;
            if (v->kind == T_RECORD)
                room += v->field_count;
            else if (v->kind != T_BAD)
                fail(c, f, "... copies a record's fields, and this is %s", type_words(c, v));
        }
    }
    struct tk_type *t = new_type(c, T_RECORD);
    t->fields = alloc(c, (room ? room : 1) * sizeof(*t->fields));
    if (!t->fields)
        return BAD;
    for (usize i = 0; i < n->count; i++) {
        struct tk_node *f = n->items[i];
        if (f->kind == N_SPREAD) {
            struct tk_type *v = f->a->type;
            for (usize j = 0; v && v->kind == T_RECORD && j < v->field_count; j++) {
                usize k = 0;
                while (k < t->field_count && !same(t->fields[k].name, t->fields[k].len, v->fields[j].name, v->fields[j].len))
                    k++;
                t->fields[k] = v->fields[j];
                t->field_count += k == t->field_count;
            }
            continue;
        }
        struct tk_type *fw = NULL;
        for (usize j = 0; w && w->kind == T_RECORD && j < w->field_count; j++)
            if (same(w->fields[j].name, w->fields[j].len, f->text, f->len))
                fw = w->fields[j].type;
        struct tk_type *v = single(c, f->a, fw);
        f->type = v;
        if (fw && fits(v, fw))
            v = fw;                     /* { x: 1 } where x is a float: made as a decimal */
        usize k = 0;
        while (k < t->field_count && !same(t->fields[k].name, t->fields[k].len, f->text, f->len))
            k++;
        if (k < t->field_count) {
            /* After ..., a field may be set again; twice by hand is a slip. */
            bool by_hand = false;
            for (usize j = 0; j < i; j++)
                by_hand |= n->items[j]->kind == N_FIELD && same(n->items[j]->text, n->items[j]->len, f->text, f->len);
            if (by_hand)
                fail(c, f, "%s is in this record twice", name_of(c, f));
        }
        t->fields[k] = (struct tk_field){ f->text, f->len, v };
        t->field_count += k == t->field_count;
    }
    return t;
}

/* n.field, where n's type t is already worked out. */
static struct tk_type *member_of(C *c, struct tk_node *n, struct tk_type *t)
{
    struct tk_type *r = real(t);
    if (r->kind == T_BAD)
        return BAD;
    if (has_none(t) && r->kind != T_ERROR) {
        fail(c, n, "%s may be none: check first, as in if (%s != none) { ... }", name_of(c, n->a),
             name_of(c, n->a));
        return BAD;
    }
    if (r->kind == T_RECORD) {
        for (usize i = 0; i < r->field_count; i++)
            if (same(r->fields[i].name, r->fields[i].len, n->text, n->len))
                return r->fields[i].type;
        fail(c, n, "%s has no field %s", type_words(c, t), name_of(c, n));
        return BAD;
    }
    bool text = is_text(r);
    if ((r->kind == T_LIST || r->kind == T_BYTES || text) && is_word(n->text, n->len, "length"))
        return &basic[T_INT];
    if (text && is_word(n->text, n->len, "bytes"))
        return &basic[T_INT];
    if (r->kind == T_MAP && is_word(n->text, n->len, "size"))
        return &basic[T_INT];
    if (r->kind == T_MAP && is_word(n->text, n->len, "length"))
        fail(c, n, "a map has no field length: how many keys it has is its size, as in m.size");
    else
        fail(c, n, "%s has no field %s", type_words(c, t), name_of(c, n));
    return BAD;
}

static struct tk_type *member(C *c, struct tk_node *n)
{
    struct tk_type *t = single(c, n->a, NULL);
    if (n->op != TK_MAYBE_DOT)
        return member_of(c, n, t);
    /* a?.name: none if a is, else its field */
    if (real(t)->kind != T_BAD && !has_none(t)) {
        fail(c, n, "%s can never be none, so use . here: %s.%.*s", name_of(c, n->a), name_of(c, n->a),
             (int)n->len, n->text);
        return member_of(c, n, t);
    }
    return with_none(c, member_of(c, n, without_none(c, t)));
}

/* A variable used inside an arrow, from the function or { } around it:
 * the arrow, and each arrow between it and the variable's own function,
 * keep the variable's box (Paul's choice: they see it live). One that
 * can hold a function is refused, since a box holding an arrow that holds
 * the box could never be freed (Paul's choice A, 9 Dec 2026). */
static void see(C *c, struct tk_node *n, struct sym *s)
{
    struct tk_node *var = s->node;
    if (var->global || var->owner == c->owner)
        return;
    if (holds_function(s->type, 0)) {
        fail(c, n, "an arrow can't use %s from around it, since %s can hold a function (it could hold "
                   "the arrow itself, and never be freed): hand it in as an input", name_of(c, n), name_of(c, n));
        return;
    }
    var->boxed = true;
    for (struct tk_node *a = c->owner; a && a != var->owner; a = a->up) {
        usize i = 0;
        while (i < a->capture_count && a->captures[i] != var)
            i++;
        if (i < a->capture_count)
            continue;
        struct tk_node **more = alloc(c, (a->capture_count + 1) * sizeof(*more));
        if (!more)
            return;
        for (usize k = 0; k < a->capture_count; k++)
            more[k] = a->captures[k];
        more[a->capture_count] = var;
        a->captures = more;
        a->capture_count++;
    }
}

static struct tk_type *name_value(C *c, struct tk_node *n)
{
    struct sym *s = lookup(c, n->text, n->len);
    if (!s) {
        fail(c, n, "unknown name: %s", name_of(c, n));
        return BAD;
    }
    n->decl = s->node;
    switch (s->kind) {
    case S_FUNC:
        if (s->node->external) {
            fail(c, n, "%s is made in C, and those can't be values yet: wrap it in an arrow, "
                       "as in (text: string) => { %s(text); }", name_of(c, n), name_of(c, n));
            return BAD;
        }
        return s->node->type ? s->node->type : BAD;
    case S_TYPE:
        fail(c, n, "%s is a type, not a value", name_of(c, n));
        return BAD;
    default:
        if (!s->ready) {
            if (c->func)
                fail(c, n, "%s is set on line %u, below this function: a function can only use variables set above it",
                     name_of(c, n), s->node->line);
            else
                fail(c, n, "%s is used before its let on line %u", name_of(c, n), s->node->line);
            return BAD;
        }
        see(c, n, s);
        return s->type ? s->type : BAD;
    }
}

static void block(C *c, struct tk_node *n);
static bool ends(const struct tk_node *n);

/* A function may reach its end when it gives back nothing, or only an
 * error: reaching the end then means no error (Paul's choice B, 9 Dec
 * 2026), as giving back nothing does. */
static bool may_end(struct tk_type **outputs, usize count)
{
    return count == 0 || (count == 1 && real(outputs[0])->kind == T_ERROR);
}

/* (n) => { ... }: an input with no type takes it from where the arrow is
 * going (want), as does a missing output type; with nothing there, the
 * outputs are those of its first return (Paul's choices, 9 Dec 2026). */
static struct tk_type *arrow(C *c, struct tk_node *n, struct tk_type *want)
{
    struct tk_type *w = want ? real(want) : NULL;
    if (w && w->kind != T_FUNCTION)
        w = NULL;
    struct sym *s = new_sym(c, S_FUNC, n);
    struct tk_type **inputs = alloc(c, (n->count + 1) * sizeof(*inputs));
    if (!s || !inputs)
        return BAD;
    s->inputs = inputs;
    s->input_count = n->count;
    for (usize i = 0; i < n->count; i++) {
        struct tk_node *v = n->items[i];
        if (v->a)
            inputs[i] = written_type(c, v->a);
        else if (w && i < w->field_count)
            inputs[i] = w->fields[i].type;
        else {
            fail(c, v, "give %s a type, as in (%s: int) => { ... }: nothing here says what it is",
                 name_of(c, v), name_of(c, v));
            inputs[i] = BAD;
        }
    }
    if (n->more_count)
        s->output_count = output_types(c, n->more, n->more_count, &s->outputs);
    else if (w && w->items) {
        s->outputs = w->items;
        s->output_count = w->count;
    } else
        s->infer = true;
    struct sym *func = c->func;
    struct tk_node *owner = c->owner;
    struct scope *was = c->scope;
    int loops = c->loops;
    c->func = s;
    n->up = owner;
    c->owner = n;
    c->loops = 0;                               /* break can't leave the arrow */
    enter(c);
    for (usize i = 0; i < n->count; i++)
        declare(c, S_VAR, n->items[i], inputs[i]);
    block(c, n->b);
    if (!may_end(s->outputs, s->output_count) && !ends(n->b))
        fail(c, n, "this arrow can reach its end without giving back %s",
             type_words(c, results(c, s->outputs, s->output_count)));
    leave(c, was);
    c->loops = loops;
    c->owner = owner;
    c->func = func;
    if (s->infer && !s->outputs) {              /* no return with a value: it gives back nothing */
        s->outputs = inputs + n->count;         /* an empty list */
        s->output_count = 0;
    }
    return function_type(c, n->items, inputs, n->count, s->outputs, s->output_count);
}

static void condition(C *c, struct tk_node *cond, const char *what);

/* A value's type, checked; `want` (or NULL) is where it's going, which
 * gives [] and { } their types. Left in n->type. */
static struct tk_type *value(C *c, struct tk_node *n, struct tk_type *want)
{
    if (!n)
        return BAD;
    struct tk_type *t;
    switch (n->kind) {
    case N_INT:
        if (n->value >= (u64)1 << 63)
            fail(c, n, "this number is too big for an int (the most is 9223372036854775807)");
        t = &basic[T_INT];
        break;
    case N_FLOAT:
        decimal_literal(c, n);
        t = &basic[T_FLOAT];
        break;
    case N_STRING:
        t = new_type(c, T_TEXT);
        t->text = n->text;
        t->len = n->len;
        break;
    case N_TEMPLATE:
        for (usize i = 0; i < n->count; i++) {
            struct tk_type *v = single(c, n->items[i], NULL);
            enum tk_type_kind k = real(v)->kind;
            if (k != T_INT && k != T_FLOAT && k != T_BOOL && !is_text(v) && k != T_BAD)
                fail(c, n->items[i], "a template shows numbers, bools and strings, not %s%s", type_words(c, v),
                     k == T_BYTES ? ": for the text bytes hold, use string(b)" : "");
        }
        t = &basic[T_STRING];
        break;
    case N_TRUE:
    case N_FALSE:
        t = &basic[T_BOOL];
        break;
    case N_NONE:
        t = &basic[T_NONE];
        break;
    case N_NAME:
        t = name_value(c, n);
        break;
    case N_LIST:
        t = list_value(c, n, want);
        break;
    case N_RECORD:
        t = record_value(c, n, want);
        break;
    case N_UNARY:
        if (n->op == TK_MINUS && n->a && n->a->kind == N_INT) {
            n->a->type = t = &basic[T_INT];             /* -9223372036854775808 is allowed */
        } else {
            t = single(c, n->a, NULL);
            if (n->op == TK_NOT && !is_kind(t, T_BOOL))
                fail(c, n, "! turns a bool round, and this is %s", type_words(c, t));
            if (n->op == TK_MINUS && !is_number(t))
                fail(c, n, "- works on numbers, and this is %s", type_words(c, t));
            if (n->op == TK_TILDE && !is_kind(t, T_INT))
                fail(c, n, "~ turns over the bits of a whole number (int), and this is %s%s", type_words(c, t),
                     is_kind(t, T_BOOL) ? ": to turn a bool round, use !" :
                     is_number(t) ? ": make a decimal whole first, as in int(x)" : "");
        }
        if (n->op == TK_NOT)
            t = &basic[T_BOOL];
        if (n->op == TK_TILDE)
            t = &basic[T_INT];
        break;
    case N_BINARY:
        t = binary(c, n);
        break;
    case N_TRY:
        t = try_value(c, n);
        break;
    case N_CALL:
        t = call(c, n);
        break;
    case N_ARROW:
        t = arrow(c, n, want);
        break;
    case N_CHOOSE: {
        condition(c, n->a, "? :");
        struct scope *was = c->scope;
        enter(c);
        narrow(c, n->a, true, 0);
        struct tk_type *b = single(c, n->b, want);
        leave(c, was);
        enter(c);
        narrow(c, n->a, false, 0);
        struct tk_type *e = single(c, n->c, want);
        leave(c, was);
        t = either(c, b, e);
        if (!t) {
            fail(c, n, "this ? : gives back %s or %s: they need to be one type", type_words(c, b), type_words(c, e));
            t = BAD;
        }
        break;
    }
    case N_MEMBER:
        t = member(c, n);
        break;
    case N_INDEX: {
        struct tk_type *l = single(c, n->a, NULL);
        if (real(l)->kind == T_MAP) {           /* m[k]: its value, or none if k isn't there */
            struct tk_type *k = single(c, n->b, real(l)->key);
            expect(c, n->b, k, real(l)->key, "a key of this map");
            t = with_none(c, real(l)->of);
            break;
        }
        struct tk_type *i = single(c, n->b, NULL);
        if (!is_kind(i, T_INT))
            fail(c, n->b, "an index is an int, not %s", type_words(c, i));
        if (real(l)->kind == T_LIST)
            t = real(l)->of ? real(l)->of : BAD;
        else if (real(l)->kind == T_BYTES)
            t = &basic[T_INT];
        else if (real(l)->kind != T_BAD && is_text(l))
            t = &basic[T_STRING];       /* one character */
        else {
            if (real(l)->kind != T_BAD)
                fail(c, n, "only a list, bytes, a map or a string has items, and this is %s", type_words(c, l));
            t = BAD;
        }
        break;
    }
    default:
        t = BAD;
    }
    n->type = t;
    return t;
}

/* Statements */

static void statement(C *c, struct tk_node *n);

/* Does this always leave the { } it's in: return, break or continue on
 * every way through? */
static bool leaves(const struct tk_node *n)
{
    if (!n)
        return false;
    switch (n->kind) {
    case N_RETURN:
    case N_BREAK:
    case N_CONTINUE:
        return true;
    case N_BLOCK:
        for (usize i = 0; i < n->count; i++)
            if (leaves(n->items[i]))
                return true;
        return false;
    case N_IF:
        return leaves(n->b) && n->c && leaves(n->c);
    default:
        return false;
    }
}

/* Statements in { }. After an if whose one side always leaves, the rest
 * of the { } knows what the other side does, as TypeScript does: after
 * if (p == none) { return; }, p isn't none. */
static void block(C *c, struct tk_node *n)
{
    if (!n)
        return;
    struct scope *was = c->scope;
    enter(c);
    for (usize i = 0; i < n->count; i++) {
        struct tk_node *st = n->items[i];
        statement(c, st);
        if (st && st->kind == N_IF) {
            bool then_leaves = leaves(st->b), else_leaves = st->c && leaves(st->c);
            if (then_leaves && !else_leaves)
                narrow(c, st->a, false, 0);
            else if (else_leaves && !then_leaves)
                narrow(c, st->a, true, 0);
        }
    }
    leave(c, was);
}

/* A block run under a condition, with the names it checked for none. */
static void guarded(C *c, struct tk_node *body, struct tk_node *cond, bool when_true)
{
    struct scope *was = c->scope;
    enter(c);
    narrow(c, cond, when_true, 0);
    if (body && body->kind == N_IF)
        statement(c, body);
    else
        block(c, body);
    leave(c, was);
}

static void condition(C *c, struct tk_node *cond, const char *what)
{
    struct tk_type *t = single(c, cond, NULL);
    if (!is_kind(t, T_BOOL))
        fail(c, cond, "%s needs a bool (true or false), and this is %s. Compare it, as in x > 0 or x != none",
             what, type_words(c, t));
}

/* let and const, at the top or inside { }. */
static void declaration(C *c, struct tk_node *n, bool top)
{
    struct tk_type *v = NULL;
    struct tk_type *want = n->count == 1 && n->items[0]->a ? written_type(c, n->items[0]->a) : NULL;
    if (n->b) {
        v = value(c, n->b, want);
        if (n->count > 1 && v->kind != T_RESULTS && v->kind != T_BAD) {
            fail(c, n->b, "this gives back one thing, and there are %u names to set", (unsigned)n->count);
            v = BAD;
        } else if (n->count > 1 && v->kind == T_RESULTS && v->count != n->count) {
            fail(c, n->b, "this gives back %u things (%s), and there are %u names to set", (unsigned)v->count,
                 type_words(c, v), (unsigned)n->count);
            v = BAD;
        } else if (n->count == 1) {
            v = one(c, n->b, v);
        }
    }
    for (usize i = 0; i < n->count; i++) {
        struct tk_node *var = n->items[i];
        struct tk_type *got = !v ? NULL : v->kind == T_RESULTS ? v->items[i] : v;
        struct tk_type *type;
        if (var->a) {
            type = n->count == 1 ? want : written_type(c, var->a);
            if (got)
                expect(c, n->b, got, type, name_of(c, var));
            else if (!has_empty(type, 0))
                fail(c, var, "give %s a starting value: %s has no empty one", name_of(c, var), type_words(c, type));
        } else {
            type = got ? widen(c, got, 0) : BAD;
            struct tk_type *r = real(type);
            if (r->kind == T_NONE || (r->kind == T_LIST && !r->of)) {
                fail(c, var, "give %s a type, as in let %s: %s = %s;", name_of(c, var), name_of(c, var),
                     r->kind == T_NONE ? "Player | none" : "string[]", r->kind == T_NONE ? "none" : "[]");
                type = BAD;
            }
        }
        var->type = type;
        if (top) {
            var->global = true;                 /* never boxed: every function can reach it */
            struct sym *s = find_in(c->mod->top, var->text, var->len);
            if (s && s->node == var) {
                s->type = type;
                s->ready = true;
            }
        } else {
            declare(c, n->kind == N_LET ? S_VAR : S_CONST, var, type);
        }
    }
}

/* m[k].lives = 1 and m[k][i] = 1 are refused: a map's value is set as a
 * whole. */
static OUT_OF_LINE bool in_map(C *c, struct tk_node *t)
{
    if (!t || t->kind != N_INDEX || !t->a || !t->a->type || real(t->a->type)->kind != T_MAP)
        return false;
    fail(c, t, "a value inside a map can't be changed where it is: copy it out, change the copy, "
               "then put it back with m[k] = copy");
    return true;
}

/* What can be set: a variable, a field of one, an item of one, a map's
 * value (m[k], its value's type: setting it never sets none). */
static struct tk_type *target(C *c, struct tk_node *t)
{
    if (!t)
        return BAD;
    if (t->kind == N_NAME) {
        struct sym *s = lookup(c, t->text, t->len);
        if (s && s->kind == S_CONST)
            fail(c, t, "%s is a const, so it can't be changed", name_of(c, t));
        else if (s && s->kind != S_VAR)
            fail(c, t, "%s is a %s, not a variable", name_of(c, t), s->kind == S_FUNC ? "function" : "type");
        if (!s || s->kind != S_VAR) {
            if (!s)
                fail(c, t, "unknown name: %s", name_of(c, t));
            return BAD;
        }
        return value(c, t, NULL);
    }
    if (t->kind == N_MEMBER) {
        if (t->op == TK_MAYBE_DOT) {
            fail(c, t, "?. can't be set: check for none first, as in if (p != none) { p.%.*s = ... }",
                 (int)t->len, t->text);
            return BAD;
        }
        target(c, t->a);
        if (in_map(c, t->a))
            return BAD;
        if ((is_word(t->text, t->len, "length") || is_word(t->text, t->len, "bytes") || is_word(t->text, t->len, "size"))
            && real(t->a->type)->kind != T_RECORD) {
            fail(c, t, ".%.*s can't be set", (int)t->len, t->text);
            return BAD;
        }
        return t->type = member(c, t);
    }
    if (t->kind == N_INDEX) {
        target(c, t->a);
        if (in_map(c, t->a))
            return BAD;
        if (real(t->a->type)->kind != T_BAD && is_text(t->a->type)) {
            fail(c, t, "a string's characters can't be set one at a time: make a new string");
            return BAD;
        }
        struct tk_type *v = value(c, t, NULL);
        if (real(t->a->type)->kind == T_MAP && real(v)->kind != T_BAD)
            return t->type = real(t->a->type)->of;
        return v;
    }
    return BAD;                         /* the parser has said why */
}

static void assignment(C *c, struct tk_node *n)
{
    struct tk_type **types = alloc(c, (n->count + 1) * sizeof(*types));
    if (!types)
        return;
    for (usize i = 0; i < n->count; i++)
        types[i] = target(c, n->items[i]);
    if (n->count == 1) {
        struct tk_type *v = single(c, n->b, types[0]);
        struct tk_node *t = n->items[0];
        bool map_value = t && t->kind == N_INDEX && t->a && t->a->type && real(t->a->type)->kind == T_MAP;
        if (n->op == TK_ASSIGN && map_value && real(v)->kind == T_NONE && !has_none(types[0])) {
            fail(c, n->b, "a map's value can't be set to none: to take the key out, use m = m.without(k)");
        } else if (n->op == TK_ASSIGN) {
            const char *where = t && t->kind == N_NAME ? name_of(c, t) : map_value ? "a value of this map" : "this";
            struct sym *s = n->items[0] && n->items[0]->kind == N_NAME ? lookup(c, n->items[0]->text, n->items[0]->len) : NULL;
            if (s && s->narrowed_line && real(v)->kind == T_NONE)
                fail(c, n->b, "%s was checked for none on line %u, so here it can't be set to none",
                     where, s->narrowed_line);
            else
                expect(c, n->b, v, types[0], where);
            if (t && t->kind == N_INDEX && t->a && t->a->type && real(t->a->type)->kind == T_BYTES)
                byte_size(c, n->b);
        } else if (n->text && !is_number(types[0])) {
            fail(c, n->items[0], "%.*s works on a whole number or a decimal, and this is %s", (int)n->len, n->text,
                 type_words(c, types[0]));
        } else {
            /* m[k] += 1 starts from an empty value (0, "") when k isn't
             * there (Paul's choice, 12 Dec 2026), so it works on V. */
            struct tk_node op = { .kind = N_BINARY, .line = n->line, .col = n->col, .a = n->items[0], .b = n->b };
            op.op = tk_plain_op(n->op);
            struct tk_type *t = binary_of(c, &op, types[0], v);
            expect(c, n->b, t, types[0], "the result");
        }
        return;
    }
    struct tk_type *v = value(c, n->b, NULL);
    if (v->kind == T_BAD)
        return;
    if (v->kind != T_RESULTS || v->count != n->count) {
        fail(c, n->b, "this gives back %s, and there are %u things to set", type_words(c, v), (unsigned)n->count);
        return;
    }
    for (usize i = 0; i < n->count; i++)
        expect(c, n->items[i], v->items[i], types[i], "this");
}

/* Does this statement always end with return? */
static bool ends(const struct tk_node *n)
{
    if (!n)
        return false;
    switch (n->kind) {
    case N_RETURN:
        return true;
    case N_BLOCK:
        for (usize i = 0; i < n->count; i++)
            if (ends(n->items[i]))
                return true;
        return false;
    case N_IF:
        return ends(n->b) && n->c && ends(n->c);
    case N_SWITCH: {
        bool fallback = false;
        for (usize i = 0; i < n->count; i++) {
            fallback |= n->items[i]->count == 0;
            if (!ends(n->items[i]->b))
                return false;
        }
        return fallback;
    }
    default:
        return false;
    }
}

static void return_statement(C *c, struct tk_node *n)
{
    if (!c->func) {
        fail(c, n, "return goes in a function. To end the program, use exit(0)");
        return;
    }
    struct sym *f = c->func;
    if (f->infer && !f->outputs) {
        /* An arrow's first return gives its outputs. */
        struct tk_type *v = n->count == 1 ? value(c, n->items[0], NULL) : NULL;
        f->output_count = v && v->kind == T_RESULTS ? v->count : n->count;
        f->outputs = alloc(c, (f->output_count + 1) * sizeof(*f->outputs));
        if (!f->outputs)
            return;
        for (usize i = 0; i < f->output_count; i++) {
            struct tk_type *t = v && v->kind == T_RESULTS ? v->items[i]
                              : v ? one(c, n->items[0], v) : single(c, n->items[i], NULL);
            f->outputs[i] = widen(c, t, 0);
            if (real(f->outputs[i])->kind == T_NONE)
                fail(c, n, "give this arrow its output type, as in (): Player | none => { ... }");
        }
        return;
    }
    if (n->count == 1 && f->output_count > 1) {
        struct tk_type *v = value(c, n->items[0], NULL);
        if (v->kind == T_RESULTS || v->kind == T_BAD) {
            expect(c, n->items[0], v, results(c, f->outputs, f->output_count), "what it gives back");
            return;
        }
    }
    if (n->count != f->output_count) {
        fail(c, n, "%s gives back %u thing%s, and this return has %u", name_of(c, f->node),
             (unsigned)f->output_count, f->output_count == 1 ? "" : "s", (unsigned)n->count);
        for (usize i = 0; i < n->count; i++)
            value(c, n->items[i], NULL);
        return;
    }
    for (usize i = 0; i < n->count; i++)
        expect(c, n->items[i], single(c, n->items[i], f->outputs[i]), f->outputs[i], "what it gives back");
}

static void switch_statement(C *c, struct tk_node *n)
{
    struct tk_type *v = single(c, n->a, NULL);
    struct tk_node *fallback = NULL;
    for (usize i = 0; i < n->count; i++) {
        struct tk_node *k = n->items[i];
        if (!k->count) {
            if (fallback)
                fail(c, k, "this switch already has a default, on line %u", fallback->line);
            fallback = k;
        }
        for (usize j = 0; j < k->count; j++) {
            struct tk_type *t = single(c, k->items[j], v);
            if (!fits(t, v) && !(is_number(t) && is_number(v)))
                fail(c, k->items[j], "this case is %s, and the switch is on %s", type_words(c, t), type_words(c, v));
        }
        block(c, k->b);
    }
}

static void statement(C *c, struct tk_node *n)
{
    if (!n)
        return;
    struct scope *was = c->scope;
    switch (n->kind) {
    case N_LET:
    case N_CONST:
        declaration(c, n, false);
        break;
    case N_ASSIGN:
        assignment(c, n);
        break;
    case N_EXPR: {
        struct tk_type *t = value(c, n->a, NULL);
        struct tk_type **items = t->kind == T_RESULTS ? t->items : &t;
        usize count = t->kind == T_RESULTS ? t->count : 1;
        if (n->a && n->a->kind != N_CALL && n->a->kind != N_TRY)
            fail(c, n, "this works something out and then does nothing with it");
        else if (real(items[count - 1])->kind == T_ERROR)
            fail(c, n, "%s gives back an error: take it (let err = ...) or use try",
                 n->a->kind == N_CALL ? name_of(c, n->a->a) : "this");
        break;
    }
    case N_BLOCK:
        block(c, n);
        break;
    case N_IF:
        condition(c, n->a, "if");
        guarded(c, n->b, n->a, true);
        if (n->c)
            guarded(c, n->c, n->a, false);
        break;
    case N_WHILE:
        condition(c, n->a, "while");
        c->loops++;
        guarded(c, n->b, n->a, true);
        c->loops--;
        break;
    case N_FOR:
        enter(c);
        statement(c, n->a);
        if (n->b)
            condition(c, n->b, "for");
        statement(c, n->c);
        c->loops++;
        block(c, n->d);
        c->loops--;
        leave(c, was);
        break;
    case N_FOR_OF: {
        struct tk_type *l = single(c, n->a, NULL), *item = BAD;
        if (real(l)->kind == T_LIST && real(l)->of)
            item = real(l)->of;
        else if (real(l)->kind == T_BYTES)
            item = &basic[T_INT];
        else if (real(l)->kind == T_MAP)
            fail(c, n->a, "for ... of walks through a list, and this is a map: walk its keys or its values, "
                          "as in for (const k of m.keys())");
        else if (real(l)->kind != T_BAD && real(l)->kind != T_LIST)
            fail(c, n->a, "for ... of walks through a list or bytes, and this is %s", type_words(c, l));
        enter(c);
        struct tk_node *v = alloc(c, sizeof(*v));   /* the loop's name, as a variable */
        if (v) {
            *v = (struct tk_node){ .kind = N_VAR, .line = n->line, .col = n->col, .text = n->text, .len = n->len };
            n->decl = v;
            declare(c, n->op == TK_CONST ? S_CONST : S_VAR, v, item);
        }
        c->loops++;
        block(c, n->d);
        c->loops--;
        leave(c, was);
        break;
    }
    case N_SWITCH:
        switch_statement(c, n);
        break;
    case N_BREAK:
    case N_CONTINUE:
        if (!c->loops)
            fail(c, n, "%s only goes inside a loop", n->kind == N_BREAK ? "break" : "continue");
        break;
    case N_RETURN:
        return_statement(c, n);
        break;
    default:
        break;
    }
}

static void function(C *c, struct tk_node *n)
{
    struct sym *s = find_in(c->mod->top, n->text, n->len);
    if (!s || s->node != n || n->external)
        return;
    struct scope *was = c->scope;
    c->func = s;
    c->owner = n;
    enter(c);
    for (usize i = 0; i < n->count; i++)
        declare(c, S_VAR, n->items[i], s->inputs[i]);
    block(c, n->b);
    if (!may_end(s->outputs, s->output_count) && !ends(n->b))
        fail(c, n, "%s can reach its end without giving back %s", name_of(c, n),
             type_words(c, results(c, s->outputs, s->output_count)));
    leave(c, was);
    c->func = NULL;
    c->owner = NULL;
}

/* A file from top to bottom: Tinkle files it imports first. */
static void check_module(C *c, struct module *m)
{
    if (m->state != M_SIGNED)
        return;
    m->state = M_CHECKING;
    for (struct link *l = m->imports; l; l = l->next)
        check_module(c, l->sym->home);
    struct module *was = c->mod;
    c->mod = m;
    struct tk_node *prog = m->ps->program;
    for (usize i = 0; i < prog->count; i++) {
        struct tk_node *n = prog->items[i];
        if (!n)
            continue;
        if (n->kind == N_FUNCTION)
            function(c, n);
        else if (n->kind == N_LET || n->kind == N_CONST)
            declaration(c, n, true);
        else if (n->kind != N_TYPEDEF && n->kind != N_IMPORT)
            statement(c, n);
    }
    m->state = M_CHECKED;
    c->mod = was;
    struct tk_check *o = c->out;
    struct tk_checked_file *f = realloc(o->files, (o->file_count + 1) * sizeof(*f));
    if (!f) {
        c->out_of_memory = true;
        return;
    }
    f[o->file_count++] = (struct tk_checked_file){ m->src.name, m->ps->program, m->src.library };
    o->files = f;
}

/* Files */

static struct module *load(C *c, const struct tk_source *src)
{
    for (struct module *m = c->modules; m; m = m->next)
        if (strcmp(m->src.key, src->key) == 0)
            return m;
    struct module *m = alloc(c, sizeof(*m));
    if (!m)
        return NULL;
    m->src.name = copy(c, src->name, strlen(src->name));
    m->src.key = copy(c, src->key, strlen(src->key));
    m->src.folder = copy(c, src->folder ? src->folder : "", src->folder ? strlen(src->folder) : 0);
    m->src.text = copy(c, src->text, src->len);
    m->src.len = src->len;
    m->src.library = src->library;
    m->ps = tk_parse(m->src.text, m->src.len, src->library);
    if (!m->ps) {
        c->out_of_memory = true;
        return NULL;
    }
    for (usize i = 0; i < m->ps->error_count; i++)
        add_error(c, m, m->ps->errors[i].line, m->ps->errors[i].col, m->ps->errors[i].text);
    struct module **end = &c->modules;
    while (*end)
        end = &(*end)->next;
    *end = m;
    return m;
}

struct tk_check *tk_check(const struct tk_source *program, const struct tk_source *builtin,
                          tk_find_fn find, void *ctx)
{
    struct tk_check *out = calloc(1, sizeof(*out));
    C *c = calloc(1, sizeof(*c));
    if (!out || !c || !(c->arena = tk_arena_new())) {
        free(out);
        free(c);
        return NULL;
    }
    out->impl = c;
    c->out = out;
    c->find = find;
    c->ctx = ctx;
    if (builtin) {
        c->builtin = load(c, builtin);
        if (c->builtin)
            collect(c, c->builtin);
    }
    struct module *prog = load(c, program);
    if (prog) {
        out->program = prog->ps->program;
        if (prog->state == M_NEW)           /* it may be the built-in file itself */
            collect(c, prog);
    }
    /* Types only mean something once every file reads cleanly. */
    bool clean = !c->out_of_memory;
    for (struct module *m = c->modules; m && clean; m = m->next)
        clean = m->ps->error_count == 0;
    if (clean) {
        for (struct module *m = c->modules; m; m = m->next)
            sign(c, m);
        for (struct module *m = c->modules; m; m = m->next)
            check_module(c, m);
    }
    if (c->out_of_memory) {
        tk_check_free(out);
        return NULL;
    }
    /* In order: file by file as they were loaded, then down each file.
     * Insertion sort: there are few, and it keeps equal ones in order. */
    usize *place = calloc(out->error_count + 1, sizeof(*place));
    if (place) {
        for (usize i = 0; i < out->error_count; i++) {
            usize k = 0;
            for (struct module *m = c->modules; m && m->src.name != out->errors[i].file; m = m->next)
                k++;
            place[i] = k;
        }
        for (usize i = 1; i < out->error_count; i++) {
            struct tk_check_error e = out->errors[i];
            usize pe = place[i], j = i;
            for (; j > 0 && (place[j - 1] > pe || (place[j - 1] == pe && (out->errors[j - 1].line > e.line ||
                   (out->errors[j - 1].line == e.line && out->errors[j - 1].col > e.col)))); j--) {
                out->errors[j] = out->errors[j - 1];
                place[j] = place[j - 1];
            }
            out->errors[j] = e;
            place[j] = pe;
        }
        free(place);
    }
    return out;
}

void tk_check_free(struct tk_check *out)
{
    if (!out)
        return;
    C *c = out->impl;
    if (c) {
        for (struct module *m = c->modules; m; m = m->next)
            tk_parse_free(m->ps);
        tk_arena_free(c->arena);
        free(c);
    }
    free(out->errors);
    free(out->files);
    free(out);
}
