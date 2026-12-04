// GS/OS 64 exception vectors.
// Every interrupt saves the whole CPU state (a "frame") on the current
// task's stack. The C handler returns the frame to resume, which may
// belong to a different task: that is how task switching works.

#include "arch_frame.h"

.macro SAVE_FRAME
    sub     sp, sp, #FRAME_SIZE
    stp     x0,  x1,  [sp, #16 * 0]
    stp     x2,  x3,  [sp, #16 * 1]
    stp     x4,  x5,  [sp, #16 * 2]
    stp     x6,  x7,  [sp, #16 * 3]
    stp     x8,  x9,  [sp, #16 * 4]
    stp     x10, x11, [sp, #16 * 5]
    stp     x12, x13, [sp, #16 * 6]
    stp     x14, x15, [sp, #16 * 7]
    stp     x16, x17, [sp, #16 * 8]
    stp     x18, x19, [sp, #16 * 9]
    stp     x20, x21, [sp, #16 * 10]
    stp     x22, x23, [sp, #16 * 11]
    stp     x24, x25, [sp, #16 * 12]
    stp     x26, x27, [sp, #16 * 13]
    stp     x28, x29, [sp, #16 * 14]
    str     x30,      [sp, #FRAME_X30]
    mrs     x0, elr_el1
    mrs     x1, spsr_el1
    stp     x0, x1,   [sp, #FRAME_ELR]
    mrs     x0, sp_el0
    str     x0,       [sp, #FRAME_SP0]
.endm

.macro RESTORE_FRAME
    ldr     x0,       [sp, #FRAME_SP0]
    msr     sp_el0, x0
    ldp     x0, x1,   [sp, #FRAME_ELR]
    msr     elr_el1, x0
    msr     spsr_el1, x1
    ldp     x0,  x1,  [sp, #16 * 0]
    ldp     x2,  x3,  [sp, #16 * 1]
    ldp     x4,  x5,  [sp, #16 * 2]
    ldp     x6,  x7,  [sp, #16 * 3]
    ldp     x8,  x9,  [sp, #16 * 4]
    ldp     x10, x11, [sp, #16 * 5]
    ldp     x12, x13, [sp, #16 * 6]
    ldp     x14, x15, [sp, #16 * 7]
    ldp     x16, x17, [sp, #16 * 8]
    ldp     x18, x19, [sp, #16 * 9]
    ldp     x20, x21, [sp, #16 * 10]
    ldp     x22, x23, [sp, #16 * 11]
    ldp     x24, x25, [sp, #16 * 12]
    ldp     x26, x27, [sp, #16 * 13]
    ldp     x28, x29, [sp, #16 * 14]
    ldr     x30,      [sp, #FRAME_X30]
    add     sp, sp, #FRAME_SIZE
    eret
.endm

.macro VECTOR handler
.balign 0x80
    b       \handler
.endm

.section .text
.balign 2048
.global exception_vectors
exception_vectors:
    // Current EL, using SP_EL0 (unused by GS/OS 64)
    VECTOR  bad_exception
    VECTOR  bad_exception
    VECTOR  bad_exception
    VECTOR  bad_exception
    // Current EL, using SP_EL1: the kernel and its tasks
    VECTOR  el1_sync
    VECTOR  el1_irq
    VECTOR  bad_exception
    VECTOR  bad_exception
    // Lower EL, 64-bit: user programs
    VECTOR  el1_sync
    VECTOR  el1_irq
    VECTOR  bad_exception
    VECTOR  bad_exception
    // Lower EL, 32-bit: never used
    VECTOR  bad_exception
    VECTOR  bad_exception
    VECTOR  bad_exception
    VECTOR  bad_exception

el1_sync:
    SAVE_FRAME
    mov     x0, sp
    bl      sync_handler
    mov     sp, x0
    RESTORE_FRAME

el1_irq:
    SAVE_FRAME
    mov     x0, sp
    bl      irq_handler
    mov     sp, x0
    RESTORE_FRAME

bad_exception:
    SAVE_FRAME
    mov     x0, sp
    bl      bad_exception_handler
1:  wfe
    b       1b
