/*
 * Linker script for bench_video (Tang Console 138K): the program in the SDRAM
 *
 *   SDRAM  0x40000000  code, read-only data (the clip), .data and .bss (the
 *                      image the boot menu loads from APP.BIN, or the bench
 *                      preloads; cached), then the decoder's work memory and
 *                      the RGB frame (not zeroed by startup.S)
 *   SRAM   0x80000000  the stack (32 KB scratch SRAM)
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
        *(.srodata*)
        . = ALIGN(4);
    } > SDRAM

    /* Initialized data: in place in the loaded image (nothing to copy) */
    .data : {
        . = ALIGN(8);
        _data_start = .;
        *(.data*)
        *(.sdata*)
        . = ALIGN(4);
        _data_end = .;
    } > SDRAM

    /* Uninitialized data (zeroed by startup.S) */
    .bss (NOLOAD) : {
        . = ALIGN(4);
        _bss_start = .;
        *(.bss*)
        *(.sbss*)
        *(COMMON)
        . = ALIGN(4);
        _bss_end = .;
    } > SDRAM

    /* The stack: the whole scratch SRAM (initial SP = its top) */
    .stack (NOLOAD) : {
        _stack_start = .;
        . = ORIGIN(SRAM) + LENGTH(SRAM);
        _stack_end = .;
    } > SRAM

    /* The decoder's work memory (1 MB, bench.h BENCH_WORK_MAX) and the
       RGB frame (512 KB, BENCH_OUT_MAX) after .bss */
    __work_start = ALIGN(_bss_end, 64);
    __out_start  = __work_start + 1024K;
    __xmem_end   = __out_start + 512K;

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
    __rom_end         = LOADADDR(.data) + SIZEOF(.data);  /* the end of the program image */
    /* The last megabyte holds the boot menu (../boot_menu/link.ld) */
    ASSERT(__xmem_end <= ORIGIN(SDRAM) + LENGTH(SDRAM) - 1M, "the program does not fit below the boot menu")
}
