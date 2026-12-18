//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      clock.h  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Calendar arithmetic and the summer time. The RTC shows local time; the
// station counts standard time in minutes since 2000-01-01 00:00 (the log's
// time base, which never jumps). Summer time follows the EU rule: from the
// last Sunday of March, 02:00 standard time, to the last Sunday of October,
// 02:00 standard time (03:00 summer time).
//----------------------------------------------------------------------------
#ifndef CLOCK_H
#define CLOCK_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t year;                  // 2000-2099
    uint8_t  month, day;            // 1-12, 1-31
    uint8_t  hour, min, sec;
} date_t;

// Days since 2000-01-01, and back
int32_t  days_from_date(unsigned y, unsigned m, unsigned d);
void     date_from_days(int32_t days, date_t *t);
// 0 = Monday .. 6 = Sunday
unsigned weekday(int32_t days);
unsigned days_in_month(unsigned y, unsigned m);
// Day of the year, 1 .. 366
unsigned day_of_year(const date_t *t);

// Minutes since 2000, and the date of a minute count
uint32_t minutes_from_date(const date_t *t);
void     date_from_minutes(uint32_t min, date_t *t);

// Summer time in force at a standard-time minute
bool     eu_summer(uint32_t std_min);

#endif // CLOCK_H
