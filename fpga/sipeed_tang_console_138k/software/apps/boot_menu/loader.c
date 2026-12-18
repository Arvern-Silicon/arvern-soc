//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      loader.c  (Tang Console 138K boot menu)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The loader (see loader.h). The image is read straight into the SDRAM at
// 0x40000000 (through the D-cache, write-through), its CRC-32 computed on the
// way, then started (stub.S). The menu stays in the program memory: a read
// error or a CRC mismatch stops here, with the error on the LEDs and the TTY
// (and on the screen for a mismatch); the mode button, or KEY[0], brings the
// menu back.
//----------------------------------------------------------------------------
#include <stdint.h>
#include <string.h>
#include "tang_board.h"
#include "led_key_sw.h"
#include "ff.h"
#include "loader.h"
#include "tang_video.h"

#define CHUNK       4096u                   // file read size

extern lks_t lks;
extern char  _app_base[];
extern void  boot_launch(void) __attribute__((noreturn));

static uint32_t crc_table[256], crc;

static void crc_init(void)
{
    for (uint32_t i = 0; i < 256u; i++) {
        uint32_t c = i;
        for (unsigned k = 0; k < 8u; k++)
            c = (c >> 1) ^ ((c & 1u) ? 0xEDB88320u : 0u);
        crc_table[i] = c;
    }
    crc = 0xFFFFFFFFu;
}

static void crc_add(const uint8_t *p, uint32_t n)
{
    uint32_t c = crc;
    while (n--)
        c = crc_table[(c ^ *p++) & 0xFFu] ^ (c >> 8);
    crc = c;
}

static void bar_draw(const loader_bar_t *b, uint32_t done, uint32_t total)
{
    const unsigned fw = total ? (unsigned) ((done >> 8) * b->w / ((total >> 8) + 1u)) : 0u;
    for (unsigned r = 0; r < b->h; r++) {
        memset(b->at + r * SCR_W, b->done, fw);
        memset(b->at + r * SCR_W + fw, b->todo, b->w - fw);
    }
}

static void __attribute__((noreturn)) fail(int err, FRESULT fr)
{
    static const char msg_read[] = "boot_menu: read error while loading, reload the menu (mode button)\n";
    static const char msg_crc[]  = "boot_menu: CRC mismatch, the image is not started, reload the menu (mode button)\n";
    menu.state   = 4u;
    menu.error   = (uint32_t) err;
    menu.fresult = (uint32_t) fr;
    lks_led_set(&lks, 0x20u | (uint32_t) err);
    for (const char *s = (err == ERR_CRC) ? msg_crc : msg_read; *s; s++)
        lks_tty_putc(&lks, *s);
    for (;;)
        ;
}

static void read_part(FIL *f, uint8_t *dst, uint32_t n, uint32_t *done, uint32_t total, const loader_bar_t *bar)
{
    while (n) {
        UINT     got = 0;
        uint32_t k   = (n < CHUNK) ? n : CHUNK;
        FRESULT  fr  = f_read(f, dst, k, &got);
        if (fr == FR_OK && got != k)
            fr = FR_INT_ERR;
        if (fr != FR_OK)
            fail(ERR_READ, fr);
        crc_add(dst, k);
        dst += k; n -= k; *done += k;
        bar_draw(bar, *done, total);
    }
}

void loader_run(FIL *f, uint32_t size, const loader_bar_t *bar, const loader_check_t *check)
{
    uint32_t done = 0;

#ifdef SIM_PERF
    extern volatile uint32_t trace_mark;
    trace_mark = 0x80000001u;           // the bench's "load" event: here to the jump (stub.S)
#endif
    menu.staged = 0u;
    crc_init();
    read_part(f, (uint8_t *) _app_base, size, &done, size, bar);
    (void) f_close(f);
    menu.crc = ~crc;
    if (check->on && menu.crc != check->expected) {
        memcpy(check->at, check->msg, check->bytes);
        fail(ERR_CRC, FR_OK);
    }
#ifndef SIMULATION
    tang_video_blank();                 // the program sets up its picture from black
#endif
    boot_launch();
}
