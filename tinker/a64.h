/* Writing ARM64 instructions, for Tinker's back end.
 *
 * Each call adds one instruction (4 bytes) to a growing block of code.
 * Nothing is assembled from text: every function builds the instruction's
 * bits itself (see a64.c, and tinker/tests/a64_check.py, which checks them
 * against clang's own assembler, byte for byte).
 *
 * Registers are numbers 0 to 31. Number 31 means the stack pointer (SP) in
 * some instructions and the zero register (XZR) in others; each function
 * says which. Everything here is 64-bit (X and D registers), except the
 * byte and 32-bit loads and stores.
 *
 * Labels are places in the code that branches can aim at before the place
 * is known. a64_finish fills in every branch once all labels are placed.
 *
 * Mistakes (an offset that doesn't fit, a label never placed) are the
 * compiler's own bugs, not the programmer's: the first one is kept in
 * `error`, and the code is no good. */
#ifndef A64_H
#define A64_H

#include "types.h"

enum {
    A64_X0 = 0, A64_X1, A64_X2, A64_X3, A64_X4, A64_X5, A64_X6, A64_X7,
    A64_X8, A64_X9, A64_X10, A64_X11, A64_X12, A64_X13, A64_X14, A64_X15,
    A64_X16, A64_X17, A64_X18, A64_X19, A64_X20, A64_X21, A64_X22, A64_X23,
    A64_X24, A64_X25, A64_X26, A64_X27, A64_X28,
    A64_FP = 29,            /* frame pointer, x29 */
    A64_LR = 30,            /* link register, x30: where ret goes back to */
    A64_SP = 31,            /* the stack pointer, where an instruction allows it */
    A64_XZR = 31,           /* zero, where an instruction means that instead */
};

/* Conditions, for b.cond, csel and cset. */
enum a64_cond {
    A64_EQ = 0, A64_NE, A64_HS, A64_LO, A64_MI, A64_PL, A64_VS, A64_VC,
    A64_HI, A64_LS, A64_GE, A64_LT, A64_GT, A64_LE, A64_AL,
};

struct a64_fixup;

struct a64 {
    u32 *code;              /* the instructions so far */
    usize count, room;      /* how many, and how many fit before growing */
    usize *labels;          /* each label's instruction number, or A64_UNPLACED */
    usize label_count, label_room;
    struct a64_fixup *fixups;
    usize fixup_count, fixup_room;
    const char *error;      /* the first mistake, or NULL */
};

#define A64_UNPLACED ((usize)-1)

void a64_init(struct a64 *a);
void a64_free(struct a64 *a);

/* Where the next instruction goes, counted in instructions (not bytes). */
usize a64_here(const struct a64 *a);
void  a64_word(struct a64 *a, u32 word);     /* one instruction, as it is */
/* Raw bytes in the code (text for ADR to point at), padded to 4 bytes. */
void  a64_bytes(struct a64 *a, const void *data, usize len);

/* Labels. */
int   a64_label(struct a64 *a);              /* a new, unplaced label */
void  a64_place(struct a64 *a, int label);   /* it's here */
/* Fill in every branch to a label. Returns false on a mistake (see error). */
bool  a64_finish(struct a64 *a);

/* ---- Moving numbers ---- */
void a64_movz(struct a64 *a, int rd, u16 imm, int shift);   /* shift 0, 16, 32 or 48 */
void a64_movk(struct a64 *a, int rd, u16 imm, int shift);
void a64_movn(struct a64 *a, int rd, u16 imm, int shift);
void a64_mov_imm(struct a64 *a, int rd, u64 value);         /* any number, 1 to 4 instructions */
void a64_mov(struct a64 *a, int rd, int rm);                /* rd = rm (XZR allowed, not SP) */
void a64_mov_sp(struct a64 *a, int rd, int rn);             /* to or from SP */

/* ---- Sums. rd and rn may be SP in the _imm forms (not adds/subs' rd) ---- */
void a64_add_imm(struct a64 *a, int rd, int rn, u32 imm);   /* 0 to 4095, or a multiple of 4096 */
void a64_sub_imm(struct a64 *a, int rd, int rn, u32 imm);
void a64_adds_imm(struct a64 *a, int rd, int rn, u32 imm);
void a64_subs_imm(struct a64 *a, int rd, int rn, u32 imm);
void a64_cmp_imm(struct a64 *a, int rn, u32 imm);
/* Register forms: 31 is XZR. */
void a64_add(struct a64 *a, int rd, int rn, int rm);
void a64_sub(struct a64 *a, int rd, int rn, int rm);
void a64_adds(struct a64 *a, int rd, int rn, int rm);
void a64_subs(struct a64 *a, int rd, int rn, int rm);
void a64_cmp(struct a64 *a, int rn, int rm);
void a64_neg(struct a64 *a, int rd, int rm);
void a64_mul(struct a64 *a, int rd, int rn, int rm);
void a64_msub(struct a64 *a, int rd, int rn, int rm, int ra);   /* rd = ra - rn * rm */
void a64_sdiv(struct a64 *a, int rd, int rn, int rm);
void a64_smulh(struct a64 *a, int rd, int rn, int rm);     /* the top 64 bits of rn * rm, signed */
void a64_udiv(struct a64 *a, int rd, int rn, int rm);

