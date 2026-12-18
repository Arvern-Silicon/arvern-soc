# sensors — air-quality sensor drivers

Drivers for the four breakouts of the [air-quality sensors](../../../README.md#air-quality-sensors).
Each takes a bound bus handle and keeps no global state; each header documents its functions.

The I2C and SPI drivers reach their bus through `sens_bus.h`: a write and a write-then-read
for I2C, a transfer that keeps or releases the chip select and a select pulse for SPI. Two
back ends fill it:

| Back end | Buses | Uses |
|---|---|---|
| `sens_bus_apb.*` | the [`apb_i2c`](https://arvern-silicon.com/docs/ips/apb_i2c/) and [`apb_spi`](https://arvern-silicon.com/docs/ips/apb_spi/) controllers, on alternate functions of the Arduino GPIO | the CPU waits only for the FIFOs; the SPI's select pulse carries 8 clocks the device ignores (the controller cannot select without clocking) |
| `sens_bus_gpio.*` | `apb_gpio_i2c` and `apb_gpio_spi` ([`apb_gpio/sw`](https://github.com/Arvern-Silicon/arvern-ips/tree/main/apb_gpio/sw)), the pins driven in software | any GPIO pins, no controller needed |

The DS18B20 driver uses `apb_gpio_ow` (1-Wire in software) directly.

| Driver | Device | Bus | Gives |
|---|---|---|---|
| `bme688.*` | Bosch BME688 | I2C, 0x76 / 0x77 | temperature (0.01 °C), pressure (Pa), humidity (0.001 %RH), gas resistance (Ω), from one forced measurement |
| `pcf8523.*` | NXP PCF8523 | I2C, 0x68 | date and time (2000–2099), whether the time is valid, the backup cell's low flag, the CLKOUT frequency, the offset |
| `mb85rs.*` | MB85RS-family FRAM | SPI | size from its ID, reads and writes at any address, block protect, sleep |
| `ds18b20.*` | Maxim DS18B20 | 1-Wire | temperature (1/16 °C) at 9–12 bits, alone on the bus |

- **BME688.** The compensation is the data sheet's integer arithmetic as Bosch's BME68x
  Sensor API computes it: the same inputs give the same outputs (`tst_sensors` checks it
  against the API). The gas resistance is the sensor's raw quantity; turning it into an
  air-quality figure is the application's work.
- **PCF8523.** `pcf8523_init` turns on the battery switch-over: from reset the device
  runs from its supply only and loses the time when the board is off. The time is
  invalid until set once (`valid` false while the oscillator-stop flag is up).
- **MB85RS.** FRAM writes need no erase and no wait; an access past the top of the array
  wraps to address 0, as the device does.
- **DS18B20.** A conversion takes 93.75 ms at 9 bits to 750 ms at 12; the application
  starts it, does other work, and reads the result when `ds18b20_busy` is false. The
  basic commands only, which DS18B20 clones implement too.

A build adds the `.c` files it uses, the back end (or both) with the drivers it needs, and
the include directories (see `../../apps/tst_sensors/Makefile`).
