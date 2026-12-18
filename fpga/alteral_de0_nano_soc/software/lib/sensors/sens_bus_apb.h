//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      sens_bus_apb.h  (DE0-Nano-SoC sensor drivers)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Sensor buses on the apb_i2c and apb_spi controllers, initialised, their
// rate and SPI mode set, enabled, with their pins handed to them.
//
// SPI: bytes in 8-bit single-lane frames on select sel, the select held
// between the parts of a transaction (APB_SPI_HOLD); the last part waits for
// the bus to go idle. The select pulse is one select period of 8 clocks with
// nothing to receive (a DUMMY entry): the controller cannot select without
// clocking, and a device that wakes on the select's falling edge ignores
// what it is sent before it is awake.
// The contexts must outlive the sensor buses that point to them.
//----------------------------------------------------------------------------
#ifndef SENS_BUS_APB_H
#define SENS_BUS_APB_H

#include "sens_bus.h"
#include "apb_i2c.h"
#include "apb_spi.h"

typedef struct {
    apb_spi_t  *spi;
    uint8_t     sel;                // the device's select
} sens_spi_apb_t;

void sens_i2c_apb(sens_i2c_t *bus, apb_i2c_t *i2c);
void sens_spi_apb(sens_spi_t *bus, sens_spi_apb_t *ctx);

#endif // SENS_BUS_APB_H
