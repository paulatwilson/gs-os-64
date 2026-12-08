// Every kind of fix-up Tinker's linker fills in, aimed at things in b.s.
// tinker/tests/link_check.py links this with ours and with ld.lld, and
// the two program files must match byte for byte.
    .section .text.start, "ax"
    .global _start
_start:
    bl      func_b                      // CALL26
    b       func_b                      // JUMP26
    b.eq    func_b                      // CONDBR19
    tbz     x0, #3, func_b              // TSTBR14
    adr     x1, near_b                  // ADR_PREL_LO21
    adrp    x2, var64                   // ADR_PREL_PG_HI21
    add     x2, x2, :lo12:var64         // ADD_ABS_LO12_NC
    ldrb    w3, [x2, :lo12:var8]        // LDST8
    ldrh    w3, [x2, :lo12:var16]       // LDST16
    ldr     w3, [x2, :lo12:var32]       // LDST32
    ldr     x3, [x2, :lo12:var64]       // LDST64
    ldr     q3, [x2, :lo12:var128]      // LDST128
    adrp    x4, table
    add     x4, x4, :lo12:table
    adrp    x5, zeroed
    str     x0, [x5, :lo12:zeroed]
    bl      local_helper
    ret
local_helper:
    adrp    x6, msg + 3                 // with an addend
    add     x6, x6, :lo12:msg + 3
    ret

    .section .rodata, "a"
    .p2align 3
table:
    .xword  func_b                      // ABS64
    .xword  var64 + 16                  // ABS64 with an addend
    .word   small                       // ABS32, to a small fixed number
    .word   func_b - .                  // PREL32
    .xword  var32 - .                   // PREL64
msg:
    .asciz  "hello, linker"

    .data
    .p2align 3
    .global ptr
ptr:
    .xword  _start                      // ABS64 in data
    .xword  msg

    .bss
    .p2align 3
    .global zeroed
zeroed:
    .zero   24
