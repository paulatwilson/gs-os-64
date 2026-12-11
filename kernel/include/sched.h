/* GS/OS 64 tasks and scheduler (step 5). */
#ifndef SCHED_H
#define SCHED_H

#include "types.h"
#include "arch_frame.h"

#define MAX_TASKS   32
#define TASK_NAME   24

enum task_state {
    TASK_FREE = 0,
    TASK_ACTIVE,        /* running right now */
    TASK_BACKGROUND,    /* ready, waiting for its turn */
    TASK_WAITING,       /* asleep until a set time or an event */
    TASK_DONE,          /* finished, memory to be tidied up */
    TASK_NEW,           /* being set up: not run, and not tidied up */
};

struct process;

/* A task's decimal (floating point) registers, saved while it isn't
 * running (fp.S). The layout is fixed by fp_save and fp_load. Kept apart
 * from struct task (sched.c), so copies of the task list stay small. */
struct fp_state {
    u64 v[64];              /* v0 to v31, 16 bytes each */
    u32 fpcr, fpsr;
    u64 pad;
} __attribute__((aligned(16)));

void fp_enable(void);
void fp_save(struct fp_state *to);
void fp_load(const struct fp_state *from);

struct task {
    int id;
    char name[TASK_NAME];
    enum task_state state;
    struct frame *frame;    /* saved CPU state while not running */
    void *stack;
    usize stack_pages;
    u64 wake_tick;
    u64 sleep_started;      /* start of the current timed or bell sleep */
    const void *wait_event;
    u64 ticks;              /* how many heartbeats it has used */
    u64 *space;             /* its memory map */
    struct process *proc;   /* NULL for parts of the system */
    bool stop;              /* asked to stop */
    bool quit_listen;       /* answers polite quit requests (GS_CALL_QUIT) */
    u8   quit;              /* GS_QUIT_NONE, _ASKED, _SEEN, _ASKING, _CANCELLED */
    u64  quit_since;        /* ms since boot when `quit` last changed */
    u32  quit_bell;         /* rung when it's asked to quit (GS_QUIT_BELL), 0 if none */
    u32  bells;             /* bells rung and not yet taken (GS_CALL_BELL) */
    u32  bell_mask;         /* the bells it's asleep waiting for, 0 if none */
    /* TEMP: lock-up watchdog (closetrace) */
    u64  exit_since;        /* tick it began releasing its program, 0 if not */
    int  exit_step;         /* which release step it's on */
    const void *lock_wait;  /* the lock it's waiting for, NULL if none */
    u64  lock_since;        /* tick it started waiting for it */
    bool watch_told;        /* the watchdog has reported it */
};

typedef void (*task_entry)(void);

void sched_init(void);
int  task_create(const char *name, task_entry entry);
/* A program: starts in user mode at `entry` with its own memory map. */
int  task_create_user(const char *name, u64 entry, u64 user_sp, u64 arg0, u64 arg1,
                      u64 *space, struct process *proc);
bool task_alive(int id);
struct task *task_find(int id);       /* call with interrupts off */
bool task_stopping(void);             /* has the current task been asked to stop? */
/* With IRQs masked, test a desktop app's sleep duration. NULL matches any. */
bool task_idle_app(u64 *space, u64 min_ticks);
void task_sleep(u64 ms);
/* Sleep up to `ms`, unless ready(arg) is already true; checked with
 * interrupts off, so a task_wake that comes after can't be missed. */
void task_sleep_unless(u64 ms, bool (*ready)(void *arg), void *arg);
/* Wake a task that's sleeping (call it after making whatever it waits
 * for ready). Does nothing if it isn't asleep. */
void task_wake(int id);
/* With IRQs masked, check the condition and call this while it is false.
 * Returns with IRQs still masked. Recheck the condition after waking. */
void task_wait_event(const void *event);
void task_wait_event_until(const void *event, u64 deadline); /* same, with a tick deadline */
void task_wake_event(const void *event);  /* IRQs masked, including in an IRQ */
/* Bells: ring bits on a task; it wakes if it's waiting for any of them.
 * Safe from interrupts. */
void task_ring(int id, u32 bits);
/* Ring `watcher`'s bell (bits) once, when task `watched` ends (bits 0 to
 * stop watching). GS_ERR_NO_TASK if it has ended already. */
int  task_watch(int watcher, int watched, u32 bits);
/* Task `id` is ending: ring everyone watching it, and drop its own watches. */
void task_watch_ended(int id);
/* Sleep up to `ms` until any bell in `mask` rings; take and return those
 * rung (0 if the time ran out or the task is being stopped). */
u32  task_bell_wait(u32 mask, u64 ms);
void task_yield(void);
void task_exit(void);
struct task *task_current(void);
void sched_each_process(void (*fn)(struct process *p));   /* interrupts off */
int  task_list(struct task *out, int max);    /* copy for display */
const char *task_state_name(enum task_state s);
u64  sched_idle_ticks(void);                   /* heartbeats spent idle */

/* Called from the exception handlers */
struct frame *sched_tick(struct frame *f);
struct frame *sched_switch(struct frame *f);
/* The current task has finished: never run it again. */
struct frame *sched_exit_current(struct frame *f);

#endif
