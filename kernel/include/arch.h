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

void mmu_init(void);
void exceptions_init(void);

#endif
