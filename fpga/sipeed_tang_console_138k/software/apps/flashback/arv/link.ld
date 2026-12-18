/*
 * Linker script for flashback (Tang Console 138K): the program in the SDRAM
 *
 *   SDRAM  0x40000000  code, read-only data, .data and .bss (the image the boot
 *                      menu loads from APP.BIN, or the bench preloads; cached),
 *                      then the heap (the engine's allocations) up to the boot
 *                      menu's last megabyte
 *   SRAM   0x80000000  the small data (.sdata, .sbss:
 *                      reached from gp in one instruction) and the Belenos driver's
 *                      state, then the stack (32 KB scratch SRAM)
 *   VRAM   0x82000000  frame A (displayed) and frame B (drawn: fb_frame_b)
 *
 */

ENTRY(_start)

MEMORY
{
    SDRAM (rwx) : ORIGIN = 0x40000000, LENGTH = 32M
    SRAM  (rw)  : ORIGIN = 0x80000000, LENGTH = 32K
}

SECTIONS
{
    .text : {
        . = ALIGN(4);
        KEEP(*(.init))
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
    } > SDRAM

    /* C++ constructors (run by arv_premain, premain.c) */
    .init_array : {
        . = ALIGN(4);
        __init_array_start = .;
        KEEP(*(SORT(.init_array.*)))
        KEEP(*(.init_array*))
        __init_array_end = .;
    } > SDRAM

    /* Initialized data: in place in the loaded image (nothing to copy) */
    .data : {
        . = ALIGN(4);
        _data_start = .;
        *(.data*)
        . = ALIGN(4);
        _data_end = .;
    } > SDRAM

    /* Uninitialized data (zeroed by startup.S) */
    .bss (NOLOAD) : {
        . = ALIGN(4);
        _bss_start = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _bss_end = .;
    } > SDRAM

    /* The small data: in the SRAM, its initial values loaded with the program
       right after .data (where .bss goes: startup.S copies them before it clears
       .bss); gp in its middle, so the linker turns an access to any of it into
       one gp-relative instruction */
    .sdata : AT(LOADADDR(.data) + SIZEOF(.data)) {
        . = ALIGN(4);
        __sdata_start = .;
        __global_pointer$ = . + 0x800;
        *(.srodata*)
        *(.sdata*)
        . = ALIGN(4);
        __sdata_end = .;
    } > SRAM
    __sdata_load = LOADADDR(.sdata);

    /* (zeroed by startup.S) */
    .sbss (NOLOAD) : {
        . = ALIGN(4);
        __sbss_start = .;
        *(.sbss*)
        *(.sram_bss)
        . = ALIGN(4);
        __sbss_end = .;
    } > SRAM
    ASSERT(__sbss_end <= __global_pointer$ + 0x800, "the small data exceeds gp's reach")

    /* The stack: the rest of the scratch SRAM (initial SP = its top) */
    .stack (NOLOAD) : {
        _stack_start = .;
        . = ORIGIN(SRAM) + LENGTH(SRAM);
        _stack_end = .;
    } > SRAM
    ASSERT(_stack_end - _stack_start >= 16K, "less than 16 KB of stack in the scratch SRAM")

    /* Heap (malloc through _sbrk): from .bss to the boot menu */
    _heap_start = ALIGN(_bss_end, 8);
    _heap_end   = ORIGIN(SDRAM) + LENGTH(SDRAM) - 1M;

    /* The frame the engine's rectangles are copied into: VRAM frame B */
    fb_frame_b = 0x82010000;

    /DISCARD/ : {
        *(.comment)
        *(.note*)
    }

    /* Startup symbols (consumed by startup.S): .data is loaded in place */
    __romdatastart    = LOADADDR(.data);
    __datastart       = ADDR(.data);
    __romdatacopysize = 0;
    __bssstart        = _bss_start;
    __bssend          = _bss_end;
    __rom_end         = LOADADDR(.sdata) + SIZEOF(.sdata);  /* the end of the program image */
    /* The last megabyte holds the boot menu (../../boot_menu/link.ld); the engine
       needs a few hundred KB plus the largest level's and cutscene's files */
    ASSERT(_heap_start + 8M <= _heap_end, "the program leaves too small a heap below the boot menu")
}
