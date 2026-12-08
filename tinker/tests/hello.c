/* Builds a GS/OS 64 program by hand, using only Tinker's back end (a64.c
 * and elf.c): no clang, no linker, no libgs. Run on the Mac or Linux:
 *
 *   hello OUTPUT
 *
 * The program prints three numbered hellos (a loop, a call and return,
 * the stack, changing its own data), a sum with decimals and a remainder,
 * then ends. Put it on a disk with mkvol app and run it in QEMU. */

#include "../a64.h"
#include "../elf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* GS/OS 64 calls (common/include/gs_api.h): x8 = the call, svc #0. */
#define CALL_EXIT  0
#define CALL_WRITE 1
#define STDOUT     1

static const char hello[] = "Hello 0 from Tinker's back end!\n";
static const char sums[]  = "5 / 2 + 5 / 2 = 0, and 17 % 5 = 0\n";
#define HELLO_DIGIT 6
#define SUM_DIGIT   16
#define REM_DIGIT   32
#define SUMS_AT     64                      /* where sums starts in the data */

static void write_text(struct a64 *a, int addr_reg, usize len)
{
    if (addr_reg != A64_X1)
        a64_mov(a, A64_X1, addr_reg);
    a64_mov_imm(a, A64_X0, STDOUT);
    a64_mov_imm(a, A64_X2, len);
    a64_mov_imm(a, A64_X8, CALL_WRITE);
    a64_svc(a, 0);
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: hello OUTPUT\n");
        return 2;
    }

    /* The data: both lines, changed as the program runs. */
    u8 data[128];
    memset(data, 0, sizeof(data));
    memcpy(data, hello, sizeof(hello) - 1);
    memcpy(data + SUMS_AT, sums, sizeof(sums) - 1);
    u64 data_at = elf_data_base(1);         /* the code is well under a page */

    struct a64 a;
    a64_init(&a);
    int loop = a64_label(&a), say = a64_label(&a), bye = a64_label(&a);

    /* ---- start ---- */
    a64_stp_pre(&a, A64_FP, A64_LR, A64_SP, -16);
    a64_mov_sp(&a, A64_FP, A64_SP);
    a64_mov_imm(&a, A64_X19, 1);
    a64_place(&a, loop);
    a64_mov(&a, A64_X0, A64_X19);
    a64_bl(&a, say);                        /* say(n) */
    a64_add_imm(&a, A64_X19, A64_X19, 1);
    a64_cmp_imm(&a, A64_X19, 3);
    a64_b_cond(&a, A64_LE, loop);

    /* 5.0 / 2.0 + 5.0 / 2.0, back to a whole number */
    a64_mov_imm(&a, A64_X9, 5);
    a64_scvtf(&a, 0, A64_X9);
    a64_mov_imm(&a, A64_X9, 2);
    a64_scvtf(&a, 1, A64_X9);
    a64_fdiv(&a, 2, 0, 1);
    a64_fadd(&a, 2, 2, 2);
    a64_fcvtzs(&a, A64_X10, 2);
    /* 17 % 5 = 17 - (17 / 5) * 5 */
    a64_mov_imm(&a, A64_X11, 17);
    a64_mov_imm(&a, A64_X12, 5);
    a64_sdiv(&a, A64_X13, A64_X11, A64_X12);
    a64_msub(&a, A64_X14, A64_X13, A64_X12, A64_X11);
    /* into the line, as digits */
    a64_mov_imm(&a, A64_X9, data_at + SUMS_AT);
    a64_add_imm(&a, A64_X10, A64_X10, '0');
    a64_strb(&a, A64_X10, A64_X9, SUM_DIGIT);
    a64_add_imm(&a, A64_X14, A64_X14, '0');
    a64_strb(&a, A64_X14, A64_X9, REM_DIGIT);
    write_text(&a, A64_X9, sizeof(sums) - 1);

    /* the last line lives in the code, found with adr */
    a64_adr(&a, A64_X1, bye);
    write_text(&a, A64_X1, 21);
    a64_mov_imm(&a, A64_X0, 0);
    a64_mov_imm(&a, A64_X8, CALL_EXIT);
    a64_svc(&a, 0);

    /* ---- say(n): print hello with its digit set to n ---- */
    a64_place(&a, say);
    a64_stp_pre(&a, A64_FP, A64_LR, A64_SP, -16);
    a64_mov_sp(&a, A64_FP, A64_SP);
    a64_mov_imm(&a, A64_X9, data_at);
    a64_add_imm(&a, A64_X10, A64_X0, '0');
    a64_strb(&a, A64_X10, A64_X9, HELLO_DIGIT);
    write_text(&a, A64_X9, sizeof(hello) - 1);
    a64_ldp_post(&a, A64_FP, A64_LR, A64_SP, 16);
    a64_ret(&a);

    a64_place(&a, bye);
    a64_bytes(&a, "Goodbye from Tinker.\n", 21);

    if (!a64_finish(&a)) {
        fprintf(stderr, "hello: %s\n", a.error);
        return 1;
    }
    usize text_len = a.count * 4;
    if (elf_data_base(text_len) != data_at) {
        fprintf(stderr, "hello: the code grew past a page\n");
        return 1;
    }

    struct elf_program p = {
        .text = (const u8 *)a.code, .text_len = text_len,
        .data = data, .data_len = sizeof(data),
        .zero_len = 4096,                   /* some zeroed data, to test it's allowed */
        .entry = ELF_TEXT_BASE,
    };
    usize len;
    u8 *file = elf_write(&p, &len);
    if (!file) {
        fprintf(stderr, "hello: couldn't make the program\n");
        return 1;
    }
    FILE *out = fopen(argv[1], "wb");
    if (!out || fwrite(file, 1, len, out) != len || fclose(out)) {
        fprintf(stderr, "hello: couldn't write %s\n", argv[1]);
        return 1;
    }
    printf("%s: %zu bytes, %zu instructions\n", argv[1], len, a.count);
    free(file);
    a64_free(&a);
    return 0;
}
