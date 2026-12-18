//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      pcf8523.h
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// NXP PCF8523 real-time clock on an I2C bus (sens_bus.h), address 0x68.
//
//   pcf8523_init         24-hour mode, interrupts off, battery switch-over
//                        and battery-low detection on (PM = 000: the reset
//                        value 111 runs from VDD only and loses the time
//                        when the board is off)
//   pcf8523_get_time     the date and time in one burst (the device freezes
//                        its counters while they are read); valid is false
//                        while the OS flag says the oscillator has stopped
//                        since the time was last set
//   pcf8523_set_time     sets the date and time and clears the OS flag
//   pcf8523_battery_low  BLF: the backup cell is below about 2.5 V
//   pcf8523_clkout       the INT1/CLKOUT pin frequency (COF)
//   pcf8523_set_offset   the ageing / accuracy offset (register 0Eh)
//
// Years 2000-2099; the weekday is computed from the date when setting.
//----------------------------------------------------------------------------
#ifndef PCF8523_H
#define PCF8523_H

#include <stdbool.h>
#include <stdint.h>
#include "sens_bus.h"

#define PCF8523_ADDR        0x68u

typedef enum {
    PCF8523_OK        =  0,
    PCF8523_ERR_PARAM = -1,         // null pointer, date or time out of range
    PCF8523_ERR_BUS   = -2          // the device did not answer
} pcf8523_status_t;

typedef enum {                      // COF: CLKOUT frequency
    PCF8523_CLKOUT_32768HZ = 0,
    PCF8523_CLKOUT_16384HZ = 1,
    PCF8523_CLKOUT_8192HZ  = 2,
    PCF8523_CLKOUT_4096HZ  = 3,
    PCF8523_CLKOUT_1024HZ  = 4,
    PCF8523_CLKOUT_32HZ    = 5,
    PCF8523_CLKOUT_1HZ     = 6,
    PCF8523_CLKOUT_OFF     = 7      // pin released
} pcf8523_clkout_t;

typedef struct {
    uint16_t year;                  // 2000-2099
    uint8_t  month;                 // 1-12
    uint8_t  day;                   // 1-31
    uint8_t  hour;                  // 0-23
    uint8_t  min;                   // 0-59
    uint8_t  sec;                   // 0-59
    uint8_t  wday;                  // 0 = Sunday .. 6 (computed by set_time)
} pcf8523_time_t;

typedef struct {
    const sens_i2c_t *bus;
} pcf8523_t;

// cap_12p5pf: the quartz load capacitance (CAP_SEL), 12.5 pF or 7 pF
pcf8523_status_t pcf8523_init(pcf8523_t *dev, const sens_i2c_t *bus, bool cap_12p5pf);
pcf8523_status_t pcf8523_get_time(const pcf8523_t *dev, pcf8523_time_t *t, bool *valid);
pcf8523_status_t pcf8523_set_time(const pcf8523_t *dev, const pcf8523_time_t *t);
pcf8523_status_t pcf8523_battery_low(const pcf8523_t *dev, bool *low);
pcf8523_status_t pcf8523_clkout(const pcf8523_t *dev, pcf8523_clkout_t cof);

// offset: -64..63 steps (4.34 ppm per step every two hours, or 4.069 ppm every
// minute with per_minute)
pcf8523_status_t pcf8523_set_offset(const pcf8523_t *dev, int8_t offset, bool per_minute);

// Day of the week, 0 = Sunday, for a date in 2000-2099
uint8_t pcf8523_weekday(uint16_t year, uint8_t month, uint8_t day);

#endif // PCF8523_H
