/* GS/OS 64 memory maps.
 *
 * The kernel uses a simple 1:1 map: the first gigabyte is hardware
 * (uncached), the second is RAM. Both are kernel-only.
 *
 * Each program gets its own map: a copy of the kernel's entries (which
 * the program itself can't touch), plus its own pages in the user area,
 * USER_BASE to USER_END. Switching programs means switching maps.
 *
 * Each map also has an ASID (address space ID), a small number the CPU
 * tags that program's cached translations with. Because the tags keep
 * programs apart, switching maps doesn't have to throw the cache (the
 * TLB) away: a program coming back to the CPU finds its translations
 * still there. Changes invalidate the affected page by ASID, and freeing
 * a map invalidates the whole ASID before reuse. The kernel's own map is
 * ASID 0; its entries are "global", the same in every map. */

#include "arch.h"
#include "mmu.h"
#include "pmm.h"
#include "kernel.h"
#include "sched.h"
#include "swap.h"

/* Descriptor bits */
#define DESC_BLOCK   0x1UL
#define DESC_TABLE   0x3UL
#define DESC_PAGE    0x3UL
#define ATTR(i)      ((u64)(i) << 2)
#define AP_KERNEL    (0UL << 6)            /* kernel read/write only */
#define AP_USER_RW   (1UL << 6)            /* program read/write */
#define AP_USER_RO   (3UL << 6)            /* program read only */
#define AP_MASK      (3UL << 6)
#define SH_INNER     (3UL << 8)
#define AF           (1UL << 10)
#define NOT_GLOBAL   (1UL << 11)
#define PXN          (1UL << 53)           /* kernel may not run this */
#define UXN          (1UL << 54)           /* program may not run this */
#define ADDR_MASK    0x0000fffffffff000UL

/* An invalid leaf: bit 0 clear, bit 1 marks swap, bits [3:2] hold
 * MAP_EXEC / MAP_WRITE, bit 4 marks I/O, bit 5 marks pageable ownership
 * and bits [63:6] hold the slot. */
#define SWAP_MARK       (1UL << 1)
#define SWAP_FLAGS_SHIFT 2
#define SWAP_BUSY       (1UL << 4)
#define SWAP_PAGEABLE   (1UL << 5)
#define SWAP_SLOT_SHIFT  6

#define MAIR_DEVICE 0
#define MAIR_NORMAL 1

static u64 kernel_l1[512] __attribute__((aligned(4096)));

/* Which map holds each ASID. 8-bit ASIDs work on every ARMv8 CPU; we use
 * the first 64, more than the most programs that can run at once. */
#define ASIDS 64
static u64 *asid_owner[ASIDS];
static bool paging_enabled[ASIDS];
static u64 swapped_pages[ASIDS];

bool arch_has_pan;

/* Has this CPU got PAN? (ARMv8.1 and later.) */
static bool cpu_has_pan(void)
{
    return ((read_sysreg(id_aa64mmfr1_el1) >> 20) & 0xf) != 0;
}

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
    sctlr &= ~(1UL << 23); /* SPAN clear: every exception turns PAN on */
    write_sysreg(sctlr_el1, sctlr);
    isb();

    arch_has_pan = cpu_has_pan();
    user_access_end();     /* PAN on from here */
    isb();
}

bool mmu_pan_on(void)
{
    return arch_has_pan && (read_sysreg(s3_0_c4_c2_3) & PSTATE_PAN);   /* the PAN register */
}

bool mmu_enabled(void)
{
    return read_sysreg(sctlr_el1) & 1;
}

u64 *mmu_kernel_space(void)
{
    return kernel_l1;
}

static u64 asid_of(u64 *space)
{
    for (u64 i = 1; i < ASIDS; i++)
        if (asid_owner[i] == space)
            return i;
    return 0;      /* the kernel's map */
}

void mmu_enable_paging(u64 *space)
{
    paging_enabled[asid_of(space)] = true;
}

void mmu_disable_paging(u64 *space)
{
    paging_enabled[asid_of(space)] = false;
}

u64 mmu_swapped_pages(u64 *space)
{
    return swapped_pages[asid_of(space)];
}

/* The ASID goes in the top 16 bits of the map's address. */
void mmu_switch(u64 *space)
{
    dsb();         /* finish any writes to the new map's tables first */
    write_sysreg(ttbr0_el1, (u64)space | (asid_of(space) << 48));
    isb();
}

