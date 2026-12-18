//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      main.c  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Office air-quality station on the LT24 with touch: room temperature,
// humidity, pressure and a VOC index from the sensor shield, logged in the
// FRAM, with a barometric forecast (README.md).
//
// The RTC's 1 Hz CLKOUT paces everything: each second the time is read, a
// measurement cycle starts every SENSE_PERIOD seconds, and the averages of
// the cycles go to the log every log interval. The screen is redrawn when
// something it shows changes, every frame while the Weather tab animates;
// otherwise the core waits for an interrupt (the RTC or the touch pen).
//----------------------------------------------------------------------------
#include "de0_board.h"
#include "ahb_plic.h"
#include "arvern_irq.h"
#include "de0_touch.h"
#include "gfx.h"
#include "font.h"
#include "ui.h"
#include "ui_kit.h"
#include "log.h"

#ifdef SIMULATION
#define HOLD_MS     5000u           // the bench's taps are long on this timebase
#else
#define HOLD_MS     500u            // a held stepper repeats after this
#endif
#define REPEAT_MS   120u            // and then this often

static plic_t            plic;
static unsigned          ctx;
static volatile uint32_t ticks;     // RTC seconds
static volatile bool     pen;

static uint32_t last_log_min = 0xFFFFFFFFu;
#ifdef SIMULATION
__attribute__((used, externally_visible)) volatile uint32_t sim_press;        // the bench prints each press: x << 16 | y, bit 31 held
#endif
static int32_t  acc_t, acc_rh, acc_p, acc_gas;
static uint16_t n_t, n_rh, n_p, n_gas;

static void on_source(uint32_t src, void *arg)
{
    (void) arg;
    if (src == BOARD_PLIC_SRC_RTC_1HZ) {
        sense_rtc_irq_clear();
        ticks = ticks + 1u;
    } else if (src == BOARD_PLIC_SRC_TOUCH_PEN) {
        touch_irq_clear();
        pen = true;
    } else {
        (void) plic_disable(&plic, ctx, src);
    }
}

static void on_external(uint32_t cause)
{
    (void) cause;
    while (plic_dispatch(&plic, ctx, on_source, 0) > 0)
        ;
}

static bool irq_init(void)
{
    const plic_config_t pcfg = { .base        = BOARD_PLIC_BASE,
                                 .num_sources = BOARD_PLIC_SOURCES,
                                 .num_harts   = BOARD_PLIC_HARTS,
                                 .prio_bits   = BOARD_PLIC_PRIO_BITS,
                                 .su_mode     = BOARD_PLIC_SU_MODE };

    arv_irq_init();
    if (plic_init(&plic, &pcfg) != PLIC_OK ||
        plic_context(&plic, 0u, false, &ctx) != PLIC_OK ||
        plic_set_priority(&plic, BOARD_PLIC_SRC_RTC_1HZ, 1u) != PLIC_OK ||
        plic_enable(&plic, ctx, BOARD_PLIC_SRC_RTC_1HZ) != PLIC_OK ||
        plic_set_priority(&plic, BOARD_PLIC_SRC_TOUCH_PEN, 1u) != PLIC_OK ||
        plic_enable(&plic, ctx, BOARD_PLIC_SRC_TOUCH_PEN) != PLIC_OK ||
        plic_set_threshold(&plic, ctx, 0u) != PLIC_OK)
        return false;
    arv_irq_attach(IRQ_M_EXT, on_external);
    arv_irq_enable(IRQ_M_EXT);
    arv_irq_global_enable();
    return true;
}

//==========================================================
// TIME
//==========================================================

static void set_rtc(const date_t *t)
{
    const pcf8523_time_t p = { t->year, t->month, t->day, t->hour, t->min, t->sec, 0u };
    (void) pcf8523_set_time(&rtc, &p);
}

// Read the RTC; returns true when the minute changed
static bool read_time(void)
{
    pcf8523_time_t p;
    bool           valid = false;
    const uint32_t before = app.std_min;

    if (!rtc_ok || pcf8523_get_time(&rtc, &p, &valid) != PCF8523_OK || !valid) {
        app.clock_ok = false;
        return false;
    }
    app.local    = (date_t) { p.year, p.month, p.day, p.hour, p.min, p.sec };
    app.clock_ok = true;
    app.summer   = cfg.rtc_summer != 0u;
    app.std_min  = minutes_from_date(&app.local) - (app.summer ? 60u : 0u);

    // EU summer time: move the RTC an hour when the rule says so
    const bool summer = eu_summer(app.std_min);
    if (summer != app.summer) {
        date_t t;
        date_from_minutes(app.std_min + (summer ? 60u : 0u), &t);
        t.sec = app.local.sec;
        set_rtc(&t);
        cfg.rtc_summer = summer;
        log_save();
        app.local  = t;
        app.summer = summer;
    }
    return app.std_min != before;
}

// A time entered in the clock editor (local time): the RTC and its summer flag
static void apply_clock(void)
{
    uint32_t m = minutes_from_date(&app.local);
    const bool summer = eu_summer(m - 60u);
    cfg.rtc_summer = summer;
    log_save();
    set_rtc(&app.local);
    (void) read_time();
}

//==========================================================
// DERIVED VALUES AND LOG
//==========================================================

static void refresh(void)
{
    const int16_t t = app.have && app.r.t_ok ? app.r.t : REC_T_NONE;
    hist_refresh(&app.h, app.std_min, app.local.hour * 60u + app.local.min, t,
                 app.have && app.r.gas_ok ? app.r.gas : 0u);
    app.fc_ok = app.h.p3h_ok && app.have && app.r.p_ok;
    if (app.fc_ok) {
        const unsigned p = (app.r.p + 5u) / 10u;
        forecast(p, (int) p - app.h.p3h, app.local.month, cfg.lat_x10 >= 0, &app.fc);
    }
    app.series_stale = true;
}

