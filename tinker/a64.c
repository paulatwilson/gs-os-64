/* Writing ARM64 instructions: see a64.h.
 *
 * The numbers here are the instructions' fixed bits, from the Arm
 * Architecture Reference Manual (Armv8-A), each checked against clang's
 * assembler by tinker/tests/a64_check.py. */

#include "a64.h"
#include <stdlib.h>
#include <string.h>

enum fixup_kind { FIX_B26, FIX_B19, FIX_ADR21 };

struct a64_fixup {
    usize at;               /* the instruction to fill in */
    int label;
    enum fixup_kind kind;
};

static void fail(struct a64 *a, const char *why)
{
    if (!a->error)
        a->error = why;
}

/* Grow an array by doubling. False (and the mistake kept) if there's no room. */
static bool grow(struct a64 *a, void **items, usize *room, usize need, usize size)
{
    if (need <= *room)
        return true;
    usize n = *room ? *room * 2 : 64;
    while (n < need)
        n *= 2;
    void *p = realloc(*items, n * size);
    if (!p) {
        fail(a, "out of memory");
        return false;
    }
    *items = p;
    *room = n;
    return true;
}

void a64_init(struct a64 *a)
{
    memset(a, 0, sizeof(*a));
}

void a64_free(struct a64 *a)
{
    free(a->code);
    free(a->labels);
    free(a->fixups);
    memset(a, 0, sizeof(*a));
}

usize a64_here(const struct a64 *a)
{
    return a->count;
}

void a64_word(struct a64 *a, u32 word)
{
    if (!grow(a, (void **)&a->code, &a->room, a->count + 1, sizeof(u32)))
        return;
    a->code[a->count++] = word;
}

void a64_bytes(struct a64 *a, const void *data, usize len)
{
    const u8 *p = data;
    for (usize i = 0; i < len; i += 4) {
        u8 w[4] = {0, 0, 0, 0};
        for (usize j = 0; j < 4 && i + j < len; j++)
            w[j] = p[i + j];
        a64_word(a, (u32)w[0] | (u32)w[1] << 8 | (u32)w[2] << 16 | (u32)w[3] << 24);
    }
}

/* ---- Labels ---- */

int a64_label(struct a64 *a)
{
    if (!grow(a, (void **)&a->labels, &a->label_room, a->label_count + 1, sizeof(usize)))
        return 0;
    a->labels[a->label_count] = A64_UNPLACED;
    return (int)a->label_count++;
}

void a64_place(struct a64 *a, int label)
{
    if (label < 0 || (usize)label >= a->label_count) {
        fail(a, "no such label");
        return;
    }
    if (a->labels[label] != A64_UNPLACED)
        fail(a, "a label placed twice");
    a->labels[label] = a->count;
}

static void to_label(struct a64 *a, u32 word, int label, enum fixup_kind kind)
{
    if (label < 0 || (usize)label >= a->label_count) {
        fail(a, "no such label");
        return;
    }
    if (!grow(a, (void **)&a->fixups, &a->fixup_room, a->fixup_count + 1, sizeof(struct a64_fixup)))
        return;
    a->fixups[a->fixup_count++] = (struct a64_fixup){ a->count, label, kind };
    a64_word(a, word);                  /* filled in by a64_finish */
}

bool a64_finish(struct a64 *a)
{
    for (usize i = 0; i < a->fixup_count && !a->error; i++) {
        struct a64_fixup *f = &a->fixups[i];
        usize target = a->labels[f->label];
        if (target == A64_UNPLACED) {
            fail(a, "a branch to a label that was never placed");
            break;
        }
        i64 words = (i64)target - (i64)f->at;
        u32 *w = &a->code[f->at];
        switch (f->kind) {
        case FIX_B26:
            if (words < -(1 << 25) || words >= (1 << 25))
                fail(a, "a branch too far");
            *w |= (u32)words & 0x3ffffff;
            break;
        case FIX_B19:
            if (words < -(1 << 18) || words >= (1 << 18))
                fail(a, "a conditional branch too far");
            *w |= ((u32)words & 0x7ffff) << 5;
            break;
        case FIX_ADR21: {
            i64 bytes = words * 4;
            if (bytes < -(1 << 20) || bytes >= (1 << 20))
                fail(a, "an address too far for adr");
            u32 v = (u32)bytes & 0x1fffff;
            *w |= (v & 3) << 29 | (v >> 2) << 5;
            break;
        }
        }
    }
    return !a->error;
}

/* ---- Checking registers and numbers ---- */

static u32 reg(struct a64 *a, int r)
{
    if (r < 0 || r > 31)
        fail(a, "a register out of range");
    return (u32)r & 31;
}

