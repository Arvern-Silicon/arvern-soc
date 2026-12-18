//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      ds18b20.c
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Maxim DS18B20 (see ds18b20.h; Maxim DS18B20 data sheet).
//----------------------------------------------------------------------------
#include "ds18b20.h"

#define CMD_CONVERT     0x44u
#define CMD_WRITE_SP    0x4Eu
#define CMD_READ_SP     0xBEu

#define TH_DEFAULT      0x4Bu       // alarm thresholds: unused, the factory values
#define TL_DEFAULT      0x46u

static ds18b20_status_t ow_status(apb_gpio_ow_status_t st)
{
    switch (st) {
    case APB_GPIO_OW_OK:        return DS18B20_OK;
    case APB_GPIO_OW_ERR_NODEV: return DS18B20_ERR_NODEV;
    case APB_GPIO_OW_ERR_BUS:   return DS18B20_ERR_BUS;
    case APB_GPIO_OW_ERR_CRC:   return DS18B20_ERR_CRC;
    default:                    return DS18B20_ERR_PARAM;
    }
}

ds18b20_status_t ds18b20_init(ds18b20_t *dev, const apb_gpio_ow_t *bus, unsigned bits)
{
    uint8_t          sp[4];
    ds18b20_status_t st;

    if (!dev || !bus || bits < 9u || bits > 12u)
        return DS18B20_ERR_PARAM;
    dev->bus  = bus;
    dev->bits = (uint8_t) bits;
    st = ow_status(apb_gpio_ow_read_rom(bus, dev->rom));
    if (st != DS18B20_OK)
        return st;
    if (dev->rom[0] != DS18B20_FAMILY)
        return DS18B20_ERR_CRC;
    st = ow_status(apb_gpio_ow_select(bus, 0));
    if (st != DS18B20_OK)
        return st;
    sp[0] = CMD_WRITE_SP;
    sp[1] = TH_DEFAULT;
    sp[2] = TL_DEFAULT;
    sp[3] = (uint8_t) (((bits - 9u) << 5) | 0x1Fu);
    apb_gpio_ow_write(bus, sp, sizeof sp);
    return DS18B20_OK;
}

ds18b20_status_t ds18b20_convert(const ds18b20_t *dev)
{
    static const uint8_t cmd = CMD_CONVERT;
    ds18b20_status_t     st;

    if (!dev)
        return DS18B20_ERR_PARAM;
    st = ow_status(apb_gpio_ow_select(dev->bus, 0));
    if (st == DS18B20_OK)
        apb_gpio_ow_write(dev->bus, &cmd, 1u);
    return st;
}

bool ds18b20_busy(const ds18b20_t *dev)
{
    return !apb_gpio_ow_read_bit(dev->bus);
}

ds18b20_status_t ds18b20_read(const ds18b20_t *dev, int16_t *temp16)
{
    static const uint8_t cmd = CMD_READ_SP;
    uint8_t              sp[9];
    uint8_t              any = 0u;
    ds18b20_status_t     st;
    uint16_t             raw;

    if (!dev || !temp16)
        return DS18B20_ERR_PARAM;
    st = ow_status(apb_gpio_ow_select(dev->bus, 0));
    if (st != DS18B20_OK)
        return st;
    apb_gpio_ow_write(dev->bus, &cmd, 1u);
    apb_gpio_ow_read(dev->bus, sp, sizeof sp);
    for (unsigned i = 0u; i < sizeof sp; i++)
        any |= sp[i];
    if (any == 0u || apb_gpio_ow_crc8(sp, sizeof sp) != 0u)
        return DS18B20_ERR_CRC;
    raw = (uint16_t) ((sp[1] << 8) | sp[0]);
    raw = (uint16_t) (raw & ~((1u << (12u - dev->bits)) - 1u));
    *temp16 = (int16_t) raw;
    return DS18B20_OK;
}
