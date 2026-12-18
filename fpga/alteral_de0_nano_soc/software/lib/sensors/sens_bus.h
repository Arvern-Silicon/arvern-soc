//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      sens_bus.h  (DE0-Nano-SoC sensor drivers)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The I2C and SPI buses as the sensor drivers see them: a few functions and
// the context they take. Two back ends fill them:
//   sens_bus_gpio.c   apb_gpio_i2c / apb_gpio_spi (pins driven in software)
//   sens_bus_apb.c    apb_i2c / apb_spi (the controllers, on GPIO alternate
//                     functions)
// A build adds the back end it uses.
//----------------------------------------------------------------------------
#ifndef SENS_BUS_H
#define SENS_BUS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    // A write, or a write then a read after a repeated START; 0 = done, any
    // other value = refused or failed (no ACK, bus fault)
    int  (*write)(void *ctx, uint8_t addr, const uint8_t *data, size_t n);
    int  (*write_read)(void *ctx, uint8_t addr, const uint8_t *wr, size_t nw,
                       uint8_t *rd, size_t nr);
    void *ctx;
} sens_i2c_t;

typedef struct {
    // n bytes under the chip select (selected first if it is not): tx NULL
    // sends zeros, rx NULL discards; last = release the select afterwards
    void (*xfer)(void *ctx, const uint8_t *tx, uint8_t *rx, size_t n, bool last);
    // a select pulse carrying no command (wakes a sleeping device): no
    // clock in software, a few ignored clocks on a controller
    void (*cs_pulse)(void *ctx);
    void *ctx;
} sens_spi_t;

static inline int sens_i2c_write(const sens_i2c_t *bus, uint8_t addr, const uint8_t *data, size_t n)
{
    return bus->write(bus->ctx, addr, data, n);
}

static inline int sens_i2c_write_read(const sens_i2c_t *bus, uint8_t addr, const uint8_t *wr,
                                      size_t nw, uint8_t *rd, size_t nr)
{
    return bus->write_read(bus->ctx, addr, wr, nw, rd, nr);
}

static inline void sens_spi_xfer(const sens_spi_t *bus, const uint8_t *tx, uint8_t *rx, size_t n,
                                 bool last)
{
    bus->xfer(bus->ctx, tx, rx, n, last);
}

static inline void sens_spi_cs_pulse(const sens_spi_t *bus)
{
    bus->cs_pulse(bus->ctx);
}

#endif // SENS_BUS_H
