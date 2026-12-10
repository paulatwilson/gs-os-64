#ifndef SWAP_H
#define SWAP_H

#include "types.h"

struct gsfs;

void swap_init(const struct gsfs *fs);

/* Slots are numbered from the start of the swap area. */
bool swap_alloc(u64 *slot);   /* false if disabled or full */
bool swap_release(u64 slot);  /* false if out of range or already free */

enum swap_fault {
    SWAP_BAD_ACCESS,
    SWAP_RESTORED,
    SWAP_READ_ERROR,
    SWAP_NO_MEMORY,
};

/* Resolve a user fault. access is zero for a read, MAP_WRITE for a write
 * or MAP_EXEC for an instruction fetch. May sleep with IRQs masked. */
enum swap_fault swap_page_in(u64 *space, u64 va, u32 access);

#endif
