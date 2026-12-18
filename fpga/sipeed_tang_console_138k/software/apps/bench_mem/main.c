//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      main.c  (bench_mem)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Memory microbenchmarks from the SDRAM (bench.c): load latency against the
// working set (random and address-order pointer chases), read, write and
// copy bandwidth, instruction fetch against the code size. Test n (1 ...)
// runs its set-up with the LEDs at 0x80 | n, then its measured part with
// the LEDs at n, so the bench's per-LED-phase rows (+perf_led,
// cache_perf.csv) give each measured part's cycles and cache events alone.
// Each measured part's checksum is printed on the TTY and compared with the
// host reference (make host_ref); the LEDs show 0x55 when every result
// matched, 0xE0 | n (n <= 31) at the first mismatch.
//
// The SPIKE build runs the same tests on the spike instruction-set
// simulator: the TTY through HTIF, the instructions of each measured part
// (minstret) printed, the verdict as the exit code.
//----------------------------------------------------------------------------
#include <stdint.h>
#include <string.h>
#include "bench.h"

extern uint8_t __work_start[];                  // link.ld

// The host reference's checksums (make host_ref), one per test
static const uint32_t expect[] = {
#include "expect.h"
};

//==========================================================
// THE PLATFORM: the board's TTY and LEDs, or spike's HTIF
//==========================================================

#ifdef SPIKE

volatile uint64_t tohost   __attribute__((section(".data.tohost"), aligned(8)));
volatile uint64_t fromhost __attribute__((section(".data.tohost"), aligned(8)));

static void htif(volatile uint64_t *cmd)
{
    tohost = (uint64_t) (uintptr_t) cmd;
    while (!fromhost)
        ;
    fromhost = 0;
}

static void tty_n(const char *s, size_t n)
{
    static volatile uint64_t cmd[8] __attribute__((aligned(64)));
    cmd[0] = 64u;                                           // write(1, s, n)
    cmd[1] = 1u;
    cmd[2] = (uint64_t) (uintptr_t) s;
    cmd[3] = n;
    __asm__ volatile ("fence" ::: "memory");
    htif(cmd);
}

static void led(uint32_t v)     { (void) v; }
static void finish(int code)    { tohost = ((uint64_t) code << 1) | 1u; for (;;) ; }

static uint64_t instret(void)
{
    uint32_t hi, lo, hi2;
    do {
        __asm__ volatile ("csrr %0, minstreth" : "=r" (hi));
        __asm__ volatile ("csrr %0, minstret"  : "=r" (lo));
        __asm__ volatile ("csrr %0, minstreth" : "=r" (hi2));
    } while (hi != hi2);
    return ((uint64_t) hi << 32) | lo;
}

#else

#include "tang_board.h"
#include "led_key_sw.h"

volatile uint32_t trace_mark;               // the bench's event marker (perf_marks.v)

static lks_t lks;

static void tty_n(const char *s, size_t n)
{
    for (size_t i = 0; i < n; i++)
        lks_tty_putc(&lks, s[i]);
}

static void led(uint32_t v)     { lks_led_set(&lks, v); }
static void finish(int code)    { (void) code; for (;;) ; }

#endif

static void tty(const char *s) { tty_n(s, strlen(s)); }

static void tty_hex(uint32_t v)
{
    char b[9];
    for (int i = 7; i >= 0; i--, v >>= 4)
        b[i] = "0123456789abcdef"[v & 15u];
    b[8] = 0;
    tty(b);
}

static void tty_dec(uint64_t v)
{
    char b[21];
    int i = 20;
    b[i] = 0;
    do {
        b[--i] = (char) ('0' + (unsigned) (v % 10u));
        v /= 10u;
    } while (v);
    tty(b + i);
}

static void fail(unsigned n, const char *why)
{
    tty("bench_mem: FAIL ");
    tty(mem_tests[n - 1u].name);
    tty(": ");
    tty(why);
    tty("\n");
    led(0xE0u | (n & 31u));
    finish((int) n);
}

int main(void)
{
#ifndef SPIKE
    lks_init(&lks, BOARD_LKS_BASE);
#endif
    tty("bench_mem: ");
    tty_dec(mem_test_n);
    tty(" tests\n");
    if (mem_test_n != sizeof(expect) / sizeof(expect[0]))
        fail(1u, "expect table size");
    bench_setup(__work_start);
    for (unsigned n = 1; n <= mem_test_n; n++) {
        led(0x80u | n);
        bench_prepare(n - 1u);
        led(n);
#ifdef SPIKE
        const uint64_t i0 = instret();
#elif defined(SIM_PERF)
        trace_mark = 0x80000000u | n;
#endif
        const uint32_t sum = bench_run(n - 1u);
#ifdef SPIKE
        const uint64_t i1 = instret();
#elif defined(SIM_PERF)
        trace_mark = 0xC0000000u | n;
#endif
        led(0x80u | n);
        tty(mem_tests[n - 1u].name);
        tty(" sum ");
        tty_hex(sum);
        tty(" ops ");
        tty_dec(mem_tests[n - 1u].ops);
#ifdef SPIKE
        tty(" instret ");
        tty_dec(i1 - i0);
#endif
        tty("\n");
        if (sum != expect[n - 1u])
            fail(n, "wrong result");
    }
    tty("bench_mem: PASS\n");
    led(0x55u);
    finish(0);
    return 0;
}
