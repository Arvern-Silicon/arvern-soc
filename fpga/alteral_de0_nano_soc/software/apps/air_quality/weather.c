//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      weather.c  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Forecast, sea-level pressure and sun times (see weather.h). Angles are in
// 1/65536 turn, fixed-point values in Q30.
//----------------------------------------------------------------------------
#include "weather.h"

#define ONE         (1LL << 30)
#define TURN        65536
#define TWO_PI_Q30  6746518852LL           // 2 pi in Q30

// sin of an angle in 1/65536 turn, Q30 (Taylor series to x^9 on +-1/4 turn)
static int64_t fsin(int32_t a)
{
    a &= TURN - 1;
    int sign = 1;
    if (a >= TURN / 2) {
        a -= TURN / 2;
        sign = -1;
    }
    if (a > TURN / 4)
        a = TURN / 2 - a;
    const int64_t x  = (int64_t) a * TWO_PI_Q30 / TURN;
    const int64_t x2 = (x * x) >> 30;
    int64_t term = x, sum = x;
    for (int k = 2; k <= 8; k += 2) {
        term = -((term * x2) >> 30) / (k * (k + 1));
        sum += term;
    }
    return sign * sum;
}

static int64_t fcos(int32_t a)
{
    return fsin(a + TURN / 4);
}

// acos of a Q30 value in [-1, 1], 0 .. 1/2 turn (bisection)
static int32_t facos(int64_t c)
{
    int32_t lo = 0, hi = TURN / 2;
    while (hi - lo > 1) {
        int32_t mid = (lo + hi) / 2;
        if (fcos(mid) > c)
            lo = mid;
        else
            hi = mid;
    }
    return lo;
}

//==========================================================
// SEA-LEVEL PRESSURE
//==========================================================

int64_t sealevel_factor(int altitude_m)
{
    // y = -5.255 ln(1 - u), u = h / 44330; factor = e^y
    const int64_t u = (int64_t) altitude_m * ONE / 44330;
    int64_t pw = u, l = 0;
    for (int k = 1; k <= 5; k++) {
        l += pw / k;
        pw = (pw * u) >> 30;
    }
    const int64_t y = l * 5255 / 1000;
    int64_t term = ONE, f = ONE;
    for (int k = 1; k <= 6; k++) {
        term = ((term * y) >> 30) / k;
        f += term;
    }
    return f;
}

uint32_t sealevel_pa(uint32_t pa, int64_t factor)
{
    return (uint32_t) (((int64_t) pa * factor + (ONE >> 1)) >> 30);
}

//==========================================================
// FORECAST
//==========================================================

static const char *const texts[26] = {
    "Settled fine",                             // A
    "Fine weather",
    "Becoming fine",
    "Fine, becoming less settled",
    "Fine, possible showers",                   // E
    "Fairly fine, improving",
    "Fairly fine, showers early",
    "Fairly fine, showery later",
    "Showery early, improving",
    "Changeable, mending",                      // J
    "Fairly fine, showers likely",
    "Rather unsettled, clearing later",
    "Unsettled, probably improving",
    "Showery, bright intervals",
    "Showery, becoming more unsettled",         // O
    "Changeable, some rain",
    "Unsettled, short fine intervals",
    "Unsettled, rain later",
    "Unsettled, rain at times",
    "Very unsettled, finer at times",           // T
    "Rain at times, worse later",
    "Rain at times, very unsettled",
    "Rain at frequent intervals",
    "Rain, very unsettled",
    "Stormy, may improve",                      // Y
    "Stormy, much rain"
};

// Z 1..32 to its letter
static const char zletter[] = " ABDHORUVXABEKNPSWXZABCFGIJLMQTYZ";

static int round_div(int n, int d)
{
    return n >= 0 ? (n + d / 2) / d : -((-n + d / 2) / d);
}

static int clamp(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

void forecast(unsigned p_dhpa, int d3h_dhpa, unsigned month, bool north, forecast_t *f)
{
    const int  p      = (int) p_dhpa;
    const bool summer = (month >= 4u && month <= 9u) == north;
    int z;

    if (d3h_dhpa < -16) {
        f->trend = TREND_FALLING;
        z = clamp(round_div(127000 - 12 * p, 1000) + (summer ? 0 : 1), 1, 9);
    } else if (d3h_dhpa > 16) {
        f->trend = TREND_RISING;
        z = clamp(round_div(185000 - 16 * p, 1000) - (summer ? 1 : 0), 20, 32);
    } else {
        f->trend = TREND_STEADY;
        z = clamp(round_div(144000 - 13 * p, 1000), 10, 19);
    }
    f->letter        = zletter[z];
    f->text          = texts[f->letter - 'A'];
    f->storm_warning = d3h_dhpa < -20;
    if (f->letter <= 'D')
        f->sky = SKY_SUN;
    else if (f->letter <= 'K')
        f->sky = SKY_CLOUD;
    else if (f->letter <= 'X')
        f->sky = SKY_RAIN;
    else
        f->sky = SKY_STORM;
}

//==========================================================
// SUN
//==========================================================

bool sun_times(int lat_x10, unsigned yday, int *rise, int *set)
{
    const int32_t lat  = lat_x10 * TURN / 3600;
    const int32_t decl = (int32_t) (-(4267LL * fcos((int32_t) (((int32_t) yday + 10) * TURN / 365))) >> 30);
    const int64_t sh0  = fsin(-152);                            // -0.833 degree
    const int64_t num  = sh0 - ((fsin(lat) * fsin(decl)) >> 30);
    const int64_t den  = (fcos(lat) * fcos(decl)) >> 30;
    const int32_t b    = ((int32_t) yday - 81) * TURN / 365;
    const int64_t eot  = (987 * fsin(2 * b) - 753 * fcos(b) - 150 * fsin(b)) >> 30;   // 0.01 min
    const int     noon = 720 - round_div((int) eot, 100);

    if (den <= 0 || num >= den) {               // the sun stays down
        *rise = *set = noon;
        return false;
    }
    if (num <= -den) {                          // the sun stays up
        *rise = 0;
        *set  = 1440;
        return false;
    }
    const int half = (int) (((int64_t) facos((num << 30) / den) * 1440 + TURN / 2) / TURN);
    *rise = noon - half;
    *set  = noon + half;
    return true;
}
