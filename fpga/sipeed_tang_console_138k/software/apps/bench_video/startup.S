#
# startup.S - minimal C runtime for the media benchmark (bare-metal RISC-V)
#
#   0. double-trap boot sequence (arm mnstatus.NMIE, clear mstatush.MDT)
#   1. set up the stack pointer, turn the SDRAM caches on
#   2. copy the initialized .data section from its ROM load image into SRAM
#   3. zero the .bss section
#   4. call main()
#
# The SPIKE build (an instruction-set simulator with none of the board's
# devices) leaves out the mnstatus write and the cache registers.
#
# No global pointer (gp) is set up: the linker script does not define
# __global_pointer$, so global accesses use absolute %hi/%lo addressing
# (same convention as the arvern core benchmark projects).
#

.section .init, "ax"
.globl _start
_start:
    # 0. Double-trap boot sequence (Smdbltrp). Out of reset mstatush.MDT = 1 and
    #    mnstatus.NMIE = 0: any trap would be treated as unexpected (a critical
    #    fault), and a write of mstatus.MIE = 1 is dropped while MDT = 1. Arm
    #    NMIE first, then clear MDT -- in that order -- before enabling interrupts.
#ifndef SPIKE
    csrsi 0x744, 8                   #    mnstatus.NMIE = 1
#endif
    csrw  mstatush, x0               #    mstatus.MDT   = 0
    la   sp, _stack_end              # 1. stack pointer (top of SRAM stack region)

#ifndef SPIKE
    # Caches on: the I-cache and D-cache of the SDRAM come out of reset
    # disabled (CTRL.EN, tang_board.h BOARD_ICACHE_BASE / BOARD_DCACHE_BASE)
    li   t0, 0x10046000
    li   t1, 1
    sw   t1, 0(t0)
    li   t0, 0x10047000
    sw   t1, 0(t0)
#endif

    # 2. copy initialized data from its ROM load image into SRAM
    la   a0, __romdatastart          #    source      (ROM)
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

3:  call main                        # 4. enter C
    j    .                           # hang if main ever returns
