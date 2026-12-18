//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      hist.c  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// History of the log (see hist.h).
//----------------------------------------------------------------------------
#include "hist.h"

unsigned air_index(uint32_t gas, uint32_t base)
{
    if (!base)
        return 0u;
    uint64_t i = ((uint64_t) gas * 100u + base / 2u) / base;
    return i > 100u ? 100u : (unsigned) i;
}

air_band_t air_band(unsigned index)
{
    return index >= 80u ? AIR_GOOD : (index >= 50u ? AIR_FAIR : AIR_POOR);
}

//==========================================================
// SUMMARY
//==========================================================

typedef struct {
    hist_t  *h;
    uint32_t now, midnight;
    bool     rate_done, p_done;
    int16_t  t_now;
} sum_ctx_t;

static bool sum_visit(const rec_t *r, void *arg)
{
    sum_ctx_t *c = arg;
    hist_t    *h = c->h;
    int32_t    v;

    if (r->min >= c->midnight && rec_value(r, Q_TEMP, &v)) {
        if (!h->today_ok || v < h->t_min)
            h->t_min = (int16_t) v;
        if (!h->today_ok || v > h->t_max)
            h->t_max = (int16_t) v;
        h->today_ok = true;
    }
    if (!c->rate_done && r->min + 60u <= c->now) {
        c->rate_done = true;
        if (r->min + 90u > c->now && rec_value(r, Q_TEMP, &v)) {
            h->t_rate  = (int16_t) ((c->t_now - v) * 60 / (int32_t) (c->now - r->min));
            h->rate_ok = true;
        }
    }
    if (!c->p_done && r->min + 180u <= c->now) {
        c->p_done = true;
        if (r->min + 210u > c->now && rec_value(r, Q_PRESS, &v)) {
            h->p3h    = (uint16_t) v;
            h->p3h_ok = true;
        }
    }
    if (rec_value(r, Q_AIR, &v) && (uint32_t) v > h->voc_base)
        h->voc_base = (uint32_t) v;
    return true;
}

void hist_refresh(hist_t *h, uint32_t now, unsigned mid, int16_t t_now, uint32_t gas_now)
{
    sum_ctx_t c = { .h = h, .now = now, .midnight = now - mid, .t_now = t_now };

    *h = (hist_t) { .voc_base = gas_now };
    if (t_now != REC_T_NONE) {
        h->today_ok = true;
        h->t_min = h->t_max = t_now;
    }
    c.rate_done = t_now == REC_T_NONE;
    log_walk(c.midnight >= 3u * 1440u ? c.midnight - 3u * 1440u : 0u, sum_visit, &c);
}

//==========================================================
// SERIES
//==========================================================

typedef struct {
    series_t  *s;
    quantity_t q;
    uint32_t   now, span, base;
    int64_t    total;
    uint32_t   n;
    uint16_t   cnt[GRAPH_COLS];
} ser_ctx_t;

static bool ser_visit(const rec_t *r, void *arg)
{
    ser_ctx_t *c = arg;
    series_t  *s = c->s;
    int32_t    v;

    if (r->min > c->now || !rec_value(r, c->q, &v))
        return true;
    if (c->q == Q_AIR)
        v = (int32_t) air_index((uint32_t) v, c->base);
    const uint32_t age = c->now - r->min;
    const int      col = GRAPH_COLS - 1 - (int) ((uint64_t) age * GRAPH_COLS / c->span);
    if (col < 0)
        return true;
    s->v[col] += v;
    c->cnt[col]++;
    if (!c->n || v < s->min)
        s->min = v;
    if (!c->n || v > s->max)
        s->max = v;
    c->total += v;
    c->n++;
    return true;
}

void hist_series(series_t *s, quantity_t q, uint32_t now, uint32_t span, uint32_t base)
{
    static ser_ctx_t c;

    c = (ser_ctx_t) { .s = s, .q = q, .now = now, .span = span, .base = base };
    for (int i = 0; i < GRAPH_COLS; i++)
        s->v[i] = 0;
    s->min = s->max = 0;
    log_walk(now >= span ? now - span : 0u, ser_visit, &c);
    for (int i = 0; i < GRAPH_COLS; i++) {
        s->ok[i] = c.cnt[i] != 0u;
        if (s->ok[i])
            s->v[i] /= c.cnt[i];
    }
    s->any = c.n != 0u;
    s->avg = c.n ? (int32_t) (c.total / c.n) : 0;
}
