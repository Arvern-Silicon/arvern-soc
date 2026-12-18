//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      sens_bus_apb.c  (DE0-Nano-SoC sensor drivers)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
#include "sens_bus_apb.h"

#define SPI_POLLS   1000000u        // polls of an idle or receive wait

static int i2c_write(void *ctx, uint8_t addr, const uint8_t *data, size_t n)
{
    return apb_i2c_write((apb_i2c_t *) ctx, addr, data, n);
}

static int i2c_write_read(void *ctx, uint8_t addr, const uint8_t *wr, size_t nw, uint8_t *rd, size_t nr)
{
    return apb_i2c_write_read((apb_i2c_t *) ctx, addr, wr, nw, rd, nr);
}

static uint8_t spi_pop(apb_spi_t *spi)
{
    for (uint32_t i = 0u; i < SPI_POLLS && apb_spi_rx_level(spi) == 0u; i++)
        ;
    return (uint8_t) apb_spi_pop(spi);
}

static void spi_xfer(void *ctx, const uint8_t *tx, uint8_t *rx, size_t n, bool last)
{
    const sens_spi_apb_t *c = (const sens_spi_apb_t *) ctx;

    if (tx || !rx) {
        // one frame an entry; a capturing frame is popped before the next
        // goes in, so the receive FIFO never fills
        for (size_t i = 0u; i < n; i++) {
            uint32_t flags = (last && i == n - 1u) ? 0u : APB_SPI_HOLD;
            (void) apb_spi_tx(c->spi, c->sel, 1u, 8u, tx ? tx[i] : 0u, flags | (rx ? APB_SPI_CAPT : 0u));
            if (rx)
                rx[i] = spi_pop(c->spi);
        }
    } else {
        // receive only: entries of up to 65536 frames, popped as they come
        // (the engine waits while the receive FIFO is full)
        for (size_t done = 0u; done < n; ) {
            size_t   k     = (n - done) > 65536u ? 65536u : (n - done);
            uint32_t flags = (last && done + k == n) ? 0u : APB_SPI_HOLD;
            (void) apb_spi_rx(c->spi, c->sel, 1u, 8u, (uint32_t) k, flags);
            for (size_t i = 0u; i < k; i++)
                rx[done + i] = spi_pop(c->spi);
            done += k;
        }
    }
    if (last)
        (void) apb_spi_wait_idle(c->spi, SPI_POLLS);
}

static void spi_cs_pulse(void *ctx)
{
    const sens_spi_apb_t *c = (const sens_spi_apb_t *) ctx;

    (void) apb_spi_dummy(c->spi, c->sel, 1u, 8u, 0u);
    (void) apb_spi_wait_idle(c->spi, SPI_POLLS);
}

void sens_i2c_apb(sens_i2c_t *bus, apb_i2c_t *i2c)
{
    bus->write      = i2c_write;
    bus->write_read = i2c_write_read;
    bus->ctx        = i2c;
}

void sens_spi_apb(sens_spi_t *bus, sens_spi_apb_t *ctx)
{
    bus->xfer     = spi_xfer;
    bus->cs_pulse = spi_cs_pulse;
    bus->ctx      = ctx;
}
