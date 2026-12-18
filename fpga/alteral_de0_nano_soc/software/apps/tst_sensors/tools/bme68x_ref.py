#!/usr/bin/env python3
# ----------------------------------------------------------------------------
#          _    _           Family:    aRVern System IPs
#         / \__/ \          File:      bme68x_ref.py
#        /   /\   \         --------------------------------------------
#    ===/   /=========      Copyright: (c) 2026, aRVern-dev
#      /   / RV \   \       Contact:   arvernsilicon@gmail.com
#     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
#
# SPDX-License-Identifier: BSD-3-Clause
# Full license text is available in the LICENSE file at the repository root.
# ----------------------------------------------------------------------------
# Reference values for the BME688 checks of tst_sensors: Bosch's BME68x
# Sensor API (BSD-3-Clause), fetched at a pinned tag and checked by SHA-256,
# runs on the host against a register image built from the bench model
# (bench/verilog/i2c_bme688_model.v: its regs_init[] bytes and raw ADC
# localparams). It is configured like the firmware's bme688_init(): T x2,
# P x16, H x1, no filter, heater 320 C for 150 ms at 25 C ambient, then one
# forced measurement in integer arithmetic (BME68X_DO_NOT_USE_FPU).
#
#   tools/bme68x_ref.py [--work DIR]
#
# Prints the compensated temperature (0.01 C), pressure (Pa), humidity
# (0.001 %RH), gas resistance (ohm) and the heater registers, as the C
# defines main.c and the stimulus use. The API is never kept in the
# repository: it is downloaded into DIR (a temporary directory by default).
# ----------------------------------------------------------------------------
import argparse
import hashlib
import io
import pathlib
import re
import subprocess
import sys
import tarfile
import tempfile
import urllib.request

TAG = "v4.4.8"
URL = f"https://codeload.github.com/boschsensortec/BME68x_SensorAPI/tar.gz/refs/tags/{TAG}"
SHA256 = "af505a1021989ad619ac9a422cbb55110629fdf5625e96b89e2257d7a089d151"

HERE = pathlib.Path(__file__).resolve().parent
MODEL = HERE.parents[3] / "bench" / "verilog" / "i2c_bme688_model.v"

HARNESS = r"""
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "bme68x.h"

static uint8_t regs[256];
static const uint32_t TEMP_ADC = %(TEMP_ADC)du, PRESS_ADC = %(PRESS_ADC)du;
static const uint16_t HUM_ADC = %(HUM_ADC)du, GAS_ADC = %(GAS_ADC)du;
static const uint8_t  GAS_RANGE = %(GAS_RANGE)du;

static void reg_write(uint8_t r, uint8_t v)
{
    regs[r] = v;
    if (r == 0x74u && (v & 3u) == 1u) {         /* forced measurement: field 0 */
        bool gas = (regs[0x71] & 0x20u) != 0u;
        regs[0x1D] = 0x80u;                     /* new_data_0, gas_meas_index 0 */
        regs[0x1F] = (uint8_t) (PRESS_ADC >> 12);
        regs[0x20] = (uint8_t) (PRESS_ADC >> 4);
        regs[0x21] = (uint8_t) (PRESS_ADC << 4);
        regs[0x22] = (uint8_t) (TEMP_ADC >> 12);
        regs[0x23] = (uint8_t) (TEMP_ADC >> 4);
        regs[0x24] = (uint8_t) (TEMP_ADC << 4);
        regs[0x25] = (uint8_t) (HUM_ADC >> 8);
        regs[0x26] = (uint8_t) HUM_ADC;
        regs[0x2C] = gas ? (uint8_t) (GAS_ADC >> 2) : 0u;
        regs[0x2D] = gas ? (uint8_t) (((GAS_ADC & 3u) << 6) | 0x30u | GAS_RANGE) : 0u;
        regs[0x74] = (uint8_t) (v & ~3u);
    }
}

static BME68X_INTF_RET_TYPE rd(uint8_t r, uint8_t *d, uint32_t n, void *p)
{
    (void) p;
    for (uint32_t i = 0; i < n; i++)
        d[i] = regs[(uint8_t) (r + i)];
    return 0;
}

/* I2C writes come as reg, data[0], then (reg, data) pairs */
static BME68X_INTF_RET_TYPE wr(uint8_t r, const uint8_t *d, uint32_t n, void *p)
{
    (void) p;
    reg_write(r & 0x7Fu, d[0]);
    for (uint32_t i = 1; i + 1 < n; i += 2)
        reg_write(d[i], d[i + 1]);
    return 0;
}

static void dly(uint32_t us, void *p) { (void) us; (void) p; }

int main(void)
{
    struct bme68x_dev dev;
    struct bme68x_conf conf;
    struct bme68x_heatr_conf heatr;
    struct bme68x_data data;
    uint8_t n = 0;

%(INIT)s
    memset(&dev, 0, sizeof dev);
    dev.intf = BME68X_I2C_INTF;
    dev.read = rd;
    dev.write = wr;
    dev.delay_us = dly;
    dev.amb_temp = 25;
    if (bme68x_init(&dev) != BME68X_OK) { puts("init failed"); return 1; }
    conf.os_hum = BME68X_OS_1X;
    conf.os_temp = BME68X_OS_2X;
    conf.os_pres = BME68X_OS_16X;
    conf.filter = BME68X_FILTER_OFF;
    conf.odr = BME68X_ODR_NONE;
    heatr.enable = BME68X_ENABLE;
    heatr.heatr_temp = 320;
    heatr.heatr_dur = 150;
    if (bme68x_set_conf(&conf, &dev) != BME68X_OK ||
        bme68x_set_heatr_conf(BME68X_FORCED_MODE, &heatr, &dev) != BME68X_OK ||
        bme68x_set_op_mode(BME68X_FORCED_MODE, &dev) != BME68X_OK ||
        bme68x_get_data(BME68X_FORCED_MODE, &data, &n, &dev) != BME68X_OK || n != 1) {
        puts("measurement failed");
        return 1;
    }
    printf("#define BME_EXP_TEMP      %%d\n", data.temperature);
    printf("#define BME_EXP_PRESS     %%uu\n", (unsigned) data.pressure);
    printf("#define BME_EXP_HUM       %%uu\n", (unsigned) data.humidity);
    printf("#define BME_EXP_GAS       %%uu\n", (unsigned) data.gas_resistance);
    printf("// status 0x%%02x, res_heat_0 0x%%02x, gas_wait_0 0x%%02x\n",
           data.status, regs[0x5A], regs[0x64]);
    return 0;
}
"""


