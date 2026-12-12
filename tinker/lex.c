/* Reading Tinker text into tokens: see lex.h. */

#include "lex.h"
#include <stdlib.h>
#include <string.h>

static const struct { const char *word; enum tk_tok kind; } keywords[] = {
    { "let", TK_LET }, { "const", TK_CONST }, { "function", TK_FUNCTION },
    { "return", TK_RETURN }, { "if", TK_IF }, { "else", TK_ELSE },
    { "for", TK_FOR }, { "while", TK_WHILE }, { "break", TK_BREAK },
    { "continue", TK_CONTINUE }, { "switch", TK_SWITCH }, { "case", TK_CASE },
    { "default", TK_DEFAULT }, { "type", TK_TYPE }, { "import", TK_IMPORT },
    { "export", TK_EXPORT }, { "try", TK_TRY }, { "true", TK_TRUE },
    { "false", TK_FALSE }, { "none", TK_NONE },
};

/* Punctuation, longest first so "<=" wins over "<". */
static const struct { const char *text; enum tk_tok kind; } puncts[] = {
    { ">>>=", TK_USHR_EQ }, { ">>>", TK_USHR }, { ">>=", TK_SHR_EQ }, { "<<=", TK_SHL_EQ },
    { "...", TK_DOTS }, { ">>", TK_SHR }, { "<<", TK_SHL }, { "&=", TK_AMP_EQ }, { "|=", TK_BAR_EQ },
    { "^=", TK_CARET_EQ }, { "=>", TK_ARROW }, { "==", TK_EQ }, { "!=", TK_NE },
    { "<=", TK_LE }, { ">=", TK_GE }, { "&&", TK_AND }, { "||", TK_OR },
    { "++", TK_PLUS_PLUS }, { "--", TK_MINUS_MINUS }, { "+=", TK_PLUS_EQ }, { "-=", TK_MINUS_EQ }, { "*=", TK_STAR_EQ },
    { "/=", TK_SLASH_EQ }, { "%=", TK_PERCENT_EQ }, { "??", TK_NONE_OR }, { "?.", TK_MAYBE_DOT },
    { "(", TK_LPAREN }, { ")", TK_RPAREN }, { "{", TK_LBRACE }, { "}", TK_RBRACE },
    { "[", TK_LBRACKET }, { "]", TK_RBRACKET }, { ";", TK_SEMI }, { ",", TK_COMMA },
    { ":", TK_COLON }, { ".", TK_DOT }, { "|", TK_BAR }, { "+", TK_PLUS },
    { "-", TK_MINUS }, { "*", TK_STAR }, { "/", TK_SLASH }, { "%", TK_PERCENT },
    { "=", TK_ASSIGN }, { "<", TK_LT }, { ">", TK_GT }, { "!", TK_NOT }, { "?", TK_QUESTION },
    { "&", TK_AMP }, { "^", TK_CARET }, { "~", TK_TILDE },
};

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

const char *tk_tok_name(enum tk_tok kind)
{
    static const char *const words[] = {
        [TK_END] = "the end of the file", [TK_BAD] = "something unreadable",
        [TK_NAME] = "a name", [TK_INT] = "a number", [TK_FLOAT] = "a number",
        [TK_STRING] = "a string", [TK_TEMPLATE] = "a template string",
        [TK_TMPL_START] = "a template string", [TK_TMPL_MID] = "'}'", [TK_TMPL_END] = "'}'",
    };
    static char quoted[TK_COUNT][16];
    if ((usize)kind < COUNT(words) && words[kind])
        return words[kind];
    if (!quoted[kind][0]) {
        const char *s = NULL;
        for (usize i = 0; i < COUNT(keywords) && !s; i++)
            if (keywords[i].kind == kind)
                s = keywords[i].word;
        for (usize i = 0; i < COUNT(puncts) && !s; i++)
            if (puncts[i].kind == kind)
                s = puncts[i].text;
        usize n = strlen(s);
        quoted[kind][0] = '\'';
        memcpy(quoted[kind] + 1, s, n);
        quoted[kind][n + 1] = '\'';
    }
    return quoted[kind];
}

enum tk_tok tk_plain_op(enum tk_tok kind)
{
    switch (kind) {
    case TK_PLUS_EQ:    return TK_PLUS;
    case TK_MINUS_EQ:   return TK_MINUS;
    case TK_STAR_EQ:    return TK_STAR;
    case TK_SLASH_EQ:   return TK_SLASH;
    case TK_PERCENT_EQ: return TK_PERCENT;
    case TK_AMP_EQ:     return TK_AMP;
    case TK_BAR_EQ:     return TK_BAR;
    case TK_CARET_EQ:   return TK_CARET;
    case TK_SHL_EQ:     return TK_SHL;
    case TK_SHR_EQ:     return TK_SHR;
    case TK_USHR_EQ:    return TK_USHR;
    default:            return kind;
    }
}

void tk_lex_init(struct tk_lexer *lx, const char *text, usize len)
{
    memset(lx, 0, sizeof(*lx));
    lx->text = lx->p = text;
    lx->end = text + len;
    lx->line = lx->col = 1;
}

void tk_lex_free(struct tk_lexer *lx)
{
    free(lx->open);
    lx->open = NULL;
    lx->depth = lx->room = 0;
}

static int peek(const struct tk_lexer *lx, usize ahead)
{
    return lx->p + ahead < lx->end ? (u8)lx->p[ahead] : -1;
}

/* Move on one byte, keeping the line and column. A column is a
 * character: UTF-8's continuation bytes don't count. */
static void step(struct tk_lexer *lx)
{
    if (*lx->p == '\n') {
        lx->line++;
        lx->col = 1;
    } else if (((u8)*lx->p & 0xC0) != 0x80) {
        lx->col++;
    }
    lx->p++;
}

static bool is_letter(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static bool is_digit(int c)  { return c >= '0' && c <= '9'; }
static bool is_hex(int c)    { return is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

/* Spaces and comments. False, with *why, for a comment never closed. */
static bool skip_space(struct tk_lexer *lx, const char **why)
{
    for (;;) {
        int c = peek(lx, 0);
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            step(lx);
        } else if (c == '/' && peek(lx, 1) == '/') {
            while (lx->p < lx->end && *lx->p != '\n')
                step(lx);
        } else if (c == '/' && peek(lx, 1) == '*') {
            step(lx);
            step(lx);
            while (!(peek(lx, 0) == '*' && peek(lx, 1) == '/')) {
                if (lx->p >= lx->end) {
                    *why = "this comment is never closed with */";
                    return false;
                }
                step(lx);
            }
            step(lx);
            step(lx);
        } else {
            return true;
        }
    }
}

/* After a bad escape: the rest of the string, so the next mistake found
 * is a real one, not this string's end read as code. */
static const char *skip_string(struct tk_lexer *lx, int quote, const char *why)
{
    for (int c = peek(lx, 0); c > 0 && c != quote && !(c == '\n' && quote == '"'); c = peek(lx, 0)) {
        step(lx);
        if (c == '\\' && peek(lx, 0) > 0)
            step(lx);
    }
    if (peek(lx, 0) == quote)
        step(lx);
    return why;
}

/* The body of a string or template, up to its closing quote, or (in a
 * template) up to ${. Escapes are only checked here; parse.c reads them. */
static const char *read_quoted(struct tk_lexer *lx, int quote, bool *opens)
{
    *opens = false;
    for (;;) {
        int c = peek(lx, 0);
        if (c < 0 || (c == '\n' && quote == '"'))
            return quote == '"' ? "this string isn't closed on its line" : "this template string is never closed";
        if (c == quote) {
            step(lx);
            return NULL;
        }
        if (quote == '`' && c == '$' && peek(lx, 1) == '{') {
            step(lx);
            step(lx);
            *opens = true;
            return NULL;
        }
        if (c == '\\') {
            step(lx);
            int e = peek(lx, 0);
            if (e == 'u') {
                /* \u{F814}: a character by its Unicode number, as in
                 * JavaScript (1 to 6 hex digits, at most 10FFFF, and not
                 * one of the halves UTF-16 pairs up). */
                step(lx);
                if (peek(lx, 0) != '{')
                    return skip_string(lx, quote, "\\u needs its number in { }, as in \\u{F814}");
                step(lx);
                u32 v = 0;
                int digits = 0;
                while (is_hex(peek(lx, 0))) {
                    int h = peek(lx, 0);
                    v = v * 16 + (u32)(h <= '9' ? h - '0' : (h | 0x20) - 'a' + 10);
                    if (++digits > 6)
                        return skip_string(lx, quote, "\\u{ } takes at most 6 hex digits");
                    step(lx);
                }
                if (digits == 0 || peek(lx, 0) != '}')
                    return skip_string(lx, quote, "\\u{ } needs hex digits and a closing }, as in \\u{F814}");
                if (v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF))
                    return skip_string(lx, quote, "\\u{ } is past Unicode's last character (10FFFF), or one of the halves UTF-16 pairs up (D800 to DFFF)");
                e = '}';
            } else if (e <= 0 || !strchr("nrt0\\\"'`${", e))
                return skip_string(lx, quote, "unknown escape: use \\n, \\r, \\t, \\0, \\\\, \\\", \\', \\`, \\$, \\{ or \\u{...}");
        }
        step(lx);
    }
}

