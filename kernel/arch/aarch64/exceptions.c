/* GS/OS 64 exception handling: where the CPU goes when something
 * interrupts normal flow. */

#include "arch.h"
#include "arch_frame.h"
#include "hal.h"
#include "kernel.h"
#include "sched.h"
#include "timer.h"
#include "process.h"
#include "console.h"
#include "input.h"

#define EC_SVC64 0x15   /* "svc" instruction: a yield or system call */

struct frame *syscall_dispatch(struct frame *f);

static bool from_program(const struct frame *f)
{
    return (f->spsr & 0xf) == 0;     /* EL0: user mode */
}

extern char exception_vectors[];

void exceptions_init(void)
{
    write_sysreg(vbar_el1, (u64)exception_vectors);
    isb();
}

static void panic_frame(const char *what, struct frame *f)
{
    u64 esr = read_sysreg(esr_el1);
    u64 far = read_sysreg(far_el1);
    kprintf("\n" C_RED "*** GS/OS 64 stopped: %s ***" C_RESET "\n", what);
    kprintf("ESR %lx  ELR %lx  FAR %lx\n", esr, f->elr, far);
    for (;;)
        wfi();
}

struct frame *sync_handler(struct frame *f)
{
    u64 esr = read_sysreg(esr_el1);
    u32 ec = (esr >> 26) & 0x3f;

    if (from_program(f)) {
        if (ec == EC_SVC64)
            return syscall_dispatch(f);
        /* Anything else a program does wrong ends that program only. */
        u64 far = read_sysreg(far_el1);
        const char *why = (ec == 0x24 || ec == 0x20) ? "bad memory access"
                        : (ec == 0x00) ? "unknown instruction" : "unexpected exception";
        console_note("\n" C_RED "  %s stopped: %s (address %lx, at %lx)" C_RESET "\n",
                     task_current()->name, why, far, f->elr);
        return process_abandon(f, -1);   /* crashed: half-saves are thrown away */
    }

    if (ec == EC_SVC64)
        return sched_switch(f);   /* a kernel task giving way */

    panic_frame("unexpected exception", f);
    return f;
}

struct frame *irq_handler(struct frame *f)
{
    u32 irq = hal_irq_ack();

    if (irq == hal_timer_irq()) {
        timer_tick();
        hal_irq_eoi(irq);
        return sched_tick(f);
    }

    if (irq >= 1020)           /* 1020+ means "nothing pending" */
        return f;
    bool input = input_interrupt(irq);
    hal_irq_eoi(irq);
    /* A key or a move has woken the window server: if the CPU was idle,
     * let it run now rather than at the next heartbeat. */
    if (input && task_current()->id == 0)
        return sched_switch(f);
    return f;
}

void bad_exception_handler(struct frame *f)
{
    panic_frame("bad exception", f);
}
