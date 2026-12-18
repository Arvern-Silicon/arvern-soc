//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      hist.h  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// What the screens derive from the log.
//
// Air (VOC) index: the gas resistance as a percentage of the clean-air
// baseline, the highest resistance of today and the three days before (VOCs
// lower the resistance). Good from 80 %, Fair from 50 %, Poor below.
//----------------------------------------------------------------------------
#ifndef HIST_H
#define HIST_H

#include <stdbool.h>
#include <stdint.h>
#include "log.h"

#define GRAPH_COLS  272

typedef struct {
    bool     today_ok;
    int16_t  t_min, t_max;          // today's room temperature range, 0.01 C
    bool     rate_ok;
    int16_t  t_rate;                // 0.01 C per hour, over the last hour
    bool     p3h_ok;
    uint16_t p3h;                   // sea-level pressure 3 h ago, 0.1 hPa
    uint32_t voc_base;              // ohm, 0 before any gas reading
} hist_t;

typedef struct {
    int32_t  v[GRAPH_COLS];         // column averages
    uint8_t  ok[GRAPH_COLS];        // the column has samples
    bool     any;
    int32_t  min, max, avg;         // over the samples of the span
} series_t;

typedef enum { AIR_POOR, AIR_FAIR, AIR_GOOD } air_band_t;

// From the log, at standard-time minute now; mid = minutes since local
// midnight; gas_now = the latest resistance (0: none)
void       hist_refresh(hist_t *h, uint32_t now, unsigned mid, int16_t t_now, uint32_t gas_now);
// The span (minutes) of quantity q ending at now, in GRAPH_COLS columns;
// Q_AIR as the index in 0.01 % against 'base'
void       hist_series(series_t *s, quantity_t q, uint32_t now, uint32_t span, uint32_t base);
// Index in percent (0-100) of a resistance against the baseline
unsigned   air_index(uint32_t gas, uint32_t base);
air_band_t air_band(unsigned index);

#endif // HIST_H
