/* tinker: GS/OS 64's own language (docs/tinker-spec.md).
 *
 * Being built a step at a time. For now it only proves the back end runs
 * inside GS/OS itself (Paul's rule: the compiler must work in GS/OS):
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

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "-test-link") == 0)
        return test_link(argv[2]);
    printf("Tinker is being built. For now: tinker -test-link PROGRAM\n");
    return argc == 1 ? 0 : 1;
}
