/* The saved CPU state for one task. Shared by assembly and C. */
#ifndef ARCH_FRAME_H
#define ARCH_FRAME_H

#define FRAME_X30   240
#define FRAME_ELR   248
#define FRAME_SPSR  256
#define FRAME_SP0   264
#define FRAME_SIZE  272

#ifndef __ASSEMBLER__
#include "types.h"

struct frame {
    u64 x[31];      /* x0 to x30 */
    u64 elr;        /* where to resume */
    u64 spsr;       /* CPU flags to resume with */
    u64 sp_el0;     /* the user stack, for programs */
};

_Static_assert(sizeof(struct frame) == FRAME_SIZE, "frame size");
#endif

#endif
