// GS/OS 64 program start-up. The kernel starts every program here with
// x0 = argc and x1 = argv, like C's main(). When main returns, the
// program ends with its return value. argc and argv are kept in
// gs_argc and gs_argv too, so a library can learn how it was started
// (the Toolbox, to reopen the program after a restart).

.section .text.start
.global _start
_start:
    adrp    x2, gs_argc
    str     w0, [x2, :lo12:gs_argc]
    adrp    x2, gs_argv
    str     x1, [x2, :lo12:gs_argv]
    bl      main
    bl      gs_exit
1:  b       1b
