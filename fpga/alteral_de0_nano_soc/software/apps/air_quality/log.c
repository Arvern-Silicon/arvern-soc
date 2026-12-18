//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      log.c  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Settings and log in the FRAM (see log.h).
//----------------------------------------------------------------------------
#include <stddef.h>
#include "log.h"
#include "sense.h"

#define MAGIC        0x31535141u        // "AQS1"
#define SLOT_SIZE    0x80u
#define REC_BASE     0x100u
#define REC_SIZE     12u
#define BURST        32u                // records read at once

_Static_assert(sizeof(settings_t) <= SLOT_SIZE, "settings fit a slot");
_Static_assert(sizeof(rec_t) == REC_SIZE, "12-byte records");

settings_t cfg;
static uint32_t cap;

static uint32_t crc32(const void *p, size_t n)
{
    const uint8_t *b = p;
    uint32_t crc = 0xFFFFFFFFu;

    while (n--) {
        crc ^= *b++;
        for (int k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1u));
    }
    return ~crc;
}

static bool slot_ok(const settings_t *s)
{
    return s->magic == MAGIC && s->crc == crc32(s, offsetof(settings_t, crc)) &&
           (s->log_min == 1u || s->log_min == 5u || s->log_min == 15u) && s->head < cap &&
           s->count <= cap;
}

static void defaults(void)
{
    cfg = (settings_t) { .magic = MAGIC, .log_min = 5u, .altitude_m = 200, .lat_x10 = 481 };
    cfg.cal = touch_cal_default;
}

bool log_init(void)
{
    settings_t s[2];

    cap = fram_ok ? (fram.size - REC_BASE) / REC_SIZE : 0u;
    defaults();
    if (!fram_ok)
        return false;
    mb85rs_read(&fram, 0u, (uint8_t *) &s[0], sizeof s[0]);
    mb85rs_read(&fram, SLOT_SIZE, (uint8_t *) &s[1], sizeof s[1]);
    const bool ok0 = slot_ok(&s[0]), ok1 = slot_ok(&s[1]);
    if (ok0 && (!ok1 || (int32_t) (s[0].seq - s[1].seq) > 0))
        cfg = s[0];
    else if (ok1)
        cfg = s[1];
    return true;
}

void log_save(void)
{
    if (!fram_ok)
        return;
    cfg.seq++;
    cfg.crc = crc32(&cfg, offsetof(settings_t, crc));
    mb85rs_write(&fram, (cfg.seq & 1u) * SLOT_SIZE, (const uint8_t *) &cfg, sizeof cfg);
}

uint32_t log_capacity(void)
{
    return cap;
}

void log_append(const rec_t *r)
{
    if (!cap)
        return;
    mb85rs_write(&fram, REC_BASE + cfg.head * REC_SIZE, (const uint8_t *) r, REC_SIZE);
    cfg.head = (cfg.head + 1u) % cap;
    if (cfg.count < cap)
        cfg.count++;
    log_save();
}

void log_clear(void)
{
    cfg.head = cfg.count = 0u;
    log_save();
}

static uint32_t index_back(uint32_t k)          // k-th newest record, 0 = newest
{
    return (cfg.head + cap - 1u - k) % cap;
}

bool log_span(uint32_t *oldest, uint32_t *newest)
{
    rec_t r;

    if (!cfg.count)
        return false;
    mb85rs_read(&fram, REC_BASE + index_back(0u) * REC_SIZE, (uint8_t *) &r, REC_SIZE);
    *newest = r.min;
    mb85rs_read(&fram, REC_BASE + index_back(cfg.count - 1u) * REC_SIZE, (uint8_t *) &r, REC_SIZE);
    *oldest = r.min;
    return true;
}

void log_walk(uint32_t since, bool (*visit)(const rec_t *r, void *arg), void *arg)
{
    static rec_t buf[BURST];

    for (uint32_t k = 0; k < cfg.count; ) {
        // a burst of consecutive records ending at the k-th newest
        const uint32_t last  = index_back(k);
        uint32_t       n     = cfg.count - k < BURST ? cfg.count - k : BURST;
        if (n > last + 1u)
            n = last + 1u;                      // not across the ring's start
        mb85rs_read(&fram, REC_BASE + (last + 1u - n) * REC_SIZE, (uint8_t *) buf, n * REC_SIZE);
        for (uint32_t i = n; i-- > 0u; k++) {
            if (buf[i].min < since || !visit(&buf[i], arg))
                return;
        }
    }
}

uint16_t gas_encode(uint32_t ohm)
{
    unsigned e = 0u;

    while (ohm >= 4096u && e < 15u) {
        ohm = (ohm + 1u) >> 1;
        e++;
    }
    return (uint16_t) ((e << 12) | (ohm > 4095u ? 4095u : ohm));
}

uint32_t gas_decode(uint16_t code)
{
    return (uint32_t) (code & 4095u) << (code >> 12);
}

bool rec_value(const rec_t *r, quantity_t q, int32_t *v)
{
    switch (q) {
    case Q_TEMP:  *v = r->t;                 return r->t != REC_T_NONE;
    case Q_RH:    *v = r->rh;                return r->rh != REC_RH_NONE;
    case Q_PRESS: *v = r->p;                 return r->p != 0u;
    default:      *v = (int32_t) gas_decode(r->gas); return r->gas != 0u;
    }
}
