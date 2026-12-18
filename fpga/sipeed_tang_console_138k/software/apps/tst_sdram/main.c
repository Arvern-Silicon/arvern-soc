//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      main.c  (tst_sdram)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The SDRAM and its caches (runs from the program memory):
//   1  every word-address bit alone (no aliasing, both ends of the SDRAM),
//      through the uncached alias
//   2  byte, halfword and word stores and loads, signed and unsigned
//   3  64 KB pattern written cached and read uncached, and the reverse
//      (8 KB of it resident in the D-cache, CTRL.INV_ALL in between)
//   4  burst-sized copies (8-word lines, unaligned starts) SDRAM to SDRAM
//   5  code run from the SDRAM: copied there, FENCE.I, called; rewritten,
//      FENCE.I, called again (the new code runs); a loop over several lines
// With the caches (CTRL.EN reads back 1):
//   6  cached / uncached alias: a resident line keeps its copy after an
//      uncached store (as documented), a range invalidate drops it
//   7  CTRL.INV_ALL of the I-cache instead of FENCE.I after new code
//   8  the counters: fills on first reads of 256 lines, none on the second
//      pass; the D-cache disabled: every read uncached
// The LED register shows 0x10 + step while it runs, 0x55 when every step
// passed, 0xE0 | step at the first failure (also on the TTY).
//----------------------------------------------------------------------------
#include <stdint.h>
#include <string.h>
#include "tang_board.h"
#include "led_key_sw.h"

#define C(a)   ((volatile uint32_t *) (BOARD_SDRAM_BASE + (a)))
#define U(a)   ((volatile uint32_t *) (BOARD_SDRAM_UC_BASE + (a)))
#define IC(o)  CACHE_REG(BOARD_ICACHE_BASE, o)
#define DC(o)  CACHE_REG(BOARD_DCACHE_BASE, o)

static lks_t    lks;
static unsigned step;

static void puts_tty(const char *s) { while (*s) lks_tty_putc(&lks, *s++); }

static void put_hex(uint32_t v)
{
    for (int i = 28; i >= 0; i -= 4)
        lks_tty_putc(&lks, "0123456789abcdef"[(v >> i) & 15u]);
}

static void __attribute__((noreturn)) fail(const char *what, uint32_t a, uint32_t got, uint32_t exp)
{
    puts_tty("tst_sdram: FAIL step ");
    lks_tty_putc(&lks, (char) ('0' + step));
    puts_tty(": ");
    puts_tty(what);
    puts_tty(" at ");
    put_hex(a);
    puts_tty(" got ");
    put_hex(got);
    puts_tty(" expected ");
    put_hex(exp);
    puts_tty("\n");
    lks_led_set(&lks, 0xE0u | step);
    for (;;)
        ;
}

static void check(const char *what, uint32_t a, uint32_t got, uint32_t exp)
{
    if (got != exp)
        fail(what, a, got, exp);
}

static void begin(unsigned n, const char *what)
{
    step = n;
    lks_led_set(&lks, 0x10u + n);
    puts_tty("tst_sdram: ");
    puts_tty(what);
    puts_tty("\n");
}

static uint32_t lfsr(uint32_t x) { return (x >> 1) ^ (-(x & 1u) & 0xEDB88320u); }

static inline void fence_i(void) { __asm__ volatile ("fence\n\t.word 0x0000100f" ::: "memory"); }

// Code for the SDRAM: position independent (registers and relative branches
// only). sum(n) = n + (n-1) + ... + 1; ret7() returns 7, patched below.
__asm__ (".section .rodata.sdfn, \"a\"\n"
         ".p2align 2\n"
         ".option push\n.option norvc\n"
         "sdfn_sum:\n"
         "    li   a1, 0\n"
         "1:  add  a1, a1, a0\n"
         "    addi a0, a0, -1\n"
         "    bnez a0, 1b\n"
         "    mv   a0, a1\n"
         "    ret\n"
         "sdfn_ret7:\n"
         "    li   a0, 7\n"
         "    ret\n"
         "sdfn_end:\n"
         ".option pop\n"
         ".globl sdfn_sum\n.globl sdfn_ret7\n.globl sdfn_end\n"
         ".text\n");
extern const uint32_t sdfn_sum[], sdfn_ret7[], sdfn_end[];

typedef uint32_t (*fn1_t)(uint32_t);
typedef uint32_t (*fn0_t)(void);

#define CODE_OFF  0x00100000u            // code at SDRAM + 1 MB
#define LI_A0(i)  ((((uint32_t) (i) & 0xFFFu) << 20) | 0x00000513u)   // addi a0, x0, i

