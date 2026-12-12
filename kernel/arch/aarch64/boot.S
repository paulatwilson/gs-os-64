// GS/OS 64: the very first code that runs.
// Parks extra CPU cores, drops from EL2 to EL1 if needed (real Pi
// firmware starts us in EL2), sets up a stack, clears memory, calls kmain.
// x0 on entry: where the loader or firmware put the device tree; kept in
// x19 and handed to kmain.

.section .text.boot
.global _start
_start:
    mov     x19, x0                 // the device tree, for kmain
    // Only core 0 boots. Other cores wait forever (for now).
    mrs     x1, mpidr_el1
    and     x1, x1, #0xff
    cbz     x1, 2f
1:  wfe
    b       1b

2:  // Which exception level are we in?
    mrs     x0, CurrentEL
    lsr     x0, x0, #2
    cmp     x0, #2
    b.ne    3f

    // In EL2: set up EL1 to be 64-bit, let it use the timer, then drop.
    mov     x0, #(1 << 31)
    msr     hcr_el2, x0
    mov     x0, #3
    msr     cnthctl_el2, x0
    msr     cntvoff_el2, xzr
    mov     x0, #0x3c5              // EL1h, all interrupts masked
    msr     spsr_el2, x0
    adr     x0, 3f
    msr     elr_el2, x0
    eret

3:  // Now in EL1.
    ldr     x0, =__boot_stack_top
    mov     sp, x0

    // Clear .bss so every global starts at zero.
    ldr     x0, =__bss_start
    ldr     x1, =__bss_end
4:  cmp     x0, x1
    b.hs    5f
    str     xzr, [x0], #8
    b       4b

5:  mov     x0, x19
    bl      kmain
6:  wfe
    b       6b

.section .bss
.balign 16
__boot_stack:
    .space  16384
__boot_stack_top:
