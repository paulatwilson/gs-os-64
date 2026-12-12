/* The tree's memory and its printing: see tree.h. */

#include "tree.h"
#include <stdlib.h>
#include <string.h>

/* The arena: blocks from malloc, each used from the start. A block holds
 * many nodes, so a tree is a handful of mallocs, not one per node. */
#define ARENA_BLOCK (64 * 1024)

struct arena_block {
    struct arena_block *next;
    usize used, size;
    _Alignas(16) u8 data[];
};

struct tk_arena {
    struct arena_block *head;
};

struct tk_arena *tk_arena_new(void)
{
    return calloc(1, sizeof(struct tk_arena));
}

void tk_arena_free(struct tk_arena *ar)
{
    if (!ar)
        return;
    for (struct arena_block *b = ar->head, *next; b; b = next) {
        next = b->next;
        free(b);
    }
    free(ar);
}

void *tk_alloc(struct tk_arena *ar, usize size)
{
    size = (size + 15) & ~(usize)15;
    struct arena_block *b = ar->head;
    if (!b || b->size - b->used < size) {
        usize room = size > ARENA_BLOCK ? size : ARENA_BLOCK;
        b = malloc(sizeof(*b) + room);
        if (!b)
            return NULL;
        b->next = ar->head;
        b->used = 0;
        b->size = room;
        ar->head = b;
    }
    void *p = b->data + b->used;
    b->used += size;
    memset(p, 0, size);
    return p;
}

/* Printing */

struct printer {
    void (*out)(void *ctx, const char *s, usize len);
    void *ctx;
};

static void put(struct printer *pr, const char *s)
{
    pr->out(pr->ctx, s, strlen(s));
}

static void put_number(struct printer *pr, u64 v)
{
    char buf[24], *p = buf + sizeof(buf);
    do
        *--p = (char)('0' + v % 10);
    while (v /= 10);
    pr->out(pr->ctx, p, (usize)(buf + sizeof(buf) - p));
}

static void put_string(struct printer *pr, const char *s, usize len)
{
    static const char hex[] = "0123456789abcdef";
    put(pr, "\"");
    for (usize i = 0; i < len; i++) {
        u8 c = (u8)s[i];
        char e[5] = { '\\', 0, 0, 0, 0 };
        if (c == '"' || c == '\\')
            e[1] = (char)c;
        else if (c == '\n')
            e[1] = 'n';
        else if (c == '\t')
            e[1] = 't';
        else if (c == '\r')
            e[1] = 'r';
        else if (c < 0x20) {
            e[1] = 'x';
            e[2] = hex[c >> 4];
            e[3] = hex[c & 15];
        } else {
            pr->out(pr->ctx, s + i, 1);
            continue;
        }
        put(pr, e);
    }
    put(pr, "\"");
}

static const char *const kind_names[N_KIND_COUNT] = {
    [N_TEMPLATE] = "template", [N_LIST] = "list", [N_RECORD] = "record",
    [N_FIELD] = "field", [N_SPREAD] = "...", [N_UNARY] = "unary", [N_BINARY] = "binary",
    [N_TRY] = "try", [N_CALL] = "call", [N_MEMBER] = "member", [N_INDEX] = "index",
    [N_TYPE_LIST] = "list-of", [N_TYPE_RECORD] = "record-type", [N_TYPE_UNION] = "one-of",
    [N_LET] = "let", [N_CONST] = "const", [N_VAR] = "var", [N_ASSIGN] = "assign",
    [N_EXPR] = "do", [N_BLOCK] = "block", [N_IF] = "if", [N_WHILE] = "while",
    [N_FOR] = "for", [N_FOR_OF] = "for-of", [N_SWITCH] = "switch", [N_CASE] = "case",
    [N_BREAK] = "break", [N_CONTINUE] = "continue", [N_RETURN] = "return",
    [N_FUNCTION] = "function", [N_TYPEDEF] = "type", [N_IMPORT] = "import",
    [N_PROGRAM] = "program", [N_ARROW] = "arrow", [N_CHOOSE] = "choose", [N_TYPE_FUNCTION] = "function-type",
};

/* Statements in a list go one a line; everything else on the same line. */
static bool on_own_lines(const struct tk_node *n)
{
    return n->kind == N_PROGRAM || n->kind == N_BLOCK;
}

static void print_node(struct printer *pr, const struct tk_node *n, int indent);

static void print_list(struct printer *pr, struct tk_node *const *items, usize count, bool lines, int indent)
{
    for (usize i = 0; i < count; i++) {
        if (lines) {
            put(pr, "\n");
            for (int j = 0; j < indent; j++)
                put(pr, "  ");
        } else {
            put(pr, " ");
        }
        print_node(pr, items[i], indent);
    }
}

static void print_node(struct printer *pr, const struct tk_node *n, int indent)
{
    if (!n) {
        put(pr, "?");
        return;
    }
    switch (n->kind) {
    case N_INT:       put_number(pr, n->value); return;
    case N_STRING:    put_string(pr, n->text, n->len); return;
    case N_TRUE:      put(pr, "true"); return;
    case N_FALSE:     put(pr, "false"); return;
    case N_NONE:      put(pr, "none"); return;
    case N_TYPE_NAME:
        if (n->count) {                     /* Map<string, int> as (Map string int) */
            put(pr, "(");
            pr->out(pr->ctx, n->text, n->len);
            print_list(pr, n->items, n->count, false, indent);
            put(pr, ")");
            return;
        }
        /* fall through */
    case N_FLOAT:
    case N_NAME:      pr->out(pr->ctx, n->text, n->len); return;
    default:          break;
    }
    put(pr, "(");
    put(pr, n->exported ? "export " : "");
    put(pr, n->external ? "external " : "");
    put(pr, kind_names[n->kind]);
    if (n->kind == N_UNARY || n->kind == N_BINARY || n->kind == N_ASSIGN || n->kind == N_FOR_OF) {
        const char *op = tk_tok_name(n->op);
        put(pr, " ");
        pr->out(pr->ctx, op + 1, strlen(op) - 2);       /* without its quotes */
    }
    if (n->text && n->kind != N_IMPORT) {
        put(pr, " ");
        pr->out(pr->ctx, n->text, n->len);
    }
    if (n->kind == N_IMPORT) {
        put(pr, " ");
        put_string(pr, n->text, n->len);
    }
    /* Then a, the lists, then b, c and d. An empty part of a for (;;)
     * shows as -, so the parts line up. */
    struct tk_node *const kids[4] = { n->a, n->b, n->c, n->d };
    for (int i = 0; i < 4; i++) {
        if (kids[i] || (n->kind == N_FOR && i < 3)) {
            put(pr, " ");
            if (kids[i])
                print_node(pr, kids[i], indent);
            else
                put(pr, "-");
        }
        if (i > 0)
            continue;
        if (n->kind == N_FUNCTION || n->kind == N_ARROW) {
            put(pr, " (");
            print_list(pr, n->items, n->count, false, indent);
            put(pr, " ) (");
            print_list(pr, n->more, n->more_count, false, indent);
            put(pr, " )");
        } else {
            print_list(pr, n->items, n->count, on_own_lines(n), indent + 1);
        }
    }
    if (on_own_lines(n) && n->count) {
        put(pr, "\n");
        for (int j = 0; j < indent; j++)
            put(pr, "  ");
    }
    put(pr, ")");
}

void tk_print_tree(const struct tk_node *n, void (*out)(void *ctx, const char *s, usize len), void *ctx)
{
    struct printer pr = { out, ctx };
    print_node(&pr, n, 0);
    put(&pr, "\n");
}
