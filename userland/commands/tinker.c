/* tinker: GS/OS 64's own language (docs/tinker-spec.md).
 *
 * Built a step at a time, inside GS/OS itself (Paul's rule: the compiler
 * must work in GS/OS).
 *
 *   tinker [-tree | -list] [-debug] FILE
 *
 * reads a Tinker program (TNKR) and every Tinkle file (TNKL) it imports,
 * checks their types, makes its code and links it with crt0, Tinker's
 * runtime (libtinker) and libgs, all from this command's own package
 * (Libraries/), found with gs_my_package. The program goes into an APP
 * package in Home/Apps named after the file (Paul's choice), so typing
 * its name runs it; building again replaces the program and keeps the
 * package's id and any lines added to its package.info. A Tinkle file is
 * only checked. -tree also prints what was read. Tinker's built-in
 * functions are declared in Libraries/Tinker. -list gives each mistake
 * as one line a program can read (Tinker Workshop's Problems):
 *   problem<Tab>file<Tab>line<Tab>column<Tab>what's wrong
 * -debug builds it for debugging in Tinker Workshop: stop points,
 * stepping and values (runtime/debug.c). It's slower, so only the
 * Workshop's Debug asks for it.
 *
 * Its package.info (read by the Makefile):
 *   description = Tinker, GS/OS 64's own language (being built)
 */

#include "gs.h"
#include "gen.h"
#include "libraries.h"
#include "package.h"
#include <stdlib.h>
#include <string.h>

/* -list: mistakes as lines for a program to read, not a person. */
static bool listing;

static void problem(const char *file, unsigned line, unsigned col, const char *text)
{
    if (listing)
        printf("problem\t%s\t%u\t%u\t%s\n", file, line, col, text);
    else
        printf("%s, line %u, column %u: %s\n", file, line, col, text);
}

/* A whole file, read into memory from malloc. NULL and *err on failure. */
static u8 *read_file(const char *path, usize *len, int *err)
{
    struct gs_file_info info;
    if ((*err = gs_info(path, &info)) != GS_OK)
        return NULL;
    u8 *b = malloc(info.size ? (usize)info.size : 1);
    if (!b) {
        *err = GS_ERR_NO_MEMORY;
        return NULL;
    }
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0) {
        free(b);
        *err = fd;
        return NULL;
    }
    u64 got = 0;
    while (got < info.size) {
        i64 n = gs_read(fd, b + got, info.size - got);
        if (n <= 0) {
            gs_close(fd);
            free(b);
            *err = n < 0 ? (int)n : GS_ERR_IO;
            return NULL;
        }
        got += (u64)n;
    }
    gs_close(fd);
    *len = (usize)info.size;
    return b;
}

/* The tree as text, gathered up and written in one go. */
struct text {
    char *bytes;
    usize len, room;
    bool failed;
};

static void add_text(void *ctx, const char *s, usize len)
{
    struct text *t = ctx;
    if (t->len + len > t->room) {
        usize room = t->room ? t->room * 2 : 4096;
        while (room < t->len + len)
            room *= 2;
        char *b = realloc(t->bytes, room);
        if (!b) {
            t->failed = true;
            return;
        }
        t->bytes = b;
        t->room = room;
    }
    memcpy(t->bytes + t->len, s, len);
    t->len += len;
}

/* Finding Tinkle files for imports (Paul's choice): the importing
 * file's own folder, then Home/Libraries, then /Libraries on the
 * startup drive. A file is a Tinkle file by its type (TNKL), never its
 * name. Each is keyed by its real path, so two spellings are one file. */
struct finder {
    char home[GS_PATH_MAX], root[GS_PATH_MAX];
    char key[GS_PATH_MAX], folder[GS_PATH_MAX], name[256], why[GS_PATH_MAX + 128];
    char *text;                     /* the last file handed over */
};

/* The folder a path is in. */
static void folder_of(const char *path, char *out, usize size)
{
    snprintf(out, size, "%s", path);
    char *slash = strrchr(out, '/');
    if (slash && slash != out)
        *slash = '\0';
}

/* take() found a file of another type: not a GS/OS error, so positive. */
enum { WRONG_TYPE = 1 };