/* ---- Moving numbers ---- */

static void mov_wide(struct a64 *a, u32 op, int rd, u16 imm, int shift)
{
    if (shift != 0 && shift != 16 && shift != 32 && shift != 48)
        fail(a, "a move's shift must be 0, 16, 32 or 48");
    a64_word(a, op | (u32)(shift / 16) << 21 | (u32)imm << 5 | reg(a, rd));
}

void a64_movz(struct a64 *a, int rd, u16 imm, int shift) { mov_wide(a, 0xD2800000, rd, imm, shift); }
void a64_movk(struct a64 *a, int rd, u16 imm, int shift) { mov_wide(a, 0xF2800000, rd, imm, shift); }
void a64_movn(struct a64 *a, int rd, u16 imm, int shift) { mov_wide(a, 0x92800000, rd, imm, shift); }

void a64_mov_imm(struct a64 *a, int rd, u64 value)
{
    int zeros = 0, ones = 0;
    for (int i = 0; i < 4; i++) {
        u16 part = (u16)(value >> (i * 16));
        zeros += part == 0;
        ones += part == 0xffff;
    }
    /* Mostly ones (a small negative number): start from all ones. */
    bool inverted = ones > zeros;
    u16 skip = inverted ? 0xffff : 0;
    bool first = true;
    for (int i = 0; i < 4; i++) {
        u16 part = (u16)(value >> (i * 16));
        if (part == skip)
            continue;
        if (first)
            inverted ? a64_movn(a, rd, (u16)~part, i * 16) : a64_movz(a, rd, part, i * 16);
        else
            a64_movk(a, rd, part, i * 16);
        first = false;
    }
    if (first)                          /* 0, or all ones */
        inverted ? a64_movn(a, rd, 0, 0) : a64_movz(a, rd, 0, 0);
}

void a64_mov(struct a64 *a, int rd, int rm) { a64_orr(a, rd, A64_XZR, rm); }
void a64_mov_sp(struct a64 *a, int rd, int rn) { a64_add_imm(a, rd, rn, 0); }

/* ---- Sums ---- */

static void add_sub_imm(struct a64 *a, u32 op, int rd, int rn, u32 imm)
{
    u32 shift = 0;
    if (imm > 4095) {
        if (imm & 4095 || imm >> 12 > 4095)
            fail(a, "a number too big for one add or sub");
        imm >>= 12;
        shift = 1;
    }
    a64_word(a, op | shift << 22 | imm << 10 | reg(a, rn) << 5 | reg(a, rd));
}

void a64_add_imm(struct a64 *a, int rd, int rn, u32 imm)  { add_sub_imm(a, 0x91000000, rd, rn, imm); }
void a64_adds_imm(struct a64 *a, int rd, int rn, u32 imm) { add_sub_imm(a, 0xB1000000, rd, rn, imm); }
void a64_sub_imm(struct a64 *a, int rd, int rn, u32 imm)  { add_sub_imm(a, 0xD1000000, rd, rn, imm); }
void a64_subs_imm(struct a64 *a, int rd, int rn, u32 imm) { add_sub_imm(a, 0xF1000000, rd, rn, imm); }
void a64_cmp_imm(struct a64 *a, int rn, u32 imm)          { a64_subs_imm(a, A64_XZR, rn, imm); }

static void three(struct a64 *a, u32 op, int rd, int rn, int rm)
{
    a64_word(a, op | reg(a, rm) << 16 | reg(a, rn) << 5 | reg(a, rd));
}

void a64_add(struct a64 *a, int rd, int rn, int rm)  { three(a, 0x8B000000, rd, rn, rm); }
void a64_adds(struct a64 *a, int rd, int rn, int rm) { three(a, 0xAB000000, rd, rn, rm); }
void a64_sub(struct a64 *a, int rd, int rn, int rm)  { three(a, 0xCB000000, rd, rn, rm); }
void a64_subs(struct a64 *a, int rd, int rn, int rm) { three(a, 0xEB000000, rd, rn, rm); }
void a64_cmp(struct a64 *a, int rn, int rm)          { a64_subs(a, A64_XZR, rn, rm); }
void a64_neg(struct a64 *a, int rd, int rm)          { a64_sub(a, rd, A64_XZR, rm); }
void a64_mul(struct a64 *a, int rd, int rn, int rm)  { a64_word(a, 0x9B007C00 | reg(a, rm) << 16 | reg(a, rn) << 5 | reg(a, rd)); }
void a64_sdiv(struct a64 *a, int rd, int rn, int rm) { three(a, 0x9AC00C00, rd, rn, rm); }
void a64_smulh(struct a64 *a, int rd, int rn, int rm) { a64_word(a, 0x9B407C00 | reg(a, rm) << 16 | reg(a, rn) << 5 | reg(a, rd)); }
void a64_udiv(struct a64 *a, int rd, int rn, int rm) { three(a, 0x9AC00800, rd, rn, rm); }

