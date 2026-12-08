/* Builds a program the way Tinker will: code made by a64.c, calling libgs
 * (written in C, built by clang), joined by Tinker's linker.
 *
 *   mixed OUTPUT crt0.S.o libgs-objects...
 *
 * The made code is main(): it calls printf with a sum it works out, calls
 * a function of its own through a fix-up, reads a number from its own
 * data, and returns 0, so crt0's _start ends the program. */

#include "../a64.h"
#include "../link.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static u8 *slurp(const char *path, usize *len)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *b = malloc(n > 0 ? (usize)n : 1);
    if (b && fread(b, 1, (usize)n, f) != (usize)n) {
        free(b);
        b = NULL;
    }
    fclose(f);
    *len = (usize)n;
    return b;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: mixed OUTPUT crt0.o libgs...\n");
        return 2;
    }
    struct linker *lk = lk_new();
    u8 *files[256];
    int nfiles = 0;
    for (int i = 2; i < argc && nfiles < 256; i++) {
        usize len;
        u8 *b = slurp(argv[i], &len);
        if (!b) {
            fprintf(stderr, "mixed: can't read %s\n", argv[i]);
            return 1;
        }
        files[nfiles++] = b;
        bool ok = len >= 8 && memcmp(b, "!<arch>\n", 8) == 0 ? lk_add_archive(lk, argv[i], b, len)
                                                            : lk_add_object(lk, argv[i], b, len);
        if (!ok) {
            fprintf(stderr, "mixed: %s\n", lk_error(lk));
            return 1;
        }
    }

    /* The made object: code, read-only text, data. */
    int obj = lk_made_object(lk, "made by a64");
    static const char fmt[] = "Made by a64, linked by Tinker: %d + %d = %d, and the data says %d\n";
    int text = lk_made_section(lk, obj, LK_RODATA, ".rodata.made", fmt, sizeof(fmt), 1);
    u8 data[8] = { 7, 0, 0, 0, 0, 0, 0, 0 };
    int dsec = lk_made_section(lk, obj, LK_DATA, ".data.made", data, sizeof(data), 8);
    lk_made_symbol(lk, obj, "made_format", text, 0, false);
    lk_made_symbol(lk, obj, "made_number", dsec, 0, true);

    struct a64 a;
    a64_init(&a);
    int add_two = a64_label(&a);
    /* main: */
    a64_stp_pre(&a, A64_FP, A64_LR, A64_SP, -16);
    a64_mov_sp(&a, A64_FP, A64_SP);
    a64_mov_imm(&a, A64_X0, 40);
    a64_mov_imm(&a, A64_X1, 2);
    usize call_add = a64_here(&a);
    a64_word(&a, 0x94000000);                   /* bl add_two, filled in by the linker */
    a64_mov(&a, A64_X3, A64_X0);                /* the sum */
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
    /* add_two(x0, x1) = x0 + x1, a function of its own, reached through a fix-up */
    a64_place(&a, add_two);
    usize add_at = a64_here(&a);
    a64_add(&a, A64_X0, A64_X0, A64_X1);
    a64_ret(&a);
    if (!a64_finish(&a)) {
        fprintf(stderr, "mixed: %s\n", a.error);
        return 1;
    }

    int code = lk_made_section(lk, obj, LK_CODE, ".text.made", a.code, a.count * 4, 4);
    bool ok = code >= 0 &&
        lk_made_symbol(lk, obj, "main", code, 0, true) &&
        lk_made_symbol(lk, obj, "add_two", code, add_at * 4, false) &&
        lk_made_fixup(lk, obj, code, call_add * 4, LK_CALL26, "add_two", 0) &&
        lk_made_fixup(lk, obj, code, adrp_data * 4, LK_ADR_PREL_PG_HI21, "made_number", 0) &&
        lk_made_fixup(lk, obj, code, ldr_data * 4, LK_LDST64_ABS_LO12_NC, "made_number", 0) &&
        lk_made_fixup(lk, obj, code, adrp_fmt * 4, LK_ADR_PREL_PG_HI21, "made_format", 0) &&
        lk_made_fixup(lk, obj, code, add_fmt * 4, LK_ADD_ABS_LO12_NC, "made_format", 0) &&
        lk_made_fixup(lk, obj, code, call_printf * 4, LK_CALL26, "printf", 0);
    a64_free(&a);
    usize len;
    u8 *file = ok ? lk_link(lk, "_start", &len) : NULL;
    if (!file) {
        fprintf(stderr, "mixed: %s\n", lk_error(lk));
        return 1;
    }
    FILE *f = fopen(argv[1], "wb");
    if (!f || fwrite(file, 1, len, f) != len || fclose(f)) {
        fprintf(stderr, "mixed: can't write %s\n", argv[1]);
        return 1;
    }
    usize c, d, z;
    lk_sizes(lk, &c, &d, &z);
    printf("%s: code %lu, data %lu, zeroed %lu bytes; main at %lx, printf at %lx\n", argv[1],
           (unsigned long)c, (unsigned long)d, (unsigned long)z,
           (unsigned long)lk_address(lk, "main"), (unsigned long)lk_address(lk, "printf"));
    free(file);
    lk_free(lk);
    for (int i = 0; i < nfiles; i++)
        free(files[i]);
    return 0;
}
