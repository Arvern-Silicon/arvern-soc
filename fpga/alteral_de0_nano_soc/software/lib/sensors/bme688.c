//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      bme688.c
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Bosch BME688 (see bme688.h; BME688 data sheet BST-BME688-DS000 rev. 1.3).
//----------------------------------------------------------------------------
#include "bme688.h"

#define REG_RES_HEAT_VAL    0x00u   // calibration block 3: 0x00..0x04
#define REG_FIELD0          0x1Du   // meas_status_0 .. gas_r_lsb: 17 bytes
#define REG_RES_HEAT0       0x5Au
#define REG_GAS_WAIT0       0x64u
#define REG_CTRL_GAS_0      0x70u
#define REG_CTRL_GAS_1      0x71u
#define REG_CTRL_HUM        0x72u
#define REG_CTRL_MEAS       0x74u
#define REG_CONFIG          0x75u
#define REG_COEFF1          0x8Au   // calibration block 1: 23 bytes
#define REG_CHIP_ID         0xD0u
#define REG_RESET           0xE0u
#define REG_COEFF2          0xE1u   // calibration block 2: 14 bytes
#define REG_VARIANT_ID      0xF0u

#define CHIP_ID             0x61u
#define VARIANT_GAS_HIGH    0x01u   // BME688
#define RESET_CMD           0xB6u
#define HEAT_OFF            0x08u   // ctrl_gas_0: heater off
#define ODR3                0x80u   // ctrl_gas_1: no standby time (odr = none)
#define RUN_GAS             0x20u   // ctrl_gas_1: run_gas, BME688 position
#define MODE_FORCED         0x01u
#define NEW_DATA            0x80u
#define GAS_VALID           0x20u
#define HEAT_STAB           0x10u

#define POLL_MAX            1000u   // 1 ms polls before giving up

static bme688_status_t wr(const bme688_t *dev, uint8_t reg, uint8_t val)
{
    uint8_t b[2] = { reg, val };
    return sens_i2c_write(dev->bus, dev->addr, b, 2u) == 0 ? BME688_OK : BME688_ERR_BUS;
}

static bme688_status_t rd(const bme688_t *dev, uint8_t reg, uint8_t *buf, size_t n)
{
    return sens_i2c_write_read(dev->bus, dev->addr, &reg, 1u, buf, n) == 0
               ? BME688_OK : BME688_ERR_BUS;
}

static inline uint16_t u16(const uint8_t *c, unsigned lsb, unsigned msb)
{
    return (uint16_t) ((c[msb] << 8) | c[lsb]);
}

// c: the three blocks back to back (0x8A..0xA0, 0xE1..0xEE, 0x00..0x04)
static void unpack(bme688_calib_t *k, const uint8_t *c)
{
    k->par_t1         = u16(c, 31, 32);
    k->par_t2         = (int16_t) u16(c, 0, 1);
    k->par_t3         = (int8_t) c[2];
    k->par_p1         = u16(c, 4, 5);
    k->par_p2         = (int16_t) u16(c, 6, 7);
    k->par_p3         = (int8_t) c[8];
    k->par_p4         = (int16_t) u16(c, 10, 11);
    k->par_p5         = (int16_t) u16(c, 12, 13);
    k->par_p7         = (int8_t) c[14];
    k->par_p6         = (int8_t) c[15];
    k->par_p8         = (int16_t) u16(c, 18, 19);
    k->par_p9         = (int16_t) u16(c, 20, 21);
    k->par_p10        = c[22];
    k->par_h2         = (uint16_t) ((c[23] << 4) | (c[24] >> 4));
    k->par_h1         = (uint16_t) ((c[25] << 4) | (c[24] & 0x0Fu));
    k->par_h3         = (int8_t) c[26];
    k->par_h4         = (int8_t) c[27];
    k->par_h5         = (int8_t) c[28];
    k->par_h6         = c[29];
    k->par_h7         = (int8_t) c[30];
    k->par_g2         = (int16_t) u16(c, 33, 34);
    k->par_g1         = (int8_t) c[35];
    k->par_g3         = (int8_t) c[36];
    k->res_heat_val   = (int8_t) c[37];
    k->res_heat_range = (uint8_t) ((c[39] & 0x30u) >> 4);
}

