/* tkjs: a Tinker file as JavaScript, so the promo film can be watched and
 * recorded in a web browser on the Mac (tools/promo/preview.sh). It reads
 * the file with Tinker's own parser (tinker/parse.c), so the browser runs
 * the same code GS/OS does.
 *
 *   tkjs [-lib] [-values] NAME FILE   prints FILE as a JavaScript module NAME
 *
 * With -values (for tools/tests/tk-reader.sh, which runs tk's reader on
 * the Mac), a value copied from a variable is copied (tk.copy), as
 * Tinker's records and lists are values, and v = [...v, x] grows v where
 * it is, as Tinker does: the code it's for never keeps a list it grows
 * anywhere else.
 *
 * Each file becomes a function scope that gives back what it exports,
 * handing out its functions first, so two files may import each other:
 *
 *     tk.module("film/film", (tk, out) => { out.newFilm = newFilm; ...
 *                                           return { newFilm, drawFilm }; });
 *
 * Types go. What JavaScript does differently is done by tools/promo/tk.js:
 *   - several results: return a, b gives tk.many(a, b), and
 *     let a, b = f() takes them apart;
 *   - try: tk.try(...) throws the error, and a function that gives back
 *     an error catches it and gives it back (tk.caught);
 *   - none is null; == and != are === and !==;
 *   - int(), float(), string() and the built-ins are tk's.
 * Records and lists are values in Tinker and shared in JavaScript: the
 * film never changes one another variable holds, so they behave the same
 * there. Only what the film and its Tinkle files use is made.
 *
 *   tkjs -values -exact -builtin FILE [-libs FOLDER]... PROGRAM
 *
 * With -exact (for tk's tests, tools/tests/tk-reader.js) the program is
 * checked first, by Tinker's own checker, and every file of it in the
 * program's folder becomes a module, named as it's imported (the
 * program "main"); imports are looked for in the importing file's
 * folder, then each -libs folder. Its whole numbers are exact, as in
 * Tinker: each int is a JavaScript BigInt (5n), and the checker's types
 * say where one meets JavaScript's numbers: a length, a byte, a string's
 * or list's function, a decimal. + - * stop past 64 bits (tk.ck), and
 * << and >>> keep 64 bits, as Tinker's do. */

#include "check.h"
#include "methods.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *o;
static bool values;      /* -values: copies, and growing in place */
static bool exact;       /* -exact: whole numbers are BigInts, by the checker's types */
static const struct tk_node *making;     /* -exact: the function or arrow being made, for return */

static void put(const char *s) { fputs(s, o); }
static void putn(const char *s, usize n) { fwrite(s, 1, n, o); }
static void tabs(int d) { for (int i = 0; i < d; i++) put("    "); }

/* -exact: what a type is underneath: int for int and int | none. */
static enum tk_type_kind base(struct tk_type *t)
{
    if (!t)
        return T_BAD;
    t = tk_type_real(t);
    if (t->kind != T_UNION)
        return t->kind;
    enum tk_type_kind k = T_NONE;
    for (usize i = 0; i < t->count; i++) {
        enum tk_type_kind one = base(t->items[i]);
        if (one == T_TEXT)
            one = T_STRING;
        if (one != T_NONE && k != T_NONE && one != k)
            return T_UNION;
        if (one != T_NONE)
            k = one;
    }
    return k;
}

static enum tk_type_kind kind_of(const struct tk_node *n)
{
    return exact && n ? base(n->type) : T_BAD;
}

/* -exact: a type's record, or NULL. */
static struct tk_type *record_of(struct tk_type *t)
{
    if (!t)
        return NULL;
    t = tk_type_real(t);
    for (usize i = 0; t->kind == T_UNION && i < t->count; i++)
        if (base(t->items[i]) == T_RECORD)
            return record_of(t->items[i]);
    return t->kind == T_RECORD ? t : NULL;
}

static struct tk_type *field_type(struct tk_type *t, const char *name, usize len)
{
    struct tk_type *r = record_of(t);
    for (usize i = 0; r && i < r->field_count; i++)
        if (r->fields[i].len == len && !memcmp(r->fields[i].name, name, len))
            return r->fields[i].type;
    return NULL;
}