static const char *read_number(struct tk_lexer *lx, enum tk_tok *kind)
{
    *kind = TK_INT;
    if (peek(lx, 0) == '0' && (peek(lx, 1) == 'x' || peek(lx, 1) == 'X')) {
        step(lx);
        step(lx);
        if (!is_hex(peek(lx, 0)))
            return "0x needs hex digits after it";
        while (is_hex(peek(lx, 0)))
            step(lx);
    } else {
        while (is_digit(peek(lx, 0)))
            step(lx);
        if (peek(lx, 0) == '.' && is_digit(peek(lx, 1))) {
            *kind = TK_FLOAT;
            step(lx);
            while (is_digit(peek(lx, 0)))
                step(lx);
        }
        if (peek(lx, 0) == 'e' || peek(lx, 0) == 'E') {
            *kind = TK_FLOAT;
            step(lx);
            if (peek(lx, 0) == '+' || peek(lx, 0) == '-')
                step(lx);
            if (!is_digit(peek(lx, 0)))
                return "an exponent needs digits, as in 1.5e3";
            while (is_digit(peek(lx, 0)))
                step(lx);
        }
    }
    if (is_letter(peek(lx, 0)) || is_digit(peek(lx, 0)))
        return "a number can't run straight into letters";
    return NULL;
}

/* Note a { or } inside a template's ${...}. Returns true if this } ends
 * the ${...}, so the template's text carries on. */
static bool brace(struct tk_lexer *lx, bool open)
{
    if (!lx->depth)
        return false;
    u32 *n = &lx->open[lx->depth - 1];
    if (open) {
        (*n)++;
        return false;
    }
    if (*n) {
        (*n)--;
        return false;
    }
    return true;
}

static bool push_template(struct tk_lexer *lx)
{
    if (lx->depth == lx->room) {
        usize n = lx->room ? lx->room * 2 : 8;
        u32 *p = realloc(lx->open, n * sizeof(*p));
        if (!p) {
            lx->out_of_memory = true;
            return false;
        }
        lx->open = p;
        lx->room = n;
    }
    lx->open[lx->depth++] = 0;
    return true;
}

struct tk_token tk_lex_next(struct tk_lexer *lx)
{
    struct tk_token t = { TK_BAD, lx->p, 0, lx->line, lx->col, NULL };
    const char *why = NULL;
    if (!skip_space(lx, &why)) {
        t.bad = why;
        t.len = (usize)(lx->p - t.at);
        return t;
    }
    t.at = lx->p;
    t.line = lx->line;
    t.col = lx->col;
    int c = peek(lx, 0);
    bool opens;
    if (c < 0) {
        t.kind = lx->depth ? TK_BAD : TK_END;
        t.bad = lx->depth ? "this template string's ${ is never closed with }" : NULL;
        lx->depth = 0;          /* said once; then it's the end */
    } else if (is_letter(c)) {
        while (is_letter(peek(lx, 0)) || is_digit(peek(lx, 0)))
            step(lx);
        t.kind = TK_NAME;
        for (usize i = 0; i < COUNT(keywords); i++)
            if (strlen(keywords[i].word) == (usize)(lx->p - t.at) &&
                memcmp(keywords[i].word, t.at, (usize)(lx->p - t.at)) == 0)
                t.kind = keywords[i].kind;
    } else if (is_digit(c)) {
        enum tk_tok kind;
        t.bad = read_number(lx, &kind);
        t.kind = t.bad ? TK_BAD : kind;
    } else if (c == '"') {
        step(lx);
        t.bad = read_quoted(lx, '"', &opens);
        t.kind = t.bad ? TK_BAD : TK_STRING;
    } else if (c == '`' || (c == '}' && brace(lx, false))) {
        bool starts = c == '`';
        step(lx);
        t.bad = read_quoted(lx, '`', &opens);
        if (t.bad)
            t.kind = TK_BAD;
        else if (starts)
            t.kind = opens ? (push_template(lx) ? TK_TMPL_START : TK_BAD) : TK_TEMPLATE;
        else
            t.kind = opens ? TK_TMPL_MID : (lx->depth--, TK_TMPL_END);
        if (lx->out_of_memory)
            t.bad = "out of memory";
    } else {
        for (usize i = 0; i < COUNT(puncts); i++) {
            usize n = strlen(puncts[i].text);
            if ((usize)(lx->end - lx->p) >= n && memcmp(puncts[i].text, lx->p, n) == 0 &&
                /* ?. before a digit is ? and a decimal, as in JavaScript: a ?.5 : 1 */
                !(puncts[i].kind == TK_MAYBE_DOT && (usize)(lx->end - lx->p) > 2 && lx->p[2] >= '0' && lx->p[2] <= '9')) {
                t.kind = puncts[i].kind;
                for (usize j = 0; j < n; j++)
                    step(lx);
                break;
            }
        }
        if (t.kind == TK_LBRACE)
            brace(lx, true);
        if (t.kind == TK_BAD) {
            t.bad = c == '\'' ? "strings use double quotes, as in \"Hello\"" : "Tinker doesn't use this character";
            do
                step(lx);
            while (lx->p < lx->end && ((u8)*lx->p & 0xC0) == 0x80);
        }
    }
    t.len = (usize)(lx->p - t.at);
    return t;
}
