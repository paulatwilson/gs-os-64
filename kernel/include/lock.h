/* A simple lock: only one task at a time may hold it. A task that finds
 * it taken gives up its turn and tries again, rather than spinning. */
#ifndef LOCK_H
#define LOCK_H

#include "arch.h"
#include "sched.h"

struct lock {
    volatile int held;
};

static inline void lock_take(struct lock *l)
{
    for (;;) {
        u64 flags = irq_save();
        if (!l->held) {
            l->held = 1;
            irq_restore(flags);
            return;
        }
        irq_restore(flags);
        task_yield();
    }
}

static inline void lock_give(struct lock *l)
{
    l->held = 0;
}

#endif
