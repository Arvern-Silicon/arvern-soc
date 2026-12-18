//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      sense.h  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The sensors on the shield and their measurement cycle.
//
// The I2C and SPI pins are handed to the apb_i2c and apb_spi controllers
// (Arduino GPIO alternate functions 0 and 1); the DS18B20 is bit-banged on
// its pin. A cycle starts every SENSE_PERIOD seconds of the RTC: the DS18B20
// conversion (12 bits) and a BME688 forced measurement (heater 320 C for
// 150 ms, its ambient set to the room temperature) run side by side and are
// collected by sense_poll as they finish, without blocking.
//
// Room temperature is the probe's; the humidity is the BME688's, corrected to
// the probe's temperature (the BME688 warms itself and sits near the board):
// RH x es(T_bme) / es(T_probe), es the Magnus saturation pressure
// 6.112 exp(17.62 T / (243.12 + T)). Pressure is reduced to sea level for
// the altitude (weather.h).
//----------------------------------------------------------------------------
#ifndef SENSE_H
#define SENSE_H

#include <stdbool.h>
#include <stdint.h>
#include "pcf8523.h"
#include "mb85rs.h"

#ifdef SIMULATION
#define SENSE_PERIOD    2u          // seconds between cycles
#else
#define SENSE_PERIOD    10u
#endif

typedef struct {
    bool     t_ok, rh_ok, p_ok, gas_ok;
    bool     probe;                 // the temperature is the probe's
    int16_t  t;                     // room temperature, 0.01 C
    uint16_t rh;                    // relative humidity, 0.01 %
    uint32_t p;                     // sea-level pressure, Pa
    uint32_t gas;                   // gas resistance, ohm
} reading_t;

extern pcf8523_t rtc;
extern mb85rs_t  fram;
extern bool      rtc_ok, fram_ok, bme_ok, probe_ok;

// Buses and devices; false when the GPIO or the controllers do not answer
bool sense_init(void);
void sense_set_altitude(int altitude_m);
// The RTC's 1 Hz CLKOUT as a falling-edge interrupt (BOARD_PLIC_SRC_RTC_1HZ)
bool sense_rtc_irq_enable(void);
void sense_rtc_irq_clear(void);
// Start a cycle (call once a second with the RTC's seconds)
void sense_tick(unsigned sec);
// Collect what finished; true when a cycle completed (*r updated)
bool sense_poll(reading_t *r);
// Wait in milliseconds of the board's timebase
void sense_wait_ms(uint32_t ms);

// Humidity corrected from t_from to t_to (0.01 C), rh in 0.001 %
uint32_t rh_correct(uint32_t rh, int t_from, int t_to);

#endif // SENSE_H
