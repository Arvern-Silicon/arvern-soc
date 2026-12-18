//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      log.h  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Settings and the measurement log in the FRAM.
//
//   0x000  settings, slot 0     two copies, written in turn; the valid copy
//   0x080  settings, slot 1     with the higher sequence number is used
//   0x100  records, a ring of 12-byte records to the end of the FRAM
//
// Settings: magic, sequence, the log interval, units, location, the touch
// calibration, whether the RTC shows summer time, the ring's head and count;
// a CRC-32 over all of it.
//
// Record (little endian): standard-time minutes since 2000 (4 B), room
// temperature 0.01 C (int16, -32768 missing), humidity 0.01 % (0xFFFF
// missing), sea-level pressure 0.1 hPa (0 missing), gas resistance as
// m << e with m the low 12 bits and e the high 4 (0 missing).
//----------------------------------------------------------------------------
#ifndef LOG_H
#define LOG_H

#include <stdbool.h>
#include <stdint.h>
#include "de0_touch.h"

typedef struct {
    uint32_t magic, seq;
    uint8_t  log_min;               // 1, 5 or 15
    uint8_t  fahrenheit;
    uint8_t  rtc_summer;            // the RTC shows summer time
    uint8_t  have_cal;
    int16_t  altitude_m;
    int16_t  lat_x10;               // latitude, 0.1 degree, north positive
    uint32_t head, count;           // next record index, records stored
    touch_cal_t cal;
    uint32_t crc;
} settings_t;

typedef struct {
    uint32_t min;
    int16_t  t;
    uint16_t rh;
    uint16_t p;
    uint16_t gas;
} rec_t;

#define REC_T_NONE    (-32768)
#define REC_RH_NONE   0xFFFFu

typedef enum { Q_TEMP, Q_RH, Q_PRESS, Q_AIR, Q_NR } quantity_t;

extern settings_t cfg;

// Settings from the FRAM (defaults without a valid copy); false: no FRAM
bool     log_init(void);
void     log_save(void);
void     log_append(const rec_t *r);
void     log_clear(void);
uint32_t log_capacity(void);
// Newest and oldest record times; false when the log is empty
bool     log_span(uint32_t *oldest, uint32_t *newest);

uint16_t gas_encode(uint32_t ohm);
uint32_t gas_decode(uint16_t code);

// A record's value of a quantity (0.01 C, 0.01 %, 0.1 hPa, ohm for Q_AIR);
// false when missing
bool     rec_value(const rec_t *r, quantity_t q, int32_t *v);

// Visit the records from the newest back to 'since' (minutes); the visitor
// returns false to stop
void     log_walk(uint32_t since, bool (*visit)(const rec_t *r, void *arg), void *arg);

#endif // LOG_H
