/* tkparse: Tinker's parser from the command line on the Mac, for tests.
 *
 *   tkparse [-lib] [-tree] FILE...
 *
 * Reads each file as a program (or a library, with -lib), prints each
 * mistake as GS/OS's tinker does ("Notes, line 3, column 9: ..."), and
 * with -tree the tree. Exits 1 if there was a mistake.
 *
 * With -deep N it reads a made-up file nested N levels deep instead
 * (calls inside calls, the deepest kind, then { }), to check TK_MAX_DEPTH. */

#include "parse.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void out(void *ctx, const char *s, usize len)
{
    fwrite(s, 1, len, ctx);
}

static int check(const char *name, const char *text, usize len, bool library, bool tree)
{
    struct tk_parse *ps = tk_parse(text, len, library);
    if (!ps) {
        printf("%s: out of memory\n", name);
        return 1;
    }
    for (usize i = 0; i < ps->error_count; i++)
        printf("%s, line %u, column %u: %s\n", name, ps->errors[i].line, ps->errors[i].col, ps->errors[i].text);
    if (tree)
        tk_print_tree(ps->program, out, stdout);
    int status = ps->error_count ? 1 : 0;
    tk_parse_free(ps);
    return status;
}

static int deep(long levels)
{
    /* f(f(f( ... 1 ... ))); then { { { ... } } }. */
    usize n = (usize)levels;
    char *text = malloc(n * 5 + 64), *p = text;
    p += sprintf(p, "let x = ");
    for (usize i = 0; i < n; i++, p += 2)
        memcpy(p, "f(", 2);
    *p++ = '1';
    memset(p, ')', n);
    p += n;
    p += sprintf(p, ";\n");
    memset(p, '{', n);
    p += n;
    memset(p, '}', n);
    p += n;
    struct tk_parse *ps = tk_parse(text, (usize)(p - text), false);
    printf("%ld levels: %zu errors\n", levels, ps ? ps->error_count : 0);
    if (ps && ps->error_count)
        printf("  %s\n", ps->errors[0].text);
    tk_parse_free(ps);
    free(text);
    return 0;
}

int main(int argc, char **argv)
{
    bool library = false, tree = false;
    int status = 0, i = 1;
    for (; i < argc && argv[i][0] == '-'; i++) {
        if (strcmp(argv[i], "-lib") == 0)
            library = true;
        else if (strcmp(argv[i], "-tree") == 0)
            tree = true;
        else if (strcmp(argv[i], "-deep") == 0 && i + 1 < argc)
            return deep(strtol(argv[i + 1], NULL, 10));
        else
            break;
    }
    if (i == argc) {
        fprintf(stderr, "usage: tkparse [-lib] [-tree] FILE...\n");
        return 2;
    }
    for (; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb");
        if (!f) {
            perror(argv[i]);
            return 2;
        }
        fseek(f, 0, SEEK_END);
        long len = ftell(f);
        fseek(f, 0, SEEK_SET);
        char *text = malloc(len ? (usize)len : 1);
        if (fread(text, 1, (usize)len, f) != (usize)len) {
            perror(argv[i]);
            return 2;
        }
        fclose(f);
        const char *name = strrchr(argv[i], '/') ? strrchr(argv[i], '/') + 1 : argv[i];
        char *base = strdup(name), *dot = strrchr(base, '.');
        if (dot)
            *dot = '\0';
        status |= check(base, text, (usize)len, library, tree);
        free(base);
        free(text);
    }
    return status;
}
