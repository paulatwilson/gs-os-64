/* GS/OS 64 scheduler (step 5): preemptive multitasking.
 *
 * Every heartbeat (100 times a second) the timer interrupts whatever is
 * running. The interrupt saves that task's CPU state, and the scheduler
 * picks the next task in turn. Tasks never have to give way politely:
 * even a task stuck in a loop is paused so others get their turn.
 *
 * Task 0 is the idle task: the kernel's own start-up code, which runs
 * only when nobody else wants the CPU. */

#include "sched.h"
#include "lock.h"
#include "gs_api.h"
#include "arch.h"
#include "pmm.h"
#include "timer.h"
#include "kernel.h"
#include "mmu.h"
#include "process.h"

#define STACK_PAGES 8                    /* 32 KB per task */
#define SPSR_EL1H_IRQ_ON 0x5             /* kernel mode, interrupts on */
#define SPSR_EL0_IRQ_ON  0x0             /* user mode, interrupts on */

static struct task tasks[MAX_TASKS];
static struct task *current;

/* Decimal registers (floating point, fp.S). Only programs use them; the
 * kernel is built with whole numbers only. `fp_owner` is the task whose
 * values are in the registers now. Switching to a kernel task (the idle
 * task, say) leaves them there, so a program that comes straight back
 * finds them untouched, with nothing saved or loaded. */
static struct fp_state fp_saved[MAX_TASKS];
static struct task *fp_owner;
static int next_id = 1;

void sched_init(void)
{
    struct task *idle = &tasks[0];
    idle->id = 0;
    strlcpy(idle->name, "Idle", TASK_NAME);
    idle->state = TASK_ACTIVE;
    idle->space = mmu_kernel_space();
    current = idle;
}

static struct task *new_task(const char *name, void **stack_out)
{
    void *stack = page_alloc(STACK_PAGES);
    if (!stack)
        return NULL;

    u64 flags = irq_save();
    struct task *t = NULL;
    for (int i = 1; i < MAX_TASKS; i++) {
        if (tasks[i].state == TASK_FREE) {
            t = &tasks[i];
            break;
        }
    }
    if (!t) {
        irq_restore(flags);
        page_free(stack, STACK_PAGES);
        return NULL;
    }
    memset(t, 0, sizeof(*t));
    memset(&fp_saved[t - tasks], 0, sizeof(fp_saved[0]));   /* a new task starts at zero */
    if (fp_owner == t)
        fp_owner = NULL;          /* what's in the registers belonged to the old task */
    t->id = next_id++;
    /* Not runnable until fully set up. Not TASK_DONE: the heartbeat
     * frees a done task's stack, and could do it while we're still
     * setting this one up, leaving it running on freed memory (the boot
     * crash with ELR 0, Paul, 7 Dec 2026). */
    t->state = TASK_NEW;
    t->stack = stack;
    t->stack_pages = STACK_PAGES;
    irq_restore(flags);

    strlcpy(t->name, name, TASK_NAME);
    *stack_out = stack;
    return t;
}

/* Build a frame that looks as if the task was interrupted just before
 * its first instruction. */
static struct frame *first_frame(void *stack)
{
    u8 *top = (u8 *)stack + STACK_PAGES * PAGE_SIZE;
    struct frame *f = (struct frame *)(top - sizeof(struct frame));
    memset(f, 0, sizeof(*f));
    return f;
}

int task_create(const char *name, task_entry entry)
{
    void *stack;
    struct task *t = new_task(name, &stack);
    if (!t)
        return -1;
    struct frame *f = first_frame(stack);
    f->elr = (u64)entry;
    f->spsr = SPSR_EL1H_IRQ_ON | arch_kernel_pstate();
    f->x[30] = (u64)task_exit;     /* returning from the task ends it */
    t->frame = f;
    t->space = mmu_kernel_space();
    t->state = TASK_BACKGROUND;
    return t->id;
}

