//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      main.c  (DE0-Nano-SoC LT24 touch test)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// LT24 touch panel test: the AD7843 on the touch SPI, PENIRQ_N on the touch
// GPIO (PLIC source 30), through bsp/de0_touch.
//
// SIMULATION (the bench's AD7843 model, stimulus sim/rtl_sim/src/tst_touch.v)
//   1  idle       pen up: PENIRQ_N high, no pen interrupt, a read refused
//                 (LEDs 0x11 while it waits for the touch)
//   2  touch      the pen interrupt through the PLIC; the raw sample is the
//                 model's X / Y exactly, the default map gives its pixels
//                 (LEDs 0x12 while it waits for the release)
//   3  release    a read refused once the pen is up (LEDs 0x13 while it
//                 waits for the second touch)
//   4  lift       the pen leaves during the conversions: the read is refused
//   5  map        touch_cal_solve on three synthetic targets maps them back
//   VERDICT on the LEDs: 0xA5 pass, 0xE0 | phase on the first failure.
//
// BOARD
//   Three crosses, one after the other: touch each one (calibration). Then
//   every touch draws a dot; KEY[1] clears the screen. The LEDs show the pen
//   (bit 7) and the touches counted.
//----------------------------------------------------------------------------

#include <stdbool.h>
#include <stdint.h>
#include "de0_board.h"
#include "de0_touch.h"
#include "led_key_sw.h"

#ifdef SIMULATION
#include "ahb_plic.h"
#include "arvern_irq.h"
#else
#include "demo_kit.h"
#endif

#define LED_WAIT(p)    (0x10u | (p))
#define LED_PASS       0xA5u
#define LED_FAIL(s)    (0xE0u | (s))

#ifdef SIMULATION
//=============================================================================
// Simulation: the checks
//=============================================================================

// The model's results (stimulus tst_touch.v)
#define SIM_X1         0x5A3u
#define SIM_Y1         0x2C7u

#define WAIT_LOOPS     20000u

static lks_t    lks;
static plic_t   plic;
static unsigned ctx;

static volatile uint32_t pen_irqs;
static volatile uint32_t other_irqs;

static void on_source(uint32_t src, void *arg)
{
    (void)arg;
    if (src == BOARD_PLIC_SRC_TOUCH_PEN) {
        pen_irqs = pen_irqs + 1u;
        touch_irq_clear();
    } else {
        other_irqs = other_irqs + 1u;
        (void)plic_disable(&plic, ctx, src);
    }
}

static void on_external(uint32_t cause)
{
    (void)cause;
    while (plic_dispatch(&plic, ctx, on_source, 0) > 0)
        ;
}

static void fail(unsigned phase)
{
    arv_irq_global_disable();
    lks_led_set(&lks, LED_FAIL(phase));
    for (;;)
        arv_wfi();
}

static bool wait_pen_irq(uint32_t base)
{
    for (uint32_t n = 0u; n < WAIT_LOOPS; n++)
        if (pen_irqs != base)
            return true;
    return false;
}

static bool wait_pen_up(void)
{
    for (uint32_t n = 0u; n < WAIT_LOOPS; n++)
        if (!touch_pen_down())
            return true;
    return false;
}

