#ifndef TIMER_H
#define TIMER_H

#include "types.h"

#define TICKS_PER_SECOND 100     /* the heartbeat: 100 times a second */

void timer_init(void);
void timer_tick(void);           /* called by the interrupt handler */
u64  timer_ticks(void);          /* ticks since boot */
u64  timer_ms(void);             /* milliseconds since boot */
u64  timer_us(void);             /* microseconds since boot */
u64  timer_hz(void);             /* the hardware counter's speed */

#endif
