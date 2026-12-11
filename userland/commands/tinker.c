/* tinker: GS/OS 64's own language (docs/tinker-spec.md).
 *
 * Built a step at a time, inside GS/OS itself (Paul's rule: the compiler
 * must work in GS/OS).
 *
 *   tinker [-tree | -list] [-debug] [-same | -minor | -major] [PLACE]
 *
 * builds a Tinker project (docs/workshop-spec.md, "The project folder"):
 * PLACE is the project's folder or anything inside it (the current
 * folder if left out); tinker looks up from there for project.info. It
 * reads source/main (TNKR) and every Tinkle file (TNKL) it imports,
 * checks their types, makes its code and links it with crt0, Tinker's
 * runtime (libtinker) and libgs, all from this command's own package
 * (Libraries/), found with gs_my_package. The app goes into the
 * project's build folder, named by project.info's name, with a
 * package.info made from project.info, its icon and its licences.
 *
 * Versions (Major.Minor.Build in project.info): a build adds 1 to Build;
 * -minor adds 1 to Minor and sets Build to 0; -major adds 1 to Major and
 * sets the others to 0; -same leaves it (Tinker Workshop's Run). -debug
 * builds it for debugging in Tinker Workshop: stop points, stepping and
 * values (runtime/debug.c), slower, and never changes the version.
 *
 *   tinker init [-in FOLDER] [TEMPLATE] NAME
 *   tinker init -list
 *
 * makes a new project from a template (the same as Tinker Workshop's New
 * Project, which runs this): a folder named NAME in lowercase, in
 * FOLDER or /Home/Documents/Tinker/Projects, with a project.info naming
 * it NAME and giving it a new id. Templates are folders: your own in
 * /Home/Documents/Tinker/Templates, then the built-in ones in this
 * command's package (Libraries/Templates). With no TEMPLATE it asks.
 * -list gives each as a line for a program to read:
 *   template<Tab>name<Tab>description
 *
 *   tinker add [-in PLACE] NAME
 *
 * adds a Tinkle file to the project PLACE is in (the current folder if
 * left out): source/NAME, where NAME is lowercase letters and digits,
 * in folders by job if wanted ("ship/ship"). Its last part must be new
 * in the whole project, as Tinker names a file by it. The file starts
 * with one function, aboutShip for "ship/ship", so it can be imported
 * (the same as Tinker Workshop's New Tinkle File, which runs this).
 *
 *   tinker deploy [system] [-yes] [PLACE]
 *
 * copies the project's built app to Home/Apps, or with system to /Apps
 * for everyone (admins only: the kernel says no to others). If an app of
 * the same id is there it asks "Replace Space Rocks 1.2.6 with 1.2.7?"
 * (-yes: the Workshop has asked already) and writes over it in place, so
 * it stays the same app; a different app of that name is left alone.
 *
 * A Tinkle file outside any project (one in /Libraries, say) is only
 * checked. -tree also prints what was read. Tinker's built-in functions
 * are declared in Libraries/Tinker. -list gives each mistake as one line
 * a program can read (Tinker Workshop's Problems):
 *   problem<Tab>file<Tab>line<Tab>column<Tab>what's wrong
 *
 * Its package.info (read by the Makefile):
 *   description = Tinker, GS/OS 64's own language (being built)
 */

#include "gs.h"
#include "gen.h"
#include "libraries.h"
#include "package.h"
#include "project.h"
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
 * file's own folder, then the project's source folder, then
 * Home/Libraries, then /Libraries on the startup drive. A name may go
 * down into folders (ship/ship; the checker allows nothing else). A file is a Tinkle file by its type (TNKL), never its
 * name. Each is keyed by its real path, so two spellings are one file. */
