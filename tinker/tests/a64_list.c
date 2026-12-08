/* Writes every kind of instruction a64.c makes, twice: as our bytes
 * (a64_list.bin) and as assembly text (a64_list.s). a64_check.py assembles
 * the text with clang and checks the two match, instruction by
 * instruction. Built and run on the Mac or Linux. */

#include "../a64.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>

static struct a64 a;
static FILE *s;

/* After each of our instructions, the same in text. A call that makes
 * several instructions (mov_imm) gets several lines. */
static void say(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(s, fmt, ap);
    va_end(ap);
    fputc('\n', s);
}

static void place(int label)
{
    a64_place(&a, label);
    say("L%d:", label);
}

/* mov_imm makes 1 to 4 instructions: `text` is what it should make. */
static void imm(int rd, unsigned long long v, const char *text)
{
    a64_mov_imm(&a, rd, v);
    fprintf(s, "%s\n", text);
}

int main(void)
{
    a64_init(&a);
    s = fopen("a64_list.s", "w");
    if (!s)
        return 1;
    say(".text");

    int back = a64_label(&a), fwd = a64_label(&a), far = a64_label(&a), str = a64_label(&a);
    place(back);

    /* Moving numbers */
    a64_movz(&a, 0, 0x1234, 0);   say("movz x0, #0x1234");
    a64_movz(&a, 5, 0xbeef, 48);  say("movz x5, #0xbeef, lsl #48");
    a64_movk(&a, 30, 0xffff, 16); say("movk x30, #0xffff, lsl #16");
    a64_movn(&a, 17, 7, 32);      say("movn x17, #7, lsl #32");
    imm(3, 0, "movz x3, #0");
    imm(3, 42, "movz x3, #42");
    imm(3, 0x10000, "movz x3, #1, lsl #16");
    imm(3, 0x123456789abcdef0ULL,
        "movz x3, #0xdef0\nmovk x3, #0x9abc, lsl #16\nmovk x3, #0x5678, lsl #32\nmovk x3, #0x1234, lsl #48");
    imm(3, (unsigned long long)-1, "movn x3, #0");
    imm(3, (unsigned long long)-2, "movn x3, #1");
    imm(3, 0xffffffff12345678ULL, "movn x3, #0xa987\nmovk x3, #0x1234, lsl #16");
    imm(3, 0x100000000ULL, "movz x3, #1, lsl #32");
    a64_mov(&a, 1, 2);            say("mov x1, x2");
    a64_mov(&a, 1, A64_XZR);      say("mov x1, xzr");
    a64_mov_sp(&a, A64_FP, A64_SP); say("mov x29, sp");
    a64_mov_sp(&a, A64_SP, 9);    say("mov sp, x9");

    /* Sums */
    a64_add_imm(&a, 0, 1, 0);       say("add x0, x1, #0");
    a64_add_imm(&a, A64_SP, A64_SP, 4095); say("add sp, sp, #4095");
    a64_add_imm(&a, 2, 3, 4096);    say("add x2, x3, #1, lsl #12");
    a64_sub_imm(&a, A64_SP, A64_SP, 32); say("sub sp, sp, #32");
    a64_adds_imm(&a, 4, 5, 1);      say("adds x4, x5, #1");
    a64_subs_imm(&a, 4, 5, 77);     say("subs x4, x5, #77");
    a64_cmp_imm(&a, 6, 100);        say("cmp x6, #100");
    a64_add(&a, 0, 1, 2);           say("add x0, x1, x2");
    a64_adds(&a, 3, 4, 5);          say("adds x3, x4, x5");
    a64_sub(&a, 28, 27, 26);        say("sub x28, x27, x26");
    a64_subs(&a, 7, 8, 9);          say("subs x7, x8, x9");
    a64_cmp(&a, 10, 11);            say("cmp x10, x11");
    a64_neg(&a, 12, 13);            say("neg x12, x13");
    a64_mul(&a, 14, 15, 16);        say("mul x14, x15, x16");
    a64_msub(&a, 0, 1, 2, 3);       say("msub x0, x1, x2, x3");
    a64_sdiv(&a, 17, 18, 19);       say("sdiv x17, x18, x19");
    a64_smulh(&a, 2, 0, 1);         say("smulh x2, x0, x1");
    a64_smulh(&a, 28, 27, 26);      say("smulh x28, x27, x26");
    a64_udiv(&a, 20, 21, 22);       say("udiv x20, x21, x22");

    /* Bits */
    a64_and(&a, 0, 1, 2);  say("and x0, x1, x2");
    a64_orr(&a, 3, 4, 5);  say("orr x3, x4, x5");
    a64_eor(&a, 6, 7, 8);  say("eor x6, x7, x8");
    a64_mvn(&a, 9, 10);    say("mvn x9, x10");
    a64_lsl(&a, 0, 1, 2);  say("lsl x0, x1, x2");
    a64_lsr(&a, 0, 1, 2);  say("lsr x0, x1, x2");
    a64_asr(&a, 0, 1, 2);  say("asr x0, x1, x2");

    /* Choosing */
    a64_csel(&a, 0, 1, 2, A64_LT); say("csel x0, x1, x2, lt");
    a64_cset(&a, 3, A64_EQ);       say("cset x3, eq");
    a64_cset(&a, 3, A64_GE);       say("cset x3, ge");
    a64_cset(&a, 3, A64_HI);       say("cset x3, hi");

    /* Branches */
    a64_b(&a, back);               say("b L%d", back);
    a64_b(&a, fwd);                say("b L%d", fwd);
    a64_bl(&a, back);              say("bl L%d", back);
    a64_bl(&a, far);               say("bl L%d", far);
    a64_b_cond(&a, A64_NE, back);  say("b.ne L%d", back);
    a64_b_cond(&a, A64_LE, fwd);   say("b.le L%d", fwd);
    a64_cbz(&a, 4, back);          say("cbz x4, L%d", back);
    a64_cbnz(&a, 5, fwd);          say("cbnz x5, L%d", fwd);
    place(fwd);
    a64_br(&a, 16);                say("br x16");
    a64_blr(&a, 17);               say("blr x17");
    a64_ret(&a);                   say("ret");

    /* Memory */
    a64_ldr(&a, 0, A64_SP, 0);     say("ldr x0, [sp]");
    a64_ldr(&a, 1, 2, 32760);      say("ldr x1, [x2, #32760]");
    a64_ldr(&a, 1, A64_FP, -8);    say("ldur x1, [x29, #-8]");
    a64_ldr(&a, 1, 2, 12);         say("ldur x1, [x2, #12]");
    a64_str(&a, 3, A64_SP, 16);    say("str x3, [sp, #16]");
    a64_str(&a, 3, A64_FP, -256);  say("stur x3, [x29, #-256]");
    a64_ldrw(&a, 4, 5, 8);         say("ldr w4, [x5, #8]");
    a64_strw(&a, 4, 5, 16380);     say("str w4, [x5, #16380]");
    a64_ldrb(&a, 6, 7, 0);         say("ldrb w6, [x7]");
    a64_strb(&a, 6, 7, 4095);      say("strb w6, [x7, #4095]");
    a64_stp(&a, 19, 20, A64_SP, 16);        say("stp x19, x20, [sp, #16]");
    a64_ldp(&a, 19, 20, A64_SP, -512);      say("ldp x19, x20, [sp, #-512]");
    a64_stp_pre(&a, A64_FP, A64_LR, A64_SP, -16); say("stp x29, x30, [sp, #-16]!");
    a64_ldp_post(&a, A64_FP, A64_LR, A64_SP, 16); say("ldp x29, x30, [sp], #16");

    /* Addresses */
    a64_adr(&a, 0, str);           say("adr x0, L%d", str);
    a64_adr(&a, 1, back);          say("adr x1, L%d", back);
    a64_adr_raw(&a, 2, 0);         say("adr x2, .");
    a64_adr_raw(&a, 2, 4);         say("adr x2, . + 4");
    a64_adr_raw(&a, 2, -12);       say("adr x2, . - 12");

    /* The system */
    a64_svc(&a, 0);    say("svc #0");
    a64_svc(&a, 7);    say("svc #7");
    a64_nop(&a);       say("nop");

    /* Decimals */
    a64_fadd(&a, 0, 1, 2);       say("fadd d0, d1, d2");
    a64_fsub(&a, 3, 4, 5);       say("fsub d3, d4, d5");
    a64_fmul(&a, 6, 7, 8);       say("fmul d6, d7, d8");
    a64_fdiv(&a, 29, 30, 31);    say("fdiv d29, d30, d31");
    a64_fneg(&a, 1, 2);          say("fneg d1, d2");
    a64_fmov(&a, 3, 4);          say("fmov d3, d4");
    a64_fmov_from_x(&a, 5, 6);   say("fmov d5, x6");
    a64_fmov_to_x(&a, 7, 8);     say("fmov x7, d8");
    a64_scvtf(&a, 9, 10);        say("scvtf d9, x10");
    a64_fcvtzs(&a, 11, 12);      say("fcvtzs x11, d12");
    a64_fcmp(&a, 13, 14);        say("fcmp d13, d14");
    a64_ldr_d(&a, 0, A64_SP, 8); say("ldr d0, [sp, #8]");
    a64_str_d(&a, 31, 3, 32760); say("str d31, [x3, #32760]");

    /* Raw bytes, and a far label */
    place(str);
    a64_bytes(&a, "Hello", 5);   say(".byte 0x48,0x65,0x6c,0x6c,0x6f,0,0,0");
    for (int i = 0; i < 3000; i++) {
        a64_nop(&a);
        say("nop");
    }
    place(far);
    a64_ret(&a);                 say("ret");

    fclose(s);
    if (!a64_finish(&a)) {
        fprintf(stderr, "a64: %s\n", a.error);
        return 1;
    }
    FILE *b = fopen("a64_list.bin", "wb");
    if (!b)
        return 1;
    fwrite(a.code, 4, a.count, b);
    fclose(b);
    printf("%zu instructions written\n", a.count);

    /* Mistakes must be caught, not written silently. */
    int caught = 0, cases = 0;
#define MUST_FAIL(code) do { struct a64 t; a64_init(&t); code; a64_finish(&t); cases++; \
        if (t.error) caught++; else fprintf(stderr, "not caught: %s\n", #code); a64_free(&t); } while (0)
    MUST_FAIL(a64_add_imm(&t, 0, 1, 4097));
    MUST_FAIL(a64_ldr(&t, 0, 1, 32768));
    MUST_FAIL(a64_ldr(&t, 0, 1, -257));
    MUST_FAIL(a64_ldrw(&t, 0, 1, 2));
    MUST_FAIL(a64_stp(&t, 0, 1, A64_SP, 4));
    MUST_FAIL(a64_stp(&t, 0, 1, A64_SP, 512));
    MUST_FAIL(a64_movz(&t, 0, 1, 8));
    MUST_FAIL(a64_add(&t, 32, 1, 2));
    MUST_FAIL(a64_cset(&t, 0, A64_AL));
    MUST_FAIL({ int l = a64_label(&t); a64_b(&t, l); });              /* never placed */
    MUST_FAIL({ int l = a64_label(&t); a64_place(&t, l); a64_place(&t, l); });
    MUST_FAIL(a64_b(&t, 5));                                          /* no such label */
    MUST_FAIL({ int l = a64_label(&t); a64_place(&t, l);
                for (int i = 0; i < (1 << 18) + 1; i++) a64_nop(&t);
                a64_cbz(&t, 0, l); });                                /* too far for cbz */
    printf("%d of %d mistakes caught\n", caught, cases);
    a64_free(&a);
    return caught == cases ? 0 : 1;
}
