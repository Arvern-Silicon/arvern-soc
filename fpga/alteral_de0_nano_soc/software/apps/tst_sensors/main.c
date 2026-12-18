//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      main.c  (DE0-Nano-SoC sensor test)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The air-quality sensors on the Arduino header, wired as on the sensor shield
// of apps/air_quality: PCF8523 RTC and BME688 on I2C (D2/D3), the RTC's 1 Hz
// CLKOUT on D9 (PLIC source 41), MB85RS2MTA FRAM on SPI (D10-D13; WP_N and
// HOLD_N pulled up on the breakout), DS18B20 on 1-Wire (the SCL pin). The
// I2C and SPI pins are handed to the apb_i2c and apb_spi controllers
// (alternate functions 0 and 1 of the Arduino GPIO); the 1-Wire is bit-banged.
//
// SIMULATION (bench models, stimulus sim/rtl_sim/src/tst_sensors.v)
//   1  I2C      probe finds 0x68 and 0x76 only; bus recovery from SDA held
//               low by the stimulus (LEDs 0x11 while it waits for that); the
//               I2C's DONE interrupt through the PLIC (source 48)
//   2  RTC      OS flag set at power-up; time set, read back and advancing
//               across midnight and a leap day; battery-low flag; 1 Hz CLKOUT
//               interrupts through the PLIC
//   3  BME688   ID, calibration, one forced measurement equal to Bosch's
//               BME68x Sensor API on the same data; no gas without the heater
//   4  FRAM     RDID; a WRITE without WREN is ignored; patterns across the
//               64 KB boundaries and the roll-over at the top; block protect;
//               sleep and wake; the SPI's DONE interrupt through the PLIC
//               (source 49)
//   5  DS18B20  ROM CRC; +23.5625 C and -10.125 C at 12 bits (LEDs 0x15: the
//               stimulus changes the temperature), 9 bits; no device after the
//               stimulus disconnects it (LEDs 0x16)
//   7  GPIO     the I2C and SPI pins back under software control, bit-banged
//               (apb_gpio_i2c / _spi): probe, the RTC's time, a FRAM pattern
//               written by the controller read back, a new one written
//   VERDICT on the LEDs: 0xA5 pass, 0xE0 | phase on the first failure (6: an
//   interrupt from another source).
//
// BOARD
//   The readings on the LT24, once a second; the LEDs count the updates.
//----------------------------------------------------------------------------

#include <stdbool.h>
#include <stdint.h>
#include "de0_board.h"
#include "ahb_aclint.h"
#include "ahb_plic.h"
#include "apb_gpio.h"
#include "apb_gpio_i2c.h"
#include "apb_gpio_spi.h"
#include "apb_gpio_ow.h"
#include "apb_i2c.h"
#include "apb_spi.h"
#include "sens_bus_gpio.h"
#include "sens_bus_apb.h"
#include "arvern_irq.h"
#include "led_key_sw.h"
#include "pcf8523.h"
#include "bme688.h"
#include "mb85rs.h"
#include "ds18b20.h"
#ifndef SIMULATION
#include "demo_kit.h"
#endif

#define LED_WAIT(p)     (0x10u | (p))
#define LED_PASS        0xA5u
#define LED_FAIL(s)     (0xE0u | (s))

#define TICKS_PER_US    (BOARD_MTIME_HZ / 1000000u)

#ifdef SIMULATION
#define I2C_HZ          400000u     // bench: four times the board rate, shorter run
#define RTC_SEC_US      2000u       // bench RTC second (i2c_pcf8523_model TICK_NS)
#else
#define I2C_HZ          100000u
#define RTC_SEC_US      1000000u
#endif
#define I2C_RISE_NS     300u        // bus line rise time
#define SPI_HZ          10000000u   // FRAM up to 25 MHz (8.3 MHz from 50 MHz)

#define I2C_PINS        BOARD_ARD_I2C_PINS_D2D3
#define SPI_PINS        BOARD_ARD_SPI_PINS

