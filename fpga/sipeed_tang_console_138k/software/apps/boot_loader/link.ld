/*
 * Linker script for the boot loader (Tang Console 138K)
 *
 *   ROM    0x20000000  the loader: startup, the SD card (SPI, FatFs), the SD
 *                      link's server, the error screen, and the .data load
 *                      image (32 KB program memory)
 *   SRAM   0x80000000  .data, .bss, the stack (32 KB scratch SRAM)
 *
 * The boot menu it starts runs from 0x41F00000 in the SDRAM
 * (../boot_menu/link.ld).
 */

ENTRY(_start)

MEMORY
{
    ROM    (rx) : ORIGIN = 0x20000000, LENGTH = 32K
    SRAM   (rw) : ORIGIN = 0x80000000, LENGTH = 32K
}

SECTIONS
{
    .text : {
        . = ALIGN(4);
        KEEP(*(.init))
        *(.text*)
        *(.rodata*)
        *(.srodata*)
        . = ALIGN(4);
    } > ROM

    .data : {
        . = ALIGN(4);
        _data_start = .;
        *(.data*)
        *(.sdata*)
        . = ALIGN(4);
        _data_end = .;
    } > SRAM AT > ROM

    .bss (NOLOAD) : {
        . = ALIGN(4);
        _bss_start = .;
        *(.bss*)
        *(.sbss*)
        *(COMMON)
        . = ALIGN(4);
        _bss_end = .;
    } > SRAM

    .stack (NOLOAD) : {
        . = ALIGN(4);
        . += 8K;
        . = ALIGN(4);
        _stack_end = .;
    } > SRAM

    /DISCARD/ : {
        *(.comment)
        *(.note*)
    }

    __romdatastart    = LOADADDR(.data);
    __datastart       = ADDR(.data);
    __romdatacopysize = SIZEOF(.data);
    __bssstart        = _bss_start;
    __bssend          = _bss_end;
}
