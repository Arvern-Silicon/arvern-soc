<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)"
            srcset="https://raw.githubusercontent.com/Arvern-Silicon/arvern/main/doc/img/aRVern_dark_title.png">
    <img src="https://raw.githubusercontent.com/Arvern-Silicon/arvern/main/doc/img/aRVern_light_title.png" alt="aRVern" width="400">
  </picture>
</p>

# aRVern on the Terasic DE0-Nano-SoC

*The aRVern RISC-V core with the Belenos graphics controller on a Terasic LT24 touch
LCD module, 42 GPIO pins on the GPIO 1 and Arduino headers, and the RISC-V debug
connector: the smallest aRVern SoC with a display.*

The board is the Terasic DE0-Nano-SoC (Intel Cyclone V SE 5CSEMA4U23C6). All the
memory is inside the FPGA: the program memory, the data SRAM and the video RAM are
block RAMs. Every peripheral except the board I/O block (`apb_led_key_sw`) comes from
[`arvern-ips`](https://github.com/Arvern-Silicon/arvern-ips) or
[`arvern-belenos`](https://github.com/Arvern-Silicon/arvern-belenos). The board's
HPS (the Arm cores, with their DDR3, Ethernet, USB and microSD) is not used. The top
level is [`rtl/verilog/arvern_fpga.v`](rtl/verilog/arvern_fpga.v); the bus system,
with the address map and the interrupt wiring, is
[`rtl/verilog/ahb_bus_system.v`](rtl/verilog/ahb_bus_system.v).

The design nearly fills the device, so the build also checks that a change to the core
or to Belenos still fits a small FPGA.

---

## The core

| Feature | This build |
|---|---|
| Base ISA | RV32E (16 registers) |
| Extensions | M (one-cycle multiplier, 33-cycle divider), Zca + Zcb + Zcmp + Zcmt, Zba + Zbb + Zbs + Zbc |
| Privilege | Machine mode only (no S/U, no PMP) |
| Counters | none (`time` comes from the ACLINT) |
| Debug | RISC-V Debug 1.0, JTAG transport (`DTM_TYPE = 0`) on GPIO 1 pins 31–40, two Sdtrig triggers |
| Branches | one bubble on a taken branch (`SINGLE_CYCLE_BRANCH = 0`) |
| Reset | synchronous (`ASYNC_RST_EN = 0`) |

The parameters are at the top of [`arvern_fpga.v`](rtl/verilog/arvern_fpga.v). The
firmware is built for the same ISA: every app's Makefile takes its `-march` from the RTL
parameters, so a core rebuilt with other extensions gets matching code.

## Clocks and reset

| Clock | Frequency | Source | Clocks |
|---|---|---|---|
| `clk_50mhz` | 50 MHz | the oscillator on `FPGA_CLK1_50`, no PLL | the whole SoC: core, buses, memories, peripherals, the LT24 bus |
| `clk_lf` | 5 MHz | `clk_50mhz` / 10 | the ACLINT's `mtime` timebase (one tick = 200 ns) |
| `jtag_tck` | up to 25 MHz | the debug adapter | the DTM's JTAG side |

The reset is `KEY0`. The build meets timing at 50 MHz.

## Memory and address map

| Base | Size | Region | Notes |
|---|---|---|---|
| `0x0200_0000` | 64 KB | ACLINT | `mtime`, `mtimecmp`, software interrupt |
| `0x0C00_0000` | 4 MB | PLIC | 49 sources, one hart, Machine context |
| `0x1004_0000` | 64 KB | APB4 peripherals | seven completers, 4 KB each (below) |
| `0x1005_0000` | 4 KB | Belenos registers | display, GPU, palette |
| `0x2000_0000` | 48 KB | Program memory | the only executable region; the program image |
| `0x8000_0000` | 48 KB | Data SRAM | data, stack, heap; not executable |
| `0x8200_0000` | 160 KB | Belenos VRAM window | two 320 × 240 frames at 8 bpp (one at 16 bpp), plus 10 KB |

The program memory is the fused SRAM controller of
[`ahb_interconnect_fused`](https://arvern-silicon.com/docs/ips/ahb_interconnect/):
the core fetches from one port and reads or writes data on the other, so a program can
read its constant tables from it.

| APB base | Completer | Board connection |
|---|---|---|
| `0x1004_0000` | board I/O (`apb_led_key_sw`) | `LED0`–`LED7`, `KEY1`, `SW0`–`SW3` |
| `0x1004_1000` | [`apb_gpio`](https://arvern-silicon.com/docs/ips/apb_gpio/), 26 pins | GPIO 1 header pins 1–28 |
| `0x1004_2000` | [`apb_gpio`](https://arvern-silicon.com/docs/ips/apb_gpio/), 16 pins | Arduino header: D0–D13, SDA, SCL |
| `0x1004_3000` | [`apb_spi`](https://arvern-silicon.com/docs/ips/apb_spi/), one lane, one chip select | the LT24's touch ADC (`ADC_DCLK`, `ADC_DIN`, `ADC_DOUT`, `ADC_CS_N`) |
| `0x1004_4000` | [`apb_gpio`](https://arvern-silicon.com/docs/ips/apb_gpio/), 2 input pins | the touch ADC's `ADC_PENIRQ_N` (pin 0) and `ADC_BUSY` (pin 1) |
| `0x1004_5000` | [`apb_i2c`](https://arvern-silicon.com/docs/ips/apb_i2c/) | Arduino header, alternate function 0 of its GPIO |
| `0x1004_6000` | [`apb_spi`](https://arvern-silicon.com/docs/ips/apb_spi/), one lane, one chip select | Arduino header, alternate function 1 of its GPIO |

[`software/bsp/de0_board.h`](software/bsp/de0_board.h) holds every base address,
size and interrupt number for the firmware.

The Arduino GPIO hands a pin to one of its two alternate functions when the firmware
sets the pin's `ALT_EN` bit, `ALT_SEL0` choosing the function. Each function reaches
fixed pins:

| Function | Signal | Pins |
|---|---|---|
| 0, I2C | `SDA` | D2 or SDA (GPIO pin 2 or 14) |
| | `SCL` | D3 or SCL (GPIO pin 3 or 15) |
| 1, SPI | `CS_N`, `MOSI`, `MISO`, `SCK` | D10, D11, D12, D13 |

The I2C lines are open drain, on whichever pair the firmware hands over (both pairs at
once make one bus). A function selected on any other pin leaves it undriven; a pin not
handed over stays a GPIO.

## Interrupts

| PLIC source | From |
|---|---|
| 1–26 | GPIO 1 header, GPIO pins 0–25 |
| 27 | `KEY1` edge |
| 28 | switch edge (`SW0`–`SW3`) |
| 29 | touch SPI |
| 30–31 | touch GPIO: `ADC_PENIRQ_N`, `ADC_BUSY` |
| 32–47 | Arduino header, GPIO pins 0–15 (41: the RTC's 1 Hz output on D9, [below](#air-quality-sensors)) |
| 48 | Arduino I2C |
| 49 | Arduino SPI |

The PLIC drives the core's machine external interrupt. Belenos has its own line: the
core's platform interrupt 16 (`mip[16]`, `mcause` 16). The ACLINT's timer and software
interrupts go to the core directly.

## Graphics and display

Belenos is built as its `classic` persona with the hardware cursor. Its GPU draws into
the VRAM (blits, fills, affine blits, gradients, lines, palette remap, mask planes), or
the CPU writes the VRAM window directly. Alpha blending, triangles and run-ahead are
off: the device has no room for them. A 16 bpp frame fills the VRAM and leaves no second
buffer.

Its display driver is the parallel DBI driver (`DIF_TYPE = 2`): it scans a frame out of
the VRAM through a 512-entry palette and sends it over the 16-bit 8080 bus of the
**Terasic LT24** module (2.4-inch 320 × 240, ILI9341 controller), which plugs directly
onto the GPIO 0 header. The module has no tearing-effect line to the FPGA.

## Touch panel

The LT24's resistive touch panel is read by an Analog Devices AD7843, a 12-bit SPI ADC
of the ADS7843 / XPT2046 family. Its serial port is on the touch `apb_spi` (mode 0, the
24-clock conversion, 1 MHz from the firmware, 2 MHz at most), and its pen interrupt
`ADC_PENIRQ_N` on the touch `apb_gpio`, which reports the pin's level and raises a
falling-edge interrupt through PLIC source 30. `ADC_BUSY` is wired to the second GPIO pin
but not needed: the conversion timing is fixed in clock periods.

The ADC library is the touch layer of the `apb_spi` driver
([`apb_spi/sw/touch`](https://github.com/Arvern-Silicon/arvern-ips/tree/main/apb_spi/sw/touch)); the
board layer, [`software/bsp/de0_touch.c`](software/bsp/de0_touch.c), samples X and Y when
the pen is down, keeps a sample only if the pen is still down once the conversions end,
and maps it to screen pixels with a three-point calibration. `tst_touch` calibrates the
panel and draws where it is touched.

## Air-quality sensors

Four breakouts on the Arduino header measure the air of a room: a Bosch **BME688**
(temperature, pressure, humidity and a gas resistance that follows volatile organic
compounds), an NXP **PCF8523** real-time clock with a backup cell, an MB85RS2MTA
**FRAM** (256 KB that keep their content without power and take any number of writes)
and a Maxim **DS18B20** temperature probe on a cable. The I2C and SPI pins are handed
to the Arduino I2C and SPI controllers ([alternate functions](#memory-and-address-map));
the `apb_gpio` driver can also run both buses in software on the same pins, and runs the
1-Wire bus
([`apb_gpio/sw`](https://github.com/Arvern-Silicon/arvern-ips/tree/main/apb_gpio/sw)).

| Arduino pin | GPIO pin | Device | Bus |
|---|---|---|---|
| D2, D3 | 2, 3 | BME688 (address 0x76), PCF8523 (0x68): `SDA`, `SCL` | I2C, 100 kHz |
| D9 | 9 | PCF8523 `INT1/CLKOUT`, 1 Hz: PLIC source 41 | interrupt |
| D10–D13 | 10–13 | FRAM `CS_N`, `SI`, `SO`, `SCK` (`WP_N`, `HOLD_N` pulled up on the breakout) | SPI, mode 0 |
| SCL | 15 | DS18B20 `DQ` | 1-Wire |

Every breakout is powered from **3.3 V** (the header's 3.3 V pin, or its IOREF pin,
which carries 3.3 V on this board): the FPGA's I/Os are not 5 V tolerant, and the
breakouts pull their lines up to their own supply. D2, D3, D9 and SCL
are open drain and need pull-ups: those of the breakouts when they have them, else
4.7 kΩ to 3.3 V (always on the DS18B20's `DQ`). The pin map follows the sensor shield
that carries the four breakouts on an Arduino proto shield: its build guide is in
[`software/apps/air_quality`](software/apps/air_quality).

The station itself is the `air_quality` app. The device drivers are in [`software/lib/sensors`](software/lib/sensors);
`tst_sensors` checks them in simulation against bench models of the four parts, and
shows the readings on the LT24 on the board.

## Board connections

| Connector | Pins | Use |
|---|---|---|
| GPIO 0 | all | the LT24 module (the 8080 data bus, `CS_N`, `RD_N`, `WR_N`, `RS`, `RESET_N`, `LCD_ON`; the touch ADC's `ADC_*` pins) |
| GPIO 1 | 1–28 | GPIO pins 0–25 (pins 11/12 are +5 V / GND) |
| GPIO 1 | 31–40 | the debug connector (below) |
| Arduino | D0–D13, SDA, SCL | GPIO pins 0–15 of the second GPIO block; the air-quality sensors on D2, D3, D9–D13 and SCL |
| `KEY0` / `KEY1` | | reset / a key for the firmware |
| `LED0`–`LED7`, `SW0`–`SW3` | | the board I/O completer |

The full pin maps, with the FPGA balls and the header orientation, are in the comments
of [`arvern_fpga.v`](rtl/verilog/arvern_fpga.v). The Terasic manuals, schematics and
the LT24 / ILI9341 documents are in [`doc/Terasic`](doc/Terasic).

## Block-RAM budget

| Memory | M10K blocks |
|---|---:|
| Belenos VRAM, 160 KB | 160 |
| Program memory, 48 KB | 48 |
| Data SRAM, 48 KB | 48 |
| Palette | 2 |
| GPU command FIFO | 1 |
| Display FIFO | 1 |
| **Total** | **260 of 270** |

The whole SoC uses 74 % of the logic (11,825 ALMs) and 8 DSP blocks.

---

## Building

Quartus Prime Lite (with Cyclone V support) on the `PATH`, or `QUARTUS_PFX` set to its
`bin/` directory with a trailing `/`:

```bash
cd synthesis/altera
./0_create_bitstream.sh demo_leds            # the SoC with an app as the program image
./1_program_fpga.sh demo_leds                # load into the FPGA (lost at power-off)
./2_generate_flash_file.sh demo_leds         # the .jic / .cdf for the configuration flash
./3_program_flash.sh demo_leds               # write the flash: the app at every power-up
```

`0_create_bitstream.sh` first builds the app's firmware and makes it the program
memory's initial content. The bitstream is written to `synthesis/altera/bitstreams/`
and the reports to `synthesis/altera/WORK/output_files/`. Leave `QUARTUS_PFX` empty
when Quartus is on the `PATH`; otherwise set it to Quartus's `bin/` directory, with a
trailing `/`. Both programming scripts use the board's USB-Blaster II:
`1_program_fpga.sh` converts the `.sof` to an `.svf` with `quartus_cpf`, then loads it
with openFPGALoader on the host, while `3_program_flash.sh` runs `quartus_pgm`, which
needs a host whose Quartus can reach the USB port. `2_generate_flash_file.sh` writes a `.cdf` beside the
`.jic`, so both can be opened in the standalone Quartus Programmer on another machine
([`DE0-Nano-SoC_howto_sof_to_jic.pdf`](doc/Terasic/DE0_NANO_SOC/DE0-Nano-SoC_howto_sof_to_jic.pdf)).

## Software

| Directory | Content |
|---|---|
| [`software/bsp`](software/bsp) | `de0_board.h` (the map above), `de0_blns.h` (the features of this Belenos instance, for the driver), the LED / key / switch driver, the touch panel (`de0_touch`) |
| [`software/lib`](software/lib) | `demo_kit` (display and input helpers), `sensors` (the air-quality sensor drivers), the SEGGER RTT library |
| [`software/apps`](software/apps) | the demos and tests below |
| [`software/tools`](software/tools) | host scripts for the demos: snapshots, video capture, profiling, performance |

The IP drivers come from `arvern-ips/<ip>/sw` and `arvern-belenos`, compiled into each
app. The `demo_*` apps are demonstrations for the board; the `tst_*` apps check a function and
report pass or fail:

| App | Content |
|---|---|
| `demo_leds` | an interrupt-driven LED demo with SEGGER RTT output |
| `demo_arvern_logo` | the aRVern logo on Belenos, one scene per controller feature |
| `demo_effects` | classic demo effects: starfield, plasma, shaded torus, volcano, sine scroller |
| `demo_raycaster` | a first-person walk through a textured maze with aRVern logos on the walls |
| `demo_text` | text drawn by the GPU: console, antialiased typography, rotated and zoomed text |
| `demo_mode7` | a Mode-7 flight over a textured ground and a full-screen rotozoomer |
| `demo_ui` | a 16 bpp user interface drawn entirely by the GPU (gradients, clipping, text) |
| `demo_water` | water ripples around the aRVern logo (the 2D wave equation at 8 bpp) |
| `demo_ogfx430` | the openGFX430 graphics demo ported to Belenos |
| `air_quality` | an office air-quality station on the sensor shield: temperature, humidity, pressure and a VOC index, a log in the FRAM, graphs, and a barometric forecast as an animated sky; touch controls |
| `tst_plic_gpio` | a PLIC and GPIO interrupt test on the GPIO 1 header |
| `tst_blns` | colour bars on the LT24, and the GPU features checked on the board: lines, the hardware cursor, mask plane and remap, the immediate source and discard, command lists and the FIFO-room calls |
| `tst_touch` | the touch panel: a three-point calibration, then a dot wherever the panel is touched (`KEY1` clears the screen) |
| `tst_sensors` | the air-quality sensors: the Arduino I2C and SPI controllers, the same buses in software, the 1-Wire bus and the four device drivers against bench models; on the board, their readings on the LT24 |
| `tst_sba_busmash` | saturates the data bus, to stress system bus access from the debugger |
| `tst_vram_starve` | measures whether CPU stores to the VRAM window can starve the GPU (a full-frame fill timed alone, against a store loop, and during a display refresh) |

A prebuilt bitstream of every `demo_*` app, with the JTAG debug transport, is attached to
every release on the [releases page](https://github.com/Arvern-Silicon/arvern-soc/releases):
`de0-nano-soc_<demo>_jtag.zip` (`leds`, `arvern_logo`, `effects`, `mode7`, `ogfx430`,
`raycaster`, `text`, `ui`, `water`), each with the `.sof` to load over JTAG and the `.jic` +
`.cdf` for the configuration flash, programmed as in [debug](https://arvern-silicon.com/docs/soc/de0_debug/).

## Simulation and lint

The simulation runs on Verilator by default (`VERILOG_SIMULATOR=iverilog` selects Icarus
Verilog; `-screen` needs Verilator and SDL2). It also needs a RISC-V GCC toolchain
(`riscv-none-elf-gcc`) for the firmware, and the `arvern`, `arvern-ips` and
`arvern-belenos` repositories checked out next to this one, as the
[repository README](https://arvern-silicon.com/docs/soc/) describes.

```bash
cd sim/rtl_sim/run
./run demo_leds -nodump            # any app with a stimulus in sim/rtl_sim/src
./run demo_mode7 -screen           # a window showing the LT24 picture
./run_lint                         # Verilator lint of the whole FPGA top
```

A memory guard kills an Icarus Verilog or Verilator simulation whose resident memory
passes `ARV_SIM_MEM_MB` megabytes (4096 by default), and the run ends with
`ERROR: simulation killed by the memory guard`: a zero-delay loop in the design would
otherwise grow the event queue until the machine runs out of memory. Raise the limit for
a run that needs more, e.g. `ARV_SIM_MEM_MB=8192 ./run <test>`.

The bench ([`bench/verilog/tb_arvern_fpga.v`](bench/verilog/tb_arvern_fpga.v)) models
the board around the FPGA, with an LT24 screen model
([`vscreen.v`](bench/verilog/vscreen.v)) and a model of its touch ADC
([`ad7843_model.v`](bench/verilog/ad7843_model.v)) and of the air-quality sensors
(`i2c_pcf8523_model.v`, `i2c_bme688_model.v`, `spi_mb85rs_model.v`, `ow_ds18b20_model.v`); each app has a stimulus file in
`sim/rtl_sim/src` that drives the bench and checks the result. [`lint/vc_static`](lint/vc_static/README.md) adds a
sign-off structural lint with Synopsys VC Static.

A simulation writes the CPU trace (`asphalt.log`) and the Belenos GPU trace
(`slipstream.log`) with the same cycle numbering; Belenos's
`sim/rtl_sim/bin/slipstream_profile.py` (in `arvern-belenos`) merges them with the
firmware ELF into a CPU and GPU profile per function, per frame and per source
line. `./run <demo> -frames A:B -collapse` traces only frames A to B of a demo and folds
its busy-wait loops.

## Debug

[`debug/README.md`](https://arvern-silicon.com/docs/soc/de0_debug/) covers how to select or rebuild a debug
transport (JTAG by default; UART, I2C or cJTAG), the adapter wiring for each, the OpenOCD
and GDB set-up, SEGGER RTT and the IDE integration. The debug link is on GPIO 1 pins
31–40.
