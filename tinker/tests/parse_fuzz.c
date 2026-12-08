/* parse_fuzz: Tinker's parser against damaged files, under the address
 * checker.
 *
 *   parse_fuzz ROUNDS SEED FILE...
 *
 * Each round takes one of the files and damages it a few times (cuts,
 * copies, and Tinker's own words and symbols dropped in at random), then
 * parses it as a program and as a library. Checks:
 *   - it finishes (a parse that never ends is stopped by the Makefile's
 *     time limit) and never crashes;
 *   - every message points inside the file;
 *   - with no messages, nothing the tree needs is missing (tree.h: "a
 *     child is NULL only where the file had a mistake").
 * Then the tree is printed, to exercise that too. */

#include "parse.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static u64 seed;

static u64 next_random(void)
{
    seed ^= seed << 13;
    seed ^= seed >> 7;
    seed ^= seed << 17;
    return seed;
}

static usize below(usize n)
{
    return n ? (usize)(next_random() % n) : 0;
}

static const char *const words[] = {
    "let ", "const ", "function ", "return ", "if ", "else ", "for ", "of ", "while ",
    "break", "continue", "switch ", "case ", "default", "type ", "import ", "from ",
    "export ", "try ", "true", "false", "none", "x", "f(", "(", ")", "{", "}", "[", "]",
    ";", ",", ":", ".", "...", "|", "=>", "+", "-", "*", "/", "%", "=", "+=", "==",
    "!=", "<", "<=", "&&", "||", "!", "\"", "\"s\"", "`", "`t ${", "${", "}`", "\\",
    "1", "1.5", "0x", "1e", "99999999999999999999", "//", "/*", "*/", "\n", "\xC3\xA9", "'",
};

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static char *damage(const char *text, usize len, usize *out_len)
{
    usize room = len * 3 + 256;
    char *b = malloc(room);
    memcpy(b, text, len);
    usize n = len, changes = 1 + below(6);
    for (usize c = 0; c < changes; c++) {
        usize at = below(n + 1);
        switch (below(3)) {
        case 0: {                                   /* cut a piece out */
            usize cut = below(n - at < 40 ? n - at + 1 : 40);
            memmove(b + at, b + at + cut, n - at - cut);
            n -= cut;
            break;
        }
        case 1: {                                   /* copy a piece elsewhere */
            usize from = below(n + 1), size = below(n - from < 40 ? n - from + 1 : 40);
            if (n + size > room)
                break;
            char piece[40];
            memcpy(piece, b + from, size);
            memmove(b + at + size, b + at, n - at);
            memcpy(b + at, piece, size);
            n += size;
            break;
        }
        default: {                                  /* drop in a word or symbol */
            const char *w = words[below(COUNT(words))];
            usize size = strlen(w);
            if (n + size > room)
                break;
            memmove(b + at + size, b + at, n - at);
            memcpy(b + at, w, size);
            n += size;
            break;
        }
        }
    }
    *out_len = n;
    return b;
}

static void discard(void *ctx, const char *s, usize len)
{
    (void)ctx;
    (void)s;
    (void)len;
}

/* With no messages, is everything the tree needs there? */
static bool whole(const struct tk_node *n)
{
    if (!n)
        return false;
    for (usize i = 0; i < n->count; i++)
        if (!whole(n->items[i]))
            return false;
    for (usize i = 0; i < n->more_count; i++)
        if (!whole(n->more[i]))
            return false;
    const struct tk_node *kids[4] = { n->a, n->b, n->c, n->d };
    for (int i = 0; i < 4; i++)
        if (kids[i] && !whole(kids[i]))
            return false;
    switch (n->kind) {
    case N_UNARY: case N_TRY: case N_SPREAD: case N_TYPE_LIST: case N_EXPR:
    case N_TYPEDEF: case N_FIELD:
        return n->a != NULL;
    case N_BINARY: case N_INDEX: case N_IF: case N_WHILE:
        return n->a && n->b;
    case N_CALL: case N_SWITCH:
        return n->a != NULL;
    case N_MEMBER:
        return n->a && n->text;
    case N_ASSIGN: case N_CASE:
        return n->b != NULL;
    case N_FOR:
        return n->d != NULL;
    case N_FOR_OF:
        return n->a && n->d && n->text;
    case N_FUNCTION:
        return n->b && n->text;
    case N_VAR: case N_IMPORT: case N_NAME: case N_TYPE_NAME: case N_FLOAT:
        return n->text != NULL;
    default:
        return true;
    }
}

static int check(const char *what, const char *text, usize len, bool library)
{
    struct tk_parse *ps = tk_parse(text, len, library);
    if (!ps) {
        printf("%s: out of memory\n", what);
        return 1;
    }
    u32 lines = 1;
    for (usize i = 0; i < len; i++)
        lines += text[i] == '\n';
    for (usize i = 0; i < ps->error_count; i++) {
        if (ps->errors[i].line < 1 || ps->errors[i].line > lines || ps->errors[i].col < 1 || !ps->errors[i].text[0]) {
            printf("%s: message %zu points outside the file: line %u, column %u: %s\n", what, i,
                   ps->errors[i].line, ps->errors[i].col, ps->errors[i].text);
            return 1;
        }
    }
    if (!ps->error_count && !whole(ps->program)) {
        printf("%s: no messages, but the tree has a gap\n", what);
        return 1;
    }
    tk_print_tree(ps->program, discard, NULL);
    tk_parse_free(ps);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 4) {
        fprintf(stderr, "usage: parse_fuzz ROUNDS SEED FILE...\n");
        return 2;
    }
    long rounds = strtol(argv[1], NULL, 10);
    seed = (u64)strtoull(argv[2], NULL, 10) * 2654435761u + 1;
    int files = argc - 3;
    char **texts = calloc((usize)files, sizeof(*texts));
    usize *lens = calloc((usize)files, sizeof(*lens));
    for (int i = 0; i < files; i++) {
        FILE *f = fopen(argv[i + 3], "rb");
        if (!f) {
            perror(argv[i + 3]);
            return 2;
        }
        fseek(f, 0, SEEK_END);
        lens[i] = (usize)ftell(f);
        fseek(f, 0, SEEK_SET);
        texts[i] = malloc(lens[i] + 1);
        if (fread(texts[i], 1, lens[i], f) != lens[i])
            return 2;
        fclose(f);
    }
    usize clean = 0;
    for (long r = 0; r < rounds; r++) {
        int which = (int)below((usize)files);
        usize len;
        char *text = damage(texts[which], lens[which], &len);
        char what[64];
        snprintf(what, sizeof(what), "round %ld (from %s)", r, argv[which + 3]);
        if (check(what, text, len, false) || check(what, text, len, true)) {
            FILE *f = fopen("parse_fuzz_failed.tnkr", "wb");
            fwrite(text, 1, len, f);
            fclose(f);
            printf("The damaged file is in parse_fuzz_failed.tnkr\n");
            return 1;
        }
        struct tk_parse *ps = tk_parse(text, len, false);
        clean += ps && !ps->error_count;
        tk_parse_free(ps);
        free(text);
    }
    printf("parse_fuzz: %ld damaged files, none crashed or hung, every message in its file "
           "(%zu still read cleanly, with whole trees)\n", rounds, clean);
    for (int i = 0; i < files; i++)
        free(texts[i]);
    free(texts);
    free(lens);
    return 0;
}
