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
 * there. Only what the film and its Tinkle files use is made. */

#include "parse.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *o;
static bool values;      /* -values: copies, and growing in place */

static void put(const char *s) { fputs(s, o); }
static void putn(const char *s, usize n) { fwrite(s, 1, n, o); }
static void tabs(int d) { for (int i = 0; i < d; i++) put("    "); }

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

static void value(const struct tk_node *n)
{
    if (!n) {
        put("undefined");
        return;
    }
    switch (n->kind) {
    case N_INT: fprintf(o, "%llu", (unsigned long long)n->value); return;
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
    case N_LIST: put("["); items(n->items, n->count); put("]"); return;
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
                value(f->a);
            }
        }
        put(" }");
        return;
    case N_SPREAD: put("..."); value(n->a); return;
    case N_UNARY: put(op_text(n->op)); put("("); value(n->a); put(")"); return;
    case N_BINARY:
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
        } else {
            value(n->a);
        }
        put("(");
        items(n->items, n->count);
        put(")");
        return;
    case N_MEMBER:
        value(n->a);
        put(n->op == TK_MAYBE_DOT ? "?." : ".");
        putn(n->text, n->len);
        return;
    case N_CHOOSE:
        put("(");
        value(n->a);
        put(" ? ");
        value(n->b);
        put(" : ");
        value(n->c);
        put(")");
        return;
    case N_INDEX: value(n->a); put("["); value(n->b); put("]"); return;
    case N_ARROW:
        put("(");
        params(n->items, n->count);
        put(" => ");
        block(n->b, 1);
        put(")");
        return;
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

/* A value, copied if -values and it's a variable's (or a part of one). */
static void copied(const struct tk_node *n)
{
    bool copy = values && n && (n->kind == N_NAME || n->kind == N_MEMBER || n->kind == N_INDEX);
    if (copy)
        put("tk.copy(");
    value(n);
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
        copied(n->b);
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
                items(b->items + 1, b->count - 1);
                put(")");
                return;
            }
            value(n->items[0]);
        }
        fprintf(o, " %s ", op_text(n->op));
        if (n->count == 1 && n->op == TK_ASSIGN)
            copied(n->b);
        else
            value(n->b);
    } else if (n->kind == N_EXPR) {
        value(n->a);
    }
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
        value(n->a);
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
            value(n->items[0]);
        } else if (n->count > 1) {
            put(" tk.many(");
            items(n->items, n->count);
            put(")");
        }
        put(";\n");
        return;
    default:
        fprintf(o, "/* ? statement %d */\n", n->kind);
        return;
    }
}

int main(int argc, char **argv)
{
    o = stdout;
    bool library = false;
    int a = 1;
    for (; a < argc && argv[a][0] == '-'; a++) {
        if (!strcmp(argv[a], "-lib"))
            library = true;
        else if (!strcmp(argv[a], "-values"))
            values = true;
        else
            break;
    }
    if (argc - a != 2) {
        fprintf(stderr, "usage: tkjs [-lib] [-values] NAME FILE\n");
        return 2;
    }
    const char *name = argv[a], *path = argv[a + 1];
    FILE *f = fopen(path, "rb");
    if (!f) {
        perror(path);
        return 1;
    }
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = malloc((size_t)len + 1);
    if (!text || fread(text, 1, (size_t)len, f) != (size_t)len)
        return 1;
    fclose(f);
    struct tk_parse *ps = tk_parse(text, (usize)len, library);
    if (!ps)
        return 1;
    for (usize i = 0; i < ps->error_count; i++)
        fprintf(stderr, "%s, line %u, column %u: %s\n", path, ps->errors[i].line, ps->errors[i].col,
                ps->errors[i].text);
    if (ps->error_count)
        return 1;
    fprintf(o, "tk.module(\"%s\", (tk, out) => {\n", name);
    const struct tk_node *prog = ps->program;
    /* Its functions handed out first (a function is there before its line
     * runs), so a file it imports that imports it back finds them. */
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
    /* Then imports: each name taken from its module. */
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
            put("    function ");
            putn(n->text, n->len);
            params(n->items, n->count);
            put(" ");
            body(n, 1);
            put("\n");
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
    tk_parse_free(ps);
    free(text);
    return 0;
}