/* -exact: a list's item type, or NULL. */
static struct tk_type *item_type(struct tk_type *t)
{
    if (!t)
        return NULL;
    t = tk_type_real(t);
    for (usize i = 0; t->kind == T_UNION && i < t->count; i++)
        if (base(t->items[i]) == T_LIST)
            return item_type(t->items[i]);
    return t->kind == T_LIST ? t->of : NULL;
}

static void js_string(const char *s, usize len, char quote)
{
    fputc(quote, o);
    for (usize i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == (unsigned char)quote || c == '\\')
            fprintf(o, "\\%c", c);
        else if (c == '\n')
            put("\\n");
        else if (c == '\r')
            put("\\r");
        else if (c == '\t')
            put("\\t");
        else if (c == '$' && quote == '`')
            put("\\$");
        else if (c < 0x20)
            fprintf(o, "\\x%02x", c);
        else
            fputc(c, o);
    }
    fputc(quote, o);
}

static void value(const struct tk_node *n);
static void block(const struct tk_node *n, int d);
static void statement(const struct tk_node *n, int d);

/* A value going where `want` is wanted: with -exact, an int where a
 * float is wanted becomes a JavaScript number. */
static void wanted(const struct tk_node *n, struct tk_type *want)
{
    bool widen = kind_of(n) == T_INT && want && base(want) == T_FLOAT;
    if (widen)
        put("Number(");
    value(n);
    if (widen)
        put(")");
}

static const char *op_text(enum tk_tok op)
{
    switch (op) {
    case TK_EQ: return "===";
    case TK_NE: return "!==";
    case TK_LT: return "<";
    case TK_LE: return "<=";
    case TK_GT: return ">";
    case TK_GE: return ">=";
    case TK_AND: return "&&";
    case TK_OR: return "||";
    case TK_NOT: return "!";
    case TK_PLUS: return "+";
    case TK_MINUS: return "-";
    case TK_STAR: return "*";
    case TK_SLASH: return "/";
    case TK_PERCENT: return "%";
    case TK_NONE_OR: return "??";
    case TK_ASSIGN: return "=";
    case TK_PLUS_EQ: return "+=";
    case TK_MINUS_EQ: return "-=";
    case TK_STAR_EQ: return "*=";
    case TK_SLASH_EQ: return "/=";
    case TK_PERCENT_EQ: return "%=";
    case TK_AMP: return "&";
    case TK_BAR: return "|";
    case TK_CARET: return "^";
    case TK_TILDE: return "~";
    case TK_SHL: return "<<";
    case TK_SHR: return ">>";
    case TK_USHR: return ">>>";
    case TK_AMP_EQ: return "&=";
    case TK_BAR_EQ: return "|=";
    case TK_CARET_EQ: return "^=";
    case TK_SHL_EQ: return "<<=";
    case TK_SHR_EQ: return ">>=";
    case TK_USHR_EQ: return ">>>=";
    default: return "/*?*/";
    }
}

static void items(struct tk_node *const *it, usize count)
{
    for (usize i = 0; i < count; i++) {
        if (i)
            put(", ");
        value(it[i]);
    }
}

static void params(struct tk_node *const *it, usize count)
{
    put("(");
    for (usize i = 0; i < count; i++) {
        if (i)
            put(", ");
        putn(it[i]->text, it[i]->len);
    }
    put(")");
}

/* -exact: a sum of whole numbers stops past 64 bits; shifts keep 64
 * bits; one meeting a decimal, or /, is worked out in JavaScript's
 * numbers. False for what JavaScript does as Tinker does (%, &, <). */