int task_create_user(const char *name, u64 entry, u64 user_sp, u64 arg0, u64 arg1,
                     u64 *space, struct process *proc)
{
    void *stack;
    struct task *t = new_task(name, &stack);
    if (!t)
        return -1;
    struct frame *f = first_frame(stack);
    f->elr = entry;
    f->spsr = SPSR_EL0_IRQ_ON;
    f->sp_el0 = user_sp;
    f->x[0] = arg0;
    f->x[1] = arg1;
    t->frame = f;
    t->space = space;
    t->proc = proc;
    t->state = TASK_BACKGROUND;
    return t->id;
}

struct task *task_find(int id)
{
    for (int i = 0; i < MAX_TASKS; i++)
        if (tasks[i].id == id && tasks[i].state != TASK_FREE)
            return &tasks[i];
    return NULL;
}

bool task_stopping(void)
{
    return current->stop;
}

/* Where a stopped program goes: see sched_switch. */
extern void process_stopped(void);

bool task_alive(int id)
{
    for (int i = 0; i < MAX_TASKS; i++)
        if (tasks[i].id == id && tasks[i].state != TASK_FREE && tasks[i].state != TASK_DONE)
            return true;
    return false;
}

/* Round robin: the next ready task after the current one.
 * The idle task only runs when nothing else can. */
static struct task *pick_next(void)
{
    int start = (int)(current - tasks);
    for (int n = 1; n <= MAX_TASKS; n++) {
        struct task *t = &tasks[(start + n) % MAX_TASKS];
        if (t != &tasks[0] && t->state == TASK_BACKGROUND)
            return t;
    }
    return &tasks[0];
}

struct frame *sched_switch(struct frame *f)
{
    current->frame = f;
    if (current->state == TASK_ACTIVE)
        current->state = TASK_BACKGROUND;

    struct task *next = pick_next();
    next->state = TASK_ACTIVE;

    /* A program asked to stop, about to go back to its own code: send it
     * into the kernel instead, to end cleanly on its own kernel stack. */
    if (next->stop && next->proc && (next->frame->spsr & 0xf) == 0) {
        next->frame->elr = (u64)process_stopped;
        next->frame->spsr = SPSR_EL1H_IRQ_ON | arch_kernel_pstate();
    }
    if (next->space != current->space)
        mmu_switch(next->space);
    /* Decimal registers: a program gets its own back. Whoever's are in
     * the registers now are put away first. */
    if (next->proc && fp_owner != next) {
        if (fp_owner)
            fp_save(&fp_saved[fp_owner - tasks]);
        fp_load(&fp_saved[next - tasks]);
        fp_owner = next;
    }
    current = next;
    return next->frame;
}

/* The current task has ended: marked Done first, then anyone waiting
 * for it is rung, so a watcher woken by it always finds it Done. */
static void current_done(void)
{
    current->state = TASK_DONE;
    kprintf("[closetrace] kernel: task %d (%s) ended\n", (int)current->id, current->name);   /* TEMP */
    task_watch_ended(current->id);
    kprintf("[closetrace] kernel: task %d watchers told\n", (int)current->id);              /* TEMP */
}

struct frame *sched_exit_current(struct frame *f)
{
    current_done();
    current->proc = NULL;
    current->space = mmu_kernel_space();
    return sched_switch(f);
}

struct frame *sched_tick(struct frame *f)
{
    u64 now = timer_ticks();
    current->ticks++;

    {   /* TEMP (closetrace): a task stuck ending, or stuck waiting for a lock */
        static u64 last_look;
        if (now - last_look >= TICKS_PER_SECOND) {
            last_look = now;
            for (int i = 1; i < MAX_TASKS; i++) {
                struct task *t = &tasks[i];
                if (t->state == TASK_FREE || t->watch_told)
                    continue;
                bool exiting = t->exit_since && now - t->exit_since > 3 * TICKS_PER_SECOND;
                bool locked = t->lock_wait && now - t->lock_since > 3 * TICKS_PER_SECOND;
                if (!exiting && !locked)
                    continue;
                t->watch_told = true;
                const struct lock *l = t->lock_wait;
                kprintf("[closetrace] WATCHDOG task %d (%s): %s, exit step %d, state %d, "
                        "wait_event %p, lock %p held by task %d, current task %d\n",
                        t->id, t->name, exiting ? "stuck ending" : "stuck on a lock",
                        t->exit_since ? t->exit_step : 0, (int)t->state, t->wait_event,
                        l, l ? l->holder : 0, current->id);
            }
        }
    }

