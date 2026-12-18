//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      de0_touch.c
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// LT24 touch panel: see de0_touch.h.
//----------------------------------------------------------------------------
#include "de0_touch.h"
#include "de0_board.h"
#include "apb_gpio.h"
#include "apb_spi_touch.h"

#define TOUCH_SCK_HZ    1000000u    // DCLK: 3 us of acquisition per conversion
#define TOUCH_SAMPLES   8u          // conversions per axis and sample
#define PEN_PIN         (1u << BOARD_TOUCH_PIN_PENIRQ)

// After a conversion the ADC drives PENIRQ_N again tPEN (about 5 us on a
// 10 nF panel) later: wait at least 1000 cycles (20 us) before reading it
#define PEN_SETTLE      1000u

const touch_cal_t touch_cal_default = { 320, 0, 0, 0, 240, 0, 4096 };

static apb_spi_t       spi;
static apb_spi_touch_t adc;
static apb_gpio_t      gpio;
static touch_cal_t     cal;

static void settle(void)
{
    for (volatile uint32_t i = 0u; i < PEN_SETTLE; i++)
        ;
}

bool touch_init(void)
{
    const apb_spi_config_t  scfg = { .base = BOARD_TOUCH_SPI_BASE };
    const apb_gpio_config_t gcfg = { .base = BOARD_TOUCH_GPIO_BASE, .pin_nr = BOARD_TOUCH_GPIO_NR, .alt_nr = 0u };

    cal = touch_cal_default;
    if (apb_spi_init(&spi, &scfg) != APB_SPI_OK ||
        apb_gpio_init(&gpio, &gcfg) != APB_GPIO_OK ||
        apb_gpio_input_enable(&gpio, gpio.pin_mask) != APB_GPIO_OK ||
        apb_spi_touch_init(&adc, &spi, 0u, BOARD_HCLK_HZ, TOUCH_SCK_HZ, 0u) != APB_SPI_TOUCH_OK ||
        apb_gpio_irq_config(&gpio, BOARD_TOUCH_PIN_PENIRQ, APB_GPIO_IRQ_FALL) != APB_GPIO_OK)
        return false;
    settle();
    touch_irq_clear();
    return apb_gpio_irq_enable(&gpio, PEN_PIN) == APB_GPIO_OK;
}

bool touch_pen_down(void)
{
    return (apb_gpio_read(&gpio) & PEN_PIN) == 0u;
}

void touch_irq_clear(void)
{
    apb_gpio_irq_clear(&gpio, PEN_PIN);
}

bool touch_read_raw(uint16_t *rx, uint16_t *ry)
{
    if (!touch_pen_down())
        return false;
    if (apb_spi_touch_read(&adc, TOUCH_SAMPLES, rx, ry) != APB_SPI_TOUCH_OK)
        return false;
    // The conversions toggled PENIRQ_N: drop those edges, then check the pen
    settle();
    touch_irq_clear();
    return touch_pen_down();
}

bool touch_read(int *x, int *y)
{
    uint16_t rx, ry;

    if (!touch_read_raw(&rx, &ry))
        return false;
    *x = (int) (((int64_t) cal.a * rx + (int64_t) cal.b * ry + cal.c) / cal.div);
    *y = (int) (((int64_t) cal.d * rx + (int64_t) cal.e * ry + cal.f) / cal.div);
    return true;
}

void touch_set_cal(const touch_cal_t *c)
{
    if (c && c->div != 0)
        cal = *c;
}

bool touch_cal_solve(const int sx[3], const int sy[3], const uint16_t rx[3], const uint16_t ry[3],
                     touch_cal_t *c)
{
    const int32_t x0 = rx[0], x1 = rx[1], x2 = rx[2];
    const int32_t y0 = ry[0], y1 = ry[1], y2 = ry[2];
    const int32_t div = (x0 - x2) * (y1 - y2) - (x1 - x2) * (y0 - y2);

    if (div == 0)
        return false;
    c->div = div;
    c->a   = (sx[0] - sx[2]) * (y1 - y2) - (sx[1] - sx[2]) * (y0 - y2);
    c->b   = (x0 - x2) * (sx[1] - sx[2]) - (sx[0] - sx[2]) * (x1 - x2);
    c->c   = (int64_t) y0 * (x2 * sx[1] - x1 * sx[2]) + (int64_t) y1 * (x0 * sx[2] - x2 * sx[0]) +
             (int64_t) y2 * (x1 * sx[0] - x0 * sx[1]);
    c->d   = (sy[0] - sy[2]) * (y1 - y2) - (sy[1] - sy[2]) * (y0 - y2);
    c->e   = (x0 - x2) * (sy[1] - sy[2]) - (sy[0] - sy[2]) * (x1 - x2);
    c->f   = (int64_t) y0 * (x2 * sy[1] - x1 * sy[2]) + (int64_t) y1 * (x0 * sy[2] - x2 * sy[0]) +
             (int64_t) y2 * (x1 * sy[0] - x0 * sy[1]);
    return true;
}
