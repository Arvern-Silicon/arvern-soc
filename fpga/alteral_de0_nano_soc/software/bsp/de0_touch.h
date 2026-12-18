//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      de0_touch.h
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The LT24 touch panel on the DE0-Nano-SoC: its AD7843 on the touch SPI
// (apb_spi_touch), PENIRQ_N on pin 0 of the touch GPIO.
//
//   touch_init       binds both, enables the pen interrupt in the ADC and a
//                    falling-edge interrupt on PENIRQ_N (PLIC source 30, not
//                    enabled in the PLIC: the application decides)
//   touch_pen_down   PENIRQ_N is low
//   touch_read_raw   a median-filtered X / Y sample, kept only if the pen was
//                    still down once the conversions ended
//   touch_read       the same in screen pixels, through the calibration
//
// The calibration is the affine map of the three-point method: screen x =
// (a·rx + b·ry + c) / div, screen y = (d·rx + e·ry + f) / div, from three
// targets and the raw samples touched on them (touch_cal_solve).
//----------------------------------------------------------------------------
#ifndef DE0_TOUCH_H
#define DE0_TOUCH_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int32_t a, b;                   // screen x: raw x and raw y coefficients
    int64_t c;                      //           constant term
    int32_t d, e;                   // screen y: raw x and raw y coefficients
    int64_t f;                      //           constant term
    int32_t div;                    // common denominator, not 0
} touch_cal_t;

// The map in use until touch_set_cal(): the raw range 0-4095 on each axis
// spread over the 320 x 240 screen
extern const touch_cal_t touch_cal_default;

bool touch_init(void);
bool touch_pen_down(void);
bool touch_read_raw(uint16_t *rx, uint16_t *ry);
bool touch_read(int *x, int *y);

void touch_set_cal(const touch_cal_t *cal);
// Solve the map from three screen targets (sx, sy) and their raw samples
// (rx, ry); false if the three samples are collinear
bool touch_cal_solve(const int sx[3], const int sy[3], const uint16_t rx[3], const uint16_t ry[3],
                     touch_cal_t *cal);

// Clear the PENIRQ_N falling edge latched in the GPIO
void touch_irq_clear(void);

#endif // DE0_TOUCH_H
