//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      main.c  (bench_media)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// A streaming / DSP benchmark from the SDRAM: three media compiled into the
// image (media.c), each decoded as fast as it goes, no output device:
//   1 mp3      MPEG-1 Layer III, stereo 44.1 kHz (the audio player's
//              decoder): bit reservoir, Huffman, IMDCT, synthesis filterbank
//   2 jpeg     baseline JPEG, 4:2:0 (the picture viewer's decoder):
//              Huffman, 8 x 8 IDCT, colour conversion, into an SDRAM buffer
//   3 png      8-bit RGB PNG (the picture viewer's decoder): inflate with
//              its 32 KB window, the row filters, into the same buffer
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

// The host reference's results (make host_ref): checksum, units (MP3
// frames, picture rows), picture width and height
static const uint32_t expect[3][4] = {
    { 0x03f37df3u,   37u,    0u,    0u },   // mp3
    { 0xaba465ebu,  300u,  400u,  300u },   // jpeg
    { 0x1cf279b1u,  200u,  256u,  200u },   // png
};

static const char *const name[3] = { "mp3", "jpeg", "png" };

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
    tty("bench_media: FAIL ");
    tty(name[n - 1]);
    tty(": ");
    tty(why);
    tty("\n");
    led(0xE0u | n);
    finish((int) n);
}

int main(void)
{
    static void (*const phase[3])(bench_res_t *) = { bench_mp3, bench_jpeg, bench_png };
#ifndef SPIKE
    lks_init(&lks, BOARD_LKS_BASE);
#endif
    tty("bench_media: mp3, jpeg, png\n");
    bench_setup(__work_start, __out_start);
    for (unsigned n = 1; n <= 3u; n++) {
        bench_res_t r;
        led(0x10u + n);
#ifdef SPIKE
        const uint64_t i0 = instret();
#elif defined(SIM_PERF)
        trace_mark = 0x80000000u | n;
#endif
        phase[n - 1](&r);
#ifdef SPIKE
        const uint64_t i1 = instret();
#elif defined(SIM_PERF)
        trace_mark = 0xC0000000u | n;
#endif
        tty(name[n - 1]);
        tty(" sum ");
        tty_hex(r.sum);
        tty(" units ");
        tty_dec(r.units);
        if (r.width) {
            tty(" ");
            tty_dec(r.width);
            tty("x");
            tty_dec(r.height);
        }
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
    tty("bench_media: PASS\n");
    led(0x55u);
    finish(0);
    return 0;
}