static bool exact_binary(const struct tk_node *n)
{
    enum tk_type_kind ka = kind_of(n->a), kb = kind_of(n->b);
    if (ka != T_INT && kb != T_INT)
        return false;
    const char *fn = n->op == TK_SHL ? "tk.shl" : n->op == TK_SHR ? "tk.shr" : n->op == TK_USHR ? "tk.ushr" : NULL;
    bool whole = ka == T_INT && kb == T_INT && n->op != TK_SLASH;
    bool sum = n->op == TK_PLUS || n->op == TK_MINUS || n->op == TK_STAR;
    bool decimal = !whole && (ka == T_INT || ka == T_FLOAT) && (kb == T_INT || kb == T_FLOAT);
    if (fn) {
        fprintf(o, "%s(", fn);
        value(n->a);
        put(", ");
        value(n->b);
        put(")");
    } else if (whole && sum) {
        put("tk.ck(");
        value(n->a);
        fprintf(o, " %s ", op_text(n->op));
        value(n->b);
        put(")");
    } else if (decimal) {
        put("(Number(");
        value(n->a);
        fprintf(o, ") %s Number(", op_text(n->op));
        value(n->b);
        put("))");
    } else {
        return false;
    }
    return true;
}

/* -exact: s.NAME(...), list.NAME(...), b.NAME(...): JavaScript's own,
 * handed numbers where Tinker has ints (a place, a count, a byte), each
 * test given its index as an int, a comparison's answer as a number, and
 * an int that comes back as an int. */
static void method_call(const struct tk_node *n)
{
    const struct tk_node *f = n->a;
    enum tk_type_kind on = kind_of(f->a);
    const struct tk_method *m = tk_method_find(on == T_LIST ? TK_ON_LIST : on == T_BYTES ? TK_ON_BYTES :
                                               on == T_MAP ? TK_ON_MAP : TK_ON_STRING, f->text, f->len);
    bool big = kind_of(n) == T_INT;
    if (big)
        put("tk.big(");
    value(f->a);
    put(".");
    putn(f->text, f->len);
    put("(");
    for (usize i = 0; i < n->count; i++) {
        char letter = m && i < strlen(m->inputs) ? m->inputs[i] : 0;
        if (!m && f->len == 4 && !memcmp(f->text, "with", 4))
            letter = i == 0 ? 'i' : 'T';
        else if (!m && f->len == 9 && !memcmp(f->text, "toSpliced", 9))
            letter = i < 2 ? 'i' : 'T';
        else if (!m && ((f->len == 3 && !memcmp(f->text, "map", 3)) || (f->len == 6 && !memcmp(f->text, "filter", 6))))
            letter = 'F';
        else if (!m && f->len == 6 && !memcmp(f->text, "reduce", 6))
            letter = i == 0 ? 'R' : 0;
        if (i)
            put(", ");
        if (letter == 'i' || (letter == 'T' && on == T_BYTES)) {
            put("tk.num(");
            value(n->items[i]);
            put(")");
        } else if (letter == 'T') {
            wanted(n->items[i], item_type(f->a->type));
        } else if (letter == 'F' || letter == 'R') {
            put("tk.cbi(");
            value(n->items[i]);
            put(letter == 'F' ? ", 1)" : ", 2)");
        } else if (letter == 'C') {
            put("tk.cbc(");
            value(n->items[i]);
            put(")");
        } else {
            value(n->items[i]);
        }
    }
    put(")");
    if (big)
        put(")");
}

/* -exact: a call's values, each as its function wants it. */
static void inputs(const struct tk_node *n)
{
    const struct tk_node *fn = n->a ? n->a->decl : NULL;
    struct tk_type *t = n->a && n->a->type ? tk_type_real(n->a->type) : NULL;
    for (usize i = 0; i < n->count; i++) {
        struct tk_type *want = NULL;
        if (fn && fn->kind == N_FUNCTION && i < fn->count)
            want = fn->items[i]->type;
        else if (t && t->kind == T_FUNCTION && i < t->field_count)
            want = t->fields[i].type;
        if (i)
            put(", ");
        wanted(n->items[i], want);
    }
}

static bool is_part(enum tk_type_kind k)
{
    return k == T_STRING || k == T_TEXT || k == T_LIST || k == T_BYTES || k == T_MAP;
}

