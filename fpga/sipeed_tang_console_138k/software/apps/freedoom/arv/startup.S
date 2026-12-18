#
# startup.S - minimal C runtime of the Freedoom port (bare-metal RISC-V)
#
#   0. double-trap boot sequence (arm mnstatus.NMIE, clear mstatush.MDT)
#   1. set up the stack pointer; copy the small data's initial values (.sdata)
#      into the SRAM from their load image (right after .data, where .bss goes)
#   2. copy the initialized .data section from its ROM load image into SRAM
#   3. zero the .bss section
#   4. zero .sbss, set gp
#   5. call main()
#
# gp is the linker script's __global_pointer$ (the middle of the small data in
# the SRAM): the linker turns an access to a small datum into one gp-relative
# instruction. Nothing in the program writes gp. This file is assembled without
# relaxation: its own references to the small data must not become
# gp-relative before gp is set.
#

#ifdef SIMULATION
#include "sim_ckpt.h"
#endif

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
#ifdef SIMULATION
    # A checkpoint the bench restored (dg_tang.c): the saved program resumes,
    # without the initialisation below (its memory is as it was saved)
    la   a0, arv_sim + CKPT_OFS
    lw   t0, 0(a0)
    li   t1, CKPT_MAGIC0
    bne  t0, t1, 9f
    lw   t0, 4(a0)
    li   t1, CKPT_MAGIC1
    bne  t0, t1, 9f
    j    arv_ckpt_resume
9:
#endif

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
    call main                        # 5. enter C
    j    .                           # hang if main ever returns

#ifdef SIMULATION
# Simulation checkpoints (dg_tang.c). The saved state (arv_ckpt_t, word
# offsets): magic 0-1, ra 2, sp 3, gp 4, tp 5, s0-s11 6-17, mstatus 18,
# mie 19, mtvec 20, mscratch 21. A call works as setjmp: only the registers a
# call preserves are saved.
#
# int arv_ckpt_save(arv_ckpt_t *c): 0 when saved, 1 when resumed from it
.section .text.arv_ckpt, "ax"
.globl arv_ckpt_save
arv_ckpt_save:
    sw   ra,  8(a0)
    sw   sp, 12(a0)
    sw   gp, 16(a0)
    sw   tp, 20(a0)
    sw   s0, 24(a0)
    sw   s1, 28(a0)
#ifndef __riscv_32e
    sw   s2, 32(a0)
    sw   s3, 36(a0)
    sw   s4, 40(a0)
    sw   s5, 44(a0)
    sw   s6, 48(a0)
    sw   s7, 52(a0)
    sw   s8, 56(a0)
    sw   s9, 60(a0)
    sw   s10, 64(a0)
    sw   s11, 68(a0)
#endif
    csrr t0, mstatus
    sw   t0, 72(a0)
    csrr t0, mie
    sw   t0, 76(a0)
    csrr t0, mtvec
    sw   t0, 80(a0)
    csrr t0, mscratch
    sw   t0, 84(a0)
    li   a0, 0
    ret

# From _start (a0 = the saved state): the saved stack and gp, the hardware set
# up again (arv_ckpt_rehw), then arv_ckpt_save returns 1
arv_ckpt_resume:
    lw   sp, 12(a0)
    lw   gp, 16(a0)
    lw   tp, 20(a0)
    addi sp, sp, -16                 # below the saved frame
    sw   a0, 0(sp)
    call arv_ckpt_rehw
    lw   a0, 0(sp)
    addi sp, sp, 16
    lw   t0, 80(a0)
    csrw mtvec, t0
    lw   t0, 84(a0)
    csrw mscratch, t0
    lw   t0, 76(a0)
    csrw mie, t0
    lw   ra,  8(a0)
    lw   s0, 24(a0)
    lw   s1, 28(a0)
#ifndef __riscv_32e
    lw   s2, 32(a0)
    lw   s3, 36(a0)
    lw   s4, 40(a0)
    lw   s5, 44(a0)
    lw   s6, 48(a0)
    lw   s7, 52(a0)
    lw   s8, 56(a0)
    lw   s9, 60(a0)
    lw   s10, 64(a0)
    lw   s11, 68(a0)
#endif
    lw   t0, 72(a0)
    csrw mstatus, t0
    li   a0, 1
    ret
#endif
