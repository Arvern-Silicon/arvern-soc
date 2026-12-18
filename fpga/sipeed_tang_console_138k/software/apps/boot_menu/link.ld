/*
 * Linker script for the boot menu (Tang Console 138K)
 *
 *   MENU   0x41F00000  the menu image (MENU.BIN): its header (startup.S), the
 *                      code, the constants and the .data load image, in the
 *                      last megabyte of the SDRAM (cached), out of a
 *                      program's way while it loads; then .sdram_bss, the
 *                      menu's larger buffers; the SD link's buffer and
 *                      mailbox are above them, in the uncached alias
 *                      (sdlink_srv.h)
 *   SRAM   0x80000000  .data, .bss, the stack (32 KB scratch SRAM)
 *
 * The boot loader (../boot_loader) reads MENU.BIN to 0x41F00000, or finds
 * it there at a reset, and starts it once its CRC is checked: the bytes the
 * CRC covers (from the header's end to _menu_end) are never written by the
 * running menu. A program is loaded at 0x40000000 (the SDRAM), up to
 * _app_max bytes; the menu stays in place.
 */

ENTRY(_start)

MEMORY
{
    MENU   (rwx) : ORIGIN = 0x41F00000, LENGTH = 960K
    SRAM   (rw)  : ORIGIN = 0x80000000, LENGTH = 32K
}

SECTIONS
{
    .header : {
        KEEP(*(.menu_header))
        KEEP(*(.menu_back))
    } > MENU

    .text : {
        . = ALIGN(4);
        KEEP(*(.init))
        *(.text*)
        *(.rodata*)
        *(.srodata*)
        . = ALIGN(4);
    } > MENU

    .data : {
        . = ALIGN(4);
        _data_start = .;
        *(.data*)
        *(.sdata*)
        . = ALIGN(4);
        _data_end = .;
    } > SRAM AT > MENU

    _menu_end  = LOADADDR(.data) + SIZEOF(.data);
    _menu_size = _menu_end - ORIGIN(MENU);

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

    /* Buffers in the SDRAM, after the image (zeroed by startup.S) */
    .sdram_bss _menu_end (NOLOAD) : {
        . = ALIGN(4);
        __sdram_bss_start = .;
        *(.sdram_bss*)
        . = ALIGN(4);
        __sdram_bss_end = .;
    } > MENU

    /DISCARD/ : {
        *(.comment)
        *(.note*)
    }

    __romdatastart    = LOADADDR(.data);
    __datastart       = ADDR(.data);
    __romdatacopysize = SIZEOF(.data);
    __bssstart        = _bss_start;
    __bssend          = _bss_end;

    /* The largest program image: half the SDRAM, the rest for its .bss,
       heap and data */
    _app_max = 16M;
    _app_base = 0x40000000;
}
