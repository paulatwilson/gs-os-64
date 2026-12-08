/* tkcheck: Tinker's checker from the command line on the Mac, for tests.
 *
 *   tkcheck -builtin FILE [-lib FOLDER]... [-types] FILE
 *
 * Checks a program (.tnkr) or Tinkle file (.tnkl), with FILE as the
 * built-in Tinkle file. An import "Player" is looked for as Player.tnkl
 * in the importing file's own folder, then in each -lib folder in turn,
 * as GS/OS looks in Home/Libraries then /Libraries. Prints each mistake
 * as GS/OS's tinker does, and with -types the type of every name a let,
 * const, input or for sets, a line each. Exits 1 if there was a mistake. */

#define _DEFAULT_SOURCE
#include "check.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_LIBS 8

struct finder {
    const char *libs[MAX_LIBS];
    int lib_count;
    char *last;                 /* the text handed over last, freed on the next call */
    char path[4096], folder[4096], name[256];
};

static char *read_all(const char *path, usize *len)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = malloc(n > 0 ? (usize)n : 1);
    if (text && fread(text, 1, (usize)n, f) != (usize)n) {
        free(text);
        text = NULL;
    }
    fclose(f);
    *len = (usize)n;
    return text;
}

/* Fill in a source from a path: its name without folder or ending. */
static bool source(struct finder *fd, const char *path, struct tk_source *src)
{
    usize len;
    char *text = read_all(path, &len);
    if (!text)
        return false;
    free(fd->last);
    fd->last = text;
    /* Its key is its real path, so two spellings are the same file. */
    if (!realpath(path, fd->path))
        snprintf(fd->path, sizeof(fd->path), "%s", path);
    snprintf(fd->folder, sizeof(fd->folder), "%s", path);
    char *slash = strrchr(fd->folder, '/');
    if (slash)
        *slash = '\0';
    else
        snprintf(fd->folder, sizeof(fd->folder), ".");
    const char *base = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
    snprintf(fd->name, sizeof(fd->name), "%s", base);
    char *dot = strrchr(fd->name, '.');
    bool library = dot && strcmp(dot, ".tnkl") == 0;
    if (dot)
        *dot = '\0';
    *src = (struct tk_source){ fd->name, fd->path, fd->folder, text, len, library };
    return true;
}

static const char *find(void *ctx, const char *folder, const char *name, struct tk_source *src)
{
    struct finder *fd = ctx;
    char path[4096];
    for (int i = -1; i < fd->lib_count; i++) {
        for (int e = 0; e < 2; e++) {
            snprintf(path, sizeof(path), "%s/%s.%s", i < 0 ? folder : fd->libs[i], name, e ? "tnkr" : "tnkl");
            if (source(fd, path, src))
                return NULL;
        }
    }
    static char why[512];
    snprintf(why, sizeof(why), "can't find the Tinkle file %s (looked in its own folder and the libraries)", name);
    return why;
}

static void list_types(const struct tk_node *n, int depth)
{
    if (!n || depth > 200)
        return;
    char buf[256];
    if ((n->kind == N_LET || n->kind == N_CONST || n->kind == N_FUNCTION) && n->count) {
        for (usize i = 0; i < n->count; i++) {
            const struct tk_node *v = n->items[i];
            tk_type_name(v->type, buf, sizeof(buf));
            printf("line %u: %.*s: %s\n", v->line, (int)v->len, v->text, buf);
        }
    }
    if (n->kind == N_FOR_OF && n->decl) {
        tk_type_name(n->decl->type, buf, sizeof(buf));
        printf("line %u: %.*s: %s\n", n->line, (int)n->len, n->text, buf);
    }
    const struct tk_node *kids[4] = { n->a, n->b, n->c, n->d };
    for (int i = 0; i < 4; i++)
        if (n->kind != N_LET && n->kind != N_CONST)
            list_types(kids[i], depth + 1);
    if (n->kind == N_LET || n->kind == N_CONST)
        list_types(n->b, depth + 1);
    for (usize i = 0; i < n->count && n->kind != N_LET && n->kind != N_CONST && n->kind != N_FUNCTION; i++)
        list_types(n->items[i], depth + 1);
}

int main(int argc, char **argv)
{
    struct finder fd = { 0 };
    const char *builtin = NULL, *file = NULL;
    bool types = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-builtin") == 0 && i + 1 < argc)
            builtin = argv[++i];
        else if (strcmp(argv[i], "-lib") == 0 && i + 1 < argc && fd.lib_count < MAX_LIBS)
            fd.libs[fd.lib_count++] = argv[++i];
        else if (strcmp(argv[i], "-types") == 0)
            types = true;
        else
            file = argv[i];
    }
    if (!builtin || !file) {
        fprintf(stderr, "usage: tkcheck -builtin FILE [-lib FOLDER]... [-types] FILE\n");
        return 2;
    }
    struct tk_source bsrc, psrc;
    struct finder bfd = { 0 };
    if (!source(&bfd, builtin, &bsrc) || !source(&fd, file, &psrc)) {
        perror(builtin);
        return 2;
    }
    /* The program's own copy: the finder reuses its buffers. */
    struct tk_source prog = psrc;
    char name[256], key[4096], folder[4096];
    snprintf(name, sizeof(name), "%s", psrc.name);
    snprintf(key, sizeof(key), "%s", psrc.key);
    snprintf(folder, sizeof(folder), "%s", psrc.folder);
    prog.name = name;
    prog.key = key;
    prog.folder = folder;
    char *text = fd.last;
    fd.last = NULL;
    struct tk_check *c = tk_check(&prog, &bsrc, find, &fd);
    if (!c) {
        printf("out of memory\n");
        return 1;
    }
    for (usize i = 0; i < c->error_count; i++)
        printf("%s, line %u, column %u: %s\n", c->errors[i].file, c->errors[i].line, c->errors[i].col, c->errors[i].text);
    if (types && c->program)
        for (usize i = 0; i < c->program->count; i++)
            list_types(c->program->items[i], 0);
    int status = c->error_count ? 1 : 0;
    tk_check_free(c);
    free(text);
    free(fd.last);
    free(bfd.last);
    return status;
}
