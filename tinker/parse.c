/* Reading a Tinker file into a tree: see parse.h and docs/tinker-spec.md.
 *
 * One function for each part of the language. Values are read with
 * Pratt parsing: each binary operator has a strength (binary_strength),
 * and a value keeps taking operators at least as strong as the one it
 * started under.
 *
 * After a mistake the parser goes quiet (no more messages), and the
 * statement it was reading gives up. The list it was in then skips to
 * just after the next ;, or past a whole { }, or up to the } that ends
 * the list, and speaks again. Every loop stops when the parser is quiet,
 * so it always moves on. */

#include "parse.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* How much of a name or number a message shows. */
#define SHOW_MAX 24

struct parser {
    struct tk_lexer lx;
    struct tk_token t;          /* the token being looked at */
    enum tk_tok prev;           /* the token before it */
    u32 prev_line, prev_col;    /* just after the token before it */
    usize open;                 /* how many { have been read and not yet closed */
    usize read;                 /* how many tokens have been read */
    struct tk_parse *ps;
    usize error_room;
    int depth;
    bool quiet, library, out_of_memory;
    bool colon_ends;            /* reading a case's values or a ? :'s first choice, where ): ends them */
    struct tk_node spare;       /* written to when out of memory, so nothing crashes */
};

/* A growing list of nodes, copied into the arena when it's done. */
struct list {
    struct tk_node **items;
    usize count, room;
};

/* Tokens */

static bool at(const struct parser *p, enum tk_tok kind)
{
    return p->t.kind == kind;
}

static bool at_word(const struct parser *p, const char *word)
{
    return at(p, TK_NAME) && p->t.len == strlen(word) && memcmp(p->t.at, word, p->t.len) == 0;
}

static void advance(struct parser *p)
{
    u32 line = p->t.line, col = p->t.col;
    for (usize i = 0; i < p->t.len; i++) {
        if (p->t.at[i] == '\n') {
            line++;
            col = 1;
        } else if (((u8)p->t.at[i] & 0xC0) != 0x80) {
            col++;
        }
    }
    p->prev_line = line;
    p->prev_col = col;
    p->prev = p->t.kind;
    p->read++;
    if (p->t.kind == TK_LBRACE)
        p->open++;
    else if (p->t.kind == TK_RBRACE && p->open)
        p->open--;
    p->t = tk_lex_next(&p->lx);
    if (p->lx.out_of_memory)
        p->out_of_memory = true;
}

static bool accept(struct parser *p, enum tk_tok kind)
{
    if (!at(p, kind))
        return false;
    advance(p);
    return true;
}

/* Memory */

static void *alloc(struct parser *p, usize size)
{
    void *m = tk_alloc(p->ps->arena, size);
    if (!m)
        p->out_of_memory = true;
    return m;
}

static struct tk_node *node(struct parser *p, enum tk_node_kind kind)
{
    struct tk_node *n = alloc(p, sizeof(*n));
    if (!n) {
        memset(&p->spare, 0, sizeof(p->spare));
        n = &p->spare;
    }
    n->kind = kind;
    n->line = p->t.line;
    n->col = p->t.col;
    return n;
}

static void push(struct parser *p, struct list *l, struct tk_node *n)
{
    if (l->count == l->room) {
        usize room = l->room ? l->room * 2 : 8;
        struct tk_node **items = realloc(l->items, room * sizeof(*items));
        if (!items) {
            p->out_of_memory = true;
            return;
        }
        l->items = items;
        l->room = room;
    }
    l->items[l->count++] = n;
}

/* Move a finished list into the arena. */
static struct tk_node **finish(struct parser *p, struct list *l, usize *count)
{
    struct tk_node **items = l->count ? alloc(p, l->count * sizeof(*items)) : NULL;
    if (items)
        memcpy(items, l->items, l->count * sizeof(*items));
    *count = items ? l->count : 0;
    free(l->items);
    memset(l, 0, sizeof(*l));
    return items;
}

/* Messages */

