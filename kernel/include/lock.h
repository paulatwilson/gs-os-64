/* A simple lock: only one task at a time may hold it.
 *
 * It's a ticket lock, so tasks get it in the order they asked. Each task
 * takes a number from `next`, then gives up its turn until `serving`
 * reaches that number. Letting go moves `serving` on to the next number.
 *
 * Taking turns matters: a task that lets go and asks again straight away
 * (a long save, one piece at a time) now joins the back of the queue
 * instead of winning the lock again before a waiting task gets to run.
 *
 * A task waiting here is in the kernel, and is only stopped on its way
 * back to its own code (see sched_switch), so a number taken is always
 * used. Both counts start at zero, so a lock needs no setting up. */
#ifndef LOCK_H
#define LOCK_H

#include "arch.h"
#include "sched.h"

struct lock {
    volatile u32 next;      /* the number the next task to ask will get */
    volatile u32 serving;   /* the number whose turn it is */
    volatile int holder;    /* TEMP (closetrace): the task holding it, 0 if none */
};

u64 timer_ticks(void);

static inline void lock_take(struct lock *l)
{
    u64 flags = irq_save();
    u32 mine = l->next++;
    irq_restore(flags);
    struct task *me = task_current();
    if (l->serving != mine) {             /* TEMP (closetrace): note the wait */
        me->lock_since = timer_ticks();
        me->lock_wait = l;
    }
    while (l->serving != mine)
        task_yield();
    me->lock_wait = NULL;
    l->holder = me->id;
    __asm__ volatile("" ::: "memory");
}

static inline void lock_give(struct lock *l)
{
    __asm__ volatile("" ::: "memory");
    l->holder = 0;
    l->serving++;
}

#endif
