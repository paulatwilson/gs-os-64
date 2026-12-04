/* Power off and restart through PSCI, the standard ARM firmware
 * interface. QEMU answers it directly; on the Pi 400 the firmware does. */

#include "types.h"

#define PSCI_SYSTEM_OFF   0x84000008UL
#define PSCI_SYSTEM_RESET 0x84000009UL

static void psci_call(u64 fn)
{
    register u64 x0 __asm__("x0") = fn;
    __asm__ volatile("hvc #0" : "+r"(x0) :: "memory");
}

void psci_system_off(void)
{
    psci_call(PSCI_SYSTEM_OFF);
}

void psci_system_reset(void)
{
    psci_call(PSCI_SYSTEM_RESET);
}