struct finder {
    char source[GS_PATH_MAX], home[GS_PATH_MAX], root[GS_PATH_MAX];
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
    /* A part of the path that's a file is nothing here too: source/talk/songs
     * looked for from source/talk goes through the Tinkle file talk, as
     * GSFS files have no .tnkl to tell them from folders. */
    if (err == GS_ERR_NOT_FOUND || err == GS_ERR_NOT_FOLDER)
        return GS_ERR_NOT_FOUND;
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
    const char *places[4] = { folder, fd->source, fd->home, fd->root };
    char path[GS_PATH_MAX];
    for (int i = 0; i < 4; i++) {
        if (!places[i][0] || (i == 1 && strcmp(places[i], folder) == 0))
            continue;
        snprintf(path, sizeof(path), "%s%s%s", places[i], i >= 2 ? "/Libraries/" : "/", name);
        int err = take(fd, path, src);
        if (err == GS_OK)
            return NULL;
        if (err != GS_ERR_NOT_FOUND)
            return fd->why;
    }
    snprintf(fd->why, sizeof(fd->why), "can't find the Tinkle file %s (looked in %s,%s Home/Libraries and /Libraries)",
             name, folder, fd->source[0] ? " the project's source," : "");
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

/* ---- Projects ---- */

/* A project found by tinker: its folder and its project.info. */
struct project {
    char folder[GS_PATH_MAX];
    char *info;                     /* project.info's text */
    usize info_len;
    struct tk_project p;
};

static bool exists(const char *path)
{
    struct gs_file_info info;
    return gs_info(path, &info) == GS_OK;
}

/* Looks up from `place` (a folder or a file) for a folder holding
 * project.info. False if there's none, all the way to the top. */
static bool find_project(const char *place, struct project *pr)
{
    char at[GS_PATH_MAX], info[GS_PATH_MAX];
    if (gs_real_path(place, at, sizeof(at)) != GS_OK)
        snprintf(at, sizeof(at), "%s", place);
    struct gs_file_info fi;
    if (gs_info(at, &fi) == GS_OK && !(fi.flags & GS_FLAG_FOLDER))
        folder_of(at, at, sizeof(at));
    for (;;) {
        snprintf(info, sizeof(info), "%s/" TK_PROJECT_INFO, at);
        if (exists(info)) {
            snprintf(pr->folder, sizeof(pr->folder), "%s", at);
            return true;
        }
        char *slash = strrchr(at, '/');
        if (!slash || slash == at)
            return false;
        *slash = '\0';
    }
}

/* Reads and checks project.info. False, having said why, if it can't. */
static bool read_project(struct project *pr)
{
    char path[GS_PATH_MAX], why[160];
    int err;
    snprintf(path, sizeof(path), "%s/" TK_PROJECT_INFO, pr->folder);
    pr->info = (char *)read_file(path, &pr->info_len, &err);
    if (!pr->info) {
        printf("tinker: can't read %s: %s\n", path, gs_error_about(path, err));
        return false;
    }
    const char *bad = tk_project_read(pr->info, pr->info_len, &pr->p, why, sizeof(why));
    if (bad) {
        problem(path, 1, 1, bad);
        return false;
    }
    return true;
}

/* Writes a whole file of a type, made if it's missing. */
static int write_file(const char *path, const char *type, const void *bytes, usize len)
{
    int fd = gs_open(path, GS_OPEN_WRITE, type);
    if (fd < 0)
        return fd;
    i64 n = gs_write(fd, bytes, len);
    int err = gs_close(fd);
    return n < 0 ? (int)n : (usize)n != len ? GS_ERR_IO : err;
}

/* Copies a file in, hidden, with a type. */
static int copy_in(const char *from, const char *to, const char *type)
{
    usize len;
    int err;
    u8 *bytes = read_file(from, &len, &err);
    if (!bytes)
        return err;
    err = write_file(to, type, bytes, len);
    free(bytes);
    return err ? err : gs_set_hidden(to, true);
}

static int make_folder(const char *path, bool hidden)
{
    int err = gs_create_folder(path);
    if (err == GS_ERR_EXISTS)
        return GS_OK;
    return err ? err : hidden ? gs_set_hidden(path, true) : GS_OK;
}

/* The app's package.info, Icon and Licences, from the project (names-spec
 * "package.info" and "Icon"). False, having said why, if one failed. */
static bool dress_package(const struct project *pr, const char *app)
{
    char path[GS_PATH_MAX], from[GS_PATH_MAX];
    static char info[4096];
    usize len = tk_project_package_info(&pr->p, pr->p.name, info, sizeof(info));
    snprintf(path, sizeof(path), "%s/package.info", app);
    int err = len ? write_file(path, "INI", info, len) : GS_ERR_NO_MEMORY;
    if (!err)
        err = gs_set_hidden(path, true);
    if (err)
        goto failed;
    snprintf(from, sizeof(from), "%s/" TK_PROJECT_ICON, pr->folder);
    snprintf(path, sizeof(path), "%s/Icon", app);
    if (exists(from) && (err = copy_in(from, path, "SVG")) != GS_OK) {
        snprintf(path, sizeof(path), "%s", from);
        goto failed;
    }
    if (pr->p.licence_count) {
        snprintf(path, sizeof(path), "%s/Licences", app);
        if ((err = make_folder(path, true)) != GS_OK)
            goto failed;
    }
    for (unsigned i = 0; i < pr->p.licence_count; i++) {
        if (!pr->p.licence[i].file[0])
            continue;
        snprintf(from, sizeof(from), "%s/%s", pr->folder, pr->p.licence[i].file);
        snprintf(path, sizeof(path), "%s/Licences/Licence %u.txt", app, i + 1);
        if ((err = copy_in(from, path, "TXT")) != GS_OK) {
            snprintf(path, sizeof(path), "%s", from);
            goto failed;
        }
    }
    return true;
failed:
    printf("tinker: can't make the app: %s: %s\n", path, gs_error_about(path, err));
    return false;
}

/* project.info again, with the new version. */
static bool save_version(const struct project *pr)
{
    char path[GS_PATH_MAX];
    usize size = pr->info_len + 64;
    char *text = malloc(size);
    usize len = text ? tk_project_with_version(pr->info, pr->info_len, &pr->p, text, size) : 0;
    snprintf(path, sizeof(path), "%s/" TK_PROJECT_INFO, pr->folder);
    int err = len ? write_file(path, "INI", text, len) : GS_ERR_NO_MEMORY;
    free(text);
    if (err)
        printf("tinker: built, but can't save the new version in %s: %s\n", path, gs_error_about(path, err));
    return !err;
}

/* Make the checked program's code, link it, and put it in the project's
 * build folder as an app. */
static int build(struct tk_check *c, const char *package, struct project *pr, enum tk_bump bump, u64 start)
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
    char folder[GS_PATH_MAX], app[GS_PATH_MAX];
    snprintf(folder, sizeof(folder), "%s/" TK_PROJECT_BUILD, pr->folder);
    snprintf(app, sizeof(app), "%s/%s", folder, pr->p.name);
    int err = make_folder(folder, false);
    if (!err)
        err = gs_make_package(app, program, len);
    if (err == GS_ERR_EXISTS) {
        printf("tinker: %s is in the way: it isn't an app, so it's left alone\n", app);
        goto done;
    } else if (err) {
        printf("tinker: can't make %s: %s\n", app, gs_error_about(app, err));
        goto done;
    }
    tk_project_bump(&pr->p, bump);
    if (!dress_package(pr, app) || (bump != TK_BUMP_NONE && !save_version(pr)))
        goto done;
    usize code, data, zero;
    lk_sizes(lk, &code, &data, &zero);
    printf("Built %s %u.%u.%u in %lu ms: build/%s (code %lu bytes).\n", pr->p.name, pr->p.major, pr->p.minor,
           pr->p.build, (unsigned long)(gs_uptime() - start), pr->p.name, (unsigned long)code);
    status = 0;
done:
    free(program);
    tk_gen_free(g);
    lk_free(lk);
    for (usize i = 0; i < TK_LIBRARY_COUNT; i++)
        free(files[i]);
    return status;
}

