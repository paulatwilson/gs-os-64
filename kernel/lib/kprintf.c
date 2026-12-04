/* kprintf: the kernel's printf, built on the shared formatter.
 * Interrupts are paused while printing so tasks' lines never mix. */

#include <stdarg.h>
#include "kernel.h"
#include "format.h"
#include "hal.h"
#include "arch.h"

static void console_put(char c, void *ctx)
{
    (void)ctx;
    hal_console_putc(c);
}

void kprintf(const char *fmt, ...)
{
    u64 flags = irq_save();
    va_list ap;
    va_start(ap, fmt);
    vformat(console_put, NULL, fmt, ap);
    va_end(ap);
    irq_restore(flags);
}

void kputs(const char *s)
{
    kprintf("%s", s);
}