void a64_msub(struct a64 *a, int rd, int rn, int rm, int ra)
{
    a64_word(a, 0x9B008000 | reg(a, rm) << 16 | reg(a, ra) << 10 | reg(a, rn) << 5 | reg(a, rd));
}

/* ---- Bits ---- */

void a64_and(struct a64 *a, int rd, int rn, int rm) { three(a, 0x8A000000, rd, rn, rm); }
void a64_orr(struct a64 *a, int rd, int rn, int rm) { three(a, 0xAA000000, rd, rn, rm); }
void a64_eor(struct a64 *a, int rd, int rn, int rm) { three(a, 0xCA000000, rd, rn, rm); }
void a64_mvn(struct a64 *a, int rd, int rm)         { three(a, 0xAA200000, rd, A64_XZR, rm); }
void a64_lsl(struct a64 *a, int rd, int rn, int rm) { three(a, 0x9AC02000, rd, rn, rm); }
void a64_lsr(struct a64 *a, int rd, int rn, int rm) { three(a, 0x9AC02400, rd, rn, rm); }
void a64_asr(struct a64 *a, int rd, int rn, int rm) { three(a, 0x9AC02800, rd, rn, rm); }

/* ---- Choosing ---- */

void a64_csel(struct a64 *a, int rd, int rn, int rm, enum a64_cond c)
{
    a64_word(a, 0x9A800000 | reg(a, rm) << 16 | ((u32)c & 15) << 12 | reg(a, rn) << 5 | reg(a, rd));
}

void a64_cset(struct a64 *a, int rd, enum a64_cond c)
{
    if (c >= A64_AL)
        fail(a, "cset needs a real condition");
    /* csinc rd, xzr, xzr, (not c) */
    a64_word(a, 0x9A9F07E0 | ((u32)(c ^ 1) & 15) << 12 | reg(a, rd));
}

/* ---- Branches ---- */

void a64_b(struct a64 *a, int label)  { to_label(a, 0x14000000, label, FIX_B26); }
void a64_bl(struct a64 *a, int label) { to_label(a, 0x94000000, label, FIX_B26); }
void a64_b_cond(struct a64 *a, enum a64_cond c, int label) { to_label(a, 0x54000000 | ((u32)c & 15), label, FIX_B19); }
void a64_cbz(struct a64 *a, int rt, int label)  { to_label(a, 0xB4000000 | reg(a, rt), label, FIX_B19); }
void a64_cbnz(struct a64 *a, int rt, int label) { to_label(a, 0xB5000000 | reg(a, rt), label, FIX_B19); }
void a64_br(struct a64 *a, int rn)  { a64_word(a, 0xD61F0000 | reg(a, rn) << 5); }
void a64_blr(struct a64 *a, int rn) { a64_word(a, 0xD63F0000 | reg(a, rn) << 5); }
void a64_ret(struct a64 *a)         { a64_word(a, 0xD65F0000 | (u32)A64_LR << 5); }

/* ---- Memory ---- */

/* Unsigned offset, scaled by the size: off must be a multiple of size. */
static void mem_scaled(struct a64 *a, u32 op, int rt, int rn, u64 off, u32 size)
{
    if (off % size || off / size > 4095)
        fail(a, "a load or store offset that doesn't fit");
    a64_word(a, op | (u32)(off / size) << 10 | reg(a, rn) << 5 | reg(a, rt));
}

static void mem64(struct a64 *a, u32 scaled, u32 unscaled, int rt, int rn, i64 off)
{
    if (off >= 0 && off % 8 == 0 && off / 8 <= 4095)
        mem_scaled(a, scaled, rt, rn, (u64)off, 8);
    else if (off >= -256 && off < 256)
        a64_word(a, unscaled | ((u32)off & 0x1ff) << 12 | reg(a, rn) << 5 | reg(a, rt));
    else
        fail(a, "a load or store offset that doesn't fit");
}