/* Read path into src. 0, GS_ERR_NOT_FOUND to look elsewhere, or a reason in fd->why. */
static int take(struct finder *fd, const char *path, struct tk_source *src)
{
    struct gs_file_info info;
    int err = gs_info(path, &info);
    if (err == GS_ERR_NOT_FOUND)
        return err;
    if (!err && strcmp(info.type, "TNKL") != 0 && strcmp(info.type, "TNKR") != 0) {
        snprintf(fd->why, sizeof(fd->why), "%s is a %s file, not a Tinkle file (TNKL)", path, info.type);
        return WRONG_TYPE;
    }
    usize len = 0;
    char *text = err ? NULL : (char *)read_file(path, &len, &err);
    if (!text) {
        snprintf(fd->why, sizeof(fd->why), "can't read %s: %s", path, gs_error_about(path, err));
        return err;
    }
    free(fd->text);
    fd->text = text;
    if (gs_real_path(path, fd->key, sizeof(fd->key)) != GS_OK)
        snprintf(fd->key, sizeof(fd->key), "%s", path);
    folder_of(fd->key, fd->folder, sizeof(fd->folder));
    snprintf(fd->name, sizeof(fd->name), "%s", info.name);
    *src = (struct tk_source){ fd->name, fd->key, fd->folder, text, len, strcmp(info.type, "TNKL") == 0 };
    return GS_OK;
}

static const char *find(void *ctx, const char *folder, const char *name, struct tk_source *src)
{
    struct finder *fd = ctx;
    const char *places[3] = { folder, fd->home, fd->root };
    char path[GS_PATH_MAX];
    for (int i = 0; i < 3; i++) {
        if (!places[i][0])
            continue;
        snprintf(path, sizeof(path), "%s%s%s", places[i], i ? "/Libraries/" : "/", name);
        int err = take(fd, path, src);
        if (err == GS_OK)
            return NULL;
        if (err != GS_ERR_NOT_FOUND)
            return fd->why;
    }
    snprintf(fd->why, sizeof(fd->why), "can't find the Tinkle file %s (looked in %s, Home/Libraries and /Libraries)",
             name, folder);
    return fd->why;
}

/* The libraries every Tinker program is linked with (libraries.h), from
 * this command's own package. Kept in files[] until the link is done (the
 * linker reads them where they are). */
static bool add_libraries(struct linker *lk, const char *package, u8 *files[TK_LIBRARY_COUNT])
{
    const struct tk_library *libs = tk_libraries;
    char path[GS_PATH_MAX];
    for (usize i = 0; i < TK_LIBRARY_COUNT; i++) {
        usize len;
        int err;
        snprintf(path, sizeof(path), "%s/Libraries/%s", package, libs[i].name);
        files[i] = read_file(path, &len, &err);
        if (!files[i]) {
            printf("tinker: can't read %s: %s\n", path, gs_error_about(path, err));
            return false;
        }
        bool ok = libs[i].archive ? lk_add_archive(lk, path, files[i], len) : lk_add_object(lk, path, files[i], len);
        if (!ok) {
            printf("tinker: %s\n", lk_error(lk));
            return false;
        }
    }
    return true;
}

/* Make the checked program's code, link it, and put it in its package. */
static int build(struct tk_check *c, const char *package, const char *name, u64 start)
{
    struct linker *lk = lk_new();
    u8 *files[TK_LIBRARY_COUNT] = { NULL };
    struct tk_gen *g = NULL;
    u8 *program = NULL;
    int status = 1;
    if (!lk) {
        printf("tinker: out of memory\n");
        return 1;
    }
    if (!add_libraries(lk, package, files))
        goto done;
    g = tk_gen(c, lk);
    if (!g) {
        printf("tinker: out of memory making code\n");
        goto done;
    }
    for (usize i = 0; i < g->error_count; i++)
        problem(g->errors[i].file, g->errors[i].line, g->errors[i].col, g->errors[i].text);
    if (g->error_count) {
        printf("Not built: %lu thing%s Tinker can't make yet.\n", (unsigned long)g->error_count,
               g->error_count == 1 ? "" : "s");
        goto done;
    }
    usize len;
    program = lk_link(lk, "_start", &len);
    if (!program) {
        printf("tinker: %s\n", lk_error(lk));
        goto done;
    }
    char home[GS_PATH_MAX], app[GS_PATH_MAX];
    gs_get_home(home, sizeof(home));
    snprintf(app, sizeof(app), "%s/Apps/%s", home, name);
    int err = gs_make_package(app, program, len);
    if (err == GS_ERR_EXISTS) {
        printf("tinker: %s is in the way: it isn't an app, so it's left alone\n", app);
        goto done;
    } else if (err) {
        printf("tinker: can't make %s: %s\n", app, gs_error_about(app, err));
        goto done;
    }
    usize code, data, zero;
    lk_sizes(lk, &code, &data, &zero);
    printf("Built %s in %lu ms: Home/Apps/%s (code %lu bytes). Type %s to run it.\n", name,
           (unsigned long)(gs_uptime() - start), name, (unsigned long)code, name);
    status = 0;
done:
    free(program);
    tk_gen_free(g);
    lk_free(lk);
    for (usize i = 0; i < TK_LIBRARY_COUNT; i++)
        free(files[i]);
    return status;
}