    for (int i = 1; i < MAX_TASKS; i++) {
        struct task *t = &tasks[i];
        if (t->state == TASK_WAITING && t->wake_tick <= now)
            t->state = TASK_BACKGROUND;
        /* A finished task's stack is free to reuse once we're not on it. */
        if (t->state == TASK_DONE && t != current) {
            page_free(t->stack, t->stack_pages);
            t->state = TASK_FREE;
        }
    }

    return sched_switch(f);
}

void task_yield(void)
{
    arch_yield();
}

void task_sleep(u64 ms)
{
    u64 t = ms * TICKS_PER_SECOND / 1000;
    u64 flags = irq_save();
    current->sleep_started = timer_ticks();
    current->wake_tick = current->sleep_started + (t ? t : 1);
    current->state = TASK_WAITING;
    irq_restore(flags);
    arch_yield();
}

void task_sleep_unless(u64 ms, bool (*ready)(void *arg), void *arg)
{
    u64 t = ms * TICKS_PER_SECOND / 1000;
    u64 flags = irq_save();
    if (ready(arg)) {
        irq_restore(flags);
        return;
    }
    current->sleep_started = timer_ticks();
    current->wake_tick = current->sleep_started + (t ? t : 1);
    current->state = TASK_WAITING;
    irq_restore(flags);
    arch_yield();
}

bool task_idle_app(u64 *space, u64 min_ticks)
{
    u64 now = timer_ticks();
    for (int i = 1; i < MAX_TASKS; i++) {
        const struct task *t = &tasks[i];
        if (t->state == TASK_WAITING && !t->wait_event && !t->stop &&
            t->proc && t->proc->console == GS_CONSOLE_DESKTOP &&
            (!space || t->space == space) && now - t->sleep_started >= min_ticks)
            return true;
    }
    return false;
}

void task_wake(int id)
{
    u64 flags = irq_save();
    struct task *t = task_find(id);
    if (t && t->state == TASK_WAITING && !t->wait_event)
        t->state = TASK_BACKGROUND;
    irq_restore(flags);
}

void task_wait_event(const void *event)
{
    task_wait_event_until(event, ~(u64)0);
}

void task_wait_event_until(const void *event, u64 deadline)
{
    current->wait_event = event;
    current->wake_tick = deadline;
    current->state = TASK_WAITING;
    arch_yield();
    current->wait_event = NULL;
}

void task_wake_event(const void *event)
{
    for (int i = 1; i < MAX_TASKS; i++) {
        struct task *t = &tasks[i];
        if (t->state == TASK_WAITING && t->wait_event == event)
            t->state = TASK_BACKGROUND;
    }
}

/* ---- Bells (Paul's choice, like the Amiga's signals) ----
 * Each task has 32. Whatever it's waiting on (a letterbox, the keyboard,
 * the screen coming free) rings the bell it was given; one wait covers
 * them all. */

void task_ring(int id, u32 bits)
{
    u64 flags = irq_save();
    struct task *t = task_find(id);
    if (t && t->state != TASK_DONE) {
        t->bells |= bits;
        if (t->state == TASK_WAITING && !t->wait_event && (t->bells & t->bell_mask))
            t->state = TASK_BACKGROUND;
    }
    irq_restore(flags);
}

/* Bells rung when a task ends (GS_BELL_ON_END): one place for each pair
 * of tasks, so the table can never fill. */
static struct { int watcher, watched; u32 bits; } watches[MAX_TASKS * MAX_TASKS];

