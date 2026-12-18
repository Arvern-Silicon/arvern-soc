//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      loader.h  (Tang Console 138K boot menu)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The loader: reads an opened APP.BIN into the program memory and starts it.
//
// The image goes to the SDRAM at 0x40000000, below the menu (link.ld): the
// caller hands over a quiet board (interrupts off, audio stopped, GPU idle)
// and the loader never returns: it starts the image (stub.S), or stops on
// an error with the menu in place.
//----------------------------------------------------------------------------
#ifndef LOADER_H
#define LOADER_H

#include <stdbool.h>
#include <stdint.h>
#include "ff.h"

enum { ERR_NONE, ERR_MOUNT, ERR_NO_DIR, ERR_NO_APPS, ERR_READ, ERR_SIZE, ERR_CRC };

// Debugger view (magic 'BMNU')
typedef struct {
    uint32_t magic;
    uint32_t state;                         // 0 mount, 1 scan, 2 menu, 3 load, 4 error
    uint32_t error;                         // ERR_*
    uint32_t fresult;                       // the FatFs result of the last error
    uint32_t apps;
    uint32_t sel;
    uint32_t size;                          // the image being loaded
    uint32_t staged;                        // 0 (the image goes straight into the SDRAM)
    uint32_t crc;                           // the image's CRC-32 as read
    uint32_t crc_expected;                  // from APP.CRC
} menu_status_t;

extern menu_status_t menu;

// The progress bar: w x h pixels at 'at' in the frame (SCR_W bytes a row)
typedef struct {
    uint8_t *at;
    unsigned w, h;
    uint8_t  done, todo;                    // colours
} loader_bar_t;

// The integrity check: the image's CRC-32 (that of zlib) against APP.CRC.
// On a mismatch the loader copies 'bytes' of a message prepared in the
// other frame ('msg') onto the screen ('at') instead of starting the image.
typedef struct {
    bool           on;
    uint32_t       expected;
    const uint8_t *msg;
    uint8_t       *at;
    uint32_t       bytes;
} loader_check_t;

void loader_run(FIL *f, uint32_t size, const loader_bar_t *bar, const loader_check_t *check)
    __attribute__((noreturn));

#endif // LOADER_H