static void accumulate(const reading_t *r)
{
    if (r->t_ok)   { acc_t += r->t;               n_t++;   }
    if (r->rh_ok)  { acc_rh += r->rh;             n_rh++;  }
    if (r->p_ok)   { acc_p += (int32_t) ((r->p + 5u) / 10u); n_p++; }
    if (r->gas_ok) { acc_gas += (int32_t) (r->gas / 16u); n_gas++; }
}

static void log_record(void)
{
    if (!app.clock_ok || !fram_ok || app.std_min % cfg.log_min != 0u || app.std_min == last_log_min ||
        !(n_t | n_rh | n_p | n_gas))
        return;
    const rec_t r = {
        .min = app.std_min,
        .t   = n_t ? (int16_t) (acc_t / n_t) : (int16_t) REC_T_NONE,
        .rh  = n_rh ? (uint16_t) (acc_rh / n_rh) : (uint16_t) REC_RH_NONE,
        .p   = n_p ? (uint16_t) (acc_p / n_p) : 0u,
        .gas = n_gas ? gas_encode((uint32_t) (acc_gas / n_gas) * 16u) : 0u
    };
    log_append(&r);
    last_log_min = app.std_min;
    acc_t = acc_rh = acc_p = acc_gas = 0;
    n_t = n_rh = n_p = n_gas = 0u;
}

//==========================================================
// MAIN
//==========================================================

int main(void)
{
    for (unsigned i = 0; i < 256u; i++)
        pal[i] = gfx_rgb[C_BG];
    demo_init();
    font_init();
    sky_init();                                 // uses frame 1 as scratch
    gfx_init();
    ui_init();

    const bool io = sense_init();
    log_init();
    if (cfg.have_cal)
        touch_set_cal(&cfg.cal);
    sense_set_altitude(cfg.altitude_m);
    (void) touch_init();
    if (!io || !irq_init() || !sense_rtc_irq_enable()) {
        gfx_begin();
        gfx_rect(0, 0, SCR_W, SCR_H, C_BG);
        text(SCR_W / 2, 110, "Sensor shield not found", &font_sans, C_POOR, C_BG, AL_CENTRE);
        gfx_flip();
        for (;;)
            arv_wfi();
    }
#ifdef SIMULATION
    {
        // the bench's RTC starts stopped: the time of the bench's log
        pcf8523_time_t p;
        bool valid = false;
        if (pcf8523_get_time(&rtc, &p, &valid) == PCF8523_OK && !valid) {
            const date_t t = { 2026, 12, 7, 10, 41, 50 };
            set_rtc(&t);
        }
    }
#endif
    (void) read_time();
    if (!app.clock_ok)
        app.tab = TAB_SETUP;
#ifndef SIMULATION
    if (!cfg.have_cal)
        (void) ui_calibrate();
#endif
    refresh();

    uint32_t seen = ticks, press_t = 0, repeat_t = 0;
    bool     down = false, dirty = true;

    for (;;) {
        if (ticks != seen) {
            seen = ticks;
            const bool minute = read_time();
            if (app.clock_ok)
                sense_tick(app.local.sec);
            if (minute) {
                log_record();
                if (last_log_min == app.std_min)
                    refresh();
                dirty = true;
            }
            if (app.tab == TAB_SETUP && app.editor == ED_NONE)
                dirty = true;                   // the seconds of the clock
        }
        reading_t r;
        if (sense_poll(&r)) {
            app.r    = r;
            app.have = true;
            accumulate(&r);
            if (r.p_ok)
                app.p_station = (uint32_t) ((int64_t) r.p * (1LL << 30) / sealevel_factor(cfg.altitude_m));
            if (!app.fc_ok && app.h.p3h_ok)
                refresh();
            dirty = true;
        }

        // touch: a press, then repeats while held. The pen is polled for as
        // long as it is down (a read can fail mid-touch); a pen-down edge
        // since the last read is a new press even if the release in between
        // was missed (the loop was busy). A read's own conversions toggle
        // PENIRQ_N: the edges they latch are dropped after it.
        if (pen || down || touch_pen_down()) {
            const bool fresh = pen;
            int x, y;
            const uint32_t now = ms_now();
            pen = false;
            if (touch_read(&x, &y)) {
                pen = false;
#ifdef SIMULATION
                sim_press = (down && !fresh ? 0x80000000u : 0u) | (uint32_t) x << 16 | (uint32_t) (y & 0xFFFF);
#endif
                if (!down || fresh) {
                    down    = true;
                    press_t = repeat_t = now;
                    ui_press(x, y, false);
                    dirty = true;
                } else if (now - press_t > HOLD_MS && now - repeat_t > REPEAT_MS) {
                    repeat_t = now;
                    ui_press(x, y, true);
                    dirty = true;
                }
            } else if (!touch_pen_down()) {
                down = false;
            }
        }
        if (ui_cal_request) {
            ui_cal_request = false;
            (void) ui_calibrate();
            dirty = true;
        }
        if (ui_clock_set) {
            ui_clock_set = false;
            apply_clock();
            refresh();
            dirty = true;
        }
        if (ui_altitude_changed) {
            ui_altitude_changed = false;
            sense_set_altitude(cfg.altitude_m);
            refresh();
        }

        if (ui_animated()) {
            ui_draw();
            wait_frames(1);                     // 30 frames a second
        } else if (dirty) {
            dirty = false;
            ui_draw();
#ifdef SIMULATION
            if (app.have)
                lks_led_set(&lks, 0x01u);       // the bench: a measurement is shown
#endif
        } else if (!down && !pen && !touch_pen_down()) {
            arv_wfi();
        }
    }
}
