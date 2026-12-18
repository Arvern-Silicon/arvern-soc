# air_quality — office air-quality station

The application runs on dedicated hardware: four sensor breakouts soldered on an Arduino
proto shield, plugged into the DE0-Nano-SoC's Arduino header, with the LT24 touch display.
It shows the room temperature, the humidity, the pressure and an air (VOC) index, keeps
their history in the FRAM, and forecasts the weather from the pressure.

## Hardware

| Part | Use |
|---|---|
| Arduino Proto Shield Rev3, with its stacking sockets | carries the breakouts, face up |
| Pimoroni BME688 breakout (PIM575) | gas, humidity, pressure, temperature (I2C 0x76) |
| Adafruit PCF8523 real-time clock (3295) and a CR1220 cell | date and time, 1 Hz interrupt (I2C 0x68) |
| Adafruit SPI FRAM breakout, 256 KB (4718) | measurement log |
| DS18B20 waterproof probe | room temperature (1-Wire) |
| Two 4.7 kΩ resistors, 30 AWG insulated wire | pull-ups, underside wiring |
| A 5-pin female header | the socket for the SCD-41, wired on the shield |
| Adafruit SCD-41 (5190), optional | CO₂ (I2C 0x62), plugs into its socket; the firmware does not read it |

[`sensor_shield_layout.html`](sensor_shield_layout.html) (open it in a browser) is the
build guide: both sides of the shield to scale, every pin and wire, the assembly order,
and the GPIO map the shield gives.

The I2C and SPI pins are run by the `apb_i2c` and the second `apb_spi` controller (Arduino
GPIO alternate functions); the DS18B20 is driven in software on its pin. The sensor
drivers are those of [`../../lib/sensors`](../../lib/sensors/README.md).

## Screens

Five tabs along the bottom; the header shows the date, the time and how many days the log
holds.

| Tab | Shows |
|---|---|
| Home | room temperature with its trend over the last hour and today's range, humidity (40–60 % is the comfort range), sea-level pressure, the air index as Good / Fair / Poor |
| Weather | the 12 h forecast as an animated sky next to its words, the pressure and its change over 3 h; a storm warning when it falls by more than 2 hPa in 3 h |
| Graph | 24 hours or 7 days of one quantity (temperature, humidity, pressure, air), with the minimum, average and maximum of the span; touching the 24 h curve shows the time and value of that point |
| Air | the air index, its band on a Poor / Fair / Good scale, the gas resistance and the clean-air baseline |
| Setup | clock, log interval (1, 5 or 15 minutes), memory use, location (altitude and latitude), units (°C / °F), touch calibration |

- **Temperature** is the probe's. The BME688 warms itself and sits near the board, so its
  humidity is corrected to the probe's temperature (Magnus saturation pressure).
- **Pressure** is reduced to sea level for the altitude set in Setup (international
  standard atmosphere).
- **Air index**: VOCs lower the BME688's gas resistance, so the index is the resistance as
  a percentage of the clean-air baseline, the highest resistance of today and the three days
  before. Good from 80 %, Fair from 50 %, Poor below. It is relative to the room's own
  clean air, not an absolute concentration; the first days set the baseline.
- **Forecast**: the Zambretti forecaster, from the sea-level pressure, its 3 h trend and
  the season (from the date and the hemisphere of the latitude). It needs 3 hours of log.
- **Sky**: day, dusk (half an hour either side of sunrise and sunset) and night follow the
  sun times computed from the latitude and the date, around noon at 12:00 standard time.
- **Summer time**: the RTC shows local time and the station moves it an hour on the EU
  dates (last Sunday of March and of October, 02:00 standard time). The log keeps standard
  time.

On the first start the station asks for the touch calibration (three crosses); a clock that
was never set opens Setup.

## Measurements and log

A measurement every 10 seconds of the RTC (the probe's 12-bit conversion and a BME688
forced measurement with its heater at 320 °C for 150 ms, side by side); every log interval
their averages go to the FRAM:

| FRAM | Content |
|---|---|
| 0x000, 0x080 | settings, two copies written in turn, each with a sequence number and a CRC-32: log interval, units, location, touch calibration, summer-time state, the log's head and count |
| 0x100 – end | records of 12 bytes, a ring: standard-time minutes since 2000 (4 B), temperature in 0.01 °C, humidity in 0.01 %, sea-level pressure in 0.1 hPa, gas resistance (12-bit mantissa, 4-bit exponent) |

256 KB hold 21,824 records: about 75 days at 5 minutes.

## Build and run

```
make            # air_quality.elf / .ihex
make run        # load over the JTAG DTM (see the Makefile for UART / I2C)
make fonts      # regenerate font_data.h (needs IBM Plex Sans in ~/Library/Fonts)
```

The ROM holds 48 KB, so the build uses `-Os` with link-time optimisation, and the four fonts
(`tools/fonts2c.py`, from IBM Plex Sans) are kept compressed and unpacked into SRAM at start.
Every glyph is pushed to the GPU as immediate data.

The board-level simulation (`-DSIMULATION`) loads the FRAM model with seven days of log,
taps through every screen on the touch model, saves a panel image of each in `frame_log/`
and checks the record the firmware logs:

```
cd ../../../sim/rtl_sim/run
./run air_quality -nodump
```
