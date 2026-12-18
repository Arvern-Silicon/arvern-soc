//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      sense.c  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Sensors and measurement cycle (see sense.h).
//----------------------------------------------------------------------------
#include "sense.h"
#include "de0_board.h"
#include "ahb_aclint.h"
#include "apb_gpio.h"
#include "apb_gpio_ow.h"
#include "apb_i2c.h"
#include "apb_spi.h"
#include "sens_bus_apb.h"
#include "bme688.h"
#include "ds18b20.h"
#include "weather.h"

#ifdef SIMULATION
#define I2C_HZ          400000u     // bench: four times the board rate
#else
#define I2C_HZ          100000u
#endif
#define I2C_RISE_NS     300u
#define SPI_HZ          10000000u

pcf8523_t rtc;
mb85rs_t  fram;
bool      rtc_ok, fram_ok, bme_ok, probe_ok;

static aclint_t       mt;
static apb_gpio_t     ard;
static apb_i2c_t      hw_i2c;
static apb_spi_t      hw_spi;
static sens_spi_apb_t hw_spi_ctx;
static sens_i2c_t     i2c;
static sens_spi_t     spi;
static apb_gpio_ow_t  ow;
static bme688_t       bme;
static ds18b20_t      ds;

static bool     bme_busy, ds_busy, cycle;
static int64_t  sl_factor = 1LL << 30;
static bme688_data_t bd;
static bool     bd_ok;
static int16_t  probe_t16;
static bool     probe_new;

static uint32_t now(void)
{
    return aclint_mtime_lo(&mt);
}

void sense_wait_ms(uint32_t ms)
{
    const uint32_t t0 = now();
    while (now() - t0 < ms * (BOARD_TIME_HZ / 1000u))
        ;
}

static uint32_t irq_save(void)
{
    uint32_t s;
    __asm__ volatile ("csrrci %0, mstatus, 8" : "=r" (s));
    return s & 8u;
}

static void irq_restore(uint32_t s)
{
    if (s)
        __asm__ volatile ("csrsi mstatus, 8");
}

bool sense_init(void)
{
    const apb_gpio_config_t gcfg = { .base = BOARD_GPIO_ARD_BASE, .pin_nr = BOARD_GPIO_ARD_NR,
                                     .alt_nr = 2u };
    const aclint_config_t   acfg = { .base = BOARD_ACLINT_BASE, .num_harts = 1u, .sswi = false,
                                     .mtime_hz = BOARD_MTIME_HZ };
    const apb_i2c_config_t  icfg = { .base = BOARD_ARD_I2C_BASE };
    const apb_spi_config_t  scfg = { .base = BOARD_ARD_SPI_BASE };

    if (aclint_init(&mt, &acfg) != ACLINT_OK ||
        apb_gpio_init(&ard, &gcfg) != APB_GPIO_OK ||
        apb_gpio_ow_init(&ow, &ard, BOARD_SENS_PIN_OW, now, BOARD_MTIME_HZ,
                         irq_save, irq_restore) != APB_GPIO_OW_OK ||
        apb_i2c_init(&hw_i2c, &icfg) != APB_I2C_OK ||
        apb_i2c_set_rate(&hw_i2c, BOARD_HCLK_HZ, I2C_HZ, I2C_RISE_NS) != APB_I2C_OK ||
        apb_spi_init(&hw_spi, &scfg) != APB_SPI_OK ||
        apb_spi_set_rate(&hw_spi, BOARD_HCLK_HZ, SPI_HZ, 0u) != APB_SPI_OK ||
        apb_spi_set_cs(&hw_spi, 0u, 1u, 1u, 1u) != APB_SPI_OK)
        return false;
    apb_spi_set_mode(&hw_spi, APB_SPI_MODE_0 | APB_SPI_IDLE_LOW);
    apb_spi_enable(&hw_spi);
    hw_spi_ctx = (sens_spi_apb_t) { .spi = &hw_spi, .sel = 0u };
    sens_i2c_apb(&i2c, &hw_i2c);
    sens_spi_apb(&spi, &hw_spi_ctx);
    if (apb_gpio_alt_select(&ard, BOARD_ARD_I2C_PINS_D2D3, BOARD_ARD_ALT_I2C) != APB_GPIO_OK ||
        apb_gpio_alt_select(&ard, BOARD_ARD_SPI_PINS, BOARD_ARD_ALT_SPI) != APB_GPIO_OK)
        return false;

    (void) apb_i2c_recover(&hw_i2c);
    rtc_ok   = pcf8523_init(&rtc, &i2c, true) == PCF8523_OK &&
               pcf8523_clkout(&rtc, PCF8523_CLKOUT_1HZ) == PCF8523_OK;
    bme_ok   = bme688_init(&bme, &i2c, BME688_ADDR_LOW, sense_wait_ms) == BME688_OK;
    fram_ok  = mb85rs_init(&fram, &spi) == MB85RS_OK;
    probe_ok = ds18b20_init(&ds, &ow, 12u) == DS18B20_OK;
    return true;
}

