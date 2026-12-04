/* GS/OS 64 memory maps: the kernel's, and one per program. */
#ifndef MMU_H
#define MMU_H

#include "types.h"

/* Where programs live in their own map: a 1 GB area. */
#define USER_BASE   0x100000000UL
#define USER_END    0x140000000UL

#define MAP_WRITE   1
#define MAP_EXEC    2

u64 *mmu_kernel_space(void);
u64 *mmu_new_space(void);
void mmu_free_space(u64 *space);
void mmu_switch(u64 *space);

/* Map one 4 KB page. Returns 0 on success. */
int  mmu_map(u64 *space, u64 va, u64 pa, u32 flags);

/* The physical address behind a program address, or 0 if it isn't
 * mapped (or isn't writable, when asked). */
u64  mmu_lookup(u64 *space, u64 va, bool want_write);

#endif
