//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      bme688.h
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Bosch BME688 gas / temperature / pressure / humidity sensor on an I2C bus
// (sens_bus.h), forced mode, integer arithmetic only.
//
//   bme688_init        soft reset, chip and variant ID, calibration data,
//                      default oversampling (T x2, P x16, H x1, no filter)
//                      and heater profile (320 C for 150 ms)
//   bme688_config      oversampling and IIR filter
//   bme688_heater      heater target temperature, duration and the ambient
//                      temperature the target is computed for (0 C: off)
//   bme688_trigger     starts one forced measurement
//   bme688_ready       new_data is set
//   bme688_read        reads field 0 and compensates it
//   bme688_measure     trigger, poll, read
//
// The compensation is the integer arithmetic of the data sheet as Bosch's
// BME68x Sensor API implements it (the "gas high" variant, BME688): the same
// inputs give the same outputs. The gas resistance is the raw sensor value;
// an air-quality index is built from it by the application.
//----------------------------------------------------------------------------
#ifndef BME688_H
#define BME688_H

#include <stdbool.h>
#include <stdint.h>
#include "sens_bus.h"

#define BME688_ADDR_LOW     0x76u   // SDO to GND (Pimoroni PIM575 default)
#define BME688_ADDR_HIGH    0x77u

typedef enum {
    BME688_OK          =  0,
    BME688_ERR_PARAM   = -1,        // null pointer, setting out of range
    BME688_ERR_BUS     = -2,        // the device did not answer
    BME688_ERR_ID      = -3,        // not a BME688 (chip ID 0x61, variant 0x01)
    BME688_ERR_TIMEOUT = -4         // no new data after the measurement time
} bme688_status_t;

typedef enum {                      // osrs_x: oversampling
    BME688_OS_SKIP = 0,
    BME688_OS_1X   = 1,
    BME688_OS_2X   = 2,
    BME688_OS_4X   = 3,
    BME688_OS_8X   = 4,
    BME688_OS_16X  = 5
} bme688_os_t;

typedef struct {                    // calibration, as the device stores it
    uint16_t par_t1;
    int16_t  par_t2;
    int8_t   par_t3;
    uint16_t par_p1;
    int16_t  par_p2;
    int8_t   par_p3;
    int16_t  par_p4;
    int16_t  par_p5;
    int8_t   par_p6;
    int8_t   par_p7;
    int16_t  par_p8;
    int16_t  par_p9;
    uint8_t  par_p10;
    uint16_t par_h1;
    uint16_t par_h2;
    int8_t   par_h3;
    int8_t   par_h4;
    int8_t   par_h5;
    uint8_t  par_h6;
    int8_t   par_h7;
    int8_t   par_g1;
    int16_t  par_g2;
    int8_t   par_g3;
    uint8_t  res_heat_range;
    int8_t   res_heat_val;
} bme688_calib_t;

typedef struct {
    int16_t  temp;                  // 0.01 C
    uint32_t press;                 // Pa
    uint32_t hum;                   // 0.001 %RH
    uint32_t gas;                   // ohm (0 if no gas measurement)
    bool     gas_valid;             // gas_valid_r: a gas conversion took place
    bool     heat_stab;             // heat_stab_r: the heater reached its target
} bme688_data_t;

typedef struct {
    const sens_i2c_t *bus;
    uint8_t         addr;
    uint8_t         ctrl_meas;      // osrs_t / osrs_p, mode bits 0
    bme688_calib_t  cal;
    void          (*wait_ms)(uint32_t);
} bme688_t;

// wait_ms: a millisecond delay (soft reset, measurement polling)
bme688_status_t bme688_init(bme688_t *dev, const sens_i2c_t *bus, uint8_t addr,
                            void (*wait_ms)(uint32_t));
bme688_status_t bme688_config(bme688_t *dev, bme688_os_t os_t, bme688_os_t os_p,
                              bme688_os_t os_h, unsigned filter);
bme688_status_t bme688_heater(bme688_t *dev, uint16_t target_c, uint16_t dur_ms, int8_t amb_c);
bme688_status_t bme688_trigger(const bme688_t *dev);
bme688_status_t bme688_ready(const bme688_t *dev, bool *ready);
bme688_status_t bme688_read(const bme688_t *dev, bme688_data_t *d);
bme688_status_t bme688_measure(const bme688_t *dev, bme688_data_t *d);

// The arithmetic alone, for checks: raw field-0 values to compensated values
void bme688_compensate(const bme688_calib_t *cal, uint32_t temp_adc, uint32_t press_adc,
                       uint16_t hum_adc, uint16_t gas_adc, uint8_t gas_range, bme688_data_t *d);
uint8_t bme688_res_heat(const bme688_calib_t *cal, uint16_t target_c, int8_t amb_c);
uint8_t bme688_gas_wait(uint16_t dur_ms);

#endif // BME688_H
