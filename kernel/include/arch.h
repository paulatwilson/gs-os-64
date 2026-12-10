/* Small CPU helpers for 64-bit ARM. */
#ifndef ARCH_H
#define ARCH_H

#include "types.h"

#define read_sysreg(r) ({ u64 _v; __asm__ volatile("mrs %0, " #r : "=r"(_v)); _v; })
#define write_sysreg(r, v) __asm__ volatile("msr " #r ", %0" :: "r"((u64)(v)))

static inline void isb(void) { __asm__ volatile("isb" ::: "memory"); }
static inline void dsb(void) { __asm__ volatile("dsb sy" ::: "memory"); }
static inline void wfi(void) { __asm__ volatile("wfi"); }

static inline void irq_enable(void)  { __asm__ volatile("msr daifclr, #2" ::: "memory"); }
static inline void irq_disable(void) { __asm__ volatile("msr daifset, #2" ::: "memory"); }

#define DAIF_IRQ (1UL << 7)

/* Turn interrupts off and remember whether they were on. */
static inline u64 irq_save(void)
{
    u64 flags = read_sysreg(daif);
    irq_disable();
    return flags;
}

static inline void irq_restore(u64 flags) { write_sysreg(daif, flags); }

/* Ask the scheduler to switch now (a voluntary "yield"). */
static inline void arch_yield(void) { __asm__ volatile("svc #0" ::: "memory"); }

static inline u32 arch_current_el(void) { return (read_sysreg(CurrentEL) >> 2) & 3; }

/* Code just written into memory (a program being loaded): push it out of
 * the data cache and drop any old copy from the instruction cache, so the
 * CPU runs what was written. Real ARM chips (the M1 under hvf, the Pi)
 * keep the two caches apart; QEMU's emulation doesn't, which is why
 * leaving this out only showed under hvf. */
static inline void arch_push_code(const void *start, u64 len)    /* each piece written... */
{
    u64 ctr = read_sysreg(ctr_el0);
    u64 line = 4UL << ((ctr >> 16) & 0xf);          /* the smallest data cache line */
    u64 a = (u64)start & ~(line - 1), end = (u64)start + len;
    for (; a < end; a += line)
        __asm__ volatile("dc cvau, %0" :: "r"(a) : "memory");
}

static inline void arch_code_ready(void)                         /* ...then once at the end */
{
    __asm__ volatile("dsb ish\n\tic ialluis\n\tdsb ish\n\tisb" ::: "memory");
}

/* PAN ("privileged access never"): while it is on, the kernel can't touch
 * program memory at all, so a kernel bug can't quietly read or write a
 * program's data. Copies to or from programs use checked physical aliases
 * with PAN still on (see copy_from_user and copy_to_user).
 * Older CPUs (ARMv8.0, like the Cortex-A72) don't have it; mmu_init checks.
 * The instructions are spelled out as numbers because the assembler,
 * targeting the A72, doesn't know them. */
extern bool arch_has_pan;

#define PSTATE_PAN (1UL << 22)

static inline void user_access_begin(void)
{
    if (arch_has_pan)
        __asm__ volatile(".inst 0xd500409f" ::: "memory");   /* msr pan, #0 */
}

static inline void user_access_end(void)
{
    if (arch_has_pan)
        __asm__ volatile(".inst 0xd500419f" ::: "memory");   /* msr pan, #1 */
}

/* The PSTATE bits a new kernel task starts with, on top of its mode. */
static inline u64 arch_kernel_pstate(void) { return arch_has_pan ? PSTATE_PAN : 0; }

void mmu_init(void);
void exceptions_init(void);

#endif
