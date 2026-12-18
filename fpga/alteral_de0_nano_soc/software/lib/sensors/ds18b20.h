//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      ds18b20.h
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Maxim DS18B20 temperature sensor, alone and externally powered on a 1-Wire
// bus (apb_gpio_ow).
//
//   ds18b20_init     reads the ROM (family 0x28) and sets the resolution
//   ds18b20_convert  starts a conversion (93.75 ms at 9 bits .. 750 ms at 12)
//   ds18b20_busy     a conversion is still running (one read slot)
//   ds18b20_read     the scratchpad, CRC-checked: the temperature in 1/16 C
//
// Only the basic commands are used, which the many DS18B20 clones also
// implement. The power-up value of the temperature register (+85 C) reads
// back until the first conversion ends.
//----------------------------------------------------------------------------
#ifndef DS18B20_H
#define DS18B20_H

#include <stdbool.h>
#include <stdint.h>
#include "apb_gpio_ow.h"

#define DS18B20_FAMILY      0x28u

typedef enum {
    DS18B20_OK        =  0,
    DS18B20_ERR_PARAM = -1,         // null pointer, resolution not 9-12
    DS18B20_ERR_NODEV = -2,         // no presence pulse
    DS18B20_ERR_BUS   = -3,         // DQ held low
    DS18B20_ERR_CRC   = -4,         // ROM or scratchpad CRC failed, or not a DS18B20
} ds18b20_status_t;

typedef struct {
    const apb_gpio_ow_t *bus;
    uint8_t              rom[8];
    uint8_t              bits;      // resolution, 9-12
} ds18b20_t;

ds18b20_status_t ds18b20_init(ds18b20_t *dev, const apb_gpio_ow_t *bus, unsigned bits);
ds18b20_status_t ds18b20_convert(const ds18b20_t *dev);
bool             ds18b20_busy(const ds18b20_t *dev);

// temp16: signed, 1/16 C; the bits below the resolution read 0
ds18b20_status_t ds18b20_read(const ds18b20_t *dev, int16_t *temp16);

#endif // DS18B20_H