int main(void)
{
    lks_init(&lks, BOARD_LKS_BASE);
    const int cached = (DC(CACHE_CTRL) & CACHE_CTRL_EN) && (IC(CACHE_CTRL) & CACHE_CTRL_EN);
    puts_tty(cached ? "tst_sdram: caches on\n" : "tst_sdram: no caches (uncached SDRAM)\n");
    if (cached) {
        puts_tty("tst_sdram: FEAT I ");
        put_hex(IC(CACHE_FEAT));
        puts_tty(" D ");
        put_hex(DC(CACHE_FEAT));
        puts_tty("\n");
    }

    // 1. Address bits: word-address bit b alone, top of the SDRAM too
    begin(1, "address bits");
    const unsigned nb = 0;
    uint32_t top = BOARD_SDRAM_SIZE;
    unsigned bits = 0;
    while ((4u << bits) < top) bits++;
    *U(0) = 0xA5A50000u;
    for (unsigned b = 0; b < bits; b++)
        *U(4u << b) = 0xA5A50001u + b;
    *U(top - 4u) = 0x5A5A5A5Au;
    check("word 0", 0, *U(0), 0xA5A50000u);
    for (unsigned b = 0; b < bits; b++)
        check("address bit", 4u << b, *U(4u << b), 0xA5A50001u + b);
    check("last word", top - 4u, *U(top - 4u), 0x5A5A5A5Au);
    (void) nb;

    // 2. Sizes
    begin(2, "byte, halfword, word");
    volatile uint8_t  *b8  = (volatile uint8_t *)  (BOARD_SDRAM_BASE + 0x2000u);
    volatile uint16_t *h16 = (volatile uint16_t *) (BOARD_SDRAM_BASE + 0x2000u);
    volatile int8_t   *s8  = (volatile int8_t *)   (BOARD_SDRAM_BASE + 0x2000u);
    volatile int16_t  *s16 = (volatile int16_t *)  (BOARD_SDRAM_BASE + 0x2000u);
    *C(0x2000u) = 0u;
    b8[0] = 0x11u; b8[1] = 0x82u; b8[2] = 0x33u; b8[3] = 0xC4u;
    check("bytes as a word", 0x2000u, *C(0x2000u), 0xC4338211u);
    check("bytes, uncached", 0x2000u, *U(0x2000u), 0xC4338211u);
    check("byte 1 unsigned", 0x2001u, b8[1], 0x82u);
    check("byte 3 signed", 0x2003u, (uint32_t) (int32_t) s8[3], 0xFFFFFFC4u);
    h16[1] = 0x9ABCu;
    check("halfword 1", 0x2002u, *U(0x2000u), 0x9ABC8211u);
    check("halfword 1 signed", 0x2002u, (uint32_t) (int32_t) s16[1], 0xFFFF9ABCu);
    check("halfword 0 unsigned", 0x2000u, h16[0], 0x8211u);
    *C(0x2004u) = 0x01020304u;
    check("word", 0x2004u, *U(0x2004u), 0x01020304u);

    // 3. Patterns, 64 KB: cached writes read uncached; uncached writes read
    //    cached after an invalidate
    begin(3, "64 KB patterns");
    uint32_t x = 0x12345678u;
    for (uint32_t a = 0x10000u; a < 0x20000u; a += 4u) { *C(a) = x; x = lfsr(x); }
    x = 0x12345678u;
    for (uint32_t a = 0x10000u; a < 0x20000u; a += 4u) { check("cached write, uncached read", a, *U(a), x); x = lfsr(x); }
    // the first 8 KB read cached, so that their lines are resident (stores
    // do not allocate in a write-through cache): without the invalidate the
    // reads below would return them
    x = 0x12345678u;
    for (uint32_t a = 0x10000u; a < 0x12000u; a += 4u) { check("cached read", a, *C(a), x); x = lfsr(x); }
    x = 0xCAFEF00Du;
    for (uint32_t a = 0x10000u; a < 0x20000u; a += 4u) { *U(a) = ~x; x = lfsr(x); }
    if (cached) DC(CACHE_CTRL) = CACHE_CTRL_EN | CACHE_CTRL_INV_ALL;
    x = 0xCAFEF00Du;
    for (uint32_t a = 0x10000u; a < 0x20000u; a += 4u) { check("uncached write, cached read", a, *C(a), ~x); x = lfsr(x); }

    // 4. Copies, SDRAM to SDRAM, lines and unaligned starts
    begin(4, "copies");
    for (uint32_t k = 0; k < 4u; k++) {
        const uint32_t src = 0x10000u + k * 36u, dst = 0x30000u + k * 4100u, n = 8192u - k * 100u;
        memcpy((void *) (BOARD_SDRAM_BASE + dst), (const void *) (BOARD_SDRAM_BASE + src), n);
        for (uint32_t i = 0; i < n; i++)
            check("copy", dst + i, ((volatile uint8_t *) BOARD_SDRAM_UC_BASE)[dst + i],
                  ((volatile uint8_t *) BOARD_SDRAM_UC_BASE)[src + i]);
    }

    // 5. Code in the SDRAM
    begin(5, "code in the SDRAM, FENCE.I");
    const uint32_t nw = (uint32_t) (sdfn_end - sdfn_sum);
    for (uint32_t i = 0; i < nw; i++)
        *C(CODE_OFF + 4u * i) = sdfn_sum[i];
    fence_i();
    const fn1_t sum  = (fn1_t) (BOARD_SDRAM_BASE + CODE_OFF);
    const fn0_t ret7 = (fn0_t) (BOARD_SDRAM_BASE + CODE_OFF + 4u * (uint32_t) (sdfn_ret7 - sdfn_sum));
    const uint32_t r7 = CODE_OFF + 4u * (uint32_t) (sdfn_ret7 - sdfn_sum);
    check("sum(1000) run from the SDRAM", CODE_OFF, sum(1000u), 500500u);
    check("ret7", r7, ret7(), 7u);
    *C(r7) = LI_A0(42);                   // the code rewritten through the D-cache
    fence_i();
    check("ret42 after FENCE.I", r7, ret7(), 42u);
    // the uncached alias runs too
    check("sum(10) from the uncached alias", CODE_OFF, ((fn1_t) (BOARD_SDRAM_UC_BASE + CODE_OFF))(10u), 55u);

    if (cached) {
        // 6. Alias coherence: an uncached store does not update a resident
        //    line; a range invalidate drops the line
        begin(6, "cached and uncached alias");
        *C(0x40000u) = 0x11111111u;
        check("cached read", 0x40000u, *C(0x40000u), 0x11111111u);
        *U(0x40000u) = 0x22222222u;
        check("resident line keeps its copy", 0x40000u, *C(0x40000u), 0x11111111u);
        check("memory has the uncached store", 0x40000u, *U(0x40000u), 0x22222222u);
        DC(CACHE_MAINT_ADDR) = BOARD_SDRAM_BASE + 0x40000u;
        DC(CACHE_MAINT_SIZE) = 4u;
        DC(CACHE_MAINT_CMD)  = 1u;        // invalidate the range
        while (DC(CACHE_STATUS) & 4u)
            ;
        check("after the range invalidate", 0x40000u, *C(0x40000u), 0x22222222u);

        // 7. New code, I-cache INV_ALL instead of FENCE.I (the store drained
        //    first: an uncached load waits for the write buffer)
        begin(7, "I-cache INV_ALL");
        check("ret42 again", r7, ret7(), 42u);
        *C(r7) = LI_A0(99);
        (void) *U(r7);
        IC(CACHE_CTRL) = CACHE_CTRL_EN | CACHE_CTRL_INV_ALL;
        // A store does not order the fetches after it (the call's target
        // may be fetched while the APB write is in flight): read CTRL back,
        // the in-order core then fetches the call after the invalidate
        (void) IC(CACHE_CTRL);
        check("ret99 after INV_ALL", r7, ret7(), 99u);

        // 8. Counters
        begin(8, "counters");
        DC(CACHE_CTRL) = CACHE_CTRL_EN | CACHE_CTRL_INV_ALL;
        DC(CACHE_CNT_ACC) = 0u;
        DC(CACHE_CNT_MISS) = 0u;
        uint32_t s = 0;
        for (uint32_t l = 0; l < 256u; l++) s += *C(0x80000u + 32u * l);
        const uint32_t m1 = DC(CACHE_CNT_MISS), a1 = DC(CACHE_CNT_ACC);
        for (uint32_t l = 0; l < 256u; l++) s += *C(0x80000u + 32u * l);
        const uint32_t m2 = DC(CACHE_CNT_MISS), a2 = DC(CACHE_CNT_ACC);
        check("misses, first pass", 0, m1, 256u);
        check("accesses, first pass", 0, a1, 256u);
        check("misses, second pass", 0, m2, 256u);
        check("accesses, second pass", 0, a2, 512u);
        DC(CACHE_CTRL) = 0u;               // disabled: every read uncached, nothing filled
        for (uint32_t l = 0; l < 16u; l++) s += *C(0x80000u + 32u * l);
        check("misses, cache disabled", 0, DC(CACHE_CNT_MISS), 256u);
        DC(CACHE_CTRL) = CACHE_CTRL_EN;
        const uint32_t im = IC(CACHE_CNT_MISS);
        check("I-cache counted fills", 0, im != 0u, 1u);
        (void) s;
    }

    puts_tty("tst_sdram: PASS\n");
    lks_led_set(&lks, 0x55u);
    for (;;)
        ;
}
