//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      main.c  (bench_video)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// A video benchmark from the SDRAM: an MPEG-1 clip compiled into the image
// (video.c: Freedoom gameplay, 480 x 272, I/P/B pictures), decoded by
// pl_mpeg as fast as it goes, no output device: bitstream and VLC decoding,
// the 8 x 8 IDCT, motion compensation from two reference frames (each
// ~196 KB, far larger than the D-cache) and the RGB888 conversion of every
// frame into an SDRAM buffer. The clip (I B B P B B P B B) is decoded in
// three phases of three frames.
// Each phase's checksum (bench.c) is printed on the TTY and compared with
// the host reference (make host_ref); the LED register shows 0x10 + n while
// phase n runs, 0x55 when every result matched, 0xE0 | n at the first
// mismatch or decoder error. The simulation build with SIM_PERF brackets
// each phase with the bench's events (trace_mark 0x80000000 | n ...
// 0xC0000000 | n: perf.csv).
//
// The SPIKE build runs the same phases on the spike instruction-set
// simulator: the TTY through HTIF, the instructions of each phase
// (minstret) printed, the verdict as the exit code.
//----------------------------------------------------------------------------
#include <stdint.h>
#include <string.h>
#include "bench.h"

extern uint8_t __work_start[], __out_start[];   // link.ld

// The host reference's results (make host_ref): checksum, frames, width, height
static const uint32_t expect[VIDEO_PHASES][4] = {
    { 0x7ba3bcffu,    3u,  480u,  272u },   // phase 1
    { 0xb04585ccu,    3u,  480u,  272u },   // phase 2
    { 0x766ab2c0u,    3u,  480u,  272u },   // phase 3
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
    tty("bench_video: FAIL phase ");
    tty_dec(n);
    tty(": ");
    tty(why);
    tty("\n");
    led(0xE0u | n);
    finish((int) n);
}

int main(void)
{
#ifndef SPIKE
    lks_init(&lks, BOARD_LKS_BASE);
#endif
    tty("bench_video: MPEG-1, ");
    tty_dec(VIDEO_FRAMES);
    tty(" frames in ");
    tty_dec(VIDEO_PHASES);
    tty(" phases\n");
    bench_setup(__work_start, __out_start);
    for (unsigned n = 1; n <= VIDEO_PHASES; n++) {
        bench_res_t r;
        led(0x10u + n);
#ifdef SPIKE
        const uint64_t i0 = instret();
#elif defined(SIM_PERF)
        trace_mark = 0x80000000u | n;
#endif
        bench_video(n, &r);
#ifdef SPIKE
        const uint64_t i1 = instret();
#elif defined(SIM_PERF)
        trace_mark = 0xC0000000u | n;
#endif
        tty("phase ");
        tty_dec(n);
        tty(" sum ");
        tty_hex(r.sum);
        tty(" frames ");
        tty_dec(r.units);
        tty(" ");
        tty_dec(r.width);
        tty("x");
        tty_dec(r.height);
#ifdef SPIKE
        tty(" instret ");
        tty_dec(i1 - i0);
#endif
        tty("\n");
        if (r.status)
            fail(n, "decoder error");
        const uint32_t *e = expect[n - 1];
        if (r.sum != e[0] || r.units != e[1] || r.width != e[2] || r.height != e[3])
            fail(n, "wrong result");
    }
    tty("bench_video: PASS\n");
    led(0x55u);
    finish(0);
    return 0;
}
