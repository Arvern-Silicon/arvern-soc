//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      weather.h  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The barometer's forecast and the sun, in integer arithmetic.
//
// Sea-level pressure: the station pressure times (1 - h / 44330)^-5.255
// (international standard atmosphere), the factor computed once per altitude.
//
// Forecast: the Zambretti forecaster. The trend is the change of the
// sea-level pressure over 3 h: rising above +1.6 hPa, falling below -1.6 hPa,
// steady between. Z = 127 - 0.12 P falling (1-9), 144 - 0.13 P steady (10-19),
// 185 - 0.16 P rising (20-32), P in hPa; one step better when rising in
// summer, one step worse when falling in winter (April to September is
// summer north of the equator). Z picks one of 26 forecasts, A to Z.
//
// Sun: sunrise and sunset from the latitude and the date (declination and
// equation of time from the day of the year, the -0.833 degree horizon),
// around noon at 12:00 standard time, so without the longitude's offset in
// the time zone.
//----------------------------------------------------------------------------
#ifndef WEATHER_H
#define WEATHER_H

#include <stdbool.h>
#include <stdint.h>

typedef enum { TREND_FALLING, TREND_STEADY, TREND_RISING } trend_t;
typedef enum { SKY_SUN, SKY_CLOUD, SKY_RAIN, SKY_STORM } sky_t;

typedef struct {
    char        letter;             // 'A' .. 'Z'
    const char *text;               // the forecast, words separated by spaces
    sky_t       sky;
    trend_t     trend;
    bool        storm_warning;      // fall of more than 2 hPa in 3 h
} forecast_t;

// Factor of the altitude in Q30
int64_t  sealevel_factor(int altitude_m);
// Sea-level pressure in Pa from the station pressure in Pa
uint32_t sealevel_pa(uint32_t pa, int64_t factor);

// p_dhpa: sea-level pressure now, 0.1 hPa; d3h_dhpa: its change over 3 h;
// month 1-12; north: latitude north of the equator
void     forecast(unsigned p_dhpa, int d3h_dhpa, unsigned month, bool north, forecast_t *f);

// Sunrise and sunset in minutes after midnight, standard time; false when the
// sun does not rise (*rise = *set = 720) or does not set (0 and 1440)
bool     sun_times(int lat_x10, unsigned yday, int *rise, int *set);

#endif // WEATHER_H
