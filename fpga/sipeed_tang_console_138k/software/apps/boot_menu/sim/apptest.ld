/* The boot_menu simulation's test programs: one section in the program memory */
ENTRY(_start)
MEMORY { ROM (rx) : ORIGIN = 0x40000000, LENGTH = 16M }
SECTIONS { .text : { *(.text*) } > ROM }
