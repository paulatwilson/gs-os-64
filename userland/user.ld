/* Layout of a GS/OS 64 program. Programs live from 0x100000000 in their
 * own memory map. Code is read-only and runnable; data is writable and
 * never runnable. */

ENTRY(_start)

PHDRS
{
    text PT_LOAD FLAGS(5);   /* read + run */
    data PT_LOAD FLAGS(6);   /* read + write */
}

SECTIONS
{
    . = 0x100000000;
    .text : {
        KEEP(*(.text.start))
        *(.text*)
    } :text
    .rodata : { *(.rodata*) } :text

    . = ALIGN(4096);
    .data : { *(.data*) } :data
    .bss : {
        *(.bss*)
        *(COMMON)
    } :data

    /DISCARD/ : { *(.comment) *(.note*) }
}
