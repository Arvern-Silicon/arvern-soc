/*----------------------------------------------------------------------------
 *          _    _           Family:    aRVern System IPs
 *         / \__/ \          File:      audio_tang.c (flashback)
 *        /   /\   \         --------------------------------------------
 *    ===/   /=========      Copyright: (c) 2026, aRVern-dev
 *      /   / RV \   \       Contact:   arvernsilicon@gmail.com
 *     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
 *
 * SPDX-License-Identifier: BSD-3-Clause
 * Full license text is available in the LICENSE file at the repository root.
 *----------------------------------------------------------------------------
 * The sound output the boot menu selected, fed by the engine's mixer (its
 * audio callback: signed 8-bit mono): 22.04 kHz, each sample sent twice per
 * 44.08 kHz I2S frame, as 16-bit stereo, made in the I2S TX_LOW interrupt
 * (PLIC). The engine's lockAudio / unlockAudio turn the interrupts off and
 * on around its changes to the mixer's state. The simulation build has no
 * output: the engine then runs silent.
 *----------------------------------------------------------------------------*/
#include <stdint.h>
#include <stdbool.h>

typedef void (*fb_audio_cb_t)(void *param, uint8_t *stream, int len);

static inline void irq_off(void) { __asm__ volatile ("csrc mstatus, 8" ::: "memory"); }
static inline void irq_on(void)  { __asm__ volatile ("csrs mstatus, 8" ::: "memory"); }

#ifdef SIMULATION

void     fb_audio_start(fb_audio_cb_t cb, void *param) { (void) cb; (void) param; }
void     fb_audio_stop(void) {}
void     fb_audio_lock(void) {}
void     fb_audio_unlock(void) {}
unsigned fb_audio_rate(void) { return 22040u; }

#else

#include "tang_board.h"
#include "apb_i2s.h"
#include "ahb_plic.h"

#define RATIO  384u                             /* MCLK / LRCK: 44.08 kHz             */
#define TX_THR 8u
#define RATE   (BOARD_HCLK_HZ / (4u * RATIO))   /* the mixing rate: half the I2S rate */

static apb_i2s_t     i2s;
static plic_t        plic;
static unsigned      plic_ctx;
static bool          running;
static fb_audio_cb_t callback;
static void         *cb_param;

/* The interrupt's mtime ticks and calls, for a debugger (the CPU share) */
volatile uint32_t arv_snd_busy, arv_snd_irqs;
uint32_t arv_mtime(void);

/* One mixed sample per two free FIFO words (each sent twice) */
static void feed(void)
{
    int8_t   buf[32];
    unsigned n = (i2s.tx_depth - apb_i2s_tx_level(&i2s)) / 2u;
    while (n) {
        const unsigned k = n > 32u ? 32u : n;
        callback(cb_param, (uint8_t *) buf, (int) k);
        for (unsigned i = 0; i < k; i++) {
            const uint32_t v = (uint16_t) ((int16_t) buf[i] * 256);
            const uint32_t w = (v << 16) | v;
            i2s.regs->TXDATA = w;
            i2s.regs->TXDATA = w;
        }
        n -= k;
    }
}

void __attribute__((interrupt("machine"), aligned(4))) arv_trap_handler(void)
{
    uint32_t cause, id;
    __asm__ volatile ("csrr %0, mcause" : "=r" (cause));
    if (!(cause >> 31))
        for (;;)
            ;                                   /* an exception: none is expected */
    const uint32_t t0 = arv_mtime();
    while ((id = plic_claim(&plic, plic_ctx)) != 0u) {
        if (id == BOARD_PLIC_SRC_I2S)
            feed();
        (void) plic_complete(&plic, plic_ctx, id);
    }
    arv_snd_busy += arv_mtime() - t0;
    arv_snd_irqs++;
}

void fb_audio_start(fb_audio_cb_t cb, void *param)
{
    const apb_i2s_config_t cfg = {
        .clocks     = { .mdiv = 1u, .ratio = RATIO },
        .format     = APB_I2S_FMT_I2S,
        .mclk       = true,
        .rx_dly     = 1u,
        .tx_packing = APB_I2S_STEREO,
        .rx_packing = APB_I2S_STEREO
    };
    const plic_config_t pcfg = { .base = BOARD_PLIC_BASE, .num_sources = BOARD_PLIC_SOURCES,
                                 .num_harts = BOARD_PLIC_HARTS, .prio_bits = BOARD_PLIC_PRIO_BITS,
                                 .su_mode = BOARD_PLIC_SU_MODE };
    if (running)
        return;
    callback = cb;
    cb_param = param;
    if ((apb_i2s_init(&i2s, BOARD_I2S_BASE) != APB_I2S_OK) || (apb_i2s_configure(&i2s, &cfg) != APB_I2S_OK) ||
        (apb_i2s_set_thresholds(&i2s, TX_THR, 1u) != APB_I2S_OK) ||
        (plic_init(&plic, &pcfg) != PLIC_OK) || (plic_context(&plic, 0u, false, &plic_ctx) != PLIC_OK))
        return;                                 /* no I2S: the game plays silent */
    (void) plic_set_priority(&plic, BOARD_PLIC_SRC_I2S, 1u);
    (void) plic_set_threshold(&plic, plic_ctx, 0u);
    (void) plic_enable(&plic, plic_ctx, BOARD_PLIC_SRC_I2S);
    __asm__ volatile ("csrw mtvec, %0" :: "r" (&arv_trap_handler));
    __asm__ volatile ("csrs mie, %0" :: "r" (1u << 11));          /* MEIE */
    running = true;
    apb_i2s_start(&i2s, true, false);
    apb_i2s_irq_enable(&i2s, APB_I2S_IRQ_TX_LOW);
    irq_on();
}

void fb_audio_stop(void)
{
    if (!running)
        return;
    irq_off();
    apb_i2s_irq_enable(&i2s, 0u);
    apb_i2s_stop(&i2s);
    running = false;
}

void     fb_audio_lock(void)   { if (running) irq_off(); }
void     fb_audio_unlock(void) { if (running) irq_on(); }
unsigned fb_audio_rate(void)   { return RATE; }

#endif