/* Where a value is set: list[i] = x, p.lives += 1. */
static void place(const struct tk_node *n)
{
    if (exact && n && n->kind == N_INDEX && kind_of(n->a) != T_MAP) {
        place(n->a);
        put("[Number(");
        value(n->b);
        put(")]");
    } else if (exact && n && n->kind == N_MEMBER) {
        place(n->a);
        put(".");
        putn(n->text, n->len);
    } else {
        value(n);
    }
}

static void value(const struct tk_node *n)
{
    if (!n) {
        put("undefined");
        return;
    }
    switch (n->kind) {
    case N_INT: fprintf(o, exact ? "%llun" : "%llu", (unsigned long long)n->value); return;
    case N_FLOAT: putn(n->text, n->len); return;
    case N_STRING: js_string(n->text, n->len, '"'); return;
    case N_TEMPLATE:
        put("`");
        for (usize i = 0; i < n->count; i++) {
            const struct tk_node *p = n->items[i];
            if (p->kind == N_STRING) {
                /* Inside: the quote marks of js_string, less its own. */
                for (usize j = 0; j < p->len; j++) {
                    char c = p->text[j];
                    if (c == '`' || c == '\\' || c == '$')
                        fputc('\\', o);
                    if (c == '\n')
                        put("\\n");
                    else
                        fputc(c, o);
                }
            } else {
                put("${tk.text(");
                value(p);
                put(")}");
            }
        }
        put("`");
        return;
    case N_TRUE: put("true"); return;
    case N_FALSE: put("false"); return;
    case N_NONE: put("null"); return;
    case N_NAME: putn(n->text, n->len); return;
    case N_LIST:
        put("[");
        for (usize i = 0; i < n->count; i++) {
            if (i)
                put(", ");
            wanted(n->items[i], n->items[i]->kind == N_SPREAD ? NULL : item_type(n->type));
        }
        put("]");
        return;
    case N_RECORD:
        put("{ ");
        for (usize i = 0; i < n->count; i++) {
            const struct tk_node *f = n->items[i];
            if (i)
                put(", ");
            if (f->kind == N_SPREAD) {
                put("...");
                value(f->a);
            } else {
                putn(f->text, f->len);
                put(": ");
                wanted(f->a, field_type(n->type, f->text, f->len));
            }
        }
        put(" }");
        return;
    case N_SPREAD: put("..."); value(n->a); return;
    case N_UNARY:
        if (n->op == TK_MINUS && kind_of(n) == T_INT) {
            put("tk.ck(-(");
            value(n->a);
            put("))");
            return;
        }
        put(op_text(n->op));
        put("(");
        value(n->a);
        put(")");
        return;
    case N_BINARY:
        if (exact && exact_binary(n))
            return;
        put("(");
        value(n->a);
        fprintf(o, " %s ", op_text(n->op));
        value(n->b);
        put(")");
        return;
    case N_TRY: put("tk.try("); value(n->a); put(")"); return;
    case N_CALL:
        /* Turning a value into a type is tk's: int(2.5), string(err). */
        if (n->a && n->a->kind == N_NAME &&
            ((n->a->len == 3 && !memcmp(n->a->text, "int", 3)) ||
             (n->a->len == 5 && !memcmp(n->a->text, "float", 5)) ||
             (n->a->len == 6 && !memcmp(n->a->text, "string", 6)) ||
             (n->a->len == 5 && !memcmp(n->a->text, "error", 5)) ||
             (n->a->len == 5 && !memcmp(n->a->text, "bytes", 5)))) {
            put("tk.as_");
            putn(n->a->text, n->a->len);
        } else if (exact && n->a && n->a->kind == N_MEMBER && is_part(kind_of(n->a->a))) {
            method_call(n);
            return;
        } else if (exact) {
            /* A function made in C (print, floatBits) gives back numbers. */
            bool big = n->a && n->a->decl && n->a->decl->external && kind_of(n) == T_INT;
            if (big)
                put("tk.big(");
            value(n->a);
            put("(");
            inputs(n);
            put(big ? "))" : ")");
            return;
        } else {
            value(n->a);
        }
        put("(");
        items(n->items, n->count);
        put(")");
        return;
    case N_MEMBER:
        if (exact && is_part(kind_of(n->a)) && kind_of(n) == T_INT) {     /* s.length, m.size */
            put("tk.big(");
            value(n->a);
            put(".");
            putn(n->text, n->len);
            put(")");
            return;
        }
        value(n->a);
        put(n->op == TK_MAYBE_DOT ? "?." : ".");
        putn(n->text, n->len);
        return;
    case N_CHOOSE:
        put("(");
        value(n->a);
        put(" ? ");
        wanted(n->b, n->type);
        put(" : ");
        wanted(n->c, n->type);
        put(")");
        return;
    case N_INDEX:
        if (exact && kind_of(n->a) == T_BYTES) {            /* a byte, as an int */
            put("tk.big(");
            place(n);
            put(")");
            return;
        }
        if (exact && kind_of(n->a) != T_MAP) {
            place(n);
            return;
        }
        value(n->a);
        put("[");
        value(n->b);
        put("]");
        return;
    case N_ARROW: {
        const struct tk_node *was = making;
        making = n;
        put("(");
        params(n->items, n->count);
        put(" => ");
        block(n->b, 1);
        put(")");
        making = was;
        return;
    }
    default:
        fprintf(o, "/* ? %d */", n->kind);
        return;
    }
}

