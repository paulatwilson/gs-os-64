/* GS/OS 64 memory maps: the kernel's, and one per program. */
#ifndef MMU_H
#define MMU_H

#include "types.h"

/* Where programs live in their own map: a 1 GB area.
 *
 *   USER_BASE   the program itself (code, then data), up to 256 MB
 *   HEAP_BASE   memory blocks the program asks for while it runs
 *   HEAP_END    a gap of one unmapped page, then the stack
 *   USER_END    the top of the stack */
#define USER_BASE   0x100000000UL
#define USER_END    0x140000000UL
#define USER_STACK_PAGES 16                                  /* 64 KB */
#define HEAP_BASE   (USER_BASE + 0x10000000UL)
#define HEAP_END    (USER_END - (USER_STACK_PAGES + 1) * 4096UL)

#define MAP_WRITE   1
#define MAP_EXEC    2
#define MAP_PAGEABLE 4       /* an owned page that may be evicted */

u64 *mmu_kernel_space(void);
/* A new, empty map for a program, with its own ASID. NULL if out of
 * memory or ASIDs. */
u64 *mmu_new_space(void);
void mmu_free_space(u64 *space);
void mmu_switch(u64 *space);
void mmu_enable_paging(u64 *space);
void mmu_disable_paging(u64 *space);
u64 mmu_swapped_pages(u64 *space);

/* Map one 4 KB page. Returns 0 on success. Swapped entries are held
 * until page-in or unmap. */
int  mmu_map(u64 *space, u64 va, u64 pa, u32 flags);

/* Replace a resident user page with a swap entry. The caller owns the
 * slot and serialises changes to the mapping. Returns the old physical
 * page on success (the entry now owns the slot), or 0 on failure. */
u64  mmu_mark_swapped(u64 *space, u64 va, u64 slot);

/* Mark and claim a page for write-out in a single step with IRQs masked. */
u64 mmu_begin_eviction(u64 *space, u64 va, u64 slot);

/* Read a swap entry and its original MAP_WRITE / MAP_EXEC permissions. */
bool mmu_lookup_swap(u64 *space, u64 va, u64 *slot, u32 *flags);

/* With IRQs masked, wait for any current I/O on this entry and claim it
 * if it is still swapped. The owner must finish before the map can be freed. */
bool mmu_begin_swap_io(u64 *space, u64 va, u64 *slot, u32 *flags);

/* Finish a claim with IRQs masked. A nonzero pa restores the mapping and
 * releases the slot. Zero leaves the page swapped. Both wake its waiters. */
void mmu_end_swap_io(u64 *space, u64 va, u64 pa);

/* Take one page out of a map, and out of the CPU's cache of
 * translations. Returns the physical page that was there (for the
 * caller to free). Returns 0 for an empty or swapped entry, releasing
 * the slot in the latter case. */
u64  mmu_unmap(u64 *space, u64 va);

/* The physical address behind a program address, or 0 if it isn't
 * mapped (or isn't writable, when asked). */
u64  mmu_lookup(u64 *space, u64 va, bool want_write);

/* Check the resident mapping's permissions and set its Access Flag.
 * Returns the physical address or zero. Call with IRQs masked. */
u64 mmu_touch(u64 *space, u64 va, u32 access);

enum mmu_age {
    MMU_INELIGIBLE,
    MMU_RECENT,
    MMU_COLD,
};

/* Give a resident page its second chance. Call with IRQs masked. */
enum mmu_age mmu_age_page(u64 *space, u64 va, u64 pa);

/* Is PAN on right now? (For the start-up report.) */
bool mmu_pan_on(void);

#endif
