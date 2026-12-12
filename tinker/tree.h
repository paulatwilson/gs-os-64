/* The tree a Tinker file is read into (docs/tinker-spec.md, step 3).
 *
 * Every part of the program is a tk_node. Which fields a node uses
 * depends on its kind, listed below. A child is NULL only where the file
 * had a mistake, which is then in the parse's errors. All of a tree's
 * memory comes from one arena and is freed together. */
#ifndef TINKER_TREE_H
#define TINKER_TREE_H

#include "lex.h"

enum tk_node_kind {
    /* Values */
    N_INT,          /* value; up to 2^63, so -9223372036854775808 can be written */
    N_FLOAT,        /* text, as written; value: its bits, read exactly by the checker */
    N_STRING,       /* text, escapes read (len bytes, may hold a zero byte) */
    N_TEMPLATE,     /* items: N_STRING pieces and the ${...} values between, in order */
    N_TRUE, N_FALSE, N_NONE,
    N_NAME,         /* text */
    N_LIST,         /* items: the values, and N_SPREAD (a: a list) */
    N_RECORD,       /* items: N_FIELD (text, a: value) and N_SPREAD (a) */
    N_FIELD, N_SPREAD,
    N_UNARY,        /* op (TK_NOT, TK_MINUS), a */
    N_BINARY,       /* op, a, b */
    N_TRY,          /* a: the call whose error goes back to the caller */
    N_CALL,         /* a: what's called, items: the arguments */
    N_MEMBER,       /* a, text: the field's name; op TK_MAYBE_DOT for a?.name (none if a is) */
    N_CHOOSE,       /* a ? b : c */
    N_INDEX,        /* a, b: the index */
    N_ARROW,        /* items: N_VAR inputs (a: type or NULL), more: output type or none,
                       b: N_BLOCK. Its type (T_FUNCTION) is set by the checker */

    /* Types */
    N_TYPE_NAME,    /* text: int, float, string, a type's name...; items: its inputs, as in
                       Map<string, int> (none for most) */
    N_TYPE_LIST,    /* a: the type of each item (int[] is a list of int) */
    N_TYPE_RECORD,  /* items: N_FIELD (text, a: its type) */
    N_TYPE_UNION,   /* items: the choices (types, or N_STRING for "text") */
    N_TYPE_FUNCTION,/* items: N_VAR inputs (a: type), a: the output type (void for none) */

    /* Statements */
    N_LET, N_CONST, /* items: N_VAR (text, a: type or NULL), b: value or NULL */
    N_VAR,
    N_ASSIGN,       /* op (TK_ASSIGN, TK_PLUS_EQ...), items: what's assigned to, b: value;
                       text: "++" or "--" when written so (read as += 1 or -= 1) */
    N_EXPR,         /* a: a value worked out for what it does (a call) */
    N_BLOCK,        /* items: statements */
    N_IF,           /* a: condition, b: N_BLOCK, c: else (N_BLOCK, N_IF or NULL) */
    N_WHILE,        /* a: condition, b: N_BLOCK */
    N_FOR,          /* a: start (statement or NULL), b: condition or NULL,
                       c: step (statement or NULL), d: N_BLOCK */
    N_FOR_OF,       /* op (TK_LET or TK_CONST), text: the name, a: the list, d: N_BLOCK */
    N_SWITCH,       /* a: value, items: N_CASE */
    N_CASE,         /* items: the values (none for default), b: N_BLOCK */
    N_BREAK, N_CONTINUE,
    N_RETURN,       /* items: the values (none for a bare return) */

    /* The top of a file */
    N_FUNCTION,     /* text: name, items: N_VAR inputs, more: output types, b: N_BLOCK,
                       or NULL with external set: made in C, in a Tinkle file */
    N_TYPEDEF,      /* text: name, a: the type (NULL when made in C: external) */
    N_IMPORT,       /* items: N_NAME, text: where from */
    N_PROGRAM,      /* items: everything at the top, in order */
    N_KIND_COUNT
};

struct tk_type;

struct tk_node {
    enum tk_node_kind kind;
    enum tk_tok op;
    bool exported;              /* N_FUNCTION, N_TYPEDEF, N_CONST */
    bool external;              /* N_FUNCTION, N_TYPEDEF: made in C (written with ; for { } or = ...) */
    u32 line, col;
    const char *text;
    usize len;
    u64 value;
    struct tk_node *a, *b, *c, *d;
    struct tk_node **items;
    usize count;
    struct tk_node **more;
    usize more_count;
    /* Filled in by the checker (check.h): a value's type, and for an
     * N_NAME the N_VAR or N_FUNCTION it names. */
    struct tk_type *type;
    struct tk_node *decl;
    /* An N_VAR's function: the N_FUNCTION or N_ARROW it belongs to, or
     * NULL for loose code. Set by the checker. */
    struct tk_node *owner;
    /* An N_ARROW's: the function or arrow it's written in (NULL in loose
     * code), and the variables from around it that it sees (N_VARs), in
     * the order its value keeps their boxes. */
    struct tk_node *up;
    struct tk_node **captures;
    usize capture_count;
    /* An N_VAR seen by an arrow: kept in a box (runtime.h), shared with the
     * arrows that see it, so each sees it live. */
    bool boxed;
    /* Filled in when code is made (gen.h): an N_VAR's place, an offset in
     * its function's frame, or in the program's globals if global. */
    i64 slot;
    bool global;
};

/* Memory for a tree, freed all at once. */
struct tk_arena;
struct tk_arena *tk_arena_new(void);
void tk_arena_free(struct tk_arena *ar);
void *tk_alloc(struct tk_arena *ar, usize size);     /* zeroed; NULL if out of memory */

/* The tree as text, for tests and `tinker -tree`: one statement a line,
 * values written inside ( ), e.g. (let (var x) (binary + 1 2)). */
void tk_print_tree(const struct tk_node *n, void (*out)(void *ctx, const char *s, usize len), void *ctx);

#endif