void bme688_compensate(const bme688_calib_t *k, uint32_t temp_adc, uint32_t press_adc,
                       uint16_t hum_adc, uint16_t gas_adc, uint8_t gas_range, bme688_data_t *d)
{
    int64_t  v1, v2, v3;
    int32_t  t_fine, p1, p2, p3, pc, ts, h1, h2, h3, h4, h5, h6, hc;
    uint32_t g1;
    int32_t  g2;

    // temperature, 0.01 C
    v1     = ((int32_t) temp_adc >> 3) - ((int32_t) k->par_t1 << 1);
    v2     = (v1 * (int32_t) k->par_t2) >> 11;
    v3     = ((v1 >> 1) * (v1 >> 1)) >> 12;
    v3     = (v3 * ((int32_t) k->par_t3 << 4)) >> 14;
    t_fine = (int32_t) (v2 + v3);
    d->temp = (int16_t) (((t_fine * 5) + 128) >> 8);

    // pressure, Pa
    p1 = (t_fine >> 1) - 64000;
    p2 = ((((p1 >> 2) * (p1 >> 2)) >> 11) * (int32_t) k->par_p6) >> 2;
    p2 = p2 + ((p1 * (int32_t) k->par_p5) * 2);
    p2 = (p2 >> 2) + ((int32_t) k->par_p4 * 65536);
    p1 = (((((p1 >> 2) * (p1 >> 2)) >> 13) * ((int32_t) k->par_p3 * 32)) >> 3) +
         (((int32_t) k->par_p2 * p1) >> 1);
    p1 = p1 >> 18;
    p1 = ((32768 + p1) * (int32_t) k->par_p1) >> 15;
    pc = 1048576 - (int32_t) press_adc;
    pc = (int32_t) ((uint32_t) (pc - (p2 >> 12)) * 3125u);
    if (pc >= 0x40000000)
        pc = (pc / p1) * 2;
    else
        pc = (pc * 2) / p1;
    p1 = ((int32_t) k->par_p9 * (int32_t) (((pc >> 3) * (pc >> 3)) >> 13)) >> 12;
    p2 = ((int32_t) (pc >> 2) * (int32_t) k->par_p8) >> 13;
    p3 = ((int32_t) (pc >> 8) * (int32_t) (pc >> 8) * (int32_t) (pc >> 8) * (int32_t) k->par_p10) >> 17;
    pc = pc + ((p1 + p2 + p3 + ((int32_t) k->par_p7 * 128)) >> 4);
    d->press = (uint32_t) pc;

    // humidity, 0.001 %RH
    ts = ((t_fine * 5) + 128) >> 8;
    h1 = (int32_t) (hum_adc - (int32_t) ((int32_t) k->par_h1 * 16)) -
         (((ts * (int32_t) k->par_h3) / 100) >> 1);
    h2 = ((int32_t) k->par_h2 *
          (((ts * (int32_t) k->par_h4) / 100) +
           (((ts * ((ts * (int32_t) k->par_h5) / 100)) >> 6) / 100) + (int32_t) (1 << 14))) >> 10;
    h3 = h1 * h2;
    h4 = (int32_t) k->par_h6 * 128;
    h4 = (h4 + ((ts * (int32_t) k->par_h7) / 100)) >> 4;
    h5 = ((h3 >> 14) * (h3 >> 14)) >> 10;
    h6 = (h4 * h5) >> 1;
    hc = (((h3 + h6) >> 10) * 1000) >> 12;
    if (hc > 100000)
        hc = 100000;
    else if (hc < 0)
        hc = 0;
    d->hum = (uint32_t) hc;

    // gas resistance, ohm (BME688 formula)
    g1 = 262144u >> gas_range;
    g2 = ((int32_t) gas_adc - 512) * 3 + 4096;
    d->gas = ((10000u * g1) / (uint32_t) g2) * 100u;
}

uint8_t bme688_res_heat(const bme688_calib_t *k, uint16_t target_c, int8_t amb_c)
{
    int32_t v1, v2, v3, v4, v5, x100;

    if (target_c > 400u)
        target_c = 400u;
    v1   = (((int32_t) amb_c * k->par_g3) / 1000) * 256;
    v2   = (k->par_g1 + 784) * (((((k->par_g2 + 154009) * (int32_t) target_c * 5) / 100) + 3276800) / 10);
    v3   = v1 + (v2 / 2);
    v4   = v3 / (k->res_heat_range + 4);
    v5   = (131 * k->res_heat_val) + 65536;
    x100 = ((v4 / v5) - 250) * 34;
    return (uint8_t) ((x100 + 50) / 100);
}

uint8_t bme688_gas_wait(uint16_t dur_ms)
{
    uint8_t factor = 0u;

    if (dur_ms >= 0xFC0u)
        return 0xFFu;
    while (dur_ms > 0x3Fu) {
        dur_ms = (uint16_t) (dur_ms / 4u);
        factor++;
    }
    return (uint8_t) (dur_ms + factor * 64u);
}

bme688_status_t bme688_init(bme688_t *dev, const sens_i2c_t *bus, uint8_t addr,
                            void (*wait_ms)(uint32_t))
{
    uint8_t c[42];
    uint8_t id;

    if (!dev || !bus || !wait_ms || (addr != BME688_ADDR_LOW && addr != BME688_ADDR_HIGH))
        return BME688_ERR_PARAM;
    dev->bus     = bus;
    dev->addr    = addr;
    dev->wait_ms = wait_ms;
    if (wr(dev, REG_RESET, RESET_CMD) != BME688_OK)
        return BME688_ERR_BUS;
    wait_ms(10u);
    if (rd(dev, REG_CHIP_ID, &id, 1u) != BME688_OK)
        return BME688_ERR_BUS;
    if (id != CHIP_ID)
        return BME688_ERR_ID;
    if (rd(dev, REG_VARIANT_ID, &id, 1u) != BME688_OK)
        return BME688_ERR_BUS;
    if (id != VARIANT_GAS_HIGH)
        return BME688_ERR_ID;
    if (rd(dev, REG_COEFF1, &c[0], 23u) != BME688_OK ||
        rd(dev, REG_COEFF2, &c[23], 14u) != BME688_OK ||
        rd(dev, REG_RES_HEAT_VAL, &c[37], 5u) != BME688_OK)
        return BME688_ERR_BUS;
    unpack(&dev->cal, c);
    if (bme688_config(dev, BME688_OS_2X, BME688_OS_16X, BME688_OS_1X, 0u) != BME688_OK)
        return BME688_ERR_BUS;
    return bme688_heater(dev, 320u, 150u, 25);
}

