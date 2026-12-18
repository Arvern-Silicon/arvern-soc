//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      clock.c  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Calendar arithmetic (see clock.h): 2000-2099, where every fourth year is a
// leap year.
//----------------------------------------------------------------------------
#include "clock.h"

static const uint16_t month_start[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };

static bool leap(unsigned y)
{
    return (y & 3u) == 0u;
}

unsigned days_in_month(unsigned y, unsigned m)
{
    static const uint8_t n[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return n[m - 1u] + (m == 2u && leap(y));
}

int32_t days_from_date(unsigned y, unsigned m, unsigned d)
{
    unsigned yy = y - 2000u;
    int32_t  n  = (int32_t) (yy * 365u + (yy + 3u) / 4u + month_start[m - 1u] + d - 1u);

    if (m > 2u && leap(y))
        n++;
    return n;
}

void date_from_days(int32_t days, date_t *t)
{
    unsigned y = 2000u;

    for (;;) {
        int32_t n = leap(y) ? 366 : 365;
        if (days < n)
            break;
        days -= n;
        y++;
    }
    unsigned m = 1u;
    while (days >= (int32_t) days_in_month(y, m)) {
        days -= (int32_t) days_in_month(y, m);
        m++;
    }
    t->year  = (uint16_t) y;
    t->month = (uint8_t) m;
    t->day   = (uint8_t) (days + 1);
}

unsigned weekday(int32_t days)
{
    return (unsigned) (days + 5) % 7u;              // 2000-01-01 was a Saturday
}

unsigned day_of_year(const date_t *t)
{
    return (unsigned) (days_from_date(t->year, t->month, t->day) -
                       days_from_date(t->year, 1u, 1u)) + 1u;
}

uint32_t minutes_from_date(const date_t *t)
{
    return (uint32_t) days_from_date(t->year, t->month, t->day) * 1440u + t->hour * 60u + t->min;
}

void date_from_minutes(uint32_t min, date_t *t)
{
    date_from_days((int32_t) (min / 1440u), t);
    min %= 1440u;
    t->hour = (uint8_t) (min / 60u);
    t->min  = (uint8_t) (min % 60u);
    t->sec  = 0u;
}

// 02:00 standard time on the last Sunday of a month
static uint32_t last_sunday_2h(unsigned y, unsigned m)
{
    int32_t d = days_from_date(y, m, days_in_month(y, m));
    d -= (int32_t) ((weekday(d) + 1u) % 7u);
    return (uint32_t) d * 1440u + 120u;
}

bool eu_summer(uint32_t std_min)
{
    date_t t;

    date_from_minutes(std_min, &t);
    return std_min >= last_sunday_2h(t.year, 3u) && std_min < last_sunday_2h(t.year, 10u);
}
