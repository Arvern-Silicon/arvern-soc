//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      sens_bus_gpio.h  (DE0-Nano-SoC sensor drivers)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Sensor buses on GPIO pins driven in software (apb_gpio_i2c, apb_gpio_spi).
// The bus handles must outlive the sensor buses that point to them.
//----------------------------------------------------------------------------
#ifndef SENS_BUS_GPIO_H
#define SENS_BUS_GPIO_H

#include "sens_bus.h"
#include "apb_gpio_i2c.h"
#include "apb_gpio_spi.h"

void sens_i2c_gpio(sens_i2c_t *bus, apb_gpio_i2c_t *i2c);
void sens_spi_gpio(sens_spi_t *bus, apb_gpio_spi_t *spi);

#endif // SENS_BUS_GPIO_H
