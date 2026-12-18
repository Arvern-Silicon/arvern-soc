#
# startup.S - minimal C runtime of the Flashback port (bare-metal RISC-V)
#
#   0. double-trap boot sequence (arm mnstatus.NMIE, clear mstatush.MDT)
#   1. set up the stack pointer; copy the small data's initial values (.sdata)
#      into the SRAM from their load image (right after .data, where .bss goes)
#   2. copy the initialized .data section from its ROM load image into SRAM
#   3. zero the .bss section
#   4. zero .sbss, set gp
#   5. call arv_premain() (the board, the C++ constructors, the program's
#      folder: premain.c), then the engine's main(0, NULL)
#
# gp is the linker script's __global_pointer$ (the middle of the small data in
# the SRAM): the linker turns an access to a small datum into one gp-relative
# instruction. Nothing in the program writes gp. This file is assembled without
# relaxation: its own references to the small data must not become
# gp-relative before gp is set.
#

.section .init, "ax"
.option norelax
.globl _start
_start:
    # 0. Double-trap boot sequence (Smdbltrp). Out of reset mstatush.MDT = 1 and
    #    mnstatus.NMIE = 0: any trap would be treated as unexpected (a critical
    #    fault), and a write of mstatus.MIE = 1 is dropped while MDT = 1. Arm
    #    NMIE first, then clear MDT -- in that order -- before enabling interrupts.
    csrsi 0x744, 8                   #    mnstatus.NMIE = 1
    csrw  mstatush, x0               #    mstatus.MDT   = 0
    la   sp, _stack_end              # 1. stack pointer (top of SRAM stack region)

    # Caches on: the I-cache and D-cache of the SDRAM come out of reset
    # disabled (CTRL.EN, tang_board.h BOARD_ICACHE_BASE / BOARD_DCACHE_BASE)
    li   t0, 0x10046000
    li   t1, 1
    sw   t1, 0(t0)
    li   t0, 0x10047000
    sw   t1, 0(t0)
    li   t1, 3                       # D-cache FEAT: FS_EN (streaming fills) and PY_EN
    sw   t1, 0x30(t0)                #   (parked store yields to loads); 0 when not built

    # 1b. the small data's initial values into the SRAM, from their load image
    #     right after .data (where .bss goes: before step 3 clears it)
    la   a0, __sdata_load
    la   a1, __sdata_start
    la   a2, __sdata_end
    bgeu a1, a2, 6f
5:  lw   t0, 0(a0)
    sw   t0, 0(a1)
    addi a0, a0, 4
    addi a1, a1, 4
    bltu a1, a2, 5b
6:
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

    # 4. the small data: zero .sbss, gp (its values were copied before .bss was cleared)
3:  la   a1, __sbss_start
    la   a2, __sbss_end
    bgeu a1, a2, 8f
7:  sw   x0, 0(a1)
    addi a1, a1, 4
    bltu a1, a2, 7b
8:
    .option push
    .option norelax
    la   gp, __global_pointer$
    .option pop
    call arv_premain                 # 5. the board and the program's folder
    li   a0, 0
    li   a1, 0
    call main                        #    enter the engine
    j    .                           # hang if main ever returns