static void add_error(struct parser *p, u32 line, u32 col, const char *fmt, va_list ap)
{
    struct tk_parse *ps = p->ps;
    if (ps->error_count == p->error_room) {
        usize room = p->error_room ? p->error_room * 2 : 8;
        struct tk_error *e = realloc(ps->errors, room * sizeof(*e));
        if (!e) {
            p->out_of_memory = true;
            return;
        }
        ps->errors = e;
        p->error_room = room;
    }
    va_list again;
    va_copy(again, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    char *text = alloc(p, (usize)n + 1);
    if (text)
        vsnprintf(text, (usize)n + 1, fmt, again);
    va_end(again);
    if (text)
        ps->errors[ps->error_count++] = (struct tk_error){ line, col, text };
}

/* A mistake the parser can carry on past: it doesn't go quiet. */
static void report(struct parser *p, u32 line, u32 col, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    add_error(p, line, col, fmt, ap);
    va_end(ap);
}

/* A mistake in what's being read: said once, then quiet until the
 * parser is back on track. */
static void fail_at(struct parser *p, u32 line, u32 col, const char *fmt, ...)
{
    if (p->quiet)
        return;
    p->quiet = true;
    va_list ap;
    va_start(ap, fmt);
    add_error(p, line, col, fmt, ap);
    va_end(ap);
}

/* How the current token is written in a message: 'score', 'while', a string. */
static const char *show(const struct parser *p, char *buf, usize size)
{
    enum tk_tok k = p->t.kind;
    if (k != TK_NAME && k != TK_INT && k != TK_FLOAT)
        return tk_tok_name(k);
    usize n = p->t.len < SHOW_MAX ? p->t.len : SHOW_MAX;
    if (size < n + 6)
        return tk_tok_name(k);
    buf[0] = '\'';
    memcpy(buf + 1, p->t.at, n);
    memcpy(buf + 1 + n, p->t.len > n ? "...'" : "'", p->t.len > n ? 5 : 2);
    return buf;
}

/* A mistake at the current token. If the token itself couldn't be read,
 * that's the real problem, so the reader's reason is given instead. */
static void fail_token(struct parser *p, const char *message)
{
    fail_at(p, p->t.line, p->t.col, "%s", at(p, TK_BAD) ? p->t.bad : message);
}

/* "expected a value but found ')'", and an optional hint after it. A ++
 * or -- found anywhere but after a name on its own line says why. */
static void fail_expected(struct parser *p, const char *what, const char *hint)
{
    char buf[SHOW_MAX + 8];
    if (at(p, TK_PLUS_PLUS) || at(p, TK_MINUS_MINUS))
        hint = " (++ and -- go after a name, on a line of their own, as in count++;)";
    if (at(p, TK_BAD))
        fail_token(p, "");
    else
        fail_at(p, p->t.line, p->t.col, "expected %s but found %s%s", what, show(p, buf, sizeof(buf)), hint);
}

/* Expect a token. If it's missing and the next thing is on a later
 * line, the message points at the end of the line it should end. */
static bool expect(struct parser *p, enum tk_tok kind, const char *hint)
{
    if (accept(p, kind))
        return true;
    if (!at(p, TK_BAD) && p->t.line > p->prev_line)
        fail_at(p, p->prev_line, p->prev_col, "expected %s at the end of this line%s", tk_tok_name(kind), hint);
    else
        fail_expected(p, tk_tok_name(kind), hint);
    return false;
}

/* Inner parts may only go so deep (TK_MAX_DEPTH, in parse.h). */
static bool enter(struct parser *p)
{
    if (p->depth == TK_MAX_DEPTH) {
        fail_at(p, p->t.line, p->t.col, "this is nested too deeply: Tinker allows %d levels", TK_MAX_DEPTH);
        return false;
    }
    p->depth++;
    return true;
}

static void leave(struct parser *p)
{
    p->depth--;
}

/* Skip to where reading can start again, in a list of statements whose
 * { } is `level` deep: just after a ;, or after a whole { } (and a ; after
 * it, as in let p = { ... };), or up to the } that ends the list. The
 * statement that failed, which began after `start` tokens, may already
 * have read its ; quietly, so that counts too. */
static void recover(struct parser *p, usize level, usize start)
{
    bool done = p->read > start && p->open == level && (p->prev == TK_SEMI || p->prev == TK_RBRACE);
    while (!done && !at(p, TK_END) && !(at(p, TK_RBRACE) && p->open == level)) {
        advance(p);
        done = p->open == level && (p->prev == TK_SEMI || p->prev == TK_RBRACE);
    }
    if (p->prev == TK_RBRACE && p->open == level)
        accept(p, TK_SEMI);
    p->quiet = false;
}

/* Names and text */

/* A name. Field names may also be words Tinker keeps for itself, as in
 * p.type or { default: 1 }, since they can't be mistaken there. */
static bool take_name(struct parser *p, struct tk_node *n, bool any_word)
{
    bool word = at(p, TK_NAME) || (any_word && p->t.kind >= TK_LET && p->t.kind <= TK_NONE);
    if (!word) {
        fail_expected(p, "a name", "");
        return false;
    }
    n->text = p->t.at;
    n->len = p->t.len;
    advance(p);
    return true;
}

/* A string's text, with its escapes read, from the current token less
 * `front` and `back` bytes of quotes or ${ }. */
static struct tk_node *text_piece(struct parser *p, usize front, usize back)
{
    struct tk_node *n = node(p, N_STRING);
    const char *s = p->t.at + front, *end = p->t.at + p->t.len - back;
    char *out = alloc(p, (usize)(end - s) + 1);
    usize len = 0;
    while (out && s < end) {
        char c = *s++;
        if (c == '\\') {
            c = *s++;
            if (c == 'u') {
                /* \u{hex}, checked by the lexer: its UTF-8, 1 to 4 bytes
                 * where the escape took at least 4. */
                u32 v = 0;
                for (s++; *s != '}'; s++)
                    v = v * 16 + (u32)(*s <= '9' ? *s - '0' : (*s | 0x20) - 'a' + 10);
                s++;
                if (v < 0x80) {
                    out[len++] = (char)v;
                } else if (v < 0x800) {
                    out[len++] = (char)(0xC0 | v >> 6);
                    out[len++] = (char)(0x80 | (v & 0x3F));
                } else if (v < 0x10000) {
                    out[len++] = (char)(0xE0 | v >> 12);
                    out[len++] = (char)(0x80 | (v >> 6 & 0x3F));
                    out[len++] = (char)(0x80 | (v & 0x3F));
                } else {
                    out[len++] = (char)(0xF0 | v >> 18);
                    out[len++] = (char)(0x80 | (v >> 12 & 0x3F));
                    out[len++] = (char)(0x80 | (v >> 6 & 0x3F));
                    out[len++] = (char)(0x80 | (v & 0x3F));
                }
                continue;
            }
            c = c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == '0' ? '\0' : c;
        }
        out[len++] = c;
    }
    n->text = out;
    n->len = len;
    advance(p);
    return n;
}

/* Values */

static struct tk_node *parse_value(struct parser *p);
static struct tk_node *parse_type(struct parser *p);
static struct tk_node *parse_block(struct parser *p, const char *hint);

static int binary_strength(enum tk_tok k)
{
    switch (k) {
    /* JavaScript's order, weakest first */
    case TK_NONE_OR:                                 return 1;
    case TK_OR:                                      return 2;
    case TK_AND:                                     return 3;
    case TK_BAR:                                     return 4;
    case TK_CARET:                                   return 5;
    case TK_AMP:                                     return 6;
    case TK_EQ: case TK_NE:                          return 7;
    case TK_LT: case TK_LE: case TK_GT: case TK_GE:  return 8;
    case TK_SHL: case TK_SHR: case TK_USHR:          return 9;
    case TK_PLUS: case TK_MINUS:                     return 10;
    case TK_STAR: case TK_SLASH: case TK_PERCENT:    return 11;
    default:                                         return 0;
    }
}

static bool starts_value(enum tk_tok k)
{
    switch (k) {
    case TK_NAME: case TK_INT: case TK_FLOAT: case TK_STRING: case TK_TEMPLATE:
    case TK_TMPL_START: case TK_TRUE: case TK_FALSE: case TK_NONE: case TK_LPAREN:
    case TK_LBRACKET: case TK_LBRACE: case TK_NOT: case TK_MINUS: case TK_TILDE: case TK_TRY:
        return true;
    default:
        return false;
    }
}

/* A whole number, decimal or 0x hex, up to 2^63 (see N_INT). */
static struct tk_node *parse_int(struct parser *p)
{
    struct tk_node *n = node(p, N_INT);
    const char *s = p->t.at, *end = s + p->t.len;
    unsigned base = 10;
    if (p->t.len > 2 && (s[1] | 0x20) == 'x') {
        base = 16;
        s += 2;
    }
    const u64 limit = (u64)1 << 63;
    for (; s < end; s++) {
        unsigned d = *s <= '9' ? (unsigned)(*s - '0') : (unsigned)((*s | 0x20) - 'a' + 10);
        if (n->value > (limit - d) / base) {
            fail_token(p, "this number is too big for an int (the most is 9223372036854775807)");
            return n;
        }
        n->value = n->value * base + d;
    }
    advance(p);
    return n;
}

/* `text ${value} text`: the pieces and values in order. Empty pieces
 * are left out; one with no ${ } at all is just a string. */
static struct tk_node *parse_template(struct parser *p)
{
    if (at(p, TK_TEMPLATE))
        return text_piece(p, 1, 1);
    struct tk_node *n = node(p, N_TEMPLATE);
    struct list parts = { 0 };
    struct tk_node *piece = text_piece(p, 1, 2);
    if (piece->len)
        push(p, &parts, piece);
    for (;;) {
        push(p, &parts, parse_value(p));
        bool more = at(p, TK_TMPL_MID);
        if (!more && !at(p, TK_TMPL_END)) {
            fail_expected(p, "'}' to end the ${ ... } in this template string", "");
            break;
        }
        piece = text_piece(p, 1, more ? 2 : 1);
        if (piece->len)
            push(p, &parts, piece);
        if (!more)
            break;
    }
    n->items = finish(p, &parts, &n->count);
    return n;
}

/* Values separated by commas, up to `close`, which may follow a last comma. */
static void value_list(struct parser *p, struct list *l, enum tk_tok close)
{
    while (!at(p, close) && !at(p, TK_END) && !p->quiet) {
        push(p, l, parse_value(p));
        if (!accept(p, TK_COMMA))
            break;
    }
    expect(p, close, "");
}

static struct tk_node *parse_record(struct parser *p)
{
    struct tk_node *n = node(p, N_RECORD);
    struct list fields = { 0 };
    advance(p);
    while (!at(p, TK_RBRACE) && !at(p, TK_END) && !p->quiet) {
        struct tk_node *f = node(p, N_FIELD);
        if (accept(p, TK_DOTS)) {
            f->kind = N_SPREAD;
            f->a = parse_value(p);
        } else if (take_name(p, f, true)) {
            if (at(p, TK_COMMA) || at(p, TK_RBRACE)) {
                /* { name, lives }: a field set from the variable of its name */
                struct tk_node *v = node(p, N_NAME);
                v->line = f->line;
                v->col = f->col;
                v->text = f->text;
                v->len = f->len;
                f->a = v;
            } else if (expect(p, TK_COLON, "")) {
                f->a = parse_value(p);
            }
        }
        push(p, &fields, f);
        if (!accept(p, TK_COMMA))
            break;
    }
    expect(p, TK_RBRACE, "");
    n->items = finish(p, &fields, &n->count);
    return n;
}

/* Is the ( being looked at the start of an arrow or a function type?
 * It is if => follows its matching ), or for an arrow, : (its output
 * type), except after a case's values, where : ends them. Read ahead on
 * a copy of the lexer, so nothing is used up. */
static bool arrow_ahead(struct parser *p, bool value)
{
    struct tk_lexer lx = p->lx;
    lx.open = NULL;
    if (p->lx.room) {
        lx.open = malloc(p->lx.room * sizeof(*lx.open));
        if (!lx.open) {
            p->out_of_memory = true;
            return false;
        }
        memcpy(lx.open, p->lx.open, p->lx.room * sizeof(*lx.open));
    }
    struct tk_token t;
    int depth = 1;
    do {
        t = tk_lex_next(&lx);
        depth += (t.kind == TK_LPAREN) - (t.kind == TK_RPAREN);
    } while (depth && t.kind != TK_END && !lx.out_of_memory);
    if (!depth)
        t = tk_lex_next(&lx);
    tk_lex_free(&lx);
    return !depth && (t.kind == TK_ARROW || (value && t.kind == TK_COLON && !p->colon_ends));
}

/* Inputs, up to ): name: type, or for an arrow just name, the type then
 * worked out from where it goes. */
static void parse_inputs(struct parser *p, struct list *inputs, bool typed)
{
    while (!at(p, TK_RPAREN) && !p->quiet) {
        struct tk_node *v = node(p, N_VAR);
        if (take_name(p, v, false)) {
            if (typed ? expect(p, TK_COLON, " (a function's inputs need types, as in name: string)")
                      : accept(p, TK_COLON))
                v->a = parse_type(p);
        }
        push(p, inputs, v);
        if (!accept(p, TK_COMMA))
            break;
    }
    expect(p, TK_RPAREN, "");
}

/* (n: int): int => { ... }, the output type left out to be worked out. */
static struct tk_node *parse_arrow(struct parser *p)
{
    struct tk_node *n = node(p, N_ARROW);
    struct list inputs = { 0 }, outputs = { 0 };
    advance(p);
    bool colon_ends = p->colon_ends;
    p->colon_ends = false;
    parse_inputs(p, &inputs, false);
    if (!p->quiet && accept(p, TK_COLON))
        push(p, &outputs, parse_type(p));
    if (!p->quiet && expect(p, TK_ARROW, ""))
        n->b = parse_block(p, " (an arrow's statements go in { }, as in (n) => { return n * 2; })");
    p->colon_ends = colon_ends;
    n->items = finish(p, &inputs, &n->count);
    n->more = finish(p, &outputs, &n->more_count);
    return n;
}

static struct tk_node *parse_primary(struct parser *p)
{
    struct tk_node *n;
    switch (p->t.kind) {
    case TK_INT:
        return parse_int(p);
    case TK_STRING:
        return text_piece(p, 1, 1);
    case TK_TEMPLATE:
    case TK_TMPL_START:
        return parse_template(p);
    case TK_FLOAT:
    case TK_NAME:
        n = node(p, p->t.kind == TK_NAME ? N_NAME : N_FLOAT);
        n->text = p->t.at;
        n->len = p->t.len;
        advance(p);
        return n;
    case TK_TRUE:
    case TK_FALSE:
    case TK_NONE:
        n = node(p, at(p, TK_TRUE) ? N_TRUE : at(p, TK_FALSE) ? N_FALSE : N_NONE);
        advance(p);
        return n;
    case TK_LPAREN:
        if (arrow_ahead(p, true))
            return parse_arrow(p);
        advance(p);
        n = parse_value(p);
        expect(p, TK_RPAREN, "");
        return n;
    case TK_LBRACKET: {
        struct list items = { 0 };
        n = node(p, N_LIST);
        advance(p);
        while (!at(p, TK_RBRACKET) && !at(p, TK_END) && !p->quiet) {     /* values, and ...lists */
            struct tk_node *v;
            if (at(p, TK_DOTS)) {
                v = node(p, N_SPREAD);
                advance(p);
                v->a = parse_value(p);
            } else {
                v = parse_value(p);
            }
            push(p, &items, v);
            if (!accept(p, TK_COMMA))
                break;
        }
        expect(p, TK_RBRACKET, "");
        n->items = finish(p, &items, &n->count);
        return n;
    }
    case TK_LBRACE:
        return parse_record(p);
    default:
        fail_expected(p, "a value", "");
        return NULL;
    }
}

/* Calls, fields and list items after a value: f(x), p.lives, list[0]. */
static struct tk_node *parse_postfix(struct parser *p)
{
    struct tk_node *v = parse_primary(p);
    while (!p->quiet) {
        struct tk_node *n;
        if (at(p, TK_LPAREN)) {
            struct list args = { 0 };
            n = node(p, N_CALL);
            advance(p);
            value_list(p, &args, TK_RPAREN);
            n->items = finish(p, &args, &n->count);
        } else if (at(p, TK_LBRACKET)) {
            n = node(p, N_INDEX);
            advance(p);
            n->b = parse_value(p);
            expect(p, TK_RBRACKET, "");
        } else if (at(p, TK_DOT) || at(p, TK_MAYBE_DOT)) {
            n = node(p, N_MEMBER);
            n->op = p->t.kind;
            advance(p);
            take_name(p, n, true);
        } else {
            break;
        }
        n->a = v;
        if (v) {
            n->line = v->line;
            n->col = v->col;
        }
        v = n;
    }
    return v;
}

/* ! - ~ and try in front of a value. Each one, and each ( ) inside, is a
 * level deeper. */
static struct tk_node *parse_unary(struct parser *p)
{
    if (!enter(p))
        return NULL;
    struct tk_node *n;
    if (at(p, TK_NOT) || at(p, TK_MINUS) || at(p, TK_TILDE) || at(p, TK_TRY)) {
        n = node(p, at(p, TK_TRY) ? N_TRY : N_UNARY);
        n->op = p->t.kind;
        advance(p);
        n->a = parse_unary(p);
    } else {
        n = parse_postfix(p);
    }
    leave(p);
    return n;
}

/* ?? next to || or && needs brackets, as JavaScript says: which goes first
 * isn't clear. `bare` are the sides made here, not in brackets (or NULL). */
static void unclear_mix(struct parser *p, const struct tk_node *n, const struct tk_node *left,
                        const struct tk_node *right)
{
    for (int i = 0; i < 2; i++) {
        const struct tk_node *side = i ? right : left;
        if (side && side->kind == N_BINARY && (side->op == TK_OR || side->op == TK_AND)) {
            const char *op = side->op == TK_OR ? "||" : "&&";
            fail_at(p, n->line, n->col, "?? can't sit next to %s without brackets, as it isn't clear which "
                    "goes first: write (a ?? b) %s c or a ?? (b %s c)", op, op, op);
        }
    }
}

static bool is_comparison(enum tk_tok k)
{
    return k == TK_EQ || k == TK_NE || k == TK_LT || k == TK_LE || k == TK_GT || k == TK_GE;
}

/* An operator as written, with no quotes. */
static const char *op_text(enum tk_tok k)
{
    switch (k) {
    case TK_EQ:    return "==";
    case TK_NE:    return "!=";
    case TK_LT:    return "<";
    case TK_LE:    return "<=";
    case TK_GT:    return ">";
    case TK_GE:    return ">=";
    case TK_AMP:   return "&";
    case TK_BAR:   return "|";
    default:       return "^";
    }
}

/* & | and ^ are weaker than == and <, as in JavaScript, so flags & 4 == 0
 * reads as flags & (4 == 0). That's never right (bit operators take
 * ints, and a comparison gives a bool), so say how to write it. */
static void weaker_than_compare(struct parser *p, const struct tk_node *n, const struct tk_node *left,
                                const struct tk_node *right)
{
    const char *op = op_text(n->op);
    if (right && right->kind == N_BINARY && is_comparison(right->op)) {
        const char *cmp = op_text(right->op);
        fail_at(p, n->line, n->col, "%s is worked out before %s, so a %s b %s c means a %s (b %s c): "
                "write (a %s b) %s c", cmp, op, op, cmp, op, cmp, op, cmp);
    } else if (left && left->kind == N_BINARY && is_comparison(left->op)) {
        const char *cmp = op_text(left->op);
        fail_at(p, n->line, n->col, "%s is worked out before %s, so a %s b %s c means (a %s b) %s c: "
                "write a %s (b %s c)", cmp, op, cmp, op, cmp, op, cmp, op);
    }
}

/* Operators by strength (Pratt). `bare`, if given, is set when the value
 * was put together here, so isn't in brackets. */
static struct tk_node *parse_binary(struct parser *p, int least, bool *bare)
{
    struct tk_node *left = parse_unary(p);
    bool left_bare = false;
    int strength;
    while ((strength = binary_strength(p->t.kind)) >= least) {
        struct tk_node *n = node(p, N_BINARY);
        n->op = p->t.kind;
        advance(p);
        n->a = left;
        bool right_bare = false;
        n->b = parse_binary(p, strength + 1, &right_bare);
        if (n->op == TK_NONE_OR)
            unclear_mix(p, n, left_bare ? left : NULL, right_bare ? n->b : NULL);
        if (n->op == TK_AMP || n->op == TK_BAR || n->op == TK_CARET)
            weaker_than_compare(p, n, left_bare ? left : NULL, right_bare ? n->b : NULL);
        left = n;
        left_bare = true;
    }
    if (bare)
        *bare = left_bare;
    return left;
}

/* A value: operators, then a ? b : c, which takes the weakest hold, as
 * in JavaScript (cond ? a : b ? c : d chooses from the right). */
static struct tk_node *parse_value(struct parser *p)
{
    struct tk_node *v = parse_binary(p, 1, NULL);
    if (p->quiet || !at(p, TK_QUESTION))
        return v;
    if (!enter(p))
        return v;
    struct tk_node *n = node(p, N_CHOOSE);
    if (v) {
        n->line = v->line;
        n->col = v->col;
    }
    advance(p);
    n->a = v;
    bool colon_ends = p->colon_ends;
    p->colon_ends = true;
    n->b = parse_value(p);
    p->colon_ends = colon_ends;
    if (expect(p, TK_COLON, " (a ? b : c chooses b when a is true, c when it's false)"))
        n->c = parse_value(p);
    leave(p);
    return n;
}

/* Types */

/* The > that ends Map<string, int>. In Map<string, Map<string, int>> the
 * reader has made >> of the two: one > is taken, and the rest left as a
 * token of its own (>> leaves >, >= leaves =, and so on). */
static void close_angle(struct parser *p)
{
    static const struct { enum tk_tok was, left; } splits[] = {
        { TK_SHR, TK_GT }, { TK_USHR, TK_SHR }, { TK_GE, TK_ASSIGN },
        { TK_SHR_EQ, TK_GE }, { TK_USHR_EQ, TK_SHR_EQ },
    };
    for (usize i = 0; i < sizeof(splits) / sizeof(splits[0]); i++) {
        if (at(p, splits[i].was)) {
            p->t.kind = splits[i].left;
            p->t.at++;
            p->t.len--;
            p->t.col++;
            return;
        }
    }
    expect(p, TK_GT, " (a type's inputs go in < >, as in Map<string, int>)");
}

/* A type with any [] after it: int, Player[], string[][], Map<string, int>. */
static struct tk_node *parse_type_part(struct parser *p)
{
    struct tk_node *n;
    if (at(p, TK_NAME) || at(p, TK_NONE)) {
        n = node(p, N_TYPE_NAME);
        n->text = p->t.at;
        n->len = p->t.len;
        advance(p);
        if (at(p, TK_LT) && !p->quiet) {        /* its inputs: Map<string, int> */
            struct list inputs = { 0 };
            advance(p);
            do
                push(p, &inputs, parse_type(p));
            while (!p->quiet && accept(p, TK_COMMA));
            if (!p->quiet)
                close_angle(p);
            n->items = finish(p, &inputs, &n->count);
        }
    } else if (at(p, TK_STRING)) {
        n = text_piece(p, 1, 1);
    } else if (at(p, TK_LPAREN) && arrow_ahead(p, false)) {
        struct list inputs = { 0 };             /* (n: int) => int */
        n = node(p, N_TYPE_FUNCTION);
        advance(p);
        parse_inputs(p, &inputs, true);
        if (!p->quiet && expect(p, TK_ARROW, ""))
            n->a = parse_type(p);
        n->items = finish(p, &inputs, &n->count);
        return n;
    } else if (at(p, TK_LPAREN)) {
        advance(p);
        n = parse_type(p);
        expect(p, TK_RPAREN, "");
    } else if (at(p, TK_LBRACE)) {
        struct list fields = { 0 };
        n = node(p, N_TYPE_RECORD);
        advance(p);
        while (!at(p, TK_RBRACE) && !at(p, TK_END) && !p->quiet) {
            struct tk_node *f = node(p, N_FIELD);
            if (take_name(p, f, true) && expect(p, TK_COLON, "")) {
                f->a = parse_type(p);
                expect(p, TK_SEMI, "");
            }
            push(p, &fields, f);
        }
        expect(p, TK_RBRACE, "");
        n->items = finish(p, &fields, &n->count);
    } else {
        fail_expected(p, "a type", "");
        return NULL;
    }
    while (!p->quiet && at(p, TK_LBRACKET)) {
        struct tk_node *list = node(p, N_TYPE_LIST);
        advance(p);
        expect(p, TK_RBRACKET, "");
        list->a = n;
        if (n) {
            list->line = n->line;
            list->col = n->col;
        }
        n = list;
    }
    return n;
}

/* A type, or a choice of them: "text" | "desktop". */
static struct tk_node *parse_type(struct parser *p)
{
    if (!enter(p))
        return NULL;
    struct tk_node *n = parse_type_part(p);
    if (at(p, TK_BAR) && !p->quiet) {
        struct tk_node *u = node(p, N_TYPE_UNION);
        struct list choices = { 0 };
        if (n) {
            u->line = n->line;
            u->col = n->col;
        }
        push(p, &choices, n);
        while (!p->quiet && accept(p, TK_BAR))
            push(p, &choices, parse_type_part(p));
        u->items = finish(p, &choices, &u->count);
        n = u;
    }
    leave(p);
    return n;
}

/* Statements */

static struct tk_node *parse_statement(struct parser *p);

/* The rest of a let or const, after its first name if `first` is given:
 * names with optional types, then = and a value. No ; */
static struct tk_node *declaration_rest(struct parser *p, struct tk_node *n, struct tk_node *first)
{
    struct list vars = { 0 };
    for (bool more = true; more && !p->quiet; more = accept(p, TK_COMMA)) {
        struct tk_node *v = first;
        if (!v) {
            v = node(p, N_VAR);
            take_name(p, v, false);
        }
        first = NULL;
        if (!p->quiet && accept(p, TK_COLON))
            v->a = parse_type(p);
        push(p, &vars, v);
    }
    n->items = finish(p, &vars, &n->count);
    if (p->quiet)
        return n;
    if (accept(p, TK_ASSIGN)) {
        n->b = parse_value(p);
    } else if (n->kind == N_CONST) {
        fail_token(p, "a const needs a value: const name = value;");
    } else {
        for (usize i = 0; i < n->count; i++)
            if (!n->items[i]->a)
                report(p, n->items[i]->line, n->items[i]->col,
                       "give this a type or a starting value: let name: type; or let name = value;");
    }
    return n;
}

static struct tk_node *parse_declaration(struct parser *p)
{
    struct tk_node *n = node(p, at(p, TK_LET) ? N_LET : N_CONST);
    advance(p);
    return declaration_rest(p, n, NULL);
}

static bool is_assign(enum tk_tok k)
{
    return k == TK_ASSIGN || tk_plain_op(k) != k;
}

/* i++ and i-- (Paul's choice A, 9 Dec 2026): a statement of their own,
 * never part of a value, read as i += 1 and i -= 1, so the checker and
 * the code maker have nothing new to learn. */
static struct tk_node *step_by_one(struct parser *p, struct tk_node *n, struct tk_node *target)
{
    n->kind = N_ASSIGN;
    n->op = at(p, TK_PLUS_PLUS) ? TK_PLUS_EQ : TK_MINUS_EQ;
    n->text = p->t.at;                  /* as written, for the checker's words */
    n->len = p->t.len;
    struct tk_node *one = node(p, N_INT);
    one->value = 1;
    struct list targets = { 0 };
    push(p, &targets, target);
    n->items = finish(p, &targets, &n->count);
    n->b = one;
    advance(p);
    if (!p->quiet && target && target->kind != N_NAME && target->kind != N_MEMBER && target->kind != N_INDEX)
        report(p, target->line, target->col, "can't change this: only a name, a field or a list item can be set");
    return n;
}

/* A let or const, an assignment (a = 1, a += 1, a, b = f()), or a value
 * worked out for what it does (a call). No ; (a for loop uses these too). */
static struct tk_node *parse_simple(struct parser *p)
{
    if (at(p, TK_LET) || at(p, TK_CONST))
        return parse_declaration(p);
    struct tk_node *n = node(p, N_EXPR);
    struct tk_node *first = parse_value(p);
    if (at(p, TK_PLUS_PLUS) || at(p, TK_MINUS_MINUS))
        return step_by_one(p, n, first);
    if (!at(p, TK_COMMA) && !is_assign(p->t.kind)) {
        n->a = first;
        return n;
    }
    struct list targets = { 0 };
    push(p, &targets, first);
    while (!p->quiet && accept(p, TK_COMMA))
        push(p, &targets, parse_value(p));
    n->kind = N_ASSIGN;
    n->op = p->t.kind;
    n->items = finish(p, &targets, &n->count);
    if (!is_assign(n->op)) {
        fail_expected(p, "'='", "");
        return n;
    }
    if (n->count > 1 && n->op != TK_ASSIGN)
        report(p, p->t.line, p->t.col, "only = can set more than one thing at once");
    advance(p);
    for (usize i = 0; i < n->count; i++) {
        struct tk_node *t = n->items[i];
        if (t && t->kind != N_NAME && t->kind != N_MEMBER && t->kind != N_INDEX)
            report(p, t->line, t->col, "can't change this: only a name, a field or a list item can be set");
    }
    n->b = parse_value(p);
    return n;
}

static const char braces_hint[] = " (if, else, for and while always need { })";

static struct tk_node *parse_if(struct parser *p)
{
    struct tk_node *first = NULL, **slot = &first;
    for (;;) {
        struct tk_node *n = node(p, N_IF);
        advance(p);
        *slot = n;
        if (expect(p, TK_LPAREN, "")) {
            n->a = parse_value(p);
            if (expect(p, TK_RPAREN, ""))
                n->b = parse_block(p, braces_hint);
        }
        if (p->quiet || !accept(p, TK_ELSE))
            break;
        if (!at(p, TK_IF)) {
            n->c = parse_block(p, braces_hint);
            break;
        }
        slot = &n->c;       /* else if: the next if hangs off this one */
    }
    return first;
}

static struct tk_node *parse_for(struct parser *p)
{
    struct tk_node *n = node(p, N_FOR);
    advance(p);
    if (!expect(p, TK_LPAREN, ""))
        return n;
    if (at(p, TK_LET) || at(p, TK_CONST)) {
        struct tk_node *d = node(p, at(p, TK_LET) ? N_LET : N_CONST);
        enum tk_tok op = p->t.kind;
        advance(p);
        struct tk_node *v = node(p, N_VAR);
        take_name(p, v, false);
        if (!p->quiet && at_word(p, "of")) {
            n->kind = N_FOR_OF;
            n->op = op;
            n->text = v->text;
            n->len = v->len;
            advance(p);
            n->a = parse_value(p);
            if (expect(p, TK_RPAREN, ""))
                n->d = parse_block(p, braces_hint);
            return n;
        }
        n->a = declaration_rest(p, d, v);
    } else if (!at(p, TK_SEMI)) {
        n->a = parse_simple(p);
    }
    if (!expect(p, TK_SEMI, ""))
        return n;
    if (!at(p, TK_SEMI))
        n->b = parse_value(p);
    if (!expect(p, TK_SEMI, ""))
        return n;
    if (!at(p, TK_RPAREN))
        n->c = parse_simple(p);
    if (expect(p, TK_RPAREN, ""))
        n->d = parse_block(p, braces_hint);
    return n;
}

/* switch (value) { case 1, 2: { ... } default: { ... } }. A case never
 * runs on into the next (Paul's choice), so there's no break. */
static struct tk_node *parse_switch(struct parser *p)
{
    struct tk_node *n = node(p, N_SWITCH);
    struct list cases = { 0 };
    advance(p);
    if (expect(p, TK_LPAREN, "")) {
        n->a = parse_value(p);
        if (expect(p, TK_RPAREN, "") && expect(p, TK_LBRACE, "")) {
            usize level = p->open;
            while (!at(p, TK_RBRACE) && !at(p, TK_END)) {
                usize start = p->read;
                struct tk_node *c = node(p, N_CASE);
                struct list values = { 0 };
                if (accept(p, TK_CASE)) {
                    p->colon_ends = true;
                    do
                        push(p, &values, parse_value(p));
                    while (!p->quiet && accept(p, TK_COMMA));
                    p->colon_ends = false;
                } else if (!accept(p, TK_DEFAULT)) {
                    fail_expected(p, "'case', 'default' or '}'", "");
                }
                c->items = finish(p, &values, &c->count);
                if (!p->quiet && expect(p, TK_COLON, ""))
                    c->b = parse_block(p, " (each case's statements go in { })");
                push(p, &cases, c);
                if (p->quiet)
                    recover(p, level, start);
            }
            expect(p, TK_RBRACE, "");
        }
    }
    n->items = finish(p, &cases, &n->count);
    return n;
}

static struct tk_node *parse_statement(struct parser *p)
{
    struct tk_node *n;
    switch (p->t.kind) {
    case TK_IF:
        return parse_if(p);
    case TK_FOR:
        return parse_for(p);
    case TK_SWITCH:
        return parse_switch(p);
    case TK_LBRACE:
        return parse_block(p, "");
    case TK_WHILE:
        n = node(p, N_WHILE);
        advance(p);
        if (expect(p, TK_LPAREN, "")) {
            n->a = parse_value(p);
            if (expect(p, TK_RPAREN, ""))
                n->b = parse_block(p, braces_hint);
        }
        return n;
    case TK_BREAK:
    case TK_CONTINUE:
        n = node(p, at(p, TK_BREAK) ? N_BREAK : N_CONTINUE);
        advance(p);
        break;
    case TK_RETURN: {
        struct list values = { 0 };
        n = node(p, N_RETURN);
        advance(p);
        if (!at(p, TK_SEMI)) {
            do
                push(p, &values, parse_value(p));
            while (!p->quiet && accept(p, TK_COMMA));
        }
        n->items = finish(p, &values, &n->count);
        break;
    }
    case TK_FUNCTION:
    case TK_TYPE:
    case TK_IMPORT:
    case TK_EXPORT:
        fail_token(p, "functions, types, imports and exports go at the top of a file, not inside { }");
        return NULL;
    default:
        if (!starts_value(p->t.kind) && !at(p, TK_LET) && !at(p, TK_CONST)) {
            fail_expected(p, "a statement", "");
            return NULL;
        }
        n = parse_simple(p);
        break;
    }
    expect(p, TK_SEMI, "");
    return n;
}

/* Statements in { }, read until the }, recovering after each mistake. */
static struct tk_node *parse_block(struct parser *p, const char *hint)
{
    if (!at(p, TK_LBRACE)) {
        expect(p, TK_LBRACE, hint);
        return NULL;
    }
    if (!enter(p))
        return NULL;
    struct tk_node *n = node(p, N_BLOCK);
    struct list body = { 0 };
    advance(p);
    usize level = p->open;
    while (!at(p, TK_RBRACE) && !at(p, TK_END)) {
        usize start = p->read;
        push(p, &body, parse_statement(p));
        if (p->quiet)
            recover(p, level, start);
    }
    if (at(p, TK_END))
        fail_at(p, n->line, n->col, "this { is never closed with }");
    else
        advance(p);
    n->items = finish(p, &body, &n->count);
    leave(p);
    return n;
}

/* The top of a file */

static struct tk_node *parse_function(struct parser *p)
{
    struct tk_node *n = node(p, N_FUNCTION);
    struct list inputs = { 0 }, outputs = { 0 };
    advance(p);
    if (take_name(p, n, false) && expect(p, TK_LPAREN, "")) {
        parse_inputs(p, &inputs, true);
        if (!p->quiet && accept(p, TK_COLON)) {
            do
                push(p, &outputs, parse_type(p));
            while (!p->quiet && accept(p, TK_COMMA));
        }
        if (!p->quiet && at(p, TK_SEMI)) {
            /* No body: made in C, in the runtime, as Tinker's built-ins are. */
            if (!p->library)
                report(p, p->t.line, p->t.col, "a function without { } is made in C, so it can "
                       "only go in a Tinkle file (TNKL)");
            n->external = true;
            advance(p);
        } else if (!p->quiet) {
            n->b = parse_block(p, "");
        }
    }
    n->items = finish(p, &inputs, &n->count);
    n->more = finish(p, &outputs, &n->more_count);
    return n;
}

static struct tk_node *parse_typedef(struct parser *p)
{
    struct tk_node *n = node(p, N_TYPEDEF);
    advance(p);
    if (take_name(p, n, false) && at(p, TK_SEMI)) {
        /* No shape: made in C, as a function without { } is (type Window;). */
        if (!p->library)
            report(p, p->t.line, p->t.col, "a type without = is made in C, so it can only go in a "
                   "Tinkle file (TNKL)");
        n->external = true;
        advance(p);
    } else if (!p->quiet && expect(p, TK_ASSIGN, "")) {
        n->a = parse_type(p);
        expect(p, TK_SEMI, "");
    }
    return n;
}

/* import { hurt, Player } from "Player"; */
static struct tk_node *parse_import(struct parser *p)
{
    struct tk_node *n = node(p, N_IMPORT);
    struct list names = { 0 };
    advance(p);
    if (expect(p, TK_LBRACE, "")) {
        do {
            struct tk_node *name = node(p, N_NAME);
            take_name(p, name, false);
            push(p, &names, name);
        } while (!p->quiet && accept(p, TK_COMMA));
        expect(p, TK_RBRACE, "");
    }
    n->items = finish(p, &names, &n->count);
    if (p->quiet)
        return n;
    if (!at_word(p, "from")) {
        fail_expected(p, "'from' and a library's name, as in from \"Player\"", "");
        return n;
    }
    advance(p);
    if (!at(p, TK_STRING)) {
        fail_expected(p, "the library's name in quotes", "");
        return n;
    }
    struct tk_node *from = text_piece(p, 1, 1);
    n->text = from->text;
    n->len = from->len;
    expect(p, TK_SEMI, "");
    return n;
}

static struct tk_node *parse_item(struct parser *p)
{
    struct tk_node *n;
    u32 line = p->t.line, col = p->t.col;
    bool exported = accept(p, TK_EXPORT);
    if (exported && !p->library)
        report(p, line, col, "export only means something in a library (TNKL)");
    switch (p->t.kind) {
    case TK_FUNCTION:
        n = parse_function(p);
        break;
    case TK_TYPE:
        n = parse_typedef(p);
        break;
    case TK_CONST:
        n = parse_declaration(p);
        expect(p, TK_SEMI, "");
        break;
    case TK_IMPORT:
        if (!exported)
            return parse_import(p);
        /* fall through */
    default:
        if (exported) {
            fail_expected(p, "'function', 'type' or 'const' after export", "");
            return NULL;
        }
        if (p->library)
            report(p, line, col, "only functions, types and consts can go in a library. "
                   "Loose code goes in a program (TNKR).");
        return parse_statement(p);
    }
    n->exported = exported;
    return n;
}

struct tk_parse *tk_parse(const char *text, usize len, bool library)
{
    struct tk_parse *ps = calloc(1, sizeof(*ps));
    struct parser *p = calloc(1, sizeof(*p));
    if (!ps || !p || !(ps->arena = tk_arena_new())) {
        free(p);
        tk_parse_free(ps);
        return NULL;
    }
    p->ps = ps;
    p->library = library;
    p->prev_line = p->prev_col = 1;
    tk_lex_init(&p->lx, text, len);
    p->t = tk_lex_next(&p->lx);

    struct tk_node *program = node(p, N_PROGRAM);
    struct list items = { 0 };
    while (!at(p, TK_END) && !p->out_of_memory) {
        if (at(p, TK_RBRACE)) {
            report(p, p->t.line, p->t.col, "this } has no { to close");
            advance(p);
            continue;
        }
        usize start = p->read;
        push(p, &items, parse_item(p));
        if (p->quiet)
            recover(p, 0, start);
    }
    program->items = finish(p, &items, &program->count);
    ps->program = program;
    /* In order down the file (a { never closed is found at the end).
     * Insertion sort: there are few, and it keeps equal ones in order. */
    for (usize i = 1; i < ps->error_count; i++) {
        struct tk_error e = ps->errors[i];
        usize j = i;
        for (; j > 0 && (ps->errors[j - 1].line > e.line ||
                         (ps->errors[j - 1].line == e.line && ps->errors[j - 1].col > e.col)); j--)
            ps->errors[j] = ps->errors[j - 1];
        ps->errors[j] = e;
    }
    tk_lex_free(&p->lx);
    bool failed = p->out_of_memory;
    free(p);
    if (failed) {
        tk_parse_free(ps);
        return NULL;
    }
    return ps;
}

void tk_parse_free(struct tk_parse *ps)
{
    if (!ps)
        return;
    free(ps->errors);
    tk_arena_free(ps->arena);
    free(ps);
}
