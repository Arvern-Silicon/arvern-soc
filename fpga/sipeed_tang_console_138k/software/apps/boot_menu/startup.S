#
# startup.S - minimal C runtime for the boot menu (bare-metal RISC-V)
#
#   0. double-trap boot sequence (arm mnstatus.NMIE, clear mstatush.MDT)
#   1. set up the stack pointer
#   2. copy the initialized .data section from its load image (in the menu
#      image) into SRAM
#   3. zero the .bss section
#   4. call main()
#
# _start_back is the way back from a program (../../bsp/tang_menu.h): the
# program jumps there with its interrupts off; the trap vector goes back to
# its reset value, then the same start-up runs, with menu_from_program set
# (main skips the intro).
#
# The menu image starts with its header (MENU.BIN, ../boot_loader): a magic,
# the image's size, the CRC-32 (that of zlib) of the bytes after the header,
# filled in after the link (tools/menu_image.py), and the entry point; then
# "BACK" and the way back from a program (inside the bytes the CRC covers).
#
# No global pointer (gp) is set up: the linker script does not define
# __global_pointer$, so global accesses use absolute %hi/%lo addressing
# (same convention as the arvern core benchmark projects).
#

.section .menu_header, "a"
    .word 0x554E4D41                 # "AMNU"
    .word _menu_size                 # bytes, the header included (link.ld)
    .word 0                          # CRC-32 of the rest (tools/menu_image.py)
    .word _start

.section .menu_back, "a"
    .word 0x4B434142                 # "BACK"
    .word _start_back

.section .init, "ax"
.globl _start_back
_start_back:
    csrci mstatus, 8                 # interrupts off (the program did it too)
    csrw  mie, x0
    li    t0, 0x20000008             # the trap vector as out of reset: the
    csrw  mtvec, t0                  # reset vector + 8 (the boot loader's)
    li    s1, 1                      # menu_from_program, stored after the .bss
    j     7f
.globl _start
_start:
    li    s1, 0
7:
    # 0. Double-trap boot sequence (Smdbltrp). Out of reset mstatush.MDT = 1 and
    #    mnstatus.NMIE = 0: any trap would be treated as unexpected (a critical
    #    fault), and a write of mstatus.MIE = 1 is dropped while MDT = 1. Arm
    #    NMIE first, then clear MDT -- in that order -- before enabling interrupts.
    csrsi 0x744, 8                   #    mnstatus.NMIE = 1
    csrw  mstatush, x0               #    mstatus.MDT   = 0
    la   sp, _stack_end              # 1. stack pointer (top of SRAM stack region)

    # Caches on (the boot loader has turned them on already; started over
    # the debugger, the menu may run before it): the I-cache and D-cache of
    # the SDRAM come out of reset disabled (CTRL.EN, tang_board.h
    # BOARD_ICACHE_BASE / BOARD_DCACHE_BASE)
    li   t0, 0x10046000
    li   t1, 1
    sw   t1, 0(t0)
    li   t0, 0x10047000
    sw   t1, 0(t0)

    # 2. copy initialized data from its load image into SRAM
    la   a0, __romdatastart          #    source      (the menu image)
    la   a1, __datastart             #    destination (SRAM)
    la   a2, __romdatacopysize       #    byte count
    beqz a2, 2f
1:  lw   t0, 0(a0)
    sw   t0, 0(a1)
    addi a0, a0, 4
    addi a1, a1, 4
    addi a2, a2, -4
    bgtz a2, 1b

    # 3. zero the .bss section
2:  la   a0, __bssstart
    la   a1, __bssend
    sub  a2, a1, a0
    beqz a2, 3f
4:  sw   x0, 0(a0)
    addi a0, a0, 4
    addi a2, a2, -4
    bnez a2, 4b

    # 3b. zero the buffers in the SDRAM (.sdram_bss; the controller holds
    #     the first access until the device is initialised)
3:  la   a0, __sdram_bss_start
    la   a1, __sdram_bss_end
    sub  a2, a1, a0
    beqz a2, 5f
6:  sw   x0, 0(a0)
    addi a0, a0, 4
    addi a2, a2, -4
    bnez a2, 6b

5:  la   t0, menu_from_program
    sw   s1, 0(t0)
    call main                        # 4. enter C
    j    .                           # hang if main ever returns
