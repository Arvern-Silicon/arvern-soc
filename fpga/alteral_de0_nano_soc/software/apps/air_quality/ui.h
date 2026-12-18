//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      ui.h  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The screens: five tabs (Home, Weather, Graph, Air, Setup) under a header
// with the date, the time and the log, and three editors opened from Setup
// (clock, location, touch calibration). Layout and colours are those of the
// approved host mock-ups.
//----------------------------------------------------------------------------
#ifndef UI_H
#define UI_H

#include <stdbool.h>
#include <stdint.h>
#include "clock.h"
#include "sense.h"
#include "hist.h"
#include "weather.h"

typedef enum { TAB_HOME, TAB_WEATHER, TAB_GRAPH, TAB_AIR, TAB_SETUP, TAB_NR } tab_t;
typedef enum { ED_NONE, ED_CLOCK, ED_LOCATION } editor_t;

typedef struct {
    // time
    date_t     local;               // what the RTC shows (summer time included)
    uint32_t   std_min;             // standard-time minutes since 2000
    bool       clock_ok;            // the RTC answers and its time is valid
    bool       summer;              // summer time in force
    // measurements
    bool       have;                // a reading exists
    reading_t  r;
    uint32_t   p_station;           // the latest station pressure, Pa (0: none)
    hist_t     h;
    bool       fc_ok;
    forecast_t fc;
    // screens
    tab_t      tab;
    editor_t   editor;
    uint8_t    graph_q, graph_span; // quantity, 0 = 24 h / 1 = 7 days
    int        cursor;              // graph column touched, -1: none
    bool       series_stale;
} app_t;

extern app_t app;

void ui_init(void);
// Draw the current screen into the back frame and show it
void ui_draw(void);
// A press at (x, y); held: the pen stayed down (repeat steppers)
void ui_press(int x, int y, bool held);
// The screen animates (draw every frame)
bool ui_animated(void);
// Settings changed by the screens, applied by the main loop
extern bool ui_clock_set;           // app.local holds a new time for the RTC
extern bool ui_cal_request;         // run the touch calibration
extern bool ui_altitude_changed;

// Touch calibration (blocking): three targets; false when it was not solved
bool ui_calibrate(void);

#endif // UI_H