/* A function's body: one that can give back an error catches tk.try's. */
static void body(const struct tk_node *fn, int d)
{
    bool errors = false;
    for (usize i = 0; i < fn->more_count; i++) {
        const struct tk_node *t = fn->more[i];
        if (t && t->kind == N_TYPE_NAME && t->len == 5 && !memcmp(t->text, "error", 5))
            errors = true;
    }
    if (!errors) {
        block(fn->b, d);
        return;
    }
    put("{\n");
    tabs(d + 1);
    fprintf(o, "try ");
    block(fn->b, d + 1);
    put(" catch (e) {\n");
    tabs(d + 2);
    fprintf(o, "return tk.caught(e, %zu);\n", fn->more_count);
    tabs(d + 1);
    put("}\n");
    tabs(d);
    put("}");
}

static void block(const struct tk_node *n, int d)
{
    put("{\n");
    for (usize i = 0; n && i < n->count; i++)
        statement(n->items[i], d + 1);
    tabs(d);
    put("}");
}

/* A value, copied if -values and it's a variable's (or a part of one);
 * with -exact, as `want` wants it (NULL: as it is). */
static void copied(const struct tk_node *n, struct tk_type *want)
{
    bool copy = values && n && (n->kind == N_NAME || n->kind == N_MEMBER || n->kind == N_INDEX);
    if (copy)
        put("tk.copy(");
    wanted(n, want);
    if (copy)
        put(")");
}

/* Are a and b written the same: p.items[i] and p.items[i]? */
static bool same_text(const struct tk_node *a, const struct tk_node *b)
{
    if (!a || !b || a->kind != b->kind)
        return false;
    switch (a->kind) {
    case N_NAME:
        return a->len == b->len && !memcmp(a->text, b->text, a->len);
    case N_MEMBER:
        return a->len == b->len && !memcmp(a->text, b->text, a->len) && same_text(a->a, b->a);
    case N_INDEX:
        return same_text(a->a, b->a) && same_text(a->b, b->b);
    case N_INT:
        return a->value == b->value;
    default:
        return false;
    }
}

static void let(const struct tk_node *n, const char *word)
{
    put(word);
    put(" ");
    if (n->count > 1) {
        put("[");
        for (usize i = 0; i < n->count; i++) {
            if (i)
                put(", ");
            putn(n->items[i]->text, n->items[i]->len);
        }
        put("]");
    } else {
        putn(n->items[0]->text, n->items[0]->len);
    }
    if (n->b) {
        put(" = ");
        copied(n->b, n->count == 1 ? n->items[0]->type : NULL);
    }
}

