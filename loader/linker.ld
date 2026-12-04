/* GS/OS 64 boot loader layout.
 * The loader's code runs straight from QEMU's flash memory at address 0.
 * Its working memory sits high in RAM, well away from where the kernel
 * is loaded (0x40080000). */

ENTRY(_start)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 64M
    RAM   (rwx) : ORIGIN = 0x5f000000, LENGTH = 16M
}

SECTIONS
{
    .text : {
        KEEP(*(.text.boot))
        *(.text*)
    } > FLASH

    .rodata : { *(.rodata*) } > FLASH

    .data : {
        __data_start = .;
        *(.data*)
        . = ALIGN(8);
        __data_end = .;
    } > RAM AT > FLASH
    __data_load = LOADADDR(.data);

    .bss (NOLOAD) : {
        . = ALIGN(16);
        __bss_start = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(16);
        __bss_end = .;
    } > RAM
}