// The 1 Hz CLKOUT on its pin, falling edge, for the caller's interrupt
// handler (BOARD_PLIC_SRC_RTC_1HZ)
bool sense_rtc_irq_enable(void)
{
    const uint32_t pin = 1u << BOARD_SENS_PIN_RTC_CLK;
    if (apb_gpio_input_enable(&ard, pin) != APB_GPIO_OK ||
        apb_gpio_irq_config(&ard, BOARD_SENS_PIN_RTC_CLK, APB_GPIO_IRQ_FALL) != APB_GPIO_OK)
        return false;
    apb_gpio_irq_clear(&ard, pin);
    return apb_gpio_irq_enable(&ard, pin) == APB_GPIO_OK;
}

void sense_rtc_irq_clear(void)
{
    apb_gpio_irq_clear(&ard, 1u << BOARD_SENS_PIN_RTC_CLK);
}

void sense_set_altitude(int altitude_m)
{
    sl_factor = sealevel_factor(altitude_m);
}

void sense_tick(unsigned sec)
{
    if (sec % SENSE_PERIOD != 0u || cycle)
        return;
    cycle = true;
    bd_ok = probe_new = false;
    if (probe_ok)
        ds_busy = ds18b20_convert(&ds) == DS18B20_OK;
    if (bme_ok)
        bme_busy = bme688_trigger(&bme) == BME688_OK;
}

// exp of a Q30 value, |x| < 1
static int64_t qexp(int64_t x)
{
    int64_t term = 1LL << 30, sum = term;
    for (int k = 1; k <= 7; k++) {
        term = ((term * x) >> 30) / k;
        sum += term;
    }
    return sum;
}

uint32_t rh_correct(uint32_t rh, int t_from, int t_to)
{
    // 17.62 (T1 / (243.12 + T1) - T2 / (243.12 + T2)), T in 0.01 C
    const int64_t a = ((int64_t) t_from << 30) / (24312 + t_from);
    const int64_t b = ((int64_t) t_to << 30) / (24312 + t_to);
    const int64_t r = ((int64_t) rh * qexp((a - b) * 1762 / 100)) >> 30;
    return r > 100000 ? 100000u : (uint32_t) r;
}

bool sense_poll(reading_t *r)
{
    if (!cycle)
        return false;
    if (bme_busy) {
        bool ready = false;
        if (bme688_ready(&bme, &ready) != BME688_OK) {
            bme_busy = false;
        } else if (ready) {
            bd_ok    = bme688_read(&bme, &bd) == BME688_OK;
            bme_busy = false;
        }
    }
    if (ds_busy && !ds18b20_busy(&ds)) {
        probe_new = ds18b20_read(&ds, &probe_t16) == DS18B20_OK;
        ds_busy   = false;
    }
    if (bme_busy || ds_busy)
        return false;
    cycle = false;

    r->probe  = probe_new;
    r->t_ok   = probe_new || bd_ok;
    r->t      = probe_new ? (int16_t) (probe_t16 * 100 / 16) : bd.temp;
    r->rh_ok  = bd_ok;
    r->rh     = bd_ok ? (uint16_t) ((probe_new ? rh_correct(bd.hum, bd.temp, r->t) : bd.hum) / 10u) : 0u;
    r->p_ok   = bd_ok;
    r->p      = bd_ok ? sealevel_pa(bd.press, sl_factor) : 0u;
    r->gas_ok = bd_ok && bd.gas_valid && bd.heat_stab;
    r->gas    = r->gas_ok ? bd.gas : 0u;
    if (bme_ok && probe_new)                    // the heater target for the room
        (void) bme688_heater(&bme, 320u, 150u, (int8_t) ((r->t + 50) / 100));
    return true;
}