static aclint_t        mt;
static apb_gpio_t      ard;
static apb_i2c_t       hw_i2c;      // the controllers
static apb_spi_t       hw_spi;
static sens_spi_apb_t  hw_spi_ctx;
static apb_gpio_i2c_t  bb_i2c;      // the same pins bit-banged
static apb_gpio_spi_t  bb_spi;
static sens_i2c_t      i2c;         // the sensor buses on the controllers
static sens_spi_t      spi;
static sens_i2c_t      bbi2c;       // and bit-banged
static sens_spi_t      bbspi;
static apb_gpio_ow_t   ow;
static pcf8523_t       rtc;
static bme688_t        bme;
static mb85rs_t        fram;
static ds18b20_t       ds;
#ifdef SIMULATION
static lks_t           lks;
#endif

static uint32_t now(void)
{
    return aclint_mtime_lo(&mt);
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

// Hand the I2C and SPI pins to the controllers (true) or back to software
static bool use_controllers(bool on)
{
    if (on)
        return apb_gpio_alt_select(&ard, I2C_PINS, BOARD_ARD_ALT_I2C) == APB_GPIO_OK &&
               apb_gpio_alt_select(&ard, SPI_PINS, BOARD_ARD_ALT_SPI) == APB_GPIO_OK;
    return apb_gpio_alt_release(&ard, I2C_PINS | SPI_PINS) == APB_GPIO_OK;
}

// Both back ends set up (the bit-banged buses first: they leave the pins
// idle), then the pins handed to the controllers
static bool buses_init(void)
{
    const apb_gpio_config_t gcfg = { .base = BOARD_GPIO_ARD_BASE, .pin_nr = BOARD_GPIO_ARD_NR,
                                     .alt_nr = 2u };
    const aclint_config_t   acfg = { .base = BOARD_ACLINT_BASE, .num_harts = 1u, .sswi = false,
                                     .mtime_hz = BOARD_MTIME_HZ };
    const apb_i2c_config_t  icfg = { .base = BOARD_ARD_I2C_BASE };
    const apb_spi_config_t  scfg = { .base = BOARD_ARD_SPI_BASE };

    if (aclint_init(&mt, &acfg) != ACLINT_OK ||
        apb_gpio_init(&ard, &gcfg) != APB_GPIO_OK ||
        apb_gpio_i2c_init(&bb_i2c, &ard, BOARD_SENS_PIN_SCL, BOARD_SENS_PIN_SDA,
                          now, BOARD_MTIME_HZ, I2C_HZ) != APB_GPIO_I2C_OK ||
        apb_gpio_spi_init(&bb_spi, &ard, BOARD_SENS_PIN_FRAM_CS, BOARD_SENS_PIN_FRAM_SCK,
                          BOARD_SENS_PIN_FRAM_MOSI, BOARD_SENS_PIN_FRAM_MISO) != APB_GPIO_SPI_OK ||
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
    sens_i2c_gpio(&bbi2c, &bb_i2c);
    sens_spi_gpio(&bbspi, &bb_spi);
    return use_controllers(true);
}

#ifdef SIMULATION
//=============================================================================
// Simulation: the checks
//=============================================================================

// Bosch BME68x Sensor API v4.4.8 on the model's calibration and raw data
// (tools/bme68x_ref.py)
#define BME_EXP_TEMP      2300
#define BME_EXP_PRESS     97993u
#define BME_EXP_HUM       44801u
#define BME_EXP_GAS       58700u

#define DS_TEMP1          0x0179    // +23.5625 C (stimulus)
#define DS_TEMP2          ((int16_t) 0xFF5E)  // -10.125 C

#define CLK_PIN           (1u << BOARD_SENS_PIN_RTC_CLK)

static plic_t            plic;
static unsigned          ctx;
static volatile uint32_t rtc_irqs;
static volatile uint32_t i2c_irqs;
static volatile uint32_t spi_irqs;
static volatile uint32_t other_irqs;

static void wait_us(uint32_t us)
{
    uint32_t t0 = now();
    while ((uint32_t) (now() - t0) < us * TICKS_PER_US)
        ;
}

// Milliseconds of the board's timebase (500 times shorter in simulation)
static void wait_ms_tb(uint32_t ms)
{
    uint32_t t0 = now();
    while ((uint32_t) (now() - t0) < ms * (BOARD_TIME_HZ / 1000u))
        ;
}

static void on_source(uint32_t src, void *arg)
{
    (void) arg;
    if (src == BOARD_PLIC_SRC_RTC_1HZ) {
        apb_gpio_irq_clear(&ard, CLK_PIN);
        rtc_irqs = rtc_irqs + 1u;
    } else if (src == BOARD_PLIC_SRC_ARD_I2C) {
        apb_i2c_irq_disable(&hw_i2c, APB_I2C_IRQ_DONE);     // DONE itself is the driver's to read
        i2c_irqs = i2c_irqs + 1u;
    } else if (src == BOARD_PLIC_SRC_ARD_SPI) {
        apb_spi_irq_disable(&hw_spi, APB_SPI_IRQ_DONE);
        spi_irqs = spi_irqs + 1u;
    } else {
        other_irqs = other_irqs + 1u;
        (void) plic_disable(&plic, ctx, src);
    }
}

static void on_external(uint32_t cause)
{
    (void) cause;
    while (plic_dispatch(&plic, ctx, on_source, 0) > 0)
        ;
}

static void fail(unsigned phase)
{
    arv_irq_global_disable();
    lks_led_set(&lks, LED_FAIL(phase));
    for (;;)
        arv_wfi();
}

static bool same_time(const pcf8523_time_t *a, const pcf8523_time_t *b)
{
    return a->year == b->year && a->month == b->month && a->day == b->day &&
           a->hour == b->hour && a->min == b->min && a->sec == b->sec && a->wday == b->wday;
}

static void phase_i2c(void)
{
    unsigned found = 0u;

    for (uint8_t a = 0x08u; a < 0x78u; a++) {
        apb_i2c_status_t st = apb_i2c_probe(&hw_i2c, a);
        bool expect = (a == PCF8523_ADDR || a == BME688_ADDR_LOW);
        if (st == APB_I2C_OK && expect)
            found++;
        else if (st != (expect ? APB_I2C_OK : APB_I2C_ERR_NACK))
            fail(1u);
    }
    if (found != 2u)
        fail(1u);

    // a target holding SDA low (the stimulus): clock it free. The pin is read
    // through the GPIO input path, which the alternate function leaves on.
    if (apb_gpio_input_enable(&ard, 1u << BOARD_SENS_PIN_SDA) != APB_GPIO_OK)
        fail(1u);
    lks_led_set(&lks, LED_WAIT(1u));
    for (uint32_t n = 0u; (apb_gpio_read(&ard) & (1u << BOARD_SENS_PIN_SDA)) != 0u; n++)
        if (n == 100000u)
            fail(1u);
    if (apb_i2c_recover(&hw_i2c) != APB_I2C_OK ||
        apb_i2c_probe(&hw_i2c, PCF8523_ADDR) != APB_I2C_OK)
        fail(1u);

    // DONE at the STOP of a probe, through the PLIC
    i2c_irqs = 0u;
    apb_i2c_irq_clear(&hw_i2c, APB_I2C_IRQ_STICKY);
    apb_i2c_irq_enable(&hw_i2c, APB_I2C_IRQ_DONE);
    if (apb_i2c_probe(&hw_i2c, BME688_ADDR_LOW) != APB_I2C_OK)
        fail(1u);
    for (uint32_t n = 0u; i2c_irqs == 0u; n++)
        if (n == 100000u)
            fail(1u);
    if (i2c_irqs != 1u)
        fail(1u);
}

// Read the time until the day changes (at most three seconds): the first
// reading of the new day must be exp
static bool next_day(pcf8523_time_t *t, const pcf8523_time_t *exp)
{
    uint32_t t0 = now();
    bool     valid;
    uint8_t  day;

    if (pcf8523_get_time(&rtc, t, &valid) != PCF8523_OK)
        return false;
    day = t->day;
    while (t->day == day) {
        if ((uint32_t) (now() - t0) > 3u * RTC_SEC_US * TICKS_PER_US ||
            pcf8523_get_time(&rtc, t, &valid) != PCF8523_OK || !valid)
            return false;
    }
    return same_time(t, exp);
}

static void phase_rtc(void)
{
    const pcf8523_time_t t1 = { 2026, 12, 5, 23, 59, 58, 6 };   // a Saturday
    const pcf8523_time_t t2 = { 2026, 12, 6, 0, 0, 0, 0 };
    const pcf8523_time_t t3 = { 2028, 2, 28, 23, 59, 59, 1 };   // a Monday, leap year
    const pcf8523_time_t t4 = { 2028, 2, 29, 0, 0, 0, 2 };
    pcf8523_time_t t;
    bool valid, low;

    if (pcf8523_init(&rtc, &i2c, true) != PCF8523_OK ||
        pcf8523_get_time(&rtc, &t, &valid) != PCF8523_OK || valid)
        fail(2u);
    if (pcf8523_set_time(&rtc, &t1) != PCF8523_OK ||
        pcf8523_get_time(&rtc, &t, &valid) != PCF8523_OK || !valid || t.sec > 59u || t.sec < 58u)
        fail(2u);
    t.sec = t1.sec;                                             // a second may have ticked
    if (!same_time(&t, &t1) || !next_day(&t, &t2))
        fail(2u);
    if (pcf8523_set_time(&rtc, &t3) != PCF8523_OK || !next_day(&t, &t4))
        fail(2u);
    if (pcf8523_battery_low(&rtc, &low) != PCF8523_OK || !low)      // the bench's cell is low
        fail(2u);

    // 1 Hz on CLKOUT: one falling edge per second
    if (pcf8523_clkout(&rtc, PCF8523_CLKOUT_1HZ) != PCF8523_OK ||
        apb_gpio_input_enable(&ard, CLK_PIN) != APB_GPIO_OK ||
        apb_gpio_irq_config(&ard, BOARD_SENS_PIN_RTC_CLK, APB_GPIO_IRQ_FALL) != APB_GPIO_OK)
        fail(2u);
    wait_us(RTC_SEC_US / 4u);
    apb_gpio_irq_clear(&ard, CLK_PIN);
    rtc_irqs = 0u;
    if (apb_gpio_irq_enable(&ard, CLK_PIN) != APB_GPIO_OK)
        fail(2u);
    wait_us(RTC_SEC_US * 3u);
    if (apb_gpio_irq_disable(&ard, CLK_PIN) != APB_GPIO_OK || rtc_irqs < 2u || rtc_irqs > 4u)
        fail(2u);
}

static void phase_bme(void)
{
    bme688_data_t d;

    if (bme688_init(&bme, &i2c, BME688_ADDR_LOW, wait_ms_tb) != BME688_OK ||
        bme688_measure(&bme, &d) != BME688_OK)
        fail(3u);
    if (d.temp != BME_EXP_TEMP || d.press != BME_EXP_PRESS || d.hum != BME_EXP_HUM ||
        d.gas != BME_EXP_GAS || !d.gas_valid || !d.heat_stab)
        fail(3u);
    if (bme688_heater(&bme, 0u, 0u, 0) != BME688_OK ||
        bme688_measure(&bme, &d) != BME688_OK || d.gas_valid || d.gas != 0u ||
        d.temp != BME_EXP_TEMP)
        fail(3u);
}

static bool fram_check(uint32_t addr, unsigned n, uint8_t seed)
{
    uint8_t w[16], r[16];

    for (unsigned i = 0u; i < n; i++)
        w[i] = (uint8_t) (seed + i * 37u);
    if (mb85rs_write(&fram, addr, w, n) != MB85RS_OK || mb85rs_read(&fram, addr, r, n) != MB85RS_OK)
        return false;
    for (unsigned i = 0u; i < n; i++)
        if (r[i] != w[i])
            return false;
    return true;
}

static void phase_fram(void)
{
    static const uint8_t wrdi = 0x04u;
    const uint8_t raw_wr[5] = { 0x02u, 0x00u, 0x01u, 0x00u, 0x5Au };   // WRITE 0x000100, 0x5A
    uint8_t b[4];

    if (mb85rs_init(&fram, &spi) != MB85RS_OK || fram.size != 262144u || fram.abytes != 3u ||
        fram.product != 0x4803u)
        fail(4u);

    // WEL clear: a WRITE is ignored
    sens_spi_xfer(&spi, &wrdi, 0, 1u, true);
    sens_spi_xfer(&spi, raw_wr, 0, sizeof raw_wr, true);
    if (mb85rs_read(&fram, 0x100u, b, 1u) != MB85RS_OK || b[0] != 0x00u)
        fail(4u);

    // the roll-over first (it writes addresses 0-3), then the boundaries
    if (!fram_check(0x3FFFCu, 8u, 0x11u))
        fail(4u);
    if (mb85rs_read(&fram, 0x00000u, b, 4u) != MB85RS_OK ||
        b[0] != (uint8_t) (0x11u + 4u * 37u) || b[3] != (uint8_t) (0x11u + 7u * 37u))
        fail(4u);
    if (!fram_check(0x00000u, 16u, 0x22u) || !fram_check(0x0FFF8u, 16u, 0x33u) ||
        !fram_check(0x1FFF8u, 16u, 0x44u) || !fram_check(0x2FFF8u, 16u, 0x55u) ||
        !fram_check(0x3FFF0u, 16u, 0x66u))
        fail(4u);

    // block protect: the upper quarter refuses writes, the rest takes them
    if (mb85rs_protect(&fram, MB85RS_PROTECT_QUARTER) != MB85RS_OK)
        fail(4u);
    b[0] = 0xC3u;
    if (mb85rs_write(&fram, 0x30000u, b, 1u) != MB85RS_OK ||
        mb85rs_read(&fram, 0x30000u, &b[1], 1u) != MB85RS_OK || b[1] == 0xC3u ||
        !fram_check(0x2FFF0u, 16u, 0x77u) ||
        mb85rs_protect(&fram, MB85RS_PROTECT_NONE) != MB85RS_OK || !fram_check(0x30000u, 4u, 0x88u))
        fail(4u);

    // sleep, then wake with a chip select and wait tREC
    mb85rs_sleep(&fram);
    mb85rs_wake(&fram);
    wait_us(400u);
    if (mb85rs_init(&fram, &spi) != MB85RS_OK || !fram_check(0x12345u, 16u, 0x99u))
        fail(4u);

    // DONE when the bus goes idle after a read, through the PLIC
    spi_irqs = 0u;
    apb_spi_irq_clear(&hw_spi, APB_SPI_IRQ_STICKY);
    apb_spi_irq_enable(&hw_spi, APB_SPI_IRQ_DONE);
    if (mb85rs_read(&fram, 0x12345u, b, 4u) != MB85RS_OK)
        fail(4u);
    for (uint32_t n = 0u; spi_irqs == 0u; n++)
        if (n == 100000u)
            fail(4u);
    if (spi_irqs != 1u)
        fail(4u);
}

// The same devices on the same pins, bit-banged
static void phase_gpio(void)
{
    pcf8523_t      rtc2;
    mb85rs_t       fram2;
    pcf8523_time_t t;
    bool           valid;
    uint8_t        r[16];

    if (!use_controllers(false) ||
        apb_gpio_i2c_probe(&bb_i2c, PCF8523_ADDR) != APB_GPIO_I2C_OK ||
        apb_gpio_i2c_probe(&bb_i2c, 0x50u) != APB_GPIO_I2C_ERR_NACK)
        fail(7u);
    if (pcf8523_init(&rtc2, &bbi2c, true) != PCF8523_OK ||
        pcf8523_get_time(&rtc2, &t, &valid) != PCF8523_OK || !valid || t.year != 2028u)
        fail(7u);
    // the last pattern of phase 4, at 0x12345 (seed 0x99)
    if (mb85rs_init(&fram2, &bbspi) != MB85RS_OK || mb85rs_read(&fram2, 0x12345u, r, 16u) != MB85RS_OK)
        fail(7u);
    for (unsigned i = 0u; i < 16u; i++)
        if (r[i] != (uint8_t) (0x99u + i * 37u))
            fail(7u);
    fram = fram2;
    if (!fram_check(0x23456u, 16u, 0xAAu))
        fail(7u);
}

static bool ds_measure(int16_t *t)
{
    if (ds18b20_convert(&ds) != DS18B20_OK)
        return false;
    for (uint32_t n = 0u; ds18b20_busy(&ds); n++)
        if (n == 20000u)
            return false;
    return ds18b20_read(&ds, t) == DS18B20_OK;
}

static void phase_ds(void)
{
    int16_t t;

    if (ds18b20_init(&ds, &ow, 12u) != DS18B20_OK || !ds_measure(&t) || t != DS_TEMP1)
        fail(5u);
    lks_led_set(&lks, LED_WAIT(5u));
    wait_us(20u);
    if (!ds_measure(&t) || t != DS_TEMP2)
        fail(5u);
    if (ds18b20_init(&ds, &ow, 9u) != DS18B20_OK || !ds_measure(&t) ||
        t != (int16_t) (DS_TEMP2 & ~7))
        fail(5u);
    lks_led_set(&lks, LED_WAIT(6u));
    wait_us(20u);
    if (ds18b20_convert(&ds) != DS18B20_ERR_NODEV)
        fail(5u);
}

int main(void)
{
    const plic_config_t pcfg = { .base        = BOARD_PLIC_BASE,
                                 .num_sources = BOARD_PLIC_SOURCES,
                                 .num_harts   = BOARD_PLIC_HARTS,
                                 .prio_bits   = BOARD_PLIC_PRIO_BITS,
                                 .su_mode     = BOARD_PLIC_SU_MODE };

    lks_init(&lks, BOARD_LKS_BASE);
    lks_led_set(&lks, 0x00u);
    arv_irq_init();
    if (!buses_init() ||
        plic_init(&plic, &pcfg) != PLIC_OK ||
        plic_context(&plic, 0u, false, &ctx) != PLIC_OK ||
        plic_set_priority(&plic, BOARD_PLIC_SRC_RTC_1HZ, 1u) != PLIC_OK ||
        plic_enable(&plic, ctx, BOARD_PLIC_SRC_RTC_1HZ) != PLIC_OK ||
        plic_set_priority(&plic, BOARD_PLIC_SRC_ARD_I2C, 1u) != PLIC_OK ||
        plic_enable(&plic, ctx, BOARD_PLIC_SRC_ARD_I2C) != PLIC_OK ||
        plic_set_priority(&plic, BOARD_PLIC_SRC_ARD_SPI, 1u) != PLIC_OK ||
        plic_enable(&plic, ctx, BOARD_PLIC_SRC_ARD_SPI) != PLIC_OK ||
        plic_set_threshold(&plic, ctx, 0u) != PLIC_OK)
        fail(1u);
    arv_irq_attach(IRQ_M_EXT, on_external);
    arv_irq_enable(IRQ_M_EXT);
    arv_irq_global_enable();

    phase_i2c();
    phase_rtc();
    phase_bme();
    phase_fram();
    phase_ds();
    phase_gpio();

    if (other_irqs != 0u)
        fail(6u);
    arv_irq_global_disable();
    lks_led_set(&lks, LED_PASS);
    for (;;)
        arv_wfi();
}

#else
//=============================================================================
// Board: the readings on the LT24
//=============================================================================

enum { C_BG, C_INK, C_BAD };

// 5 x 7 glyphs, one byte per column (bit 0 = top row)
static const struct { char c; uint8_t col[5]; } glyphs[] = {
    { '0', { 0x3E, 0x51, 0x49, 0x45, 0x3E } }, { '1', { 0x00, 0x42, 0x7F, 0x40, 0x00 } },
    { '2', { 0x42, 0x61, 0x51, 0x49, 0x46 } }, { '3', { 0x21, 0x41, 0x45, 0x4B, 0x31 } },
    { '4', { 0x18, 0x14, 0x12, 0x7F, 0x10 } }, { '5', { 0x27, 0x45, 0x45, 0x45, 0x39 } },
    { '6', { 0x3C, 0x4A, 0x49, 0x49, 0x30 } }, { '7', { 0x01, 0x71, 0x09, 0x05, 0x03 } },
    { '8', { 0x36, 0x49, 0x49, 0x49, 0x36 } }, { '9', { 0x06, 0x49, 0x49, 0x29, 0x1E } },
    { '.', { 0x00, 0x60, 0x60, 0x00, 0x00 } }, { '-', { 0x08, 0x08, 0x08, 0x08, 0x08 } },
    { ':', { 0x00, 0x36, 0x36, 0x00, 0x00 } }, { '%', { 0x23, 0x13, 0x08, 0x64, 0x62 } },
    { '/', { 0x20, 0x10, 0x08, 0x04, 0x02 } }, { 'A', { 0x7E, 0x11, 0x11, 0x11, 0x7E } },
    { 'B', { 0x7F, 0x49, 0x49, 0x49, 0x36 } }, { 'C', { 0x3E, 0x41, 0x41, 0x41, 0x22 } },
    { 'D', { 0x7F, 0x41, 0x41, 0x22, 0x1C } }, { 'E', { 0x7F, 0x49, 0x49, 0x49, 0x41 } },
    { 'F', { 0x7F, 0x09, 0x09, 0x09, 0x01 } }, { 'G', { 0x3E, 0x41, 0x49, 0x49, 0x7A } },
    { 'H', { 0x7F, 0x08, 0x08, 0x08, 0x7F } }, { 'I', { 0x00, 0x41, 0x7F, 0x41, 0x00 } },
    { 'K', { 0x7F, 0x08, 0x14, 0x22, 0x41 } }, { 'L', { 0x7F, 0x40, 0x40, 0x40, 0x40 } },
    { 'M', { 0x7F, 0x02, 0x0C, 0x02, 0x7F } }, { 'N', { 0x7F, 0x04, 0x08, 0x10, 0x7F } },
    { 'O', { 0x3E, 0x41, 0x41, 0x41, 0x3E } }, { 'P', { 0x7F, 0x09, 0x09, 0x09, 0x06 } },
    { 'R', { 0x7F, 0x09, 0x19, 0x29, 0x46 } }, { 'S', { 0x46, 0x49, 0x49, 0x49, 0x31 } },
    { 'T', { 0x01, 0x01, 0x7F, 0x01, 0x01 } }, { 'U', { 0x3F, 0x40, 0x40, 0x40, 0x3F } },
    { 'W', { 0x3F, 0x40, 0x38, 0x40, 0x3F } }, { 'Y', { 0x07, 0x08, 0x70, 0x08, 0x07 } },
};

// A string at (x, y), each font pixel a 2 x 2 fill; the line is cleared first
static void text(unsigned x, unsigned y, const char *s, uint8_t colour)
{
    fill(y * SCR_W, SCR_W, 16u, C_BG);
    for (; *s; s++, x += 12u) {
        for (unsigned g = 0u; g < sizeof glyphs / sizeof glyphs[0]; g++) {
            if (glyphs[g].c != *s)
                continue;
            for (unsigned cx = 0u; cx < 5u; cx++)
                for (unsigned cy = 0u; cy < 7u; cy++)
                    if ((glyphs[g].col[cx] >> cy) & 1u)
                        fill((y + 2u * cy) * SCR_W + x + 2u * cx, 2u, 2u, colour);
            break;
        }
    }
}

static char *put_str(char *p, const char *s)
{
    while (*s)
        *p++ = *s++;
    return p;
}

// v / 10^dec with dec decimals, signed
static char *put_fix(char *p, int32_t v, unsigned dec)
{
    char     tmp[12];
    unsigned n = 0u;
    uint32_t u = (uint32_t) (v < 0 ? -v : v);

    if (v < 0)
        *p++ = '-';
    do {
        tmp[n++] = (char) ('0' + u % 10u);
        u /= 10u;
    } while (u != 0u || n <= dec);
    while (n > 0u) {
        if (n == dec)
            *p++ = '.';
        *p++ = tmp[--n];
    }
    return p;
}

static char *put_2(char *p, unsigned v)
{
    *p++ = (char) ('0' + v / 10u);
    *p++ = (char) ('0' + v % 10u);
    return p;
}

int main(void)
{
    char     line[40], *p;
    bool     rtc_ok, bme_ok, fram_ok, ds_ok;
    uint32_t updates = 0u;

    pal[C_BG]  = 0x101820u;
    pal[C_INK] = 0xf0f0f0u;
    pal[C_BAD] = 0xff6040u;
    demo_init();
    fill(F0, SCR_W, SCR_H, C_BG);

    if (!buses_init()) {
        text(8u, 8u, "GPIO ERROR", C_BAD);
        for (;;)
            ;
    }
    rtc_ok  = pcf8523_init(&rtc, &i2c, true) == PCF8523_OK;
    bme_ok  = bme688_init(&bme, &i2c, BME688_ADDR_LOW, wait_ms) == BME688_OK;
    fram_ok = mb85rs_init(&fram, &spi) == MB85RS_OK;
    ds_ok   = ds18b20_init(&ds, &ow, 12u) == DS18B20_OK;

    p = put_str(line, "FRAM ");
    p = fram_ok ? put_str(put_fix(p, (int32_t) (fram.size / 1024u), 0u), " KB") : put_str(p, "NONE");
    *p = 0;
    text(8u, 200u, line, fram_ok ? C_INK : C_BAD);

    for (;;) {
        pcf8523_time_t t;
        bme688_data_t  d;
        int16_t        t16;
        bool           valid = false;

        if (ds_ok)
            ds_ok = ds18b20_convert(&ds) == DS18B20_OK;

        p = line;
        if (rtc_ok && pcf8523_get_time(&rtc, &t, &valid) == PCF8523_OK) {
            p = put_fix(p, t.year, 0u);
            *p++ = '-';
            p = put_2(p, t.month);
            *p++ = '-';
            p = put_2(p, t.day);
            *p++ = ' ';
            p = put_2(p, t.hour);
            *p++ = ':';
            p = put_2(p, t.min);
            *p++ = ':';
            p = put_2(p, t.sec);
            if (!valid)
                p = put_str(p, " SET");
        } else {
            p = put_str(p, "RTC NONE");
        }
        *p = 0;
        text(8u, 8u, line, rtc_ok && valid ? C_INK : C_BAD);

        if (bme_ok && bme688_measure(&bme, &d) == BME688_OK) {
            p = put_fix(put_str(line, "TEMP "), d.temp, 2u);
            *p = 0;
            text(8u, 40u, line, C_INK);
            p = put_fix(put_str(line, "HUM  "), (int32_t) (d.hum / 10u), 2u);
            *p++ = '%';
            *p = 0;
            text(8u, 72u, line, C_INK);
            p = put_fix(put_str(line, "PRES "), (int32_t) d.press, 2u);
            *p = 0;
            text(8u, 104u, line, C_INK);
            p = put_fix(put_str(line, "GAS  "), (int32_t) d.gas, 0u);
            *p = 0;
            text(8u, 136u, line, d.gas_valid && d.heat_stab ? C_INK : C_BAD);
        } else {
            text(8u, 40u, "BME688 NONE", C_BAD);
        }

        wait_ms(750u);
        if (ds_ok && !ds18b20_busy(&ds) && ds18b20_read(&ds, &t16) == DS18B20_OK) {
            p = put_fix(put_str(line, "PROBE "), (int32_t) t16 * 100 / 16, 2u);
            *p = 0;
            text(8u, 168u, line, C_INK);
        } else {
            text(8u, 168u, "PROBE NONE", C_BAD);
        }

        lks_led_set(&lks, ++updates & 0xFFu);
        wait_ms(250u);
    }
}
#endif
