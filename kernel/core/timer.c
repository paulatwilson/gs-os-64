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
static volatile u64 ticks;

void timer_init(void)
{
    counter_hz = read_sysreg(cntfrq_el0);
    interval = counter_hz / TICKS_PER_SECOND;

    write_sysreg(cntv_tval_el0, interval);
    write_sysreg(cntv_ctl_el0, 1);          /* enable, unmasked */
    hal_irq_enable(hal_timer_irq());
}

void timer_tick(void)
{
    ticks++;
    write_sysreg(cntv_tval_el0, interval);  /* set up the next tick */
    console_poll();                         /* collect any keys typed */
    sound_tick();                           /* keep the sound card fed */
}

u64 timer_ticks(void) { return ticks; }
u64 timer_ms(void)    { return ticks * (1000 / TICKS_PER_SECOND); }
u64 timer_hz(void)    { return counter_hz; }
