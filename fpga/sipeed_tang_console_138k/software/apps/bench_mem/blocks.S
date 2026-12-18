//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      blocks.S  (bench_mem)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The instruction-side test's code: BLK_N blocks of exactly 1 KB, block k at
// mem_blocks + 1024 * k, each 255 32-bit `addi a0, a0, 1` then `ret`: a call
// returns its argument plus 255. Uncompressed, so every block has the same
// size and instruction count.
//----------------------------------------------------------------------------
#define BLK_N 128

    .section .text.mem_blocks, "ax"
    .option push
    .option norvc
    .balign 1024
    .globl mem_blocks
mem_blocks:
    .rept BLK_N
    .rept 255
    addi a0, a0, 1
    .endr
    ret
    .endr
    .option pop
