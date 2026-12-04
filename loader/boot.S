// GS/OS 64 boot loader: first instructions, run from flash.

.section .text.boot
.global _start
_start:
    // Only core 0 loads the system.
    mrs     x1, mpidr_el1
    and     x1, x1, #0xff
    cbz     x1, 2f
1:  wfe
    b       1b

2:  ldr     x0, =__loader_stack_top
    mov     sp, x0

    // Copy initialised data from flash to RAM.
    ldr     x0, =__data_start
    ldr     x1, =__data_end
    ldr     x2, =__data_load
3:  cmp     x0, x1
    b.hs    4f
    ldr     x3, [x2], #8
    str     x3, [x0], #8
    b       3b

    // Clear .bss.
4:  ldr     x0, =__bss_start
    ldr     x1, =__bss_end
5:  cmp     x0, x1
    b.hs    6f
    str     xzr, [x0], #8
    b       5b

6:  bl      loader_main
7:  wfe
    b       7b

// Jump to the kernel: x0 = entry address. Never returns.
.global loader_jump
loader_jump:
    ic      iallu
    dsb     sy
    isb
    br      x0

.section .bss
.balign 16
    .space  32768
__loader_stack_top:
