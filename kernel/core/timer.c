/* GS/OS 64 heartbeat (step 3).
 * Uses the ARM generic timer, which every 64-bit ARM chip has, so this
 * file works unchanged on QEMU and on the Pi 400. */

#include "timer.h"
#include "arch.h"
#include "hal.h"
#include "console.h"
#include "sound.h"

static u64 counter_hz;
static u64 interval;
static u64 start;                           /* the counter at timer_init */
static volatile u64 ticks;

void timer_init(void)
{
    counter_hz = read_sysreg(cntfrq_el0);
    interval = counter_hz / TICKS_PER_SECOND;
    start = read_sysreg(cntvct_el0);
#ifdef OCEANUS_TIMES
    write_sysreg(cntkctl_el1, read_sysreg(cntkctl_el1) | 2);   /* TEMPORARY: programs may read the counter */
#endif

    write_sysreg(cntv_cval_el0, start + interval);
    write_sysreg(cntv_ctl_el0, 1);          /* enable, unmasked */
    hal_irq_enable(hal_timer_irq());
}

void timer_tick(void)
{
    ticks++;
    /* The next tick is due one interval after the last was due, not
     * after now, so lateness doesn't add up. If we've fallen far behind
     * (QEMU paused, say), start again from now rather than rush. */
    u64 next = read_sysreg(cntv_cval_el0) + interval;
    u64 now = read_sysreg(cntvct_el0);
    if (next <= now)
        next = now + interval;
    write_sysreg(cntv_cval_el0, next);
    console_poll();                         /* collect any keys typed */
    sound_tick();                           /* keep the sound card fed */
}

u64 timer_ticks(void) { return ticks; }
/* From the counter itself, so it keeps true time even when ticks are
 * late. Split so the sum can't overflow. */
u64 timer_ms(void)
{
    if (!counter_hz)
        return 0;                           /* before timer_init */
    u64 c = read_sysreg(cntvct_el0) - start;
    return c / counter_hz * 1000 + c % counter_hz * 1000 / counter_hz;
}
u64 timer_us(void)
{
    if (!counter_hz)
        return 0;
    u64 c = read_sysreg(cntvct_el0) - start;
    return c / counter_hz * 1000000 + c % counter_hz * 1000000 / counter_hz;
}
u64 timer_hz(void)    { return counter_hz; }