def fetch(work: pathlib.Path) -> pathlib.Path:
    blob = urllib.request.urlopen(URL, timeout=60).read()
    digest = hashlib.sha256(blob).hexdigest()
    if digest != SHA256:
        sys.exit(f"bme68x_ref: {URL}: SHA-256 {digest}, expected {SHA256}")
    with tarfile.open(fileobj=io.BytesIO(blob), mode="r:gz") as tar:
        names = [m for m in tar.getmembers()
                 if m.isfile() and pathlib.PurePosixPath(m.name).name in ("bme68x.c", "bme68x.h",
                                                                            "bme68x_defs.h")]
        if len(names) != 3:
            sys.exit("bme68x_ref: unexpected archive layout")
        for m in names:
            (work / pathlib.PurePosixPath(m.name).name).write_bytes(tar.extractfile(m).read())
    return work


def model_data() -> dict:
    text = MODEL.read_text()
    regs = re.findall(r"regs_init\[8'h([0-9A-Fa-f]{2})\]\s*=\s*8'h([0-9A-Fa-f]{2})\s*;", text)
    if not regs:
        sys.exit(f"bme68x_ref: no regs_init[] bytes in {MODEL}")
    vals = {}
    for name in ("TEMP_ADC", "PRESS_ADC", "HUM_ADC", "GAS_ADC", "GAS_RANGE"):
        m = re.search(rf"localparam\s*\[\d+:0\]\s*{name}\s*=\s*\d+'h([0-9A-Fa-f]+)\s*;", text)
        if not m:
            sys.exit(f"bme68x_ref: no localparam {name} in {MODEL}")
        vals[name] = int(m.group(1), 16)
    vals["INIT"] = "\n".join(f"    regs[0x{a}] = 0x{v};" for a, v in regs)
    return vals


def main() -> None:
    ap = argparse.ArgumentParser(description="BME688 reference values from Bosch's BME68x Sensor API")
    ap.add_argument("--work", type=pathlib.Path, help="download and build directory")
    args = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        work = args.work or pathlib.Path(tmp)
        work.mkdir(parents=True, exist_ok=True)
        fetch(work)
        (work / "ref.c").write_text(HARNESS % model_data())
        exe = work / "ref"
        subprocess.run(["cc", "-O1", "-std=c99", "-DBME68X_DO_NOT_USE_FPU", "-I", str(work),
                        str(work / "ref.c"), str(work / "bme68x.c"), "-o", str(exe)], check=True)
        sys.stdout.write(subprocess.run([str(exe)], check=True, capture_output=True,
                                        text=True).stdout)


if __name__ == "__main__":
    main()