bme688_status_t bme688_config(bme688_t *dev, bme688_os_t os_t, bme688_os_t os_p,
                              bme688_os_t os_h, unsigned filter)
{
    if (!dev || (unsigned) os_t > 5u || (unsigned) os_p > 5u || (unsigned) os_h > 5u || filter > 7u)
        return BME688_ERR_PARAM;
    dev->ctrl_meas = (uint8_t) (((unsigned) os_t << 5) | ((unsigned) os_p << 2));
    if (wr(dev, REG_CTRL_HUM, (uint8_t) os_h) != BME688_OK ||
        wr(dev, REG_CONFIG, (uint8_t) (filter << 2)) != BME688_OK)
        return BME688_ERR_BUS;
    return wr(dev, REG_CTRL_MEAS, dev->ctrl_meas);      // sleep; ctrl_hum takes effect here
}

bme688_status_t bme688_heater(bme688_t *dev, uint16_t target_c, uint16_t dur_ms, int8_t amb_c)
{
    if (!dev)
        return BME688_ERR_PARAM;
    if (target_c == 0u) {
        if (wr(dev, REG_CTRL_GAS_0, HEAT_OFF) != BME688_OK)
            return BME688_ERR_BUS;
        return wr(dev, REG_CTRL_GAS_1, ODR3);
    }
    if (wr(dev, REG_RES_HEAT0, bme688_res_heat(&dev->cal, target_c, amb_c)) != BME688_OK ||
        wr(dev, REG_GAS_WAIT0, bme688_gas_wait(dur_ms)) != BME688_OK ||
        wr(dev, REG_CTRL_GAS_0, 0u) != BME688_OK)
        return BME688_ERR_BUS;
    return wr(dev, REG_CTRL_GAS_1, ODR3 | RUN_GAS);      // heater profile 0 (nb_conv 0)
}

bme688_status_t bme688_trigger(const bme688_t *dev)
{
    if (!dev)
        return BME688_ERR_PARAM;
    return wr(dev, REG_CTRL_MEAS, (uint8_t) (dev->ctrl_meas | MODE_FORCED));
}

bme688_status_t bme688_ready(const bme688_t *dev, bool *ready)
{
    uint8_t s;

    if (!dev || !ready)
        return BME688_ERR_PARAM;
    if (rd(dev, REG_FIELD0, &s, 1u) != BME688_OK)
        return BME688_ERR_BUS;
    *ready = (s & NEW_DATA) != 0u;
    return BME688_OK;
}

bme688_status_t bme688_read(const bme688_t *dev, bme688_data_t *d)
{
    uint8_t  f[17];
    uint32_t temp_adc, press_adc;
    uint16_t hum_adc, gas_adc;

    if (!dev || !d)
        return BME688_ERR_PARAM;
    if (rd(dev, REG_FIELD0, f, sizeof f) != BME688_OK)
        return BME688_ERR_BUS;
    press_adc = ((uint32_t) f[2] << 12) | ((uint32_t) f[3] << 4) | ((uint32_t) f[4] >> 4);
    temp_adc  = ((uint32_t) f[5] << 12) | ((uint32_t) f[6] << 4) | ((uint32_t) f[7] >> 4);
    hum_adc   = (uint16_t) ((f[8] << 8) | f[9]);
    gas_adc   = (uint16_t) ((f[15] << 2) | (f[16] >> 6));
    bme688_compensate(&dev->cal, temp_adc, press_adc, hum_adc, gas_adc, (uint8_t) (f[16] & 0x0Fu), d);
    d->gas_valid = (f[16] & GAS_VALID) != 0u;
    d->heat_stab = (f[16] & HEAT_STAB) != 0u;
    if (!d->gas_valid)
        d->gas = 0u;
    return BME688_OK;
}

bme688_status_t bme688_measure(const bme688_t *dev, bme688_data_t *d)
{
    bme688_status_t st;
    bool            ready = false;

    st = bme688_trigger(dev);
    for (unsigned i = 0u; st == BME688_OK && !ready; i++) {
        if (i == POLL_MAX)
            return BME688_ERR_TIMEOUT;
        dev->wait_ms(1u);
        st = bme688_ready(dev, &ready);
    }
    return st == BME688_OK ? bme688_read(dev, d) : st;
}
