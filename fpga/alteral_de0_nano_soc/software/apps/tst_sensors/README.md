# tst_sensors — air-quality sensor test

A check of the [air-quality sensors](../../../README.md#air-quality-sensors) on the
Arduino header: the Arduino I2C and SPI controllers on their alternate-function pins, the
same buses run in software by the `apb_gpio` driver, the 1-Wire bus, and the drivers of
`../../lib/sensors` for the BME688, the PCF8523 real-time clock, the MB85RS2MTA FRAM and the
DS18B20 probe. The simulation build checks them against the
bench's models of the four parts; the board build shows their readings.

## Simulation

`sim/rtl_sim/run/run tst_sensors` builds the firmware with `-DSIMULATION`; the stimulus
(`sim/rtl_sim/src/tst_sensors.v`) connects the models, with the RTC's backup cell low
and the probe at +23.5625 °C. The I2C bus runs at 400 kHz and an RTC second lasts
2 ms in the bench. Phases 1 to 4 run on the controllers; phase 7 hands the pins back to
the GPIO and runs the buses in software.

| Phase | LEDs | Stimulus | Check |
|---|---|---|---|
| 1 I2C | `0x11` | SDA held low until SCL has clocked three times | a probe of every address finds 0x68 and 0x76 only; the bus recovery frees SDA; the I2C's `DONE` interrupt through the PLIC (source 48) |
| 2 RTC | | | the oscillator-stop flag at power-up; the time set, read back, and running across midnight and 29 February; the low-cell flag; the 1 Hz CLKOUT interrupt through the PLIC, once a second |
| 3 BME688 | | | the chip and variant IDs; a forced measurement equal to Bosch's BME68x Sensor API on the same data; no gas value with the heater off |
| 4 FRAM | | | the device ID and size; a write without WREN ignored; patterns across the 64 KB boundaries and the wrap at the top; the upper quarter write-protected; sleep and wake; the SPI's `DONE` interrupt through the PLIC (source 49) |
| 5 DS18B20 | `0x15`, `0x16` | the probe at −10.125 °C, then disconnected | the ROM CRC; +23.5625 °C and −10.125 °C at 12 bits, −10.5 °C at 9 bits; no device once disconnected |
| 7 GPIO | | | in software on the same pins: a probe, the clock's time, a FRAM pattern written by the controller read back, a new one written and checked |

The LEDs then give the verdict: `0xA5` pass, `0xE0 | phase` failure in that phase (6: an
interrupt from another source). The stimulus also checks that no model saw a protocol
or timing error, the BME688's heater registers against the API, the measurement and
conversion counts, and the buses idle at the end.

The BME688 reference values come from `tools/bme68x_ref.py`, which downloads the API at
a pinned tag (checked by SHA-256), builds it on the host with the bench model's
calibration and raw data, and prints them; rerun it after a change to the model.

## Board

Wire the breakouts as in the [table](../../../README.md#air-quality-sensors), load a
bitstream, then `make run-jtag`. The board build reads the sensors through the controllers. The LT24 shows the date and time (`SET` until the clock
has been set), the BME688's temperature, humidity, pressure (Pa) and gas resistance (Ω),
the probe's temperature and the FRAM's size, once a second; a missing device reads
`NONE`, in red. The LEDs count the updates.
