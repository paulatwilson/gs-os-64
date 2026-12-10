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
#include "net.h"
#include "virtio_blk.h"
#include "virtio_gpu.h"
#include "log.h"
#include "pmm.h"
#include "board.h"
#include "format.h"
#include "mmu.h"
#include "swap.h"
#include <stdarg.h>

#define EC_SVC64 0x15   /* "svc" instruction: a yield or system call */
#define EC_USER_INSN_ABORT 0x20
#define EC_USER_DATA_ABORT 0x24
#define FSC_LEAF_TRANSLATION 0x07
#define FSC_L1_TRANSLATION 0x05
#define FSC_LEAF_ACCESS_FLAG 0x0b
#define ESR_WRITE (1UL << 6)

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

/* ---- The crash report (docs/system-log-spec.md) ---- */

struct report {
    char *p;
    usize room, n;
};

static void report_put(char c, void *ctx)
{
    struct report *r = ctx;
    if (r->n < r->room)
        r->p[r->n++] = c;
}

static void report(struct report *r, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vformat(report_put, r, fmt, ap);
    va_end(ap);
}

/* Is [addr, addr+16) a place a frame record could be: in this task's own
 * stack, or (the idle task, on the start-up stack) somewhere in RAM? */
static bool frame_ok(const struct task *t, u64 addr)
{
    if (addr & 7)
        return false;
    if (t && t->stack) {
        u64 lo = (u64)t->stack, hi = lo + t->stack_pages * 4096;
        return addr >= lo && addr + 16 <= hi;
    }
    return addr >= RAM_BASE && addr + 16 <= RAM_BASE + (u64)pmm_total_pages() * 4096;
}

/* The registers, as both reports show them. */
static void report_registers(struct report *r, const struct frame *f)
{
    report(r, "Registers\n");
    for (int i = 0; i < 31; i += 2) {
        if (i + 1 < 31)
            report(r, "  x%-2d %016lx   x%-2d %016lx\n", i, f->x[i], i + 1, f->x[i + 1]);
        else
            report(r, "  x%-2d %016lx\n", i, f->x[i]);
    }
}

/* The call chain: each function keeps its caller's frame pointer and
 * return address in a frame record, x29 pointing at the newest. `read`
 * fetches the record at an address (16 bytes), or says it can't. */
static void report_chain(struct report *r, const struct frame *f,
                         bool (*read)(const struct task *t, u64 at, u64 record[2]), const struct task *t)
{
    report(r, "\nCall chain (newest first)\n  %016lx\n", f->elr);
    u64 fp = f->x[29], rec[2];
    for (int depth = 0; depth < 32 && read(t, fp, rec); depth++) {
        u64 next = rec[0], lr = rec[1];
        if (!lr)
            break;
        report(r, "  %016lx\n", lr - 4);     /* the call, not the return */
        if (next <= fp)
            break;                           /* stacks grow down: callers are higher */
        fp = next;
    }
}

/* The last lines of the log, in whatever room is left. */
static void report_tail(struct report *r)
{
    report(r, "\nThe last lines of the log\n");
    usize tail = 8 * 1024;
    if (r->room - r->n < tail)
        tail = r->room - r->n;
    r->n += log_tail_text(r->p + r->n, tail);
}

/* The kernel's own frame records, in its stacks. */
static bool kernel_record(const struct task *t, u64 at, u64 record[2])
{
    if (!frame_ok(t, at))
        return false;
    record[0] = ((u64 *)at)[0];
    record[1] = ((u64 *)at)[1];
    return true;
}

/* A program's frame records, in its own memory. */
static bool program_record(const struct task *t, u64 at, u64 record[2])
{
    return !(at & 7) && copy_from_user(t->proc, record, at, 16) == GS_OK;
}

/* Build the report and write it to the crash area with the polled disk
 * driver. Interrupts are off and stay off: nothing here waits for them. */
static void save_report(const char *what, struct frame *f, u64 esr, u64 far)
{
    usize room;
    struct report r;
    r.p = log_crash_text(&room);
    r.room = room;
    r.n = 0;
    struct task *t = task_current();

    report(&r, "GS/OS 64 stopped: %s\n\n", what);
    report(&r, "ESR   %016lx  (class %lx)\n", esr, (esr >> 26) & 0x3f);
    report(&r, "ELR   %016lx  where it stopped\n", f->elr);
    report(&r, "FAR   %016lx  the address it touched\n", far);
    report(&r, "SPSR  %016lx\n", f->spsr);
    report(&r, "LR    %016lx\n", f->x[30]);
    report(&r, "SP    %016lx\n", (u64)f + sizeof(*f));
    if (t)
        report(&r, "Task  %d, %s\n", t->id, t->name);
    report(&r, "Up    %lu.%03lu seconds\n\n", timer_ms() / 1000, timer_ms() % 1000);
    report_registers(&r, f);
    report_chain(&r, f, kernel_record, t);
    report_tail(&r);

    if (log_crash_save(r.n) == 0)
        kprintf("The report is saved; the next start-up puts it in System/Logs.\n");
    else
        kprintf("The crash report couldn't be saved.\n");
}

/* A program stopped: it crashed (`crashed`, with the fault's ESR and
 * FAR), or gave up with a reason of its own (GS_CALL_GIVE_UP). Its report is
 * kept (log_stop_add), and it ends, its half-saves thrown away.
 * Interrupts are off. */
