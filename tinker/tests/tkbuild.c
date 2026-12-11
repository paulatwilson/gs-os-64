/* tkbuild: the whole of Tinker on the Mac, for tests: check a program,
 * make its code, and link it with crt0, libtinker and libgs into a GS/OS
 * program file.
 *
 *   tkbuild [-debug] -builtin FILE -libs FOLDER [-lib FOLDER]... -o PROGRAM FILE
 *
 * -libs is where crt0, libtinker and libgs are (build/tinker-libs, made
 * by make); -lib as for tkcheck. Prints mistakes as GS/OS's tinker does.
 * The program can then go on a test disk with mkvol app. */

#define _DEFAULT_SOURCE
#include "gen.h"
#include "libraries.h"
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

static bool add_lib(struct linker *lk, const char *folder, const char *name, bool archive, char **keep)
{
    char path[4096];
    usize len;
    snprintf(path, sizeof(path), "%s/%s", folder, name);
    *keep = read_all(path, &len);
    if (!*keep) {
        perror(path);
        return false;
    }
    if (!(archive ? lk_add_archive(lk, name, (u8 *)*keep, len) : lk_add_object(lk, name, (u8 *)*keep, len))) {
        printf("%s\n", lk_error(lk));
        return false;
    }
    return true;
}

int main(int argc, char **argv)
{
    struct finder fd = { 0 };
    const char *builtin = NULL, *file = NULL, *libs = NULL, *out = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-builtin") == 0 && i + 1 < argc)
            builtin = argv[++i];
        else if (strcmp(argv[i], "-libs") == 0 && i + 1 < argc)
            libs = argv[++i];
        else if (strcmp(argv[i], "-debug") == 0)
            tk_gen_debug = true;            /* for Tinker Workshop's Debug (runtime/debug.c) */
        else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc)
            out = argv[++i];
        else if (strcmp(argv[i], "-lib") == 0 && i + 1 < argc && fd.lib_count < MAX_LIBS)
            fd.libs[fd.lib_count++] = argv[++i];
        else
            file = argv[i];
    }
    if (!builtin || !file || !libs || !out) {
        fprintf(stderr, "usage: tkbuild -builtin FILE -libs FOLDER [-lib FOLDER]... -o PROGRAM FILE\n");
        return 2;
    }
    struct tk_source bsrc, psrc;
    struct finder bfd = { 0 };
    if (!source(&bfd, builtin, &bsrc) || !source(&fd, file, &psrc)) {
        perror(file);
        return 2;
    }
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
    int status = 1;
    struct linker *lk = lk_new();
    char *files[TK_LIBRARY_COUNT] = { NULL };
    struct tk_gen *g = NULL;
    if (!c || !lk) {
        printf("out of memory\n");
        goto done;
    }
    for (usize i = 0; i < c->error_count; i++)
        printf("%s, line %u, column %u: %s\n", c->errors[i].file, c->errors[i].line, c->errors[i].col, c->errors[i].text);
    if (c->error_count)
        goto done;
    for (usize i = 0; i < TK_LIBRARY_COUNT; i++)
        if (!add_lib(lk, libs, tk_libraries[i].name, tk_libraries[i].archive, &files[i]))
            goto done;
    g = tk_gen(c, lk);
    if (!g) {
        printf("out of memory\n");
        goto done;
    }
    for (usize i = 0; i < g->error_count; i++)
        printf("%s, line %u, column %u: %s\n", g->errors[i].file, g->errors[i].line, g->errors[i].col, g->errors[i].text);
    if (g->error_count)
        goto done;
    usize len;
    u8 *program = lk_link(lk, "_start", &len);
    if (!program) {
        printf("%s\n", lk_error(lk));
        goto done;
    }
    FILE *f = fopen(out, "wb");
    if (!f || fwrite(program, 1, len, f) != len) {
        perror(out);
        free(program);
        goto done;
    }
    fclose(f);
    free(program);
    usize code, data, zero;
    lk_sizes(lk, &code, &data, &zero);
    printf("%s: made, code %zu bytes\n", name, code);
    status = 0;
done:
    tk_gen_free(g);
    tk_check_free(c);
    lk_free(lk);
    for (usize i = 0; i < TK_LIBRARY_COUNT; i++)
        free(files[i]);
    free(text);
    free(fd.last);
    free(bfd.last);
    return status;
}