static void simple(const struct tk_node *n)
{
    if (!n)
        return;
    if (n->kind == N_LET)
        let(n, "let");
    else if (n->kind == N_CONST)
        let(n, "const");
    else if (n->kind == N_ASSIGN) {
        if (n->count > 1) {
            put("[");
            items(n->items, n->count);
            put("]");
        } else {
            const struct tk_node *b = n->b;
            if (values && n->op == TK_ASSIGN && b && b->kind == N_LIST && b->count &&
                b->items[0]->kind == N_SPREAD && same_text(b->items[0]->a, n->items[0])) {
                /* v = [...v, x]: grown where it is */
                value(n->items[0]);
                put(".push(");
                for (usize i = 1; i < b->count; i++) {
                    if (i > 1)
                        put(", ");
                    wanted(b->items[i], item_type(b->type));
                }
                put(")");
                return;
            }
            if (exact && n->op != TK_ASSIGN && kind_of(n->items[0]) == T_INT) {
                /* x += 1: x = tk.ck(x + 1n), x <<= 2: x = tk.shl(x, 2n) */
                const char *fn = n->op == TK_SHL_EQ ? "tk.shl" : n->op == TK_SHR_EQ ? "tk.shr" :
                                 n->op == TK_USHR_EQ ? "tk.ushr" : NULL;
                bool sum = n->op == TK_PLUS_EQ || n->op == TK_MINUS_EQ || n->op == TK_STAR_EQ;
                place(n->items[0]);
                put(" = ");
                fprintf(o, "%s(", fn ? fn : sum ? "tk.ck" : "");
                place(n->items[0]);
                if (fn) {
                    put(", ");
                } else {
                    const char *op = op_text(n->op);
                    fprintf(o, " %.*s ", (int)strlen(op) - 1, op);
                }
                value(n->b);
                put(")");
                return;
            }
            place(n->items[0]);
        }
        fprintf(o, " %s ", op_text(n->op));
        if (n->count == 1 && n->op == TK_ASSIGN)
            copied(n->b, n->items[0]->type);
        else if (n->count == 1)
            wanted(n->b, n->items[0]->type);
        else
            value(n->b);
    } else if (n->kind == N_EXPR) {
        value(n->a);
    }
}

/* -exact: the type of the i-th result of the function being made. */
static struct tk_type *output(usize i)
{
    struct tk_type *t = exact && making && making->type ? tk_type_real(making->type) : NULL;
    return t && t->kind == T_FUNCTION && i < t->count ? t->items[i] : NULL;
}

static void statement(const struct tk_node *n, int d)
{
    if (!n)
        return;
    tabs(d);
    switch (n->kind) {
    case N_LET: case N_CONST: case N_ASSIGN: case N_EXPR:
        simple(n);
        put(";\n");
        return;
    case N_BLOCK: block(n, d); put("\n"); return;
    case N_IF:
        put("if (");
        value(n->a);
        put(") ");
        block(n->b, d);
        while (n->c) {
            if (n->c->kind == N_IF) {
                n = n->c;
                put(" else if (");
                value(n->a);
                put(") ");
                block(n->b, d);
            } else {
                put(" else ");
                block(n->c, d);
                break;
            }
        }
        put("\n");
        return;
    case N_WHILE: put("while ("); value(n->a); put(") "); block(n->b, d); put("\n"); return;
    case N_FOR:
        put("for (");
        simple(n->a);
        put("; ");
        if (n->b)
            value(n->b);
        put("; ");
        simple(n->c);
        put(") ");
        block(n->d, d);
        put("\n");
        return;
    case N_FOR_OF:
        fprintf(o, "for (%s ", n->op == TK_CONST ? "const" : "let");
        putn(n->text, n->len);
        put(" of ");
        if (kind_of(n->a) == T_BYTES) {         /* each byte as an int */
            put("tk.ints(");
            value(n->a);
            put(")");
        } else {
            value(n->a);
        }
        put(") ");
        block(n->d, d);
        put("\n");
        return;
    case N_SWITCH:
        put("switch (");
        value(n->a);
        put(") {\n");
        for (usize i = 0; i < n->count; i++) {
            const struct tk_node *c = n->items[i];
            tabs(d + 1);
            if (!c->count)
                put("default: ");
            for (usize j = 0; j < c->count; j++) {
                put("case ");
                value(c->items[j]);
                put(": ");
            }
            block(c->b, d + 1);
            put(" break;\n");
        }
        tabs(d);
        put("}\n");
        return;
    case N_BREAK: put("break;\n"); return;
    case N_CONTINUE: put("continue;\n"); return;
    case N_RETURN:
        put("return");
        if (n->count == 1) {
            put(" ");
            wanted(n->items[0], output(0));
        } else if (n->count > 1) {
            put(" tk.many(");
            for (usize i = 0; i < n->count; i++) {
                if (i)
                    put(", ");
                wanted(n->items[i], output(i));
            }
            put(")");
        }
        put(";\n");
        return;
    default:
        fprintf(o, "/* ? statement %d */\n", n->kind);
        return;
    }
}

/* One file as a module: its functions handed out first (a function is
 * there before its line runs), so a file it imports that imports it back
 * finds them; then its imports, each name taken from its module. */
static void module(const char *name, const struct tk_node *prog)
{
    fprintf(o, "tk.module(\"%s\", (tk, out) => {\n", name);
    for (usize i = 0; i < prog->count; i++) {
        const struct tk_node *n = prog->items[i];
        if (n->kind == N_FUNCTION && n->exported && !n->external) {
            put("    out.");
            putn(n->text, n->len);
            put(" = ");
            putn(n->text, n->len);
            put(";\n");
        }
    }
    for (usize i = 0; i < prog->count; i++) {
        const struct tk_node *n = prog->items[i];
        if (n->kind != N_IMPORT)
            continue;
        put("    const { ");
        for (usize j = 0; j < n->count; j++) {
            if (j)
                put(", ");
            putn(n->items[j]->text, n->items[j]->len);
        }
        put(" } = tk.use(");
        js_string(n->text, n->len, '"');
        put(");\n");
    }
    for (usize i = 0; i < prog->count; i++) {
        const struct tk_node *n = prog->items[i];
        switch (n->kind) {
        case N_IMPORT: case N_TYPEDEF:
            break;
        case N_FUNCTION:
            if (n->external)
                break;
            making = n;
            put("    function ");
            putn(n->text, n->len);
            params(n->items, n->count);
            put(" ");
            body(n, 1);
            put("\n");
            making = NULL;
            break;
        default:
            statement(n, 1);
            break;
        }
    }
    put("    return { ");
    bool first = true;
    for (usize i = 0; i < prog->count; i++) {
        const struct tk_node *n = prog->items[i];
        if (!n->exported || n->kind == N_TYPEDEF)
            continue;
        const char *nm = n->text;
        usize nl = n->len;
        if (n->kind == N_CONST) {
            nm = n->items[0]->text;
            nl = n->items[0]->len;
        }
        if (!first)
            put(", ");
        putn(nm, nl);
        first = false;
    }
    put(" };\n});\n");
}

static char *read_all(const char *path, usize *len)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = malloc(n > 0 ? (usize)n + 1 : 1);
    if (text && fread(text, 1, (usize)n, f) != (usize)n) {
        free(text);
        text = NULL;
    }
    fclose(f);
    *len = n > 0 ? (usize)n : 0;
    return text;
}

/* -exact: where imports are looked for, and every file found: its name
 * as imported and its path, kept until the end (the checker's trees
 * point into their texts). */
#define MAX_LIBS 8

struct found {
    char *name, *path, *text;
};

struct finder {
    const char *libs[MAX_LIBS];
    int lib_count;
    struct found *files;
    usize count, room;
};

static bool load(struct finder *fd, const char *name, const char *path, struct tk_source *src)
{
    usize len;
    char *text = read_all(path, &len);
    if (!text)
        return false;
    if (fd->count == fd->room) {
        fd->room = fd->room ? fd->room * 2 : 16;
        fd->files = realloc(fd->files, fd->room * sizeof(*fd->files));
        if (!fd->files) {
            fprintf(stderr, "tkjs: out of memory\n");
            exit(1);
        }
    }
    char real[PATH_MAX];
    if (!realpath(path, real))
        snprintf(real, sizeof(real), "%s", path);
    struct found *f = &fd->files[fd->count++];
    *f = (struct found){ strdup(name), strdup(real), text };
    static char folder[PATH_MAX];
    snprintf(folder, sizeof(folder), "%s", real);
    char *slash = strrchr(folder, '/');
    if (slash)
        *slash = '\0';
    const char *dot = strrchr(path, '.');
    *src = (struct tk_source){ f->name, f->path, folder, text, len, dot && !strcmp(dot, ".tnkl") };
    return true;
}