/* Read, check and build a Tinker file, listing its mistakes: 1 if there were any. */
static int read_tinker(const char *path, bool tree)
{
    struct finder *fd = calloc(1, sizeof(*fd));
    struct finder *bfd = calloc(1, sizeof(*bfd));
    char package[GS_PATH_MAX], builtin_path[GS_PATH_MAX];
    struct tk_source prog, builtin;
    int status = 1, err;
    if (!fd || !bfd) {
        printf("tinker: out of memory\n");
        goto done;
    }
    gs_get_home(fd->home, sizeof(fd->home));
    struct gs_volume_info vol;
    if (gs_volume(&vol) == GS_OK)
        snprintf(fd->root, sizeof(fd->root), "/%s", vol.name);
    if ((err = gs_my_package(package, sizeof(package))) != GS_OK) {
        printf("tinker: can't find my own package: %s\n", gs_error_text(err));
        goto done;
    }
    snprintf(builtin_path, sizeof(builtin_path), "%s/Libraries/Tinker", package);
    if (take(bfd, builtin_path, &builtin) != GS_OK) {
        printf("tinker: %s\n", bfd->why[0] ? bfd->why : "can't read the built-in Tinkle file");
        goto done;
    }
    err = take(fd, path, &prog);
    if (err) {
        if (err == WRONG_TYPE)
            printf("tinker: %s is not a Tinker program (TNKR) or Tinkle file (TNKL)\n", path);
        else
            printf("tinker: %s\n", err == GS_ERR_NOT_FOUND ? gs_error_about(path, err) : fd->why);
        goto done;
    }
    /* The program keeps its own copy: the finder reuses its buffers. */
    char name[256], key[GS_PATH_MAX], folder[GS_PATH_MAX];
    snprintf(name, sizeof(name), "%s", prog.name);
    snprintf(key, sizeof(key), "%s", prog.key);
    snprintf(folder, sizeof(folder), "%s", prog.folder);
    prog.name = name;
    prog.key = key;
    prog.folder = folder;
    char *text = fd->text;
    fd->text = NULL;

    u64 start = gs_uptime();
    struct tk_check *c = tk_check(&prog, &builtin, find, fd);
    if (!c) {
        printf("tinker: out of memory reading %s\n", name);
        goto done;
    }
    for (usize i = 0; i < c->error_count; i++)
        problem(c->errors[i].file, c->errors[i].line, c->errors[i].col, c->errors[i].text);
    if (tree && c->program) {
        struct text t = { 0 };
        tk_print_tree(c->program, add_text, &t);
        if (t.failed)
            printf("tinker: out of memory printing the tree\n");
        else
            gs_write(GS_STDOUT, t.bytes, t.len);
        free(t.bytes);
    }
    usize count = c->error_count;
    if (count)
        printf("%lu mistake%s.\n", (unsigned long)count, count == 1 ? "" : "s");
    else if (prog.library)
        printf("%s: no mistakes (a Tinkle file is used by programs, not run on its own).\n", name);
    else
        status = build(c, package, name, start);
    if (count || prog.library)
        status = count ? 1 : 0;
    tk_check_free(c);
    free(text);
done:
    if (fd)
        free(fd->text);
    if (bfd)
        free(bfd->text);
    free(fd);
    free(bfd);
    return status;
}

int main(int argc, char **argv)
{
    bool tree = false;
    int at = 1;
    for (; at < argc - 1 && argv[at][0] == '-'; at++) {
        if (strcmp(argv[at], "-tree") == 0 && !listing)
            tree = true;
        else if (strcmp(argv[at], "-list") == 0 && !tree)
            listing = true;
        else if (strcmp(argv[at], "-debug") == 0)
            tk_gen_debug = true;
        else
            break;
    }
    if (at == argc - 1 && argv[at][0] != '-')
        return read_tinker(argv[at], tree);
    printf("usage: tinker [-tree | -list] [-debug] FILE\n");
    return 1;
}