int main(void)
{
    const plic_config_t pcfg = { .base        = BOARD_PLIC_BASE,
                                 .num_sources = BOARD_PLIC_SOURCES,
                                 .num_harts   = BOARD_PLIC_HARTS,
                                 .prio_bits   = BOARD_PLIC_PRIO_BITS,
                                 .su_mode     = BOARD_PLIC_SU_MODE };
    uint16_t rx, ry;
    int      x, y;

    lks_init(&lks, BOARD_LKS_BASE);
    lks_led_set(&lks, 0x00u);
    arv_irq_init();

    // 1: idle
    if (!touch_init() ||
        plic_init(&plic, &pcfg) != PLIC_OK ||
        plic_context(&plic, 0u, false, &ctx) != PLIC_OK ||
        plic_set_priority(&plic, BOARD_PLIC_SRC_TOUCH_PEN, 1u) != PLIC_OK ||
        plic_enable(&plic, ctx, BOARD_PLIC_SRC_TOUCH_PEN) != PLIC_OK ||
        plic_set_threshold(&plic, ctx, 0u) != PLIC_OK)
        fail(1u);
    arv_irq_attach(IRQ_M_EXT, on_external);
    arv_irq_enable(IRQ_M_EXT);
    arv_irq_global_enable();
    if (touch_pen_down() || touch_read_raw(&rx, &ry) || pen_irqs != 0u)
        fail(1u);

    // 2: touch
    lks_led_set(&lks, LED_WAIT(1u));
    if (!wait_pen_irq(0u) || !touch_read_raw(&rx, &ry))
        fail(2u);
    if (rx != SIM_X1 || ry != SIM_Y1)
        fail(2u);
    touch_set_cal(&touch_cal_default);
    if (!touch_read(&x, &y) || x != (int) (SIM_X1 * 320u / 4096u) || y != (int) (SIM_Y1 * 240u / 4096u))
        fail(2u);

    // 3: release (a read's own conversions may have latched an edge: clear it)
    lks_led_set(&lks, LED_WAIT(2u));
    if (!wait_pen_up() || touch_read_raw(&rx, &ry))
        fail(3u);
    touch_irq_clear();
    uint32_t base = pen_irqs;

    // 4: lift during the conversions
    lks_led_set(&lks, LED_WAIT(3u));
    if (!wait_pen_irq(base) || touch_read_raw(&rx, &ry))
        fail(4u);

    // 5: map, targets as on the board
    {
        static const int      sx[3] = { 32, 288, 160 }, sy[3] = { 24, 120, 216 };
        static const uint16_t ux[3] = { 3700, 420, 2050 }, uy[3] = { 3500, 2010, 520 };
        touch_cal_t c;
        if (!touch_cal_solve(sx, sy, ux, uy, &c))
            fail(5u);
        touch_set_cal(&c);
        for (unsigned i = 0u; i < 3u; i++) {
            int px = (int) (((int64_t) c.a * ux[i] + (int64_t) c.b * uy[i] + c.c) / c.div);
            int py = (int) (((int64_t) c.d * ux[i] + (int64_t) c.e * uy[i] + c.f) / c.div);
            if (px < sx[i] - 1 || px > sx[i] + 1 || py < sy[i] - 1 || py > sy[i] + 1)
                fail(5u);
        }
    }

    if (other_irqs != 0u)
        fail(6u);
    arv_irq_global_disable();
    lks_led_set(&lks, LED_PASS);
    for (;;)
        arv_wfi();
}

#else
//=============================================================================
// Board: calibration, then drawing
//=============================================================================

enum { C_BG, C_INK, C_CROSS, C_DOT };

static void cross(int x, int y, uint8_t colour)
{
    fill((uint32_t) (y * (int) SCR_W + x - 8), 17u, 1u, colour);
    fill((uint32_t) ((y - 8) * (int) SCR_W + x), 1u, 17u, colour);
}

// One raw sample of a press: the mean of the reads taken while the pen is
// down, after it has rested 100 ms
static void press(uint16_t *rx, uint16_t *ry)
{
    uint32_t sx, sy, n;

    do {
        while (!touch_pen_down())
            ;
        wait_ms(100u);
        sx = sy = n = 0u;
        for (unsigned i = 0u; i < 16u; i++) {
            uint16_t x, y;
            if (touch_read_raw(&x, &y)) {
                sx += x;
                sy += y;
                n++;
            }
        }
    } while (n < 8u);
    *rx = (uint16_t) (sx / n);
    *ry = (uint16_t) (sy / n);
    while (touch_pen_down())
        ;
    wait_ms(200u);
}

int main(void)
{
    static const int sx[3] = { 32, 288, 160 }, sy[3] = { 24, 120, 216 };
    uint16_t rx[3], ry[3];
    touch_cal_t cal;
    uint32_t touches = 0u;

    pal[C_BG]    = 0x101820u;
    pal[C_INK]   = 0xf0f0f0u;
    pal[C_CROSS] = 0xffb030u;
    pal[C_DOT]   = 0x50ff80u;
    demo_init();
    fill(F0, SCR_W, SCR_H, C_BG);

    if (!touch_init()) {
        lks_led_set(&lks, LED_FAIL(1u));
        for (;;)
            ;
    }

    do {
        for (unsigned i = 0u; i < 3u; i++) {
            lks_led_set(&lks, LED_WAIT(i + 1u));
            cross(sx[i], sy[i], C_CROSS);
            press(&rx[i], &ry[i]);
            cross(sx[i], sy[i], C_BG);
        }
    } while (!touch_cal_solve(sx, sy, rx, ry, &cal));
    touch_set_cal(&cal);

    for (;;) {
        int x, y;
        if (lks_key_pressed(&lks, 1u))
            fill(F0, SCR_W, SCR_H, C_BG);
        bool down = touch_read(&x, &y);
        if (down && x >= 2 && x < (int) SCR_W - 2 && y >= 2 && y < (int) SCR_H - 2) {
            fill((uint32_t) ((y - 2) * (int) SCR_W + x - 2), 5u, 5u, C_DOT);
            touches++;
        }
        lks_led_set(&lks, (down ? 0x80u : 0u) | (touches & 0x7Fu));
    }
}
#endif
