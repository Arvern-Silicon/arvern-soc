//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      mb85rs.h
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// MB85RS-family SPI FRAM (RAMXEED / Fujitsu, e.g. the 256 KB MB85RS2MTA) on
// an SPI bus (sens_bus.h).
//
//   mb85rs_init     RDID: checks the manufacturer, takes the size from the
//                   density field (2^(density + 10) bytes) and the address
//                   width from the size (2 bytes up to 64 KB, else 3)
//   mb85rs_read     READ from any address, any length
//   mb85rs_write    WREN, then WRITE: FRAM needs no erase and no write wait
//   mb85rs_protect  block protect (BP1/BP0 in the status register)
//   mb85rs_sleep / mb85rs_wake   SLEEP; a chip select wakes the device,
//                   which then needs 400 us (tREC) before the next command
//
// An access running past the top of the array rolls over to address 0, as
// the device does.
//----------------------------------------------------------------------------
#ifndef MB85RS_H
#define MB85RS_H

#include <stddef.h>
#include <stdint.h>
#include "sens_bus.h"

typedef enum {
    MB85RS_OK         =  0,
    MB85RS_ERR_PARAM  = -1,         // null pointer, address beyond the array
    MB85RS_ERR_ABSENT = -2          // RDID did not return a RAMXEED / Fujitsu device
} mb85rs_status_t;

typedef enum {                      // BP1/BP0: write-protected part of the array
    MB85RS_PROTECT_NONE    = 0,
    MB85RS_PROTECT_QUARTER = 1,     // upper 1/4
    MB85RS_PROTECT_HALF    = 2,     // upper 1/2
    MB85RS_PROTECT_ALL     = 3
} mb85rs_protect_t;

typedef struct {
    const sens_spi_t     *bus;
    uint32_t              size;     // bytes
    uint8_t               abytes;   // address bytes: 2 or 3
    uint16_t              product;  // RDID product ID, first byte high
} mb85rs_t;

mb85rs_status_t mb85rs_init(mb85rs_t *dev, const sens_spi_t *bus);
mb85rs_status_t mb85rs_read(const mb85rs_t *dev, uint32_t addr, uint8_t *buf, size_t n);
mb85rs_status_t mb85rs_write(const mb85rs_t *dev, uint32_t addr, const uint8_t *buf, size_t n);
mb85rs_status_t mb85rs_protect(const mb85rs_t *dev, mb85rs_protect_t bp);
void            mb85rs_sleep(const mb85rs_t *dev);
void            mb85rs_wake(const mb85rs_t *dev);

#endif // MB85RS_H
