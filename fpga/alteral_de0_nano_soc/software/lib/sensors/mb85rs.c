//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      mb85rs.c
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// MB85RS-family SPI FRAM (see mb85rs.h; MB85RS2MTA data sheet DS501-00032).
//----------------------------------------------------------------------------
#include "mb85rs.h"

#define OP_WREN     0x06u
#define OP_RDSR     0x05u
#define OP_WRSR     0x01u
#define OP_READ     0x03u
#define OP_WRITE    0x02u
#define OP_RDID     0x9Fu
#define OP_SLEEP    0xB9u

#define ID_MAKER    0x04u           // RAMXEED / Fujitsu
#define ID_CONT     0x7Fu           // continuation code

static void cmd(const mb85rs_t *dev, uint8_t op)
{
    sens_spi_xfer(dev->bus, &op, 0, 1u, true);
}

// Opcode and address; the chip select stays low unless last
static void header(const mb85rs_t *dev, uint8_t op, uint32_t addr, bool last)
{
    uint8_t h[4] = { op, (uint8_t) (addr >> 16), (uint8_t) (addr >> 8), (uint8_t) addr };

    if (dev->abytes == 2u) {
        h[1] = h[2];
        h[2] = h[3];
    }
    sens_spi_xfer(dev->bus, h, 0, 1u + dev->abytes, last);
}

mb85rs_status_t mb85rs_init(mb85rs_t *dev, const sens_spi_t *bus)
{
    static const uint8_t op = OP_RDID;
    uint8_t id[4];
    unsigned density;

    if (!dev || !bus)
        return MB85RS_ERR_PARAM;
    dev->bus = bus;
    sens_spi_xfer(bus, &op, 0, 1u, false);
    sens_spi_xfer(bus, 0, id, sizeof id, true);
    density = id[2] & 0x1Fu;
    if (id[0] != ID_MAKER || id[1] != ID_CONT || density < 1u || density > 12u)
        return MB85RS_ERR_ABSENT;
    dev->size    = 1u << (density + 10u);
    dev->abytes  = dev->size > 0x10000u ? 3u : 2u;
    dev->product = (uint16_t) ((id[2] << 8) | id[3]);
    return MB85RS_OK;
}

mb85rs_status_t mb85rs_read(const mb85rs_t *dev, uint32_t addr, uint8_t *buf, size_t n)
{
    if (!dev || (n != 0u && !buf) || addr >= dev->size)
        return MB85RS_ERR_PARAM;
    header(dev, OP_READ, addr, n == 0u);
    if (n != 0u)
        sens_spi_xfer(dev->bus, 0, buf, n, true);
    return MB85RS_OK;
}

mb85rs_status_t mb85rs_write(const mb85rs_t *dev, uint32_t addr, const uint8_t *buf, size_t n)
{
    if (!dev || (n != 0u && !buf) || addr >= dev->size)
        return MB85RS_ERR_PARAM;
    cmd(dev, OP_WREN);
    header(dev, OP_WRITE, addr, n == 0u);
    if (n != 0u)
        sens_spi_xfer(dev->bus, buf, 0, n, true);
    return MB85RS_OK;
}

mb85rs_status_t mb85rs_protect(const mb85rs_t *dev, mb85rs_protect_t bp)
{
    uint8_t w[2] = { OP_WRSR, 0u };
    uint8_t r[2] = { OP_RDSR, 0u };

    if (!dev || (unsigned) bp > 3u)
        return MB85RS_ERR_PARAM;
    sens_spi_xfer(dev->bus, r, r, 2u, true);
    w[1] = (uint8_t) ((r[1] & 0xF0u) | ((unsigned) bp << 2));
    cmd(dev, OP_WREN);
    sens_spi_xfer(dev->bus, w, 0, 2u, true);
    return MB85RS_OK;
}

void mb85rs_sleep(const mb85rs_t *dev)
{
    cmd(dev, OP_SLEEP);
}

void mb85rs_wake(const mb85rs_t *dev)
{
    sens_spi_cs_pulse(dev->bus);
}
