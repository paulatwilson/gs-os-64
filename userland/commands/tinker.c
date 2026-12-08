/* tinker: GS/OS 64's own language (docs/tinker-spec.md).
 *
 * Being built a step at a time, inside GS/OS itself (Paul's rule: the
 * compiler must work in GS/OS). So far:
 *
 *   tinker [-tree] FILE
 *
 * reads a Tinker program (TNKR) or Tinkle file (TNKL) and every Tinkle
 * file it imports, checks their types, and lists the mistakes, each with
 * its file, line and column; -tree also prints what it read. Tinker's
 * built-in functions are declared in Libraries/Tinker in this package.
 * Making code from it comes in step 5.
 *
 *   tinker -test-link PROGRAM
 *
 * makes a small program from code written by a64.c, joins it to crt0 and
 * libgs with Tinker's linker, and saves it as PROGRAM. The libraries come
 * from this command's own package (Libraries/crt0, Libraries/libgs),
 * found with gs_my_package, so nothing is hard-coded. -test-link is
 * temporary, like tbdemo: it goes once tinker compiles real programs.
 *
 * Its package.info (read by the Makefile):
 *   description = Tinker, GS/OS 64's own language (being built)
 */

#include "gs.h"
#include "a64.h"
#include "link.h"
#include "check.h"
#include <stdlib.h>
#include <string.h>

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

static int save_program(const char *path, const u8 *bytes, usize len)
{
    int fd = gs_open(path, GS_OPEN_WRITE, "BIN");
    if (fd < 0)
        return fd;
    i64 n = gs_write(fd, bytes, len);
    int err = gs_close(fd);
    return n < 0 ? (int)n : (usize)n != len ? GS_ERR_IO : err;
}

/* The made code: main() works out 40 + 2 with a function of its own,
 * reads a number from its own data, and prints them with libgs's printf. */
static bool make_code(struct linker *lk)
{
    int obj = lk_made_object(lk, "made by a64");
    static const char fmt[] = "Made by a64 and linked by Tinker, inside GS/OS: %d + %d = %d, and the data says %d\n";
    static const u8 data[8] = { 7 };
    int text = lk_made_section(lk, obj, LK_RODATA, ".rodata.made", fmt, sizeof(fmt), 1);
    int dsec = lk_made_section(lk, obj, LK_DATA, ".data.made", data, sizeof(data), 8);
    if (text < 0 || dsec < 0 || !lk_made_symbol(lk, obj, "made_format", text, 0, false) ||
        !lk_made_symbol(lk, obj, "made_number", dsec, 0, false))
        return false;

    struct a64 a;
    a64_init(&a);
    int add_two = a64_label(&a);
    a64_stp_pre(&a, A64_FP, A64_LR, A64_SP, -16);
    a64_mov_sp(&a, A64_FP, A64_SP);
    a64_mov_imm(&a, A64_X0, 40);
    a64_mov_imm(&a, A64_X1, 2);
    a64_bl(&a, add_two);
    a64_mov(&a, A64_X3, A64_X0);
    usize adrp_data = a64_here(&a);
    a64_word(&a, 0x90000004);                   /* adrp x4, made_number */
    usize ldr_data = a64_here(&a);
    a64_word(&a, 0xF9400084);                   /* ldr x4, [x4, :lo12:made_number] */
    a64_mov_imm(&a, A64_X1, 40);
    a64_mov_imm(&a, A64_X2, 2);
    usize adrp_fmt = a64_here(&a);
    a64_word(&a, 0x90000000);                   /* adrp x0, made_format */
    usize add_fmt = a64_here(&a);
    a64_word(&a, 0x91000000);                   /* add x0, x0, :lo12:made_format */
    usize call_printf = a64_here(&a);
    a64_word(&a, 0x94000000);                   /* bl printf */
    a64_mov_imm(&a, A64_X0, 0);
    a64_ldp_post(&a, A64_FP, A64_LR, A64_SP, 16);
    a64_ret(&a);
    a64_place(&a, add_two);
    a64_add(&a, A64_X0, A64_X0, A64_X1);
    a64_ret(&a);
    if (!a64_finish(&a)) {
        printf("tinker: %s\n", a.error);
        a64_free(&a);
        return false;
    }
    int code = lk_made_section(lk, obj, LK_CODE, ".text.made", a.code, a.count * 4, 4);
    bool ok = code >= 0 &&
        lk_made_symbol(lk, obj, "main", code, 0, true) &&
        lk_made_fixup(lk, obj, code, adrp_data * 4, LK_ADR_PREL_PG_HI21, "made_number", 0) &&
        lk_made_fixup(lk, obj, code, ldr_data * 4, LK_LDST64_ABS_LO12_NC, "made_number", 0) &&
        lk_made_fixup(lk, obj, code, adrp_fmt * 4, LK_ADR_PREL_PG_HI21, "made_format", 0) &&
        lk_made_fixup(lk, obj, code, add_fmt * 4, LK_ADD_ABS_LO12_NC, "made_format", 0) &&
        lk_made_fixup(lk, obj, code, call_printf * 4, LK_CALL26, "printf", 0);
    a64_free(&a);
    return ok;
}