static struct frame *program_stopped(struct frame *f, const char *reason, bool crashed, u64 esr, u64 far)
{
    struct task *t = task_current();
    struct process *p = t->proc;
    struct gs_stop_report h;
    memset(&h, 0, sizeof(h));
    h.task = t->id;
    h.uid = p->real_uid;
    h.desktop = p->console == GS_CONSOLE_DESKTOP;
    h.crashed = crashed;
    strlcpy(h.program, t->name, sizeof(h.program));
    strlcpy(h.person, p->user_name, sizeof(h.person));
    strlcpy(h.reason, reason, sizeof(h.reason));

    usize room;
    struct report r;
    r.p = log_stop_text(&room);
    r.room = room;
    r.n = 0;
    report(&r, "%s stopped: %s\n\n", h.program, h.reason);
    report(&r, "Person  %s\n", h.person);
    report(&r, "Task    %d\n", t->id);
    report(&r, "Up      %lu.%03lu seconds\n", timer_ms() / 1000, timer_ms() % 1000);
    if (crashed) {
        report(&r, "ESR     %016lx  (class %lx)\n", esr, (esr >> 26) & 0x3f);
        report(&r, "FAR     %016lx  the address it touched\n", far);
    }
    report(&r, "ELR     %016lx  where it %s\n", f->elr, crashed ? "stopped" : "asked to stop");
    report(&r, "SP      %016lx\n\n", f->sp_el0);
    report_registers(&r, f);
    report_chain(&r, f, program_record, t);
    report_tail(&r);
    log_stop_add(&h, r.n);
    return process_abandon(f, -1);
}

/* GS_CALL_GIVE_UP (reason, length): the calling program gives up. */
struct frame *program_give_up(struct frame *f)
{
    char reason[GS_LOG_TEXT_MAX];
    u64 len = f->x[1] < sizeof(reason) - 1 ? f->x[1] : sizeof(reason) - 1;
    irq_enable();
    int err = copy_from_user(task_current()->proc, reason, f->x[0], len);
    irq_disable();
    if (err)
        len = 0;
    reason[log_clean(reason, len)] = '\0';
    return program_stopped(f, reason[0] ? reason : "it gave up", false, 0, 0);
}

static void panic_frame(const char *what, struct frame *f)
{
    irq_save();                       /* off for good: nothing else runs now */
    u64 esr = read_sysreg(esr_el1);
    u64 far = read_sysreg(far_el1);
    kprintf("\n" C_RED "*** GS/OS 64 stopped: %s ***" C_RESET "\n", what);
    kprintf("ESR %lx  ELR %lx  FAR %lx\n", esr, f->elr, far);
    save_report(what, f, esr, far);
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
        u64 far = read_sysreg(far_el1);
        bool abort = ec == EC_USER_DATA_ABORT || ec == EC_USER_INSN_ABORT;
        enum swap_fault swap = SWAP_BAD_ACCESS;
        int zero = GS_ERR_BAD_ADDRESS;
        u32 access = ec == EC_USER_INSN_ABORT ? MAP_EXEC : (esr & ESR_WRITE) ? MAP_WRITE : 0;
        if (abort && (esr & 0x3f) == FSC_LEAF_ACCESS_FLAG &&
            mmu_touch(task_current()->space, far, access))
            return f;
        u32 fsc = esr & 0x3f;
        if (abort && fsc >= FSC_L1_TRANSLATION && fsc <= FSC_LEAF_TRANSLATION) {
            if (fsc == FSC_LEAF_TRANSLATION)
                swap = swap_page_in(task_current()->space, far, access);
            if (ec == EC_USER_DATA_ABORT && swap == SWAP_BAD_ACCESS)
                zero = memory_fault_zero(task_current()->proc, far);
            if (task_stopping())
                return process_abandon(f, -2);
            if (swap == SWAP_RESTORED || zero == GS_OK)
                return f;
        }
        /* Anything else a program does wrong ends that program only. */
        const char *why = swap == SWAP_READ_ERROR ? "swap read failed"
                        : swap == SWAP_NO_MEMORY ? "no memory for swap page"
                        : zero == GS_ERR_NO_MEMORY ? "no memory for heap page"
                        : abort ? "bad memory access"
                        : (ec == 0x00) ? "unknown instruction" : "unexpected exception";
        char reason[GS_LOG_TEXT_MAX];
        struct report words = { reason, sizeof(reason) - 1, 0 };
        report(&words, "%s (address %lx, at %lx)", why, far, f->elr);
        reason[words.n] = '\0';
        console_note("\n" C_RED "  %s stopped: %s" C_RESET "\n", task_current()->name, reason);
        return program_stopped(f, reason, true, esr, far);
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
    bool net = !input && net_interrupt(irq);
    bool disk = !input && !net && virtio_blk_interrupt(irq);
    bool gpu = !input && !net && !disk && virtio_gpu_interrupt(irq);
    hal_irq_eoi(irq);
    /* If an IRQ woke a task while idle, run it now. */
    if ((input || net || disk || gpu) && task_current()->id == 0)
        return sched_switch(f);
    return f;
}

void bad_exception_handler(struct frame *f)
{
    panic_frame("bad exception", f);
}