void a64_ldr(struct a64 *a, int rt, int rn, i64 off)  { mem64(a, 0xF9400000, 0xF8400000, rt, rn, off); }
void a64_str(struct a64 *a, int rt, int rn, i64 off)  { mem64(a, 0xF9000000, 0xF8000000, rt, rn, off); }
void a64_ldrw(struct a64 *a, int rt, int rn, u32 off) { mem_scaled(a, 0xB9400000, rt, rn, off, 4); }
void a64_strw(struct a64 *a, int rt, int rn, u32 off) { mem_scaled(a, 0xB9000000, rt, rn, off, 4); }
void a64_ldrb(struct a64 *a, int rt, int rn, u32 off) { mem_scaled(a, 0x39400000, rt, rn, off, 1); }
void a64_strb(struct a64 *a, int rt, int rn, u32 off) { mem_scaled(a, 0x39000000, rt, rn, off, 1); }
void a64_ldr_d(struct a64 *a, int dt, int rn, u32 off) { mem_scaled(a, 0xFD400000, dt, rn, off, 8); }
void a64_str_d(struct a64 *a, int dt, int rn, u32 off) { mem_scaled(a, 0xFD000000, dt, rn, off, 8); }

static void pair(struct a64 *a, u32 op, int rt, int rt2, int rn, i32 off)
{
    if (off % 8 || off < -512 || off > 504)
        fail(a, "a pair offset that doesn't fit");
    a64_word(a, op | ((u32)(off / 8) & 0x7f) << 15 | reg(a, rt2) << 10 | reg(a, rn) << 5 | reg(a, rt));
}

void a64_stp(struct a64 *a, int rt, int rt2, int rn, i32 off)      { pair(a, 0xA9000000, rt, rt2, rn, off); }
void a64_ldp(struct a64 *a, int rt, int rt2, int rn, i32 off)      { pair(a, 0xA9400000, rt, rt2, rn, off); }
void a64_stp_pre(struct a64 *a, int rt, int rt2, int rn, i32 off)  { pair(a, 0xA9800000, rt, rt2, rn, off); }
void a64_ldp_post(struct a64 *a, int rt, int rt2, int rn, i32 off) { pair(a, 0xA8C00000, rt, rt2, rn, off); }

/* ---- Addresses ---- */

void a64_adr(struct a64 *a, int rd, int label) { to_label(a, 0x10000000 | reg(a, rd), label, FIX_ADR21); }

static void adr_form(struct a64 *a, u32 op, int rd, i64 v)
{
    if (v < -(1 << 20) || v >= (1 << 20))
        fail(a, "an address too far");
    u32 b = (u32)v & 0x1fffff;
    a64_word(a, op | (b & 3) << 29 | (b >> 2) << 5 | reg(a, rd));
}

void a64_adr_raw(struct a64 *a, int rd, i32 bytes)  { adr_form(a, 0x10000000, rd, bytes); }
void a64_adrp_raw(struct a64 *a, int rd, i64 pages) { adr_form(a, 0x90000000, rd, pages); }

/* ---- The system ---- */

void a64_svc(struct a64 *a, u16 imm) { a64_word(a, 0xD4000001 | (u32)imm << 5); }
void a64_nop(struct a64 *a)          { a64_word(a, 0xD503201F); }

/* ---- Decimals ---- */

void a64_fadd(struct a64 *a, int dd, int dn, int dm) { three(a, 0x1E602800, dd, dn, dm); }
void a64_fsub(struct a64 *a, int dd, int dn, int dm) { three(a, 0x1E603800, dd, dn, dm); }
void a64_fmul(struct a64 *a, int dd, int dn, int dm) { three(a, 0x1E600800, dd, dn, dm); }
void a64_fdiv(struct a64 *a, int dd, int dn, int dm) { three(a, 0x1E601800, dd, dn, dm); }

static void two(struct a64 *a, u32 op, int rd, int rn)
{
    a64_word(a, op | reg(a, rn) << 5 | reg(a, rd));
}

void a64_fneg(struct a64 *a, int dd, int dn)        { two(a, 0x1E614000, dd, dn); }
void a64_fmov(struct a64 *a, int dd, int dn)        { two(a, 0x1E604000, dd, dn); }
void a64_fmov_from_x(struct a64 *a, int dd, int xn) { two(a, 0x9E670000, dd, xn); }
void a64_fmov_to_x(struct a64 *a, int xd, int dn)   { two(a, 0x9E660000, xd, dn); }
void a64_scvtf(struct a64 *a, int dd, int xn)       { two(a, 0x9E620000, dd, xn); }
void a64_fcvtzs(struct a64 *a, int xd, int dn)      { two(a, 0x9E780000, xd, dn); }

void a64_fcmp(struct a64 *a, int dn, int dm)
{
    a64_word(a, 0x1E602000 | reg(a, dm) << 16 | reg(a, dn) << 5);
}