static int test_link(const char *out)
{
    char package[GS_PATH_MAX], path[GS_PATH_MAX];
    int err = gs_my_package(package, sizeof(package));
    if (err) {
        printf("tinker: can't find my own package: %s\n", gs_error_text(err));
        return 1;
    }
    struct linker *lk = lk_new();
    u8 *files[2] = { NULL, NULL };
    static const char *const names[2] = { "crt0", "libgs" };
    int status = 1;
    if (!lk) {
        printf("tinker: out of memory\n");
        return 1;
    }
    for (int i = 0; i < 2; i++) {
        usize len;
        snprintf(path, sizeof(path), "%s/Libraries/%s", package, names[i]);
        files[i] = read_file(path, &len, &err);
        if (!files[i]) {
            printf("tinker: can't read %s: %s\n", path, gs_error_about(path, err));
            goto done;
        }
        bool ok = i == 0 ? lk_add_object(lk, path, files[i], len) : lk_add_archive(lk, path, files[i], len);
        if (!ok)
            goto failed;
    }
    if (!make_code(lk))
        goto failed;
    usize len;
    u64 start = gs_uptime();
    u8 *program = lk_link(lk, "_start", &len);
    if (!program)
        goto failed;
    u64 took = gs_uptime() - start;
    err = save_program(out, program, len);
    free(program);
    if (err) {
        printf("tinker: can't save %s: %s\n", out, gs_error_about(out, err));
        goto done;
    }
    usize code, data, zero;
    lk_sizes(lk, &code, &data, &zero);
    printf("Linked %s in %lu ms: code %lu, data %lu, zeroed %lu bytes.\n", out, (unsigned long)took,
           (unsigned long)code, (unsigned long)data, (unsigned long)zero);
    status = 0;
    goto done;
failed:
    printf("tinker: %s\n", lk_error(lk) ? lk_error(lk) : "out of memory");
done:
    lk_free(lk);
    free(files[0]);
    free(files[1]);
    return status;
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

/* Read and check a Tinker file, and list its mistakes: 1 if there were any. */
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
    u64 took = gs_uptime() - start;
    free(text);
    if (!c) {
        printf("tinker: out of memory reading %s\n", name);
        goto done;
    }
    for (usize i = 0; i < c->error_count; i++)
        printf("%s, line %u, column %u: %s\n", c->errors[i].file, c->errors[i].line, c->errors[i].col,
               c->errors[i].text);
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
    else
        printf("%s: no mistakes, every type checked (in %lu ms). Making programs from it comes next.\n", name,
               (unsigned long)took);
    tk_check_free(c);
    status = count ? 1 : 0;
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
    if (argc == 3 && strcmp(argv[1], "-test-link") == 0)
        return test_link(argv[2]);
    bool tree = argc == 3 && strcmp(argv[1], "-tree") == 0;
    if (argc == 2 + tree && argv[1 + tree][0] != '-')
        return read_tinker(argv[1 + tree], tree);
    printf("usage: tinker [-tree] FILE\n       tinker -test-link PROGRAM\n");
    return 1;
}
