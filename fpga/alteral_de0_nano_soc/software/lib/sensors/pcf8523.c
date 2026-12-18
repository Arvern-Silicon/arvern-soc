//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      pcf8523.c
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// NXP PCF8523 real-time clock (see pcf8523.h; NXP data sheet Rev. 6/7).
//----------------------------------------------------------------------------
#include "pcf8523.h"

#define REG_CONTROL_1   0x00u
#define REG_CONTROL_3   0x02u
#define REG_SECONDS     0x03u
#define REG_OFFSET      0x0Eu
#define REG_TMR_CLKOUT  0x0Fu

#define C1_CAP_SEL      0x80u
#define C3_PM_STD       0x00u       // switch-over standard mode, battery-low detection on
#define C3_BLF          0x04u
#define SEC_OS          0x80u
#define OFFSET_MODE     0x80u

static inline uint8_t bcd2bin(uint8_t v) { return (uint8_t) ((v >> 4) * 10u + (v & 0x0Fu)); }
static inline uint8_t bin2bcd(uint8_t v) { return (uint8_t) (((v / 10u) << 4) | (v % 10u)); }

static pcf8523_status_t wr(const pcf8523_t *dev, const uint8_t *buf, size_t n)
{
    return sens_i2c_write(dev->bus, PCF8523_ADDR, buf, n) == 0 ? PCF8523_OK : PCF8523_ERR_BUS;
}

static pcf8523_status_t rd(const pcf8523_t *dev, uint8_t reg, uint8_t *buf, size_t n)
{
    return sens_i2c_write_read(dev->bus, PCF8523_ADDR, &reg, 1u, buf, n) == 0
               ? PCF8523_OK : PCF8523_ERR_BUS;
}

uint8_t pcf8523_weekday(uint16_t year, uint8_t month, uint8_t day)
{
    static const uint8_t k[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    unsigned y = year;

    if (month < 3u)
        y--;
    return (uint8_t) ((y + y / 4u - y / 100u + y / 400u + k[month - 1u] + day) % 7u);
}

pcf8523_status_t pcf8523_init(pcf8523_t *dev, const sens_i2c_t *bus, bool cap_12p5pf)
{
    uint8_t buf[2];

    if (!dev || !bus)
        return PCF8523_ERR_PARAM;
    dev->bus = bus;
    buf[0] = REG_CONTROL_1;
    buf[1] = cap_12p5pf ? C1_CAP_SEL : 0u;      // running, 24 h, no interrupts
    if (wr(dev, buf, 2u) != PCF8523_OK)
        return PCF8523_ERR_BUS;
    buf[0] = REG_CONTROL_3;
    buf[1] = C3_PM_STD;
    return wr(dev, buf, 2u);
}

pcf8523_status_t pcf8523_get_time(const pcf8523_t *dev, pcf8523_time_t *t, bool *valid)
{
    uint8_t r[7];

    if (!dev || !t)
        return PCF8523_ERR_PARAM;
    if (rd(dev, REG_SECONDS, r, sizeof r) != PCF8523_OK)
        return PCF8523_ERR_BUS;
    t->sec   = bcd2bin(r[0] & 0x7Fu);
    t->min   = bcd2bin(r[1] & 0x7Fu);
    t->hour  = bcd2bin(r[2] & 0x3Fu);
    t->day   = bcd2bin(r[3] & 0x3Fu);
    t->wday  = (uint8_t) (r[4] & 0x07u);
    t->month = bcd2bin(r[5] & 0x1Fu);
    t->year  = (uint16_t) (2000u + bcd2bin(r[6]));
    if (valid)
        *valid = (r[0] & SEC_OS) == 0u;
    return PCF8523_OK;
}

pcf8523_status_t pcf8523_set_time(const pcf8523_t *dev, const pcf8523_time_t *t)
{
    static const uint8_t mdays[12] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    uint8_t buf[8];

    if (!dev || !t || t->year < 2000u || t->year > 2099u || t->month < 1u || t->month > 12u ||
        t->day < 1u || t->day > mdays[t->month - 1u] ||
        (t->month == 2u && t->day == 29u && (t->year % 4u) != 0u) ||
        t->hour > 23u || t->min > 59u || t->sec > 59u)
        return PCF8523_ERR_PARAM;
    buf[0] = REG_SECONDS;
    buf[1] = bin2bcd(t->sec);                   // OS = 0
    buf[2] = bin2bcd(t->min);
    buf[3] = bin2bcd(t->hour);
    buf[4] = bin2bcd(t->day);
    buf[5] = pcf8523_weekday(t->year, t->month, t->day);
    buf[6] = bin2bcd(t->month);
    buf[7] = bin2bcd((uint8_t) (t->year - 2000u));
    return wr(dev, buf, sizeof buf);
}

pcf8523_status_t pcf8523_battery_low(const pcf8523_t *dev, bool *low)
{
    uint8_t c3;

    if (!dev || !low)
        return PCF8523_ERR_PARAM;
    if (rd(dev, REG_CONTROL_3, &c3, 1u) != PCF8523_OK)
        return PCF8523_ERR_BUS;
    *low = (c3 & C3_BLF) != 0u;
    return PCF8523_OK;
}

pcf8523_status_t pcf8523_clkout(const pcf8523_t *dev, pcf8523_clkout_t cof)
{
    uint8_t buf[2];

    if (!dev || (unsigned) cof > 7u)
        return PCF8523_ERR_PARAM;
    buf[0] = REG_TMR_CLKOUT;
    buf[1] = (uint8_t) ((unsigned) cof << 3);   // timers off
    return wr(dev, buf, 2u);
}

pcf8523_status_t pcf8523_set_offset(const pcf8523_t *dev, int8_t offset, bool per_minute)
{
    uint8_t buf[2];

    if (!dev || offset < -64 || offset > 63)
        return PCF8523_ERR_PARAM;
    buf[0] = REG_OFFSET;
    buf[1] = (uint8_t) (((uint8_t) offset & 0x7Fu) | (per_minute ? OFFSET_MODE : 0u));
    return wr(dev, buf, 2u);
}