/* Reads, checks and (for a project) builds, listing mistakes: 1 if there
 * were any. pr is NULL for a lone Tinkle file, only checked. */
static int read_tinker(const char *path, struct project *pr, enum tk_bump bump, bool tree)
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
    if (pr)
        snprintf(fd->source, sizeof(fd->source), "%s/" TK_PROJECT_SOURCE, pr->folder);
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
    if (pr && prog.library) {
        printf("tinker: %s should be the program (TNKR), not a Tinkle file\n", path);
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
    if (count) {
        printf("%lu mistake%s.\n", (unsigned long)count, count == 1 ? "" : "s");
    } else if (!pr) {
        printf("%s: no mistakes (a Tinkle file is used by programs, not run on its own).\n", name);
        status = 0;
    } else {
        status = build(c, package, pr, bump, start);
    }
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

/* tinker [options] PLACE: the project PLACE is in, or a lone Tinkle file. */
static int tinker(const char *place, enum tk_bump bump, bool tree)
{
    static struct project pr;
    char main_path[GS_PATH_MAX];
    if (!find_project(place, &pr)) {
        struct gs_file_info info;
        if (gs_info(place, &info) == GS_OK && strcmp(info.type, "TNKL") == 0)
            return read_tinker(place, NULL, bump, tree);
        printf("tinker: %s isn't in a project (no project.info above it). tinker init makes one.\n", place);
        return 1;
    }
    if (!read_project(&pr)) {
        free(pr.info);
        return 1;
    }
    snprintf(main_path, sizeof(main_path), "%s/" TK_PROJECT_SOURCE "/" TK_PROJECT_MAIN, pr.folder);
    int status = read_tinker(main_path, &pr, bump, tree);
    free(pr.info);
    return status;
}

/* ---- New projects: tinker init ---- */

#define TEMPLATES_MAX 32

struct template {
    char name[64], folder[GS_PATH_MAX], description[120];
};

/* The description line of a template's template.info. */
static void template_description(const char *folder, char *out, usize size)
{
    char path[GS_PATH_MAX];
    usize len;
    int err;
    out[0] = '\0';
    snprintf(path, sizeof(path), "%s/template.info", folder);
    char *text = (char *)read_file(path, &len, &err);
    if (!text)
        return;
    for (usize i = 0; i < len;) {
        usize e = i;
        while (e < len && text[e] != '\n')
            e++;
        if (e - i > 14 && memcmp(text + i, "description = ", 14) == 0) {
            snprintf(out, size, "%.*s", (int)(e - i - 14), text + i + 14);
            break;
        }
        i = e + 1;
    }
    free(text);
}

/* Your own templates first, then the built-in ones; a name already
 * listed is skipped, so yours wins. The count. */
static int find_templates(const char *package, struct template *t)
{
    char places[2][GS_PATH_MAX];
    gs_get_home(places[0], sizeof(places[0]));
    snprintf(places[0] + strlen(places[0]), sizeof(places[0]) - strlen(places[0]), "/Documents/Tinker/Templates");
    snprintf(places[1], sizeof(places[1]), "%s/Libraries/Templates", package);
    int count = 0;
    for (int p = 0; p < 2; p++) {
        int fd = gs_open(places[p], GS_OPEN_READ, NULL);
        if (fd < 0)
            continue;
        struct gs_file_info info;
        while (count < TEMPLATES_MAX && gs_read_folder(fd, &info) == 1) {
            if (!(info.flags & GS_FLAG_FOLDER) || info.name[0] == '.')
                continue;
            bool twice = false;
            for (int i = 0; i < count && !twice; i++)
                twice = strcmp(t[i].name, info.name) == 0;
            if (twice)
                continue;
            snprintf(t[count].name, sizeof(t[count].name), "%s", info.name);
            snprintf(t[count].folder, sizeof(t[count].folder), "%s/%s", places[p], info.name);
            template_description(t[count].folder, t[count].description, sizeof(t[count].description));
            count++;
        }
        gs_close(fd);
    }
    return count;
}

/* A file's bytes with every %NAME% made the project's name. */
static u8 *with_name(const u8 *bytes, usize len, const char *name, usize *out_len)
{
    usize nlen = strlen(name), count = 0;
    for (usize i = 0; i + 6 <= len; i++)
        if (memcmp(bytes + i, "%NAME%", 6) == 0)
            count++;
    usize size = len + count * nlen + 1;
    u8 *out = malloc(size);
    if (!out)
        return NULL;
    usize o = 0;
    for (usize i = 0; i < len;) {
        if (i + 6 <= len && memcmp(bytes + i, "%NAME%", 6) == 0) {
            memcpy(out + o, name, nlen);
            o += nlen;
            i += 6;
        } else {
            out[o++] = bytes[i++];
        }
    }
    *out_len = o;
    return out;
}

/* Copies a folder's insides into `to` (which must exist), keeping types,
 * folder types (APP) and hidden files. Files already there are written
 * over in place, so a package keeps its own identity. With a name, it's
 * a template: %NAME% is filled in Tinker files and icons, and the top's
 * template.info is left behind. */
static int copy_tree(const char *from, const char *to, const char *name, bool top)
{
    int fd = gs_open(from, GS_OPEN_READ, NULL);
    if (fd < 0)
        return fd;
    int err = GS_OK;
    struct gs_file_info info;
    while (!err && gs_read_folder(fd, &info) == 1) {
        char src[GS_PATH_MAX], dst[GS_PATH_MAX];
        if (name && top && strcmp(info.name, "template.info") == 0)
            continue;
        snprintf(src, sizeof(src), "%s/%s", from, info.name);
        snprintf(dst, sizeof(dst), "%s/%s", to, info.name);
        bool hidden = info.flags & GS_FLAG_INVISIBLE;
        if (info.flags & GS_FLAG_FOLDER) {
            err = gs_create_folder_type(dst, info.type[0] ? info.type : "DIR");
            if (err == GS_ERR_EXISTS)
                err = GS_OK;
            if (!err && hidden)
                err = gs_set_hidden(dst, true);
            if (!err)
                err = copy_tree(src, dst, name, false);
            continue;
        }
        usize len;
        u8 *bytes = read_file(src, &len, &err);
        if (!bytes)
            break;
        if (name && (!strcmp(info.type, "TNKR") || !strcmp(info.type, "TNKL") || !strcmp(info.type, "SVG"))) {
            u8 *named = with_name(bytes, len, name, &len);
            free(bytes);
            if (!(bytes = named)) {
                err = GS_ERR_NO_MEMORY;
                break;
            }
        }
        err = write_file(dst, info.type, bytes, len);
        free(bytes);
        if (!err && hidden)
            err = gs_set_hidden(dst, true);
    }
    gs_close(fd);
    return err;
}

/* A name an app can have: it goes into Tinker strings and the icon, and
 * names folders, so no / " \ ` $ < > & or control letters. */
static bool good_app_name(const char *name)
{
    if (!name[0] || strlen(name) >= sizeof(((struct tk_project *)0)->name) || name[0] == '.')
        return false;
    for (const u8 *s = (const u8 *)name; *s; s++)
        if (*s < 32 || *s == 127 || strchr("/\"\\`$<>&", *s))
            return false;
    return true;
}

/* Makes a folder and any missing folders above it. */
static int make_folders(const char *path)
{
    char at[GS_PATH_MAX];
    snprintf(at, sizeof(at), "%s", path);
    for (char *s = at + 1; *s; s++) {
        if (*s != '/')
            continue;
        *s = '\0';
        int err = exists(at) ? GS_OK : make_folder(at, false);
        *s = '/';
        if (err)
            return err;
    }
    return make_folder(at, false);
}

static int init(int argc, char **argv)
{
    char package[GS_PATH_MAX], parent[GS_PATH_MAX] = "";
    struct template *t = calloc(TEMPLATES_MAX, sizeof(*t));
    int status = 1, err;
    if (!t) {
        printf("tinker: out of memory\n");
        return 1;
    }
    if ((err = gs_my_package(package, sizeof(package))) != GS_OK) {
        printf("tinker: can't find my own package: %s\n", gs_error_text(err));
        goto done;
    }
    int count = find_templates(package, t);
    int at = 2;
    bool list = false;
    for (; at < argc && argv[at][0] == '-'; at++) {
        if (strcmp(argv[at], "-list") == 0)
            list = true;
        else if (strcmp(argv[at], "-in") == 0 && at + 1 < argc)
            snprintf(parent, sizeof(parent), "%s", argv[++at]);
        else
            goto usage;
    }
    if (list) {
        for (int i = 0; i < count; i++)
            printf("template\t%s\t%s\n", t[i].name, t[i].description);
        status = 0;
        goto done;
    }
    if (argc - at < 1 || argc - at > 2)
        goto usage;
    const char *name = argv[argc - 1];
    struct template *chosen = NULL;
    if (argc - at == 2) {
        for (int i = 0; i < count && !chosen; i++)
            if (strcmp(t[i].name, argv[at]) == 0)
                chosen = &t[i];
        if (!chosen) {
            printf("tinker: there's no template called %s. tinker init -list shows them.\n", argv[at]);
            goto done;
        }
    } else {
        if (!count) {
            printf("tinker: there are no templates.\n");
            goto done;
        }
        for (int i = 0; i < count; i++)
            printf("  %d. %s: %s\n", i + 1, t[i].name, t[i].description);
        printf("Which one (1 to %d)? ", count);
        char line[16];
        int n = gs_read_line(line, sizeof(line), false) > 0 ? atoi(line) : 0;
        printf("\n");
        if (n < 1 || n > count) {
            printf("No project made.\n");
            goto done;
        }
        chosen = &t[n - 1];
    }
    if (!good_app_name(name)) {
        printf("tinker: %s can't be an app's name: leave out / \" \\ ` $ < > &\n", name);
        goto done;
    }
    if (!parent[0]) {
        gs_get_home(parent, sizeof(parent));
        snprintf(parent + strlen(parent), sizeof(parent) - strlen(parent), "/Documents/Tinker/Projects");
    }
    /* The folder is the name in lowercase; project.info keeps its case. */
    char folder[GS_PATH_MAX], path[GS_PATH_MAX];
    int n = snprintf(folder, sizeof(folder), "%s/", parent);
    for (const char *s = name; *s && n < (int)sizeof(folder) - 1; s++)
        folder[n++] = *s >= 'A' && *s <= 'Z' ? (char)(*s - 'A' + 'a') : *s;
    folder[n] = '\0';
    if (exists(folder)) {
        printf("tinker: %s is already there, so nothing was made.\n", folder);
        goto done;
    }
    if ((err = make_folders(folder)) != GS_OK) {
        printf("tinker: can't make %s: %s\n", folder, gs_error_about(folder, err));
        goto done;
    }
    err = copy_tree(chosen->folder, folder, name, true);
    snprintf(path, sizeof(path), "%s/" TK_PROJECT_SETTINGS, folder);
    if (!err)
        err = make_folder(path, true);
    if (!err) {
        static const char hex[] = "0123456789abcdef";
        u8 bytes[8];
        char id[17], info[1024];
        err = gs_random(bytes, sizeof(bytes));
        for (int i = 0; i < 8; i++) {
            id[i * 2] = hex[bytes[i] >> 4];
            id[i * 2 + 1] = hex[bytes[i] & 15];
        }
        id[16] = '\0';
        usize len = tk_project_new_info(name, id, info, sizeof(info));
        snprintf(path, sizeof(path), "%s/" TK_PROJECT_INFO, folder);
        if (!err)
            err = len ? write_file(path, "INI", info, len) : GS_ERR_NO_MEMORY;
    }
    if (err) {
        printf("tinker: can't make the project in %s: %s\n", folder, gs_error_about(path, err));
        goto done;
    }
    printf("Made %s (%s) in %s.\nBuild it with: tinker \"%s\"\n", name, chosen->name, folder, folder);
    status = 0;
    goto done;
usage:
    printf("usage: tinker init [-in FOLDER] [TEMPLATE] NAME\n       tinker init -list\n");
done:
    free(t);
    return status;
}

/* ---- New Tinkle files: tinker add ---- */

/* Whether a file named `name` is anywhere under `folder`. */
static bool name_used(const char *folder, const char *name)
{
    int fd = gs_open(folder, GS_OPEN_READ, NULL);
    if (fd < 0)
        return false;
    bool used = false;
    struct gs_file_info info;
    while (!used && gs_read_folder(fd, &info) == 1) {
        if (info.flags & GS_FLAG_FOLDER) {
            char inner[GS_PATH_MAX];
            snprintf(inner, sizeof(inner), "%s/%s", folder, info.name);
            used = name_used(inner, name);
        } else {
            used = strcmp(info.name, name) == 0;
        }
    }
    gs_close(fd);
    return used;
}

/* A Tinkle file's name: parts of lowercase letters and digits (each
 * starting with a letter), split by /. Its last part, or NULL. */
static const char *good_tinkle_name(const char *name)
{
    const char *last = name;
    bool start = true;
    if (!name[0] || strlen(name) >= 64 || !strcmp(name, "main"))
        return NULL;
    for (const char *s = name; *s; s++) {
        if (*s == '/') {
            if (start)
                return NULL;
            start = true;
            last = s + 1;
        } else if ((*s >= 'a' && *s <= 'z') || (!start && *s >= '0' && *s <= '9')) {
            start = false;
        } else {
            return NULL;
        }
    }
    return start ? NULL : last;
}

static int add(int argc, char **argv)
{
    static struct project pr;
    char here[GS_PATH_MAX];
    const char *place = NULL;
    int at = 2;
    if (at + 1 < argc && strcmp(argv[at], "-in") == 0) {
        place = argv[at + 1];
        at += 2;
    }
    if (at != argc - 1) {
        printf("usage: tinker add [-in PLACE] NAME\n");
        return 1;
    }
    const char *name = argv[at];
    const char *last = good_tinkle_name(name);
    if (!last) {
        printf("tinker: %s can't name a Tinkle file: use lowercase letters and digits, with / for folders "
               "(ship/ship).\n", name);
        return 1;
    }
    if (!place) {
        gs_get_prefix(here, sizeof(here));
        place = here;
    }
    if (!find_project(place, &pr)) {
        printf("tinker: %s isn't in a project (no project.info above it).\n", place);
        return 1;
    }
    char source[GS_PATH_MAX], path[GS_PATH_MAX], text[512];
    snprintf(source, sizeof(source), "%s/" TK_PROJECT_SOURCE, pr.folder);
    if (name_used(source, last)) {
        printf("tinker: there's already a file called %s in this project: Tinker names a file by its "
               "last part, so pick another name.\n", last);
        return 1;
    }
    snprintf(path, sizeof(path), "%s/%s", source, name);
    char *slash = strrchr(path, '/');
    *slash = '\0';
    int err = make_folders(path);
    *slash = '/';
    usize len = (usize)snprintf(text, sizeof(text),
        "// %s: say here what this Tinkle file is for.\n"
        "\n"
        "// An example to start from: import it in main with\n"
        "// import { about%c%s } from \"%s\";\n"
        "export function about%c%s(): string {\n"
        "    return \"%s\";\n"
        "}\n",
        last, last[0] - 'a' + 'A', last + 1, name, last[0] - 'a' + 'A', last + 1, last);
    if (!err)
        err = write_file(path, "TNKL", text, len);
    if (err) {
        printf("tinker: can't make %s: %s\n", path, gs_error_about(path, err));
        return 1;
    }
    printf("Added %s.\n", name);
    return 0;
}

/* ---- Deploying: tinker deploy ---- */

/* Asks a yes or no question on the console. */
static bool ask_yes(const char *question)
{
    char line[8];
    printf("%s (y/n) ", question);
    bool yes = gs_read_line(line, sizeof(line), false) > 0 && (line[0] == 'y' || line[0] == 'Y');
    printf("\n");
    return yes;
}

/* tinker deploy [system] [-yes] [PLACE]: copies the built app to
 * Home/Apps, or /Apps for everyone (admins). */
static int deploy(int argc, char **argv)
{
    static struct project pr;
    bool system = false, yes = false;
    const char *place = NULL;
    char here[GS_PATH_MAX];
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "system") == 0 && !system && !place)
            system = true;
        else if (strcmp(argv[i], "-yes") == 0)
            yes = true;                 /* the Workshop has asked already */
        else if (argv[i][0] != '-' && !place)
            place = argv[i];
        else {
            printf("usage: tinker deploy [system] [-yes] [PLACE]\n");
            return 1;
        }
    }
    if (!place) {
        gs_get_prefix(here, sizeof(here));
        place = here;
    }
    if (!find_project(place, &pr)) {
        printf("tinker: %s isn't in a project (no project.info above it).\n", place);
        return 1;
    }
    int status = 1, err;
    if (!read_project(&pr))
        goto done;
    char app[GS_PATH_MAX], to[GS_PATH_MAX], info[GS_PATH_MAX];
    snprintf(app, sizeof(app), "%s/" TK_PROJECT_BUILD "/%s", pr.folder, pr.p.name);
    if (!exists(app)) {
        printf("tinker: %s hasn't been built yet. Build it first with: tinker\n", pr.p.name);
        goto done;
    }
    if (system) {
        struct gs_volume_info vol;
        if ((err = gs_volume(&vol)) != GS_OK) {
            printf("tinker: can't find the startup drive: %s\n", gs_error_text(err));
            goto done;
        }
        snprintf(to, sizeof(to), "/%s/Apps/%s", vol.name, pr.p.name);
    } else {
        gs_get_home(to, sizeof(to));
        snprintf(to + strlen(to), sizeof(to) - strlen(to), "/Apps/%s", pr.p.name);
    }
    /* The version being deployed is the built one, in its package.info. */
    struct tk_project built, there;
    char why[160];
    usize len;
    snprintf(info, sizeof(info), "%s/package.info", app);
    char *text = (char *)read_file(info, &len, &err);
    bool ok = text && !tk_project_read(text, len, &built, why, sizeof(why));
    free(text);
    if (!ok) {
        printf("tinker: %s's package.info can't be read: build it again.\n", pr.p.name);
        goto done;
    }
    struct gs_file_info fi;
    if (gs_info(to, &fi) == GS_OK) {
        snprintf(info, sizeof(info), "%s/package.info", to);
        text = (char *)read_file(info, &len, &err);
        ok = text && !tk_project_read(text, len, &there, why, sizeof(why)) && strcmp(fi.type, "APP") == 0 &&
             strcmp(there.id, built.id) == 0;
        free(text);
        if (!ok) {
            printf("tinker: %s is already there, and it's a different app: it's left alone.\n", to);
            goto done;
        }
        char question[256];
        snprintf(question, sizeof(question), "Replace %s %u.%u.%u with %u.%u.%u?", pr.p.name, there.major,
                 there.minor, there.build, built.major, built.minor, built.build);
        if (!yes && !ask_yes(question)) {
            printf("Not deployed.\n");
            status = 0;
            goto done;
        }
    } else if ((err = gs_create_folder_type(to, "APP")) != GS_OK) {
        printf("tinker: can't make %s: %s\n", to, gs_error_about(to, err));
        goto done;
    }
    if ((err = copy_tree(app, to, NULL, true)) != GS_OK) {
        printf("tinker: can't copy %s to %s: %s\n", pr.p.name, to, gs_error_about(to, err));
        goto done;
    }
    printf("Deployed %s %u.%u.%u to %s.\n", pr.p.name, built.major, built.minor, built.build, to);
    status = 0;