u64 *mmu_new_space(void)
{
    u64 *l1 = page_alloc(1);
    if (!l1)
        return NULL;
    l1[0] = kernel_l1[0];
    l1[1] = kernel_l1[1];

    u64 flags = irq_save();
    for (u64 i = 1; i < ASIDS; i++) {
        if (!asid_owner[i]) {
            asid_owner[i] = l1;
            irq_restore(flags);
            return l1;
        }
    }
    irq_restore(flags);
    page_free(l1, 1);
    return NULL;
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

static bool is_swapped(u64 entry)
{
    return (entry & 3) == SWAP_MARK;
}

static u32 swap_flags(u64 entry)
{
    return (entry >> SWAP_FLAGS_SHIFT) & (MAP_WRITE | MAP_EXEC);
}

static u64 page_descriptor(u64 pa, u32 flags)
{
    u64 d = (pa & ADDR_MASK) | DESC_PAGE | ATTR(MAIR_NORMAL) | SH_INNER | AF | NOT_GLOBAL | PXN;
    d |= (flags & MAP_WRITE) ? AP_USER_RW : AP_USER_RO;
    if (!(flags & MAP_EXEC))
        d |= UXN;
    return d;
}

int mmu_map(u64 *space, u64 va, u64 pa, u32 flags)
{
    if (va < USER_BASE || va >= USER_END)
        return -1;
    u64 *e = page_entry(space, va, true);
    if (!e)
        return -1;
    u64 irq = irq_save();
    if (is_swapped(*e)) {
        irq_restore(irq);
        return -1;
    }
    if (*e & 1)
        swap_untrack_page(space, va, *e & ADDR_MASK);
    *e = page_descriptor(pa, flags);
    if (flags & MAP_PAGEABLE)
        swap_track_page(space, va, pa);
    __asm__ volatile("" ::: "memory");
    irq_restore(irq);
    return 0;
}

/* Forget one translation tagged with this map's ASID. */
static void invalidate_page(u64 *space, u64 va)
{
    dsb();
    __asm__ volatile("tlbi vae1, %0" :: "r"((asid_of(space) << 48) | (va >> 12)) : "memory");
    dsb();
    isb();
}

static u64 mark_swapped(u64 *space, u64 va, u64 slot, u64 busy)
{
    if (va < USER_BASE || va >= USER_END || slot > (~0ULL >> SWAP_SLOT_SHIFT))
        return 0;
    u64 *e = page_entry(space, va, false);
    if (!e || !(*e & 1))
        return 0;
    u64 resident = *e;
    u64 pa = resident & ADDR_MASK;
    u64 flags = (resident & AP_MASK) == AP_USER_RW ? MAP_WRITE : 0;
    if (!(resident & UXN))
        flags |= MAP_EXEC;
    u64 pageable = swap_untrack_page(space, va, pa) ? SWAP_PAGEABLE : 0;
    *e = (slot << SWAP_SLOT_SHIFT) | (flags << SWAP_FLAGS_SHIFT) | SWAP_MARK | pageable | busy;
    swapped_pages[asid_of(space)]++;
    invalidate_page(space, va);
    return pa;
}

u64 mmu_mark_swapped(u64 *space, u64 va, u64 slot)
{
    return mark_swapped(space, va, slot, 0);
}

u64 mmu_begin_eviction(u64 *space, u64 va, u64 slot)
{
    return mark_swapped(space, va, slot, SWAP_BUSY);
}

bool mmu_lookup_swap(u64 *space, u64 va, u64 *slot, u32 *flags)
{
    if (va < USER_BASE || va >= USER_END)
        return false;
    u64 *e = page_entry(space, va, false);
    if (!e)
        return false;
    u64 entry = *e;
    if (!is_swapped(entry))
        return false;
    *slot = entry >> SWAP_SLOT_SHIFT;
    *flags = swap_flags(entry);
    return true;
}

/* The leaf address is stable for the life of the mapping's page tables. */
static void wait_swap_io(u64 *e)
{
    while (is_swapped(*e) && (*e & SWAP_BUSY))
        task_wait_event(e);
}

bool mmu_begin_swap_io(u64 *space, u64 va, u64 *slot, u32 *flags)
{
    if (va < USER_BASE || va >= USER_END)
        return false;
    u64 *e = page_entry(space, va, false);
    if (!e)
        return false;
    wait_swap_io(e);
    if (!is_swapped(*e))
        return false;
    *slot = *e >> SWAP_SLOT_SHIFT;
    *flags = swap_flags(*e);
    *e |= SWAP_BUSY;
    return true;
}

void mmu_end_swap_io(u64 *space, u64 va, u64 pa)
{
    u64 *e = page_entry(space, va, false);
    u64 entry = *e;
    if (pa) {
        *e = page_descriptor(pa, swap_flags(entry));
        if (entry & SWAP_PAGEABLE)
            swap_track_page(space, va, pa);
        swapped_pages[asid_of(space)]--;
        invalidate_page(space, va);
        swap_release(entry >> SWAP_SLOT_SHIFT);
    } else {
        *e = entry & ~SWAP_BUSY;
    }
    task_wake_event(e);
}

u64 mmu_unmap(u64 *space, u64 va)
{
    if (va < USER_BASE || va >= USER_END)
        return 0;
    u64 *e = page_entry(space, va, false);
    if (!e)
        return 0;
    u64 irq = irq_save();
    wait_swap_io(e);
    u64 entry = *e;
    *e = 0;
    if (is_swapped(entry)) {
        swapped_pages[asid_of(space)]--;
        swap_release(entry >> SWAP_SLOT_SHIFT);
    }
    if (entry & 1) {
        swap_untrack_page(space, va, entry & ADDR_MASK);
        invalidate_page(space, va);
    }
    __asm__ volatile("" ::: "memory");
    irq_restore(irq);
    return (entry & 1) ? entry & ADDR_MASK : 0;
}

u64 mmu_lookup(u64 *space, u64 va, bool want_write)
{
    if (va < USER_BASE || va >= USER_END)
        return 0;
    u64 *e = page_entry(space, va, false);
    if (!e || !(*e & 1))
        return 0;
    if (want_write && (*e & AP_MASK) != AP_USER_RW)
        return 0;
    return (*e & ADDR_MASK) | (va & (PAGE_SIZE - 1));
}

u64 mmu_touch(u64 *space, u64 va, u32 access)
{
    if (va < USER_BASE || va >= USER_END)
        return 0;
    u64 *e = page_entry(space, va, false);
    if (!e || !(*e & 1) ||
        ((access & MAP_WRITE) && (*e & AP_MASK) != AP_USER_RW) ||
        ((access & MAP_EXEC) && (*e & UXN)))
        return 0;
    if (!(*e & AF)) {
        *e |= AF;
        invalidate_page(space, va);
    }
    return (*e & ADDR_MASK) | (va & (PAGE_SIZE - 1));
}

enum mmu_age mmu_age_page(u64 *space, u64 va, u64 pa)
{
    if (!paging_enabled[asid_of(space)])
        return MMU_INELIGIBLE;
    u64 *e = page_entry(space, va, false);
    if (!e || !(*e & 1) || (*e & ADDR_MASK) != pa)
        return MMU_INELIGIBLE;
    if (!(*e & AF))
        return MMU_COLD;
    *e &= ~AF;
    invalidate_page(space, va);
    return MMU_RECENT;
}

/* Free every user page and table in a map, then the map itself.
 * Must not be the map currently in use. */
void mmu_free_space(u64 *space)
{
    mmu_disable_paging(space);
    swap_minimised(space, false);
    /* First forget every translation tagged with its ASID, so nothing
     * can reach its pages once they belong to someone else. */
    u64 asid = asid_of(space);
    if (asid) {
        dsb();
        __asm__ volatile("tlbi aside1, %0" :: "r"(asid << 48) : "memory");
        dsb();
        isb();
    }

    for (u64 i = USER_BASE >> 30; i < (USER_END >> 30); i++) {
        if (!(space[i] & 1))
            continue;
        u64 *l2 = (u64 *)(space[i] & ADDR_MASK);
        for (int j = 0; j < 512; j++) {
            if (!(l2[j] & 1))
                continue;
            u64 *l3 = (u64 *)(l2[j] & ADDR_MASK);
            for (int k = 0; k < 512; k++) {
                u64 irq = irq_save();
                wait_swap_io(&l3[k]);
                u64 entry = l3[k];
                l3[k] = 0;
                if (entry & 1)
                    swap_untrack_page(space, (i << 30) | ((u64)j << 21) | ((u64)k << 12),
                                      entry & ADDR_MASK);
                __asm__ volatile("" ::: "memory");
                irq_restore(irq);
                if (entry & 1)
                    page_free((void *)(entry & ADDR_MASK), 1);
                else if (is_swapped(entry))
                    swap_release(entry >> SWAP_SLOT_SHIFT);
            }
            page_free(l3, 1);
        }
        page_free(l2, 1);
    }
    if (asid) {
        u64 flags = irq_save();
        swapped_pages[asid] = 0;
        asid_owner[asid] = NULL;
        irq_restore(flags);
    }
    page_free(space, 1);
}
