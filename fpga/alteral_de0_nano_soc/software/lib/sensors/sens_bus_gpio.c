//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      sens_bus_gpio.c  (DE0-Nano-SoC sensor drivers)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
#include "sens_bus_gpio.h"

static int i2c_write(void *ctx, uint8_t addr, const uint8_t *data, size_t n)
{
    return apb_gpio_i2c_write((apb_gpio_i2c_t *) ctx, addr, data, n);
}

static int i2c_write_read(void *ctx, uint8_t addr, const uint8_t *wr, size_t nw, uint8_t *rd, size_t nr)
{
    return apb_gpio_i2c_write_read((apb_gpio_i2c_t *) ctx, addr, wr, nw, rd, nr);
}

static void spi_xfer(void *ctx, const uint8_t *tx, uint8_t *rx, size_t n, bool last)
{
    const apb_gpio_spi_t *spi = (const apb_gpio_spi_t *) ctx;

    apb_gpio_spi_select(spi);
    apb_gpio_spi_xfer(spi, tx, rx, n);
    if (last)
        apb_gpio_spi_deselect(spi);
}

static void spi_cs_pulse(void *ctx)
{
    const apb_gpio_spi_t *spi = (const apb_gpio_spi_t *) ctx;

    apb_gpio_spi_select(spi);
    apb_gpio_spi_deselect(spi);
}

void sens_i2c_gpio(sens_i2c_t *bus, apb_gpio_i2c_t *i2c)
{
    bus->write      = i2c_write;
    bus->write_read = i2c_write_read;
    bus->ctx        = i2c;
}

void sens_spi_gpio(sens_spi_t *bus, apb_gpio_spi_t *spi)
{
    bus->xfer     = spi_xfer;
    bus->cs_pulse = spi_cs_pulse;
    bus->ctx      = spi;
}