done:
    free(pr.info);
    pr.info = NULL;
    return status;
}

int main(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "init") == 0)
        return init(argc, argv);
    if (argc >= 2 && strcmp(argv[1], "deploy") == 0)
        return deploy(argc, argv);
    if (argc >= 2 && strcmp(argv[1], "add") == 0)
        return add(argc, argv);
    bool tree = false;
    enum tk_bump bump = TK_BUMP_BUILD;
    int at = 1;
    for (; at < argc && argv[at][0] == '-'; at++) {
        if (strcmp(argv[at], "-tree") == 0 && !listing)
            tree = true;
        else if (strcmp(argv[at], "-list") == 0 && !tree)
            listing = true;
        else if (strcmp(argv[at], "-debug") == 0)
            tk_gen_debug = true;
        else if (strcmp(argv[at], "-same") == 0)
            bump = TK_BUMP_NONE;
        else if (strcmp(argv[at], "-minor") == 0)
            bump = TK_BUMP_MINOR;
        else if (strcmp(argv[at], "-major") == 0)
            bump = TK_BUMP_MAJOR;
        else
            break;
    }
    if (tk_gen_debug)
        bump = TK_BUMP_NONE;            /* Debug never changes the version */
    if (at >= argc - 1 && (at == argc || argv[at][0] != '-'))
    {
        char here[GS_PATH_MAX] = ".";
        if (at == argc)
            gs_get_prefix(here, sizeof(here));
        return tinker(at < argc ? argv[at] : here, bump, tree);
    }
    printf("usage: tinker [-tree | -list] [-debug] [-same | -minor | -major] [PLACE]\n"
           "       tinker init [-in FOLDER] [TEMPLATE] NAME\n"
           "       tinker init -list\n"
           "       tinker add [-in PLACE] NAME\n"
           "       tinker deploy [system] [-yes] [PLACE]\n");
    return 1;
}
