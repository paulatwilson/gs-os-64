// GS/OS 64 program start-up. The kernel starts every program here with
// x0 = argc and x1 = argv, like C's main(). When main returns, the
// program ends with its return value.

.section .text.start
.global _start
_start:
    bl      main
    bl      gs_exit
1:  b       1b
