    .text
    .global func_b, near_b
    nop
func_b:
    ret
near_b:
    .word 0x12345678

    .section .rodata, "a"
    .p2align 4
    .global var128
var128:
    .quad 1, 2

    .data
    .global var8, var16, var32, var64
var8:   .byte 1
    .p2align 1
var16:  .hword 2
    .p2align 2
var32:  .word 3
    .p2align 3
var64:  .xword 4

    .global small
    .set small, 0x1234
