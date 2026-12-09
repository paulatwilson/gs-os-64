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
    return n && n->text ? copy(c, n->text, n->len) : "?";
}

/* Types */

static struct tk_type basic[] = {
    [T_BAD] = { .kind = T_BAD }, [T_NOTHING] = { .kind = T_NOTHING }, [T_INT] = { .kind = T_INT },
    [T_FLOAT] = { .kind = T_FLOAT }, [T_BOOL] = { .kind = T_BOOL }, [T_STRING] = { .kind = T_STRING },
    [T_ERROR] = { .kind = T_ERROR }, [T_NONE] = { .kind = T_NONE }, [T_PRINTABLE] = { .kind = T_PRINTABLE },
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
        [T_PRINTABLE] = "printable",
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

/* Can a let leave out its starting value? Only if the type has an empty
 * one: 0, 0.0, false, "", [], none, or a record of those. */
static bool has_empty(struct tk_type *t, int depth)
{
    struct tk_type *r = real(t);
    switch (r->kind) {
    case T_INT: case T_FLOAT: case T_BOOL: case T_STRING: case T_LIST: case T_ERROR:
    case T_NONE: case T_BAD:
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
    return s;
}

/* Types written in the file */

static struct tk_type *written_type_of(C *c, struct tk_node *n);

/* A type written in the file, worked out and left in its node. */
static struct tk_type *written_type(C *c, struct tk_node *n)
{
    struct tk_type *t = written_type_of(c, n);
    if (n)
        n->type = t;
    return t;
}

static struct tk_type *written_type_of(C *c, struct tk_node *n)
{
    if (!n)
        return BAD;
    static const struct { const char *word; enum tk_type_kind kind; } basics[] = {
        { "int", T_INT }, { "float", T_FLOAT }, { "bool", T_BOOL }, { "string", T_STRING },
        { "error", T_ERROR }, { "none", T_NONE },
    };
    struct tk_type *t;
    switch (n->kind) {
    case N_TYPE_NAME:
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
    const char *why = c->find ? c->find(c->ctx, m->src.folder, copy(c, imp->text, imp->len), &src) : "no finder";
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
    for (struct sym *s = m->top; s; s = s->next)
        if (s->kind == S_TYPE)
            s->type->of = written_type(c, s->node->a);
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
        s->output_count = f->more_count;
        s->inputs = alloc(c, (f->count + 1) * sizeof(*s->inputs));
        s->outputs = alloc(c, (f->more_count + 1) * sizeof(*s->outputs));
        if (!s->inputs || !s->outputs)
            break;
        for (usize i = 0; i < f->count; i++) {
            c->printable_at = f->external ? f->items[i]->a : NULL;
            s->inputs[i] = written_type(c, f->items[i]->a);
            c->printable_at = NULL;
            f->items[i]->type = s->inputs[i];
        }
        for (usize i = 0; i < f->more_count; i++)
            s->outputs[i] = written_type(c, f->more[i]);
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
    if (!s || s->kind != S_VAR || !s->type || real(s->type)->kind == T_ERROR)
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

/* list.with(i, item) and list.toSpliced(start, skip, items...): each
 * gives a new list, as JavaScript's do; the list itself is unchanged. */
static struct tk_type *list_call(C *c, struct tk_node *n, struct tk_type *l)
{
    struct tk_node *f = n->a;
    struct tk_type *of = real(l)->of ? real(l)->of : BAD;
    bool with = is_word(f->text, f->len, "with"), spliced = is_word(f->text, f->len, "toSpliced");
    if (!with && !spliced) {
        fail(c, f, "a list has no function %s (it has with and toSpliced)", name_of(c, f));
        for (usize i = 0; i < n->count; i++)
            value(c, n->items[i], NULL);
        return BAD;
    }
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

static struct tk_type *call(C *c, struct tk_node *n)
{
    struct tk_node *f = n->a;
    if (f && f->kind == N_MEMBER) {
        struct tk_type *l = single(c, f->a, NULL);
        f->type = l;                            /* what the function belongs to */
        if (real(l)->kind == T_LIST)
            return list_call(c, n, l);
        if (real(l)->kind != T_BAD)
            fail(c, f, "%s has no function %s", type_words(c, l), name_of(c, f));
        for (usize i = 0; i < n->count; i++)
            value(c, n->items[i], NULL);
        return BAD;
    }
    if (!f || f->kind != N_NAME) {
        fail(c, n, "only a function's name can be called, as in save()");
        for (usize i = 0; i < n->count; i++)
            value(c, n->items[i], NULL);
        return BAD;
    }
    /* A type's name converts to it: int(2.5), float(2), string(42), error("Not found"). */
    static const struct { const char *word; enum tk_type_kind to; unsigned from; } conversions[] = {
        { "int", T_INT, 1u << T_INT | 1u << T_FLOAT },
        { "float", T_FLOAT, 1u << T_INT | 1u << T_FLOAT },
        { "string", T_STRING, 1u << T_INT | 1u << T_FLOAT | 1u << T_BOOL | 1u << T_STRING | 1u << T_TEXT | 1u << T_ERROR },
        { "error", T_ERROR, 1u << T_STRING | 1u << T_TEXT },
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
        if (vk != T_BAD && !(conversions[k].from & 1u << vk))
            fail(c, n->items[0], "%s(...) can't turn %s into %s", conversions[k].word, type_words(c, v),
                 conversions[k].word);
        return &basic[conversions[k].to];
    }
    struct sym *s = lookup(c, f->text, f->len);
    if (!s || s->kind != S_FUNC) {
        fail(c, f, s ? "%s isn't a function" : "unknown function: %s", name_of(c, f));
        for (usize i = 0; i < n->count; i++)
            value(c, n->items[i], NULL);
        return BAD;
    }
    f->decl = s->node;
    if (n->count != s->input_count)
        fail(c, n, "%s takes %u value%s, not %u", name_of(c, f), (unsigned)s->input_count,
             s->input_count == 1 ? "" : "s", (unsigned)n->count);
    for (usize i = 0; i < n->count; i++) {
        struct tk_type *want = i < s->input_count ? s->inputs[i] : NULL;
        struct tk_type *v = single(c, n->items[i], want);
        if (want) {
            const char *input = name_of(c, s->node->items[i]);
            usize len = strlen(input) + 40;
            char *where = alloc(c, len);
            if (where)
                snprintf(where, len, "%s's input %s", name_of(c, f), input);
            expect(c, n->items[i], v, want, where ? where : "this");
        }
    }
    return results(c, s->outputs, s->output_count);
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
        b = single(c, n->b, NULL);
    }
    const char *op = tk_tok_name(n->op);
    bool compares = n->op == TK_AND || n->op == TK_OR || n->op == TK_EQ || n->op == TK_NE ||
                    n->op == TK_LT || n->op == TK_LE || n->op == TK_GT || n->op == TK_GE;
    if (real(a)->kind == T_BAD || real(b)->kind == T_BAD)
        return compares ? &basic[T_BOOL] : BAD;        /* already said */
    switch (n->op) {
    case TK_AND:
    case TK_OR:
        if (!is_kind(a, T_BOOL) || !is_kind(b, T_BOOL))
            fail(c, n, "%s joins two bools, not %s and %s", op, type_words(c, a), type_words(c, b));
        return &basic[T_BOOL];
    case TK_EQ:
    case TK_NE:
        if (real(b)->kind == T_NONE && !has_none(a))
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
            fail(c, n, "%s works on numbers, not %s and %s", op, type_words(c, a), type_words(c, b));
            return BAD;
        }
        if (n->op == TK_SLASH)
            return &basic[T_FLOAT];             /* 5 / 2 is 2.5 (Paul's choice) */
        return real(a)->kind == T_INT && real(b)->kind == T_INT ? &basic[T_INT] : &basic[T_FLOAT];
    }
}

static struct tk_type *list_value(C *c, struct tk_node *n, struct tk_type *want)
{
    struct tk_type *t = new_type(c, T_LIST);
    struct tk_type *of = want && real(want)->kind == T_LIST ? real(want)->of : NULL;
    t->of = of;                                 /* [] where a string[] is wanted is a string[] */
    bool kept = false;                          /* a ...list's items are in, as they are */
    for (usize i = 0; i < n->count; i++) {
        struct tk_node *item = n->items[i];
        struct tk_type *v;
        if (item->kind == N_SPREAD) {           /* ...list: its items, kept as they are */
            struct tk_type *l = single(c, item->a, want && real(want)->kind == T_LIST ? want : NULL);
            item->type = l;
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
    return t;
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

static struct tk_type *member(C *c, struct tk_node *n)
{
    struct tk_type *t = single(c, n->a, NULL), *r = real(t);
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
    if ((r->kind == T_LIST || text) && is_word(n->text, n->len, "length"))
        return &basic[T_INT];
    if (text && is_word(n->text, n->len, "bytes"))
        return &basic[T_INT];
    fail(c, n, "%s has no field %s", type_words(c, t), name_of(c, n));
    return BAD;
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
        fail(c, n, "%s is a function: call it, as in %s(). Functions as values come later", name_of(c, n), name_of(c, n));
        return BAD;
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
        return s->type ? s->type : BAD;
    }
}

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
            if (k != T_INT && k != T_FLOAT && k != T_BOOL && k != T_STRING && k != T_TEXT && k != T_BAD)
                fail(c, n->items[i], "a template shows numbers, bools and strings, not %s", type_words(c, v));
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
        }
        if (n->op == TK_NOT)
            t = &basic[T_BOOL];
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
    case N_MEMBER:
        t = member(c, n);
        break;
    case N_INDEX: {
        struct tk_type *l = single(c, n->a, NULL), *i = single(c, n->b, NULL);
        if (!is_kind(i, T_INT))
            fail(c, n->b, "an index is an int, not %s", type_words(c, i));
        if (real(l)->kind == T_LIST)
            t = real(l)->of ? real(l)->of : BAD;
        else if (real(l)->kind != T_BAD && is_text(l))
            t = &basic[T_STRING];       /* one character */
        else {
            if (real(l)->kind != T_BAD)
                fail(c, n, "only a list or a string has items, and this is %s", type_words(c, l));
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

static void block(C *c, struct tk_node *n)
{
    if (!n)
        return;
    struct scope *was = c->scope;
    enter(c);
    for (usize i = 0; i < n->count; i++)
        statement(c, n->items[i]);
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

/* What can be set: a variable, a field of one, an item of one. */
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
        target(c, t->a);
        if ((is_word(t->text, t->len, "length") || is_word(t->text, t->len, "bytes"))
            && real(t->a->type)->kind != T_RECORD) {
            fail(c, t, ".%.*s can't be set", (int)t->len, t->text);
            return BAD;
        }
        return t->type = member(c, t);
    }
    if (t->kind == N_INDEX) {
        target(c, t->a);
        if (real(t->a->type)->kind != T_BAD && is_text(t->a->type)) {
            fail(c, t, "a string's characters can't be set one at a time: make a new string");
            return BAD;
        }
        return value(c, t, NULL);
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
        if (n->op == TK_ASSIGN) {
            const char *where = n->items[0] && n->items[0]->kind == N_NAME ? name_of(c, n->items[0]) : "this";
            struct sym *s = n->items[0] && n->items[0]->kind == N_NAME ? lookup(c, n->items[0]->text, n->items[0]->len) : NULL;
            if (s && s->narrowed_line && real(v)->kind == T_NONE)
                fail(c, n->b, "%s was checked for none on line %u, so here it can't be set to none",
                     where, s->narrowed_line);
            else
                expect(c, n->b, v, types[0], where);
        } else {
            struct tk_node op = { .kind = N_BINARY, .line = n->line, .col = n->col, .a = n->items[0], .b = n->b };
            op.op = n->op == TK_PLUS_EQ ? TK_PLUS : n->op == TK_MINUS_EQ ? TK_MINUS : n->op == TK_STAR_EQ ? TK_STAR :
                    n->op == TK_SLASH_EQ ? TK_SLASH : TK_PERCENT;
            struct tk_type *t = binary(c, &op);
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
        else if (real(l)->kind != T_BAD && real(l)->kind != T_LIST)
            fail(c, n->a, "for ... of walks through a list, and this is %s", type_words(c, l));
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
    enter(c);
    for (usize i = 0; i < n->count; i++)
        declare(c, S_VAR, n->items[i], s->inputs[i]);
    block(c, n->b);
    if (s->output_count && !ends(n->b))
        fail(c, n, "%s can reach its end without giving back %s", name_of(c, n),
             type_words(c, results(c, s->outputs, s->output_count)));
    leave(c, was);
    c->func = NULL;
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
