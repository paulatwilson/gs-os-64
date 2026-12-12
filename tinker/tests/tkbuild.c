/* tkbuild: the whole of Tinker on the Mac, for tests: check a program,
 * make its code, and link it with crt0, libtinker and libgs into a GS/OS
 * program file.
 *
 *   tkbuild [-debug] -builtin FILE -libs FOLDER [-lib FOLDER]... -o PROGRAM FILE
 *   tkbuild [-debug] [-same | -minor | -major] -builtin FILE -libs FOLDER [-lib FOLDER]...
 *           [-info PACKAGE.INFO] -o PROGRAM -project FOLDER
 *
 * With -project it builds a Tinker project as GS/OS's tinker does
 * (docs/workshop-spec.md, "The project folder"): source/main.tnkr, with
 * imports also found in source/ (ship/ship), and project.info's version
 * moved on as tinker does (-same leaves it). -info writes the app's
 * package.info, for mkvol.
 *
 * -libs is where crt0, libtinker and libgs are (build/tinker-libs, made
 * by make); -lib as for tkcheck. Prints mistakes as GS/OS's tinker does.
 * The program can then go on a test disk with mkvol app.
 *
 *   tkbuild [-debug] -made -builtin FILE [-lib FOLDER]... (-project FOLDER | FILE)
 *
 * With -made it links nothing and writes no file: it prints the code
 * Tinker made, as it's handed to the linker (lk_made_lines), for tk's
 * code maker to be compared with, byte for byte (docs/tinker-spec.md,
 * "Tinker in Tinker"). A project's version stays as it is. */

#define _DEFAULT_SOURCE
#include "gen.h"
#include "libraries.h"
#include "project.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_LIBS 8

struct finder {
    const char *source;         /* the project's source folder, or NULL */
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
    for (int i = -2; i < fd->lib_count; i++) {
        const char *in = i == -2 ? folder : i == -1 ? fd->source : fd->libs[i];
        if (!in || (i == -1 && strcmp(in, folder) == 0))
            continue;
        for (int e = 0; e < 2; e++) {
            snprintf(path, sizeof(path), "%s/%s.%s", in, name, e ? "tnkr" : "tnkl");
            if (source(fd, path, src))
                return NULL;
        }
    }
    static char why[512];
    snprintf(why, sizeof(why), "can't find the Tinkle file %s (looked in its own folder and the libraries)", name);
    return why;
}

static bool write_all(const char *path, const char *text, usize len)
{
    FILE *f = fopen(path, "wb");
    bool ok = f && fwrite(text, 1, len, f) == len;
    if (f && fclose(f) != 0)
        ok = false;
    if (!ok)
        perror(path);
    return ok;
}

static void print_line(void *ctx, const char *line)
{
    (void)ctx;
    printf("%s\n", line);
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
    const char *builtin = NULL, *file = NULL, *libs = NULL, *out = NULL, *project = NULL, *info_out = NULL;
    enum tk_bump bump = TK_BUMP_BUILD;
    bool made = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-builtin") == 0 && i + 1 < argc)
            builtin = argv[++i];
        else if (strcmp(argv[i], "-libs") == 0 && i + 1 < argc)
            libs = argv[++i];
        else if (strcmp(argv[i], "-debug") == 0)
            tk_gen_debug = true;            /* for Tinker Workshop's Debug (runtime/debug.c) */
        else if (strcmp(argv[i], "-project") == 0 && i + 1 < argc)
            project = argv[++i];
        else if (strcmp(argv[i], "-info") == 0 && i + 1 < argc)
            info_out = argv[++i];
        else if (strcmp(argv[i], "-made") == 0)
            made = true;
        else if (strcmp(argv[i], "-same") == 0)
            bump = TK_BUMP_NONE;
        else if (strcmp(argv[i], "-minor") == 0)
            bump = TK_BUMP_MINOR;
        else if (strcmp(argv[i], "-major") == 0)
            bump = TK_BUMP_MAJOR;
        else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc)
            out = argv[++i];
        else if (strcmp(argv[i], "-lib") == 0 && i + 1 < argc && fd.lib_count < MAX_LIBS)
            fd.libs[fd.lib_count++] = argv[++i];
        else
            file = argv[i];
    }
    /* A project: its project.info, and source/main.tnkr as the file. */
    static char main_path[4096], source_path[4096], info_path[4096];
    static struct tk_project proj;
    char *info_text = NULL;
    usize info_len = 0;
    if (project) {
        char why[160];
        snprintf(info_path, sizeof(info_path), "%s/" TK_PROJECT_INFO, project);
        snprintf(source_path, sizeof(source_path), "%s/" TK_PROJECT_SOURCE, project);
        snprintf(main_path, sizeof(main_path), "%s/" TK_PROJECT_MAIN ".tnkr", source_path);
        info_text = read_all(info_path, &info_len);
        if (!info_text) {
            perror(info_path);
            return 2;
        }
        const char *bad = tk_project_read(info_text, info_len, &proj, why, sizeof(why));
        if (bad) {
            printf("%s, line 1, column 1: %s\n", info_path, bad);
            return 1;
        }
        fd.source = source_path;
        file = main_path;
    }
    if (tk_gen_debug)
        bump = TK_BUMP_NONE;
    if (!builtin || !file || (!made && (!libs || !out))) {
        fprintf(stderr, "usage: tkbuild [-debug] [-same | -minor | -major] -builtin FILE -libs FOLDER [-lib FOLDER]...\n"
                        "               [-info PACKAGE.INFO] -o PROGRAM (-project FOLDER | FILE)\n"
                        "       tkbuild [-debug] -made -builtin FILE [-lib FOLDER]... (-project FOLDER | FILE)\n");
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
    for (usize i = 0; !made && i < TK_LIBRARY_COUNT; i++)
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
    if (made) {                             /* the only object the linker was handed */
        lk_made_lines(lk, 0, print_line, NULL);
        status = 0;
        goto done;
    }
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
    if (project) {
        static char text[8192];
        tk_project_bump(&proj, bump);
        usize n = tk_project_package_info(&proj, proj.name, text, sizeof(text));
        if (info_out && (!n || !write_all(info_out, text, n)))
            goto done;
        if (bump != TK_BUMP_NONE) {
            n = tk_project_with_version(info_text, info_len, &proj, text, sizeof(text));
            if (!n || !write_all(info_path, text, n))
                goto done;
        }
        printf("%s %u.%u.%u: made, code %zu bytes\n", proj.name, proj.major, proj.minor, proj.build, code);
    } else {
        printf("%s: made, code %zu bytes\n", name, code);
    }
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
    free(info_text);
    return status;
}