static const char *find(void *ctx, const char *folder, const char *name, struct tk_source *src)
{
    struct finder *fd = ctx;
    char path[PATH_MAX];
    for (int i = -1; i < fd->lib_count; i++) {
        for (int e = 0; e < 2; e++) {
            snprintf(path, sizeof(path), "%s/%s.%s", i < 0 ? folder : fd->libs[i], name, e ? "tnkr" : "tnkl");
            if (load(fd, name, path, src))
                return NULL;
        }
    }
    static char why[PATH_MAX + 100];
    snprintf(why, sizeof(why), "can't find the Tinkle file %s", name);
    return why;
}

/* -exact: the program checked, then each of its files in its folder as a module. */
static int program(const char *builtin, const char *path, struct finder *fd)
{
    struct finder own = { 0 };
    struct tk_source bsrc, psrc;
    if (!load(&own, "builtin", builtin, &bsrc) || !load(fd, "main", path, &psrc)) {
        perror(path);
        return 1;
    }
    char top[PATH_MAX];
    snprintf(top, sizeof(top), "%s/", psrc.folder);
    struct tk_check *c = tk_check(&psrc, &bsrc, find, fd);
    if (!c)
        return 1;
    for (usize i = 0; i < c->error_count; i++)
        fprintf(stderr, "%s, line %u, column %u: %s\n", c->errors[i].file, c->errors[i].line, c->errors[i].col,
                c->errors[i].text);
    if (c->error_count)
        return 1;
    for (usize i = 0; i < c->file_count; i++) {
        const char *where = NULL;
        for (usize j = 0; j < fd->count && !where; j++)
            if (!strcmp(fd->files[j].name, c->files[i].name))
                where = fd->files[j].path;
        if (where && !strncmp(where, top, strlen(top)))
            module(c->files[i].name, c->files[i].tree);
        else if (!strcmp(c->files[i].name, "main"))
            module("main", c->files[i].tree);
    }
    return 0;
}

int main(int argc, char **argv)
{
    o = stdout;
    bool library = false;
    const char *builtin = NULL;
    struct finder fd = { 0 };
    int a = 1;
    for (; a < argc && argv[a][0] == '-'; a++) {
        if (!strcmp(argv[a], "-lib"))
            library = true;
        else if (!strcmp(argv[a], "-values"))
            values = true;
        else if (!strcmp(argv[a], "-exact"))
            exact = true;
        else if (!strcmp(argv[a], "-builtin") && a + 1 < argc)
            builtin = argv[++a];
        else if (!strcmp(argv[a], "-libs") && a + 1 < argc && fd.lib_count < MAX_LIBS)
            fd.libs[fd.lib_count++] = argv[++a];
        else
            break;
    }
    if (exact) {
        if (argc - a != 1 || !builtin) {
            fprintf(stderr, "usage: tkjs -values -exact -builtin FILE [-libs FOLDER]... PROGRAM\n");
            return 2;
        }
        return program(builtin, argv[a], &fd);
    }
    if (argc - a != 2) {
        fprintf(stderr, "usage: tkjs [-lib] [-values] NAME FILE\n");
        return 2;
    }
    const char *name = argv[a], *path = argv[a + 1];
    usize len;
    char *text = read_all(path, &len);
    if (!text) {
        perror(path);
        return 1;
    }
    struct tk_parse *ps = tk_parse(text, len, library);
    if (!ps)
        return 1;
    for (usize i = 0; i < ps->error_count; i++)
        fprintf(stderr, "%s, line %u, column %u: %s\n", path, ps->errors[i].line, ps->errors[i].col,
                ps->errors[i].text);
    if (ps->error_count)
        return 1;
    module(name, ps->program);
    tk_parse_free(ps);
    free(text);
    return 0;
}
