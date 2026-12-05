/* GS/OS 64: decimal numbers (floating point) for programs.
 *
 * The CPU has two sets of working registers: x0 to x30 for whole
 * numbers, and v0 to v31 (with FPCR and FPSR, its settings and flags)
 * for decimals. The kernel is built to use only the first set
 * (-mgeneral-regs-only), so the decimal registers always hold the
 * running program's values. When the scheduler switches programs it
 * saves them for the old task and loads them for the new one
 * (sched_switch), so programs never spoil each other's decimals.
 *
 * struct fp_state (sched.h): 32 registers of 16 bytes, then FPCR and
 * FPSR: 520 bytes, 16-byte aligned. */

.text

/* Let both the kernel and programs use the decimal registers
 * (CPACR_EL1.FPEN = 0b11). Without this, any decimal instruction traps. */
.global fp_enable
fp_enable:
    mrs x0, cpacr_el1
    orr x0, x0, #(3 << 20)
    msr cpacr_el1, x0
    isb
    ret

/* fp_save(struct fp_state *to) */
.global fp_save
fp_save:
    stp q0,  q1,  [x0, #0]
    stp q2,  q3,  [x0, #32]
    stp q4,  q5,  [x0, #64]
    stp q6,  q7,  [x0, #96]
    stp q8,  q9,  [x0, #128]
    stp q10, q11, [x0, #160]
    stp q12, q13, [x0, #192]
    stp q14, q15, [x0, #224]
    stp q16, q17, [x0, #256]
    stp q18, q19, [x0, #288]
    stp q20, q21, [x0, #320]
    stp q22, q23, [x0, #352]
    stp q24, q25, [x0, #384]
    stp q26, q27, [x0, #416]
    stp q28, q29, [x0, #448]
    stp q30, q31, [x0, #480]
    mrs x1, fpcr
    mrs x2, fpsr
    str w1, [x0, #512]
    str w2, [x0, #516]
    ret

/* fp_load(const struct fp_state *from) */
.global fp_load
fp_load:
    ldp q0,  q1,  [x0, #0]
    ldp q2,  q3,  [x0, #32]
    ldp q4,  q5,  [x0, #64]
    ldp q6,  q7,  [x0, #96]
    ldp q8,  q9,  [x0, #128]
    ldp q10, q11, [x0, #160]
    ldp q12, q13, [x0, #192]
    ldp q14, q15, [x0, #224]
    ldp q16, q17, [x0, #256]
    ldp q18, q19, [x0, #288]
    ldp q20, q21, [x0, #320]
    ldp q22, q23, [x0, #352]
    ldp q24, q25, [x0, #384]
    ldp q26, q27, [x0, #416]
    ldp q28, q29, [x0, #448]
    ldp q30, q31, [x0, #480]
    ldr w1, [x0, #512]
    ldr w2, [x0, #516]
    msr fpsr, x2
    /* FPCR (rounding and similar settings) is almost always the same for
     * every program; writing it is slow on some CPUs (and in QEMU), so
     * only when it differs. */
    mrs x3, fpcr
    cmp x1, x3
    b.eq 1f
    msr fpcr, x1
1:  ret