int task_watch(int watcher, int watched, u32 bits)
{
    u64 flags = irq_save();
    struct task *t = task_find(watched);
    int r = GS_OK, free_slot = -1, found = -1;
    if (!t || t->state == TASK_DONE) {
        r = GS_ERR_NO_TASK;
    } else {
        for (int i = 0; i < MAX_TASKS * MAX_TASKS; i++) {
            if (watches[i].watcher == watcher && watches[i].watched == watched)
                found = i;
            else if (!watches[i].watcher && free_slot < 0)
                free_slot = i;
        }
        if (found >= 0 && !bits)
            watches[found].watcher = 0;
        else if (found >= 0)
            watches[found].bits = bits;
        else if (bits && free_slot >= 0)
            watches[free_slot] = (typeof(watches[0])){ watcher, watched, bits };
        else if (bits)
            r = GS_ERR_TOO_MANY;          /* can't happen: one place per pair */
    }
    irq_restore(flags);
    return r;
}

void task_watch_ended(int id)
{
    for (int i = 0; i < MAX_TASKS * MAX_TASKS; i++) {
        u64 flags = irq_save();
        int watcher = 0;
        u32 bits = 0;
        if (watches[i].watcher && watches[i].watched == id) {
            watcher = watches[i].watcher;
            bits = watches[i].bits;
            watches[i].watcher = 0;
        } else if (watches[i].watcher == id) {
            watches[i].watcher = 0;       /* it can't be rung any more */
        }
        irq_restore(flags);
        if (watcher)
            task_ring(watcher, bits);
    }
}

/* For task_sleep_unless (interrupts off): rung already, or say what we wait for. */
static bool rung(void *arg)
{
    u32 mask = *(u32 *)arg;
    if (current->bells & mask)
        return true;
    current->bell_mask = mask;
    return false;
}

u32 task_bell_wait(u32 mask, u64 ms)
{
    u64 start = timer_ms();
    u64 deadline = ms > ~0ULL - start ? ~0ULL : start + ms;
    for (;;) {
        u64 flags = irq_save();
        current->bell_mask = 0;
        u32 got = current->bells & mask;
        current->bells &= ~got;
        irq_restore(flags);
        if (got)
            return got;
        u64 now = timer_ms();
        if (now >= deadline || task_stopping() || !mask)
            return 0;
        u64 nap = deadline - now;
        if (nap > 60000)
            nap = 60000;                  /* long waits go a minute at a time */
        task_sleep_unless(nap, rung, &mask);
    }
}

void task_exit(void)
{
    irq_disable();
    current_done();
    irq_enable();
    arch_yield();
    for (;;)
        ;   /* never reached: a finished task is never picked again */
}

struct task *task_current(void) { return current; }

u64 sched_idle_ticks(void) { return tasks[0].ticks; }

/* Calls fn once for each program's process (several tasks can share
 * one), with interrupts off, so no program runs meanwhile. Used when
 * drive 0 is renamed (process_drive_renamed). */
void sched_each_process(void (*fn)(struct process *p))
{
    u64 flags = irq_save();
    for (int i = 0; i < MAX_TASKS; i++) {
        struct process *p = tasks[i].proc;
        if (tasks[i].state == TASK_FREE || !p)
            continue;
        bool seen = false;
        for (int j = 0; j < i && !seen; j++)
            seen = tasks[j].state != TASK_FREE && tasks[j].proc == p;
        if (!seen)
            fn(p);
    }
    irq_restore(flags);
}

int task_list(struct task *out, int max)
{
    int n = 0;
    u64 flags = irq_save();
    for (int i = 0; i < MAX_TASKS && n < max; i++)
        if (tasks[i].state != TASK_FREE)
            out[n++] = tasks[i];
    irq_restore(flags);
    return n;
}

const char *task_state_name(enum task_state s)
{
    switch (s) {
    case TASK_ACTIVE:     return "Active";
    case TASK_BACKGROUND: return "Background";
    case TASK_WAITING:    return "Waiting";
    case TASK_DONE:       return "Done";
    case TASK_NEW:        return "Starting";
    default:              return "Free";
    }
}
