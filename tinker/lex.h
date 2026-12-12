/* Reading Tinker text into tokens (docs/tinker-spec.md, step 3).
 *
 * The parser asks for one token at a time. Each token is a piece of the
 * text (start and length), never copied, with its line and column so
 * every message can point at it. Columns count characters, not bytes.
 *
 * Template strings are split up so their ${...} parts are ordinary
 * tokens: `Hi ${name}!` gives TK_TMPL_START "`Hi ${", the tokens of
 * `name`, then TK_TMPL_END "}!`". With more than one ${...}, the pieces
 * between are TK_TMPL_MID. One with no ${...} is a whole TK_TEMPLATE. */
#ifndef TINKER_LEX_H
#define TINKER_LEX_H

#include "types.h"

enum tk_tok {
    TK_END, TK_BAD, TK_NAME, TK_INT, TK_FLOAT, TK_STRING,
    TK_TEMPLATE, TK_TMPL_START, TK_TMPL_MID, TK_TMPL_END,

    /* Keywords (names that can't be used for anything else) */
    TK_LET, TK_CONST, TK_FUNCTION, TK_RETURN, TK_IF, TK_ELSE, TK_FOR,
    TK_WHILE, TK_BREAK, TK_CONTINUE, TK_SWITCH, TK_CASE, TK_DEFAULT,
    TK_TYPE, TK_IMPORT, TK_EXPORT, TK_TRY, TK_TRUE, TK_FALSE, TK_NONE,

    /* Punctuation */
    TK_LPAREN, TK_RPAREN, TK_LBRACE, TK_RBRACE, TK_LBRACKET, TK_RBRACKET,
    TK_SEMI, TK_COMMA, TK_COLON, TK_DOT, TK_DOTS, TK_BAR, TK_ARROW,
    TK_PLUS, TK_MINUS, TK_STAR, TK_SLASH, TK_PERCENT,
    TK_ASSIGN, TK_PLUS_PLUS, TK_MINUS_MINUS, TK_PLUS_EQ, TK_MINUS_EQ, TK_STAR_EQ, TK_SLASH_EQ, TK_PERCENT_EQ,
    TK_EQ, TK_NE, TK_LT, TK_LE, TK_GT, TK_GE, TK_AND, TK_OR, TK_NOT,
    /* Bits, on ints: & (and | is TK_BAR, as in types) ^ ~ << >> >>>, and
     * their = forms */
    TK_AMP, TK_CARET, TK_TILDE, TK_SHL, TK_SHR, TK_USHR,
    TK_AMP_EQ, TK_BAR_EQ, TK_CARET_EQ, TK_SHL_EQ, TK_SHR_EQ, TK_USHR_EQ,
    TK_QUESTION, TK_NONE_OR, TK_MAYBE_DOT,     /* ? ?? ?. */
    TK_COUNT
};

struct tk_token {
    enum tk_tok kind;
    const char *at;         /* in the text */
    usize len;
    u32 line, col;
    const char *bad;        /* TK_BAD: what's wrong, in words */
};

struct tk_lexer {
    const char *text, *end, *p;
    u32 line, col;
    /* Template strings being read: for each, how many { are open inside
     * its current ${...}. Grows as needed. */
    u32 *open;
    usize depth, room;
    bool out_of_memory;
};

void tk_lex_init(struct tk_lexer *lx, const char *text, usize len);
void tk_lex_free(struct tk_lexer *lx);
struct tk_token tk_lex_next(struct tk_lexer *lx);

/* How a token kind is written, for messages: "';'", "'while'", "a name". */
const char *tk_tok_name(enum tk_tok kind);

/* The operator inside one that sets: TK_PLUS for TK_PLUS_EQ, TK_SHL for
 * TK_SHL_EQ. Any other kind is given back as it is. */
enum tk_tok tk_plain_op(enum tk_tok kind);

#endif