/* ---- Bits ---- */
void a64_and(struct a64 *a, int rd, int rn, int rm);
void a64_orr(struct a64 *a, int rd, int rn, int rm);
void a64_eor(struct a64 *a, int rd, int rn, int rm);
void a64_mvn(struct a64 *a, int rd, int rm);
void a64_lsl(struct a64 *a, int rd, int rn, int rm);        /* by a register */
void a64_lsr(struct a64 *a, int rd, int rn, int rm);
void a64_asr(struct a64 *a, int rd, int rn, int rm);

/* ---- Choosing ---- */
void a64_csel(struct a64 *a, int rd, int rn, int rm, enum a64_cond c);
void a64_cset(struct a64 *a, int rd, enum a64_cond c);      /* rd = 1 if c, else 0 */

/* ---- Branches: to a label ---- */
void a64_b(struct a64 *a, int label);
void a64_bl(struct a64 *a, int label);
void a64_b_cond(struct a64 *a, enum a64_cond c, int label);
void a64_cbz(struct a64 *a, int rt, int label);
void a64_cbnz(struct a64 *a, int rt, int label);
/* ... and to a register */
void a64_br(struct a64 *a, int rn);
void a64_blr(struct a64 *a, int rn);
void a64_ret(struct a64 *a);

/* ---- Memory. rn may be SP. Offsets in bytes ---- */
void a64_ldr(struct a64 *a, int rt, int rn, i64 off);       /* 64-bit: picks the right form */
void a64_str(struct a64 *a, int rt, int rn, i64 off);
void a64_ldrw(struct a64 *a, int rt, int rn, u32 off);      /* 32-bit, zero-extended */
void a64_strw(struct a64 *a, int rt, int rn, u32 off);
void a64_ldrb(struct a64 *a, int rt, int rn, u32 off);      /* one byte, zero-extended */
void a64_strb(struct a64 *a, int rt, int rn, u32 off);
/* Pairs, for saving registers: [rn + off] */
void a64_stp(struct a64 *a, int rt, int rt2, int rn, i32 off);
void a64_ldp(struct a64 *a, int rt, int rt2, int rn, i32 off);
void a64_stp_pre(struct a64 *a, int rt, int rt2, int rn, i32 off);   /* rn += off, then store */
void a64_ldp_post(struct a64 *a, int rt, int rt2, int rn, i32 off);  /* load, then rn += off */

/* ---- Addresses ---- */
void a64_adr(struct a64 *a, int rd, int label);             /* rd = the label's address */
void a64_adr_raw(struct a64 *a, int rd, i32 bytes);         /* rd = here + bytes */
void a64_adrp_raw(struct a64 *a, int rd, i64 pages);        /* rd = here's page + pages * 4096 */

/* ---- The system ---- */
void a64_svc(struct a64 *a, u16 imm);
void a64_nop(struct a64 *a);

/* ---- Decimals (D registers, 64-bit floats) ---- */
void a64_fadd(struct a64 *a, int dd, int dn, int dm);
void a64_fsub(struct a64 *a, int dd, int dn, int dm);
void a64_fmul(struct a64 *a, int dd, int dn, int dm);
void a64_fdiv(struct a64 *a, int dd, int dn, int dm);
void a64_fneg(struct a64 *a, int dd, int dn);
void a64_fmov(struct a64 *a, int dd, int dn);
void a64_fmov_from_x(struct a64 *a, int dd, int xn);        /* the bits, unchanged */
void a64_fmov_to_x(struct a64 *a, int xd, int dn);
void a64_scvtf(struct a64 *a, int dd, int xn);              /* int to float */
void a64_fcvtzs(struct a64 *a, int xd, int dn);             /* float to int, towards zero */
void a64_fcmp(struct a64 *a, int dn, int dm);
void a64_ldr_d(struct a64 *a, int dt, int rn, u32 off);
void a64_str_d(struct a64 *a, int dt, int rn, u32 off);

#endif
