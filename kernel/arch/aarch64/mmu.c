/* GS/OS 64 memory maps.
 *
 * The kernel uses a simple 1:1 map: the first gigabyte is hardware
 * (uncached), the second is RAM. Both are kernel-only.
 *
 * Each program gets its own map: a copy of the kernel's entries (which
 * the program itself can't touch), plus its own pages in the user area,
 * USER_BASE to USER_END. Switching programs means switching maps. */

#include "arch.h"
#include "mmu.h"
#include "pmm.h"
#include "kernel.h"

/* Descriptor bits */
#define DESC_BLOCK   0x1UL
#define DESC_TABLE   0x3UL
#define DESC_PAGE    0x3UL
#define ATTR(i)      ((u64)(i) << 2)
#define AP_KERNEL    (0UL << 6)            /* kernel read/write only */
#define AP_USER_RW   (1UL << 6)            /* program read/write */
#define AP_USER_RO   (3UL << 6)            /* program read only */
#define SH_INNER     (3UL << 8)
#define AF           (1UL << 10)
#define NOT_GLOBAL   (1UL << 11)
#define PXN          (1UL << 53)           /* kernel may not run this */
#define UXN          (1UL << 54)           /* program may not run this */
#define ADDR_MASK    0x0000fffffffff000UL

#define MAIR_DEVICE 0
#define MAIR_NORMAL 1

static u64 kernel_l1[512] __attribute__((aligned(4096)));

void mmu_init(void)
{
    kernel_l1[0] = 0x00000000UL | DESC_BLOCK | ATTR(MAIR_DEVICE) | AP_KERNEL | AF | PXN | UXN;
    kernel_l1[1] = 0x40000000UL | DESC_BLOCK | ATTR(MAIR_NORMAL) | AP_KERNEL | SH_INNER | AF | UXN;

    write_sysreg(mair_el1, (0x00UL << (8 * MAIR_DEVICE)) |   /* Device nGnRnE */
                           (0xFFUL << (8 * MAIR_NORMAL)));   /* Normal, write-back */

    u64 tcr = (25UL << 0)      /* T0SZ: 39-bit addresses */
            | (1UL << 8)       /* inner write-back */
            | (1UL << 10)      /* outer write-back */
            | (3UL << 12)      /* inner shareable */
            | (0UL << 14)      /* 4 KB pages */
            | (1UL << 23)      /* EPD1: no upper-half table */
            | (2UL << 32);     /* IPS: 40-bit physical */
    write_sysreg(tcr_el1, tcr);
    write_sysreg(ttbr0_el1, (u64)kernel_l1);

    dsb();
    __asm__ volatile("tlbi vmalle1" ::: "memory");
    dsb();
    isb();

    u64 sctlr = read_sysreg(sctlr_el1);
    sctlr |= (1UL << 0)    /* M: MMU on */
           | (1UL << 2)    /* C: data cache on */
           | (1UL << 12);  /* I: instruction cache on */
    write_sysreg(sctlr_el1, sctlr);
    isb();
}

bool mmu_enabled(void)
{
    return read_sysreg(sctlr_el1) & 1;
}

u64 *mmu_kernel_space(void)
{
    return kernel_l1;
}

void mmu_switch(u64 *space)
{
    dsb();
    write_sysreg(ttbr0_el1, (u64)space);
    isb();
    __asm__ volatile("tlbi vmalle1" ::: "memory");
    dsb();
    isb();
}

u64 *mmu_new_space(void)
{
    u64 *l1 = page_alloc(1);
    if (!l1)
        return NULL;
    l1[0] = kernel_l1[0];
    l1[1] = kernel_l1[1];
    return l1;
}

/* Find (or make) the next-level table under an entry. */
static u64 *next_table(u64 *entry, bool create)
{
    if (*entry & 1)
        return (u64 *)(*entry & ADDR_MASK);
    if (!create)
        return NULL;
    u64 *t = page_alloc(1);
    if (!t)
        return NULL;
    *entry = (u64)t | DESC_TABLE;
    return t;
}

static u64 *page_entry(u64 *space, u64 va, bool create)
{
    u64 *l2 = next_table(&space[(va >> 30) & 511], create);
    if (!l2)
        return NULL;
    u64 *l3 = next_table(&l2[(va >> 21) & 511], create);
    if (!l3)
        return NULL;
    return &l3[(va >> 12) & 511];
}

int mmu_map(u64 *space, u64 va, u64 pa, u32 flags)
{
    if (va < USER_BASE || va >= USER_END)
        return -1;
    u64 *e = page_entry(space, va, true);
    if (!e)
        return -1;
    u64 d = (pa & ADDR_MASK) | DESC_PAGE | ATTR(MAIR_NORMAL) | SH_INNER | AF | NOT_GLOBAL | PXN;
    d |= (flags & MAP_WRITE) ? AP_USER_RW : AP_USER_RO;
    if (!(flags & MAP_EXEC))
        d |= UXN;
    *e = d;
    return 0;
}

u64 mmu_lookup(u64 *space, u64 va, bool want_write)
{
    if (va < USER_BASE || va >= USER_END)
        return 0;
    u64 *e = page_entry(space, va, false);
    if (!e || !(*e & 1))
        return 0;
    if (want_write && (*e & (3UL << 6)) != AP_USER_RW)
        return 0;
    return (*e & ADDR_MASK) | (va & (PAGE_SIZE - 1));
}

/* Free every user page and table in a map, then the map itself.
 * Must not be the map currently in use. */
void mmu_free_space(u64 *space)
{
    for (u64 i = USER_BASE >> 30; i < (USER_END >> 30); i++) {
        if (!(space[i] & 1))
            continue;
        u64 *l2 = (u64 *)(space[i] & ADDR_MASK);
        for (int j = 0; j < 512; j++) {
            if (!(l2[j] & 1))
                continue;
            u64 *l3 = (u64 *)(l2[j] & ADDR_MASK);
            for (int k = 0; k < 512; k++)
                if (l3[k] & 1)
                    page_free((void *)(l3[k] & ADDR_MASK), 1);
            page_free(l3, 1);
        }
        page_free(l2, 1);
    }
    page_free(space, 1);
}
