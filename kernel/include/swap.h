#ifndef SWAP_H
#define SWAP_H

#include "types.h"

struct gsfs;

void swap_init(const struct gsfs *fs);

/* Slots are numbered from the start of the swap area. */
bool swap_alloc(u64 *slot);   /* false if disabled or full */
bool swap_release(u64 slot);  /* false if out of range or already free */

#endif
