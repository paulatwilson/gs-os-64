/* GS/OS 64 hardware layer.
 * Everything that differs between machines sits behind these calls.
 * Each board (qemu-virt now, pi400 later) has its own folder that
 * provides them. Nothing else in the kernel touches hardware directly. */
#ifndef HAL_H
#define HAL_H

#include "types.h"

/* Board description */
const char *hal_board_name(void);
u64  hal_ram_base(void);
u64  hal_ram_size(void);

/* Console (serial for now) */
void hal_console_init(void);
void hal_console_putc(char c);
int  hal_console_getc(void);          /* -1 if no key waiting */

/* Clock: seconds since 1 Jan 1970 */
u64  hal_rtc_seconds(void);

/* Interrupt controller */
void hal_irq_init(void);
void hal_irq_enable(u32 irq);
u32  hal_irq_ack(void);
void hal_irq_eoi(u32 irq);
u32  hal_timer_irq(void);

#endif
