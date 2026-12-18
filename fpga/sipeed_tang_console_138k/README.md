<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)"
            srcset="https://raw.githubusercontent.com/Arvern-Silicon/arvern/main/doc/img/aRVern_dark_title.png">
    <img src="https://raw.githubusercontent.com/Arvern-Silicon/arvern/main/doc/img/aRVern_light_title.png" alt="aRVern" width="400">
  </picture>
</p>

# aRVern on the Sipeed Tang Console 138K

*A small game console built around the aRVern RISC-V core: the Belenos graphics
controller on an LCD panel or an HDMI monitor, stereo audio, two USB ports for a
keyboard, a mouse or a gamepad, a microSD card, and a boot menu that starts the
programs on the card.*

The board is the Sipeed Tang Console 138K (a Tang Mega 138K SoM, Gowin
GW5AST-LV138PG484A), with the Sipeed SDRAM module on its SDRAM0 header. Programs
run from that SDRAM, behind a 32 KB instruction cache and a 32 KB data cache. The boot
loader's program memory, a scratch SRAM and the video RAM are block RAMs. Every
peripheral except the board I/O block (`apb_board_io`) comes from [`arvern-ips`](https://github.com/Arvern-Silicon/arvern-ips) or
[`arvern-belenos`](https://github.com/Arvern-Silicon/arvern-belenos). The top level is
[`rtl/verilog/arvern_fpga.v`](rtl/verilog/arvern_fpga.v); the bus system, with the
address map and the interrupt wiring, is
[`rtl/verilog/ahb_bus_system.v`](rtl/verilog/ahb_bus_system.v).

![The Tang Console 138K SoC](doc/img/tang_soc.drawio.svg)

New to the board? [The first 30 minutes](https://arvern-silicon.com/docs/soc/tang_start/)
goes from the prebuilt bitstream and microSD card to a game on the screen, then to a
breakpoint in your own firmware.

---

## The core

| Feature | This build |
|---|---|
| Base ISA | RV32E (16 registers) |
| Extensions | M (one-cycle multiplier, 33-cycle divider), Zca + Zcb, Zba + Zbb + Zbs + Zbc |
| Privilege | Machine mode only (no S/U, no PMP) |
| Counters | none (`time` comes from the ACLINT) |
| Debug | RISC-V Debug 1.0, JTAG transport (`DTM_TYPE = 0`) on the SDRAM1 header J10 |
| Branches | one bubble on a taken branch (`SINGLE_CYCLE_BRANCH = 0`) |
| Reset | synchronous (`ASYNC_RST_EN = 0`) |

The parameters are at the top of [`arvern_fpga.v`](rtl/verilog/arvern_fpga.v). The
firmware is built for the same ISA: every app's Makefile takes its `-march` from the RTL
parameters, so a core rebuilt with other extensions gets matching code.

## Clocks and reset

| Clock | Frequency | Source | Clocks |
|---|---|---|---|
| `clk_sys` | 33.854 MHz | PLL from the 50 MHz oscillator | the whole SoC: core, buses, memories, peripherals |
| `clk_lf` | 5.642 MHz | `clk_sys` / 6 | the ACLINT's `mtime` timebase (one tick = 177 ns) |
| `clk_ser` | 135.16 MHz | PLL (HDMI build only) | the TMDS serialisers |
| `clk_pix` | 27.03 MHz | `clk_ser` / 5 (HDMI build only) | Belenos's HDMI pixel side |
| `clk_pix` | 11.285 MHz | second output of the system PLL (LCD build only) | Belenos's panel timing |

The LCD build's separate pixel clock is the default (`BOARD_LCD_PCLK_SEP = 1`); with 0,
Belenos derives the panel timing from `clk_sys`. The
reset combines `KEY0` and the PLL lock. The board's mode button reloads the FPGA from
its configuration flash, which brings the boot menu back from any program.

## Memory and address map

| Base | Size | Region | Notes |
|---|---|---|---|
| `0x0200_0000` | 64 KB | ACLINT | `mtime`, `mtimecmp`, software interrupt |
| `0x0C00_0000` | 4 MB | PLIC | 31 sources, one hart, Machine context |
| `0x1004_0000` | 64 KB | APB4 peripherals | eight completers, 4 KB each (below) |
| `0x1005_0000` | 4 KB | Belenos registers | display, GPU, palette |
| `0x2000_0000` | 32 KB | Program memory | executable; the boot loader (or a test) |
| `0x4000_0000` | 32 MB | SDRAM, cached | executable; code, data and heap of the programs the menu loads; the boot menu in the last megabyte |
| `0x5000_0000` | 32 MB | SDRAM, uncached alias | the same memory, bypassing the caches |
| `0x8000_0000` | 32 KB | Scratch SRAM | stacks, the boot loader's and the boot menu's data; not executable |
| `0x8200_0000` | 272 KB | Belenos VRAM window | two 480 × 272 frames at 8 bpp, plus 17 KB |

The program memory is the fused SRAM controller of
[`ahb_interconnect_fused`](https://arvern-silicon.com/docs/ips/ahb_interconnect/):
the core fetches from one port and reads or writes data on the other, so a program can
read its constant tables. Its
data port is registered (`PMEM_B_APH_REG`), which keeps the memory banks' select off the
core's data-address path. A data access to the program memory therefore takes one wait
state, or two when it coincides with an instruction fetch. Instruction fetches are
unaffected.

| APB base | Completer | Board connection |
|---|---|---|
| `0x1004_0000` | [`apb_board_io`](rtl/verilog/apb_board_io.v) | the SoM LEDs, `KEY1`, the sound output select (`AUDIO_OUT`; the amplifier is enabled for the speaker only), the microSD card detect, a TTY register for the simulation |
| `0x1004_1000` | [`apb_gpio`](https://arvern-silicon.com/docs/ips/apb_gpio/), 16 pins | PMOD0 (pins 0–7) and PMOD1 (pins 8–15) |
| `0x1004_2000` | [`apb_i2s`](https://arvern-silicon.com/docs/ips/apb_i2s/) | one stream to the selected output: HDMI audio (Belenos), the onboard MAX98357A amplifier or a Pmod I2S2 on PMOD1 (selected at reset: HDMI in the HDMI build, the Pmod in the LCD build) |
| `0x1004_3000` | [`apb_usb_host`](https://arvern-silicon.com/docs/ips/apb_usb_host/) | USB-A J15 |
| `0x1004_4000` | [`apb_usb_host`](https://arvern-silicon.com/docs/ips/apb_usb_host/) | USB-A J16 |
| `0x1004_5000` | [`apb_spi`](https://arvern-silicon.com/docs/ips/apb_spi/) | the microSD slot J22, in SPI mode |
| `0x1004_6000` | [`arv_icache`](https://arvern-silicon.com/docs/ips/arv_cache/) registers | the instruction cache of the SDRAM |
| `0x1004_7000` | [`arv_dcache`](https://arvern-silicon.com/docs/ips/arv_cache/) registers | the data cache of the SDRAM |

[`software/bsp/tang_board.h`](software/bsp/tang_board.h) holds every base address,
size and interrupt number for the firmware.

### The SDRAM and its caches

The SDRAM is the Sipeed SDRAM module on the SDRAM0 header (J9): two W9825G6KH-6
(32 MB each, x16) on one bus, behind
[`arv_sdram_controller`](https://arvern-silicon.com/docs/ips/arv_sdram_controller/)
([`rtl/verilog/sdram_mem_system.v`](rtl/verilog/sdram_mem_system.v)):

- **Clock.** The memory clock is `clk_sys` (`CLK_RATIO = 1`). `SDRAM_CLK` is a
  second output of the system PLL, `clk_sys` delayed by `SDRAM_CLK_PE` VCO periods
  (1.231 ns each; 20, i.e. 24.6 ns), driven through an ODDR to match the command pins'
  I/O registers. One phase serves both directions: a later clock gives the commands and
  the write data more setup at the device and moves the read data later. CAS latency 2;
  the read data is captured three `clk_sys` edges after the READ (`RD_LAT = 3`);
  `T_RDWR = 5`. On the board the reads work from PE 16 to 23.9 with `RD_LAT = 3`, and
  a write loses its second beat below PE 9.5 when all 16 DQ lines fall between its
  beats: PE 20 is the middle of that range. The pins' flops sit in the I/O cells
  (`synthesis.tcl`) and their input and output delays are constrained against the
  SDRAM clock (`design.sdc`, with a multicycle path on the read capture), so the place
  and route checks the capture window. The timing parameters are the datasheet's values
  converted to cycles of the 29.54 ns clock; they are set, with the capture-window
  derivation, in [`sdram_mem_system.v`](rtl/verilog/sdram_mem_system.v).
- **One chip.** The module has one chip-select pin: the second chip's CS is its
  inverse (a 74LVC1G04), and CKE is tied high. The controller initialises and
  refreshes its chips with one command, every CS low, so only the first chip can be
  used (`SDRAM_NR_CS = 1`, 32 MB). The CS pin is then held low, so the second chip
  never sees a command: the controller raises its CS between commands, and the
  inverted CS would reach the second chip a gate delay after the command lines
  change. `SDRAM_NR_CS = 2` is for a module with two CS pins.
- **Caches.** [`arv_icache` and `arv_dcache`](https://arvern-silicon.com/docs/ips/arv_cache/),
  32 KB each, two ways, 8-word lines, the D-cache write-through with a 4-entry write
  buffer; HADDR bit 28 is the uncached alias. They are disabled at reset;
  every program's `startup.S` enables both (`CTRL.EN`). FENCE.I acts on both caches
  through the core's cache sideband (`CACHE_IF_EN = 1`), and the debugger's stores to
  the SDRAM (system bus access) invalidate the I-cache lines they touch.
  `SDRAM_CACHE_EN = 0` replaces them with two uncached AHB ports.
- **Fetch path.** The fused interconnect's executable side is the program memory
  only: fetches from the SDRAM are split off in front of it
  (`ahb_x_split`, [ahb_interconnect](https://arvern-silicon.com/docs/ips/ahb_interconnect/#executable-manager-split)); a fetch from the
  program memory right after one from the SDRAM takes one wait state.
- **Resets.** The controller and the caches' memory-port state are reset by the
  power-on reset only (`KEY0` and the PLL lock), so the debugger's `ndmreset` preserves
  the SDRAM's contents and state.

## Interrupts

| PLIC source | From |
|---|---|
| 1–16 | PMOD GPIO pins 0–15 |
| 17 | I2S controller |
| 18 | SPI controller (microSD) |
| 27 | `KEY1` edge |
| 28 | switch edge (never fires: this board has no switches) |
| 29 | USB host J15 |
| 30 | USB host J16 |

The PLIC drives the core's machine external interrupt. Belenos has its own line: the
core's platform interrupt 16 (`mip[16]`, `mcause` 16). The ACLINT's timer and software
interrupts go to the core directly.

## Graphics and display

Belenos is built as its `classic` persona with the hardware cursor. Its GPU draws into
the VRAM (blits, fills, affine blits, gradients, lines), or the CPU writes the VRAM
window directly. Its display driver scans a frame out of the
VRAM through a 512-entry palette and three 1024-pixel line buffers (bilinear scaling).
A bitstream drives one of two displays, chosen at build time:

| Build | Display | Picture |
|---|---|---|
| LCD | Sipeed 4.3-inch 480 × 272 RGB panel, 40-pin connector | native, 60 Hz |
| HDMI | a TV or monitor on J13, 720 × 480 at 60 Hz (CTA-861 VIC 3, 16:9) | 480 × 272 scaled up |

The same firmware runs on both: it asks Belenos which driver it has.

## Block-RAM budget

| Memory | Block RAMs |
|---|---:|
| Belenos VRAM, 272 KB | 137 |
| Program memory, 32 KB | 16 |
| Scratch SRAM, 32 KB | 16 |
| I-cache and D-cache, 32 KB each (data and tags) | 36 (18 each) |
| Display line buffers | 6 |
| Palette | 1 |

The peripherals' FIFOs and buffers are registers.

---

## Building

```bash
cd synthesis/gowin
./0_create_bitstream.sh boot_loader          # HDMI build of the boot loader (the default)
./0_create_bitstream.sh tst_blns lcd         # an app of the program memory, LCD build
./0_create_bitstream.sh --recipe boot_loader # search for a configuration again (see below)
./1_program_fpga.sh boot_loader_hdmi         # load into the FPGA (lost at power-off)
./2_program_flash.sh boot_loader_hdmi        # write the flash: the menu at every power-up
```

`0_create_bitstream.sh` first builds the app's firmware and makes it the program
memory's initial content. The app is the boot loader or a test linked for the program
memory; the boot menu and the programs linked for the SDRAM are loaded from the card
instead. The bitstream is written to `synthesis/gowin/bitstreams/`, as `<app>.fs` for
the panel and `<app>_hdmi.fs` for HDMI. `1_program_fpga.sh` and `2_program_flash.sh`
take the display as their second argument (`lcd` or `hdmi`, default `hdmi`), or the
bitstream's name: `./1_program_fpga.sh tst_blns lcd` loads the LCD build above. Gowin
EDA is found on the `PATH` or through `GOWIN_HOME`.

Gowin's place and route is deterministic and has no seed option: running a failing
build again changes nothing. The top level therefore has a `PNR_SEED` parameter, a
small LFSR that drives nothing but changes the netlist, and so the placement. A build
*configuration* is a placement option, a route option and a `PNR_SEED` value. The
placer is given a tighter clock than the requirement (27 ns for 29.538 ns,
`GOWIN_SYS_PERIOD` changes it), which tends to give a faster placement; timing is
judged against the requirement, so the slack in Gowin's own reports reads low.

`last_pass_hdmi.txt` and `last_pass_lcd.txt` hold the last configuration that met
timing on each display, with the source revisions it was found on, and a plain run
builds it (one build, 30 to 60 minutes). A configuration holds only for the design it
was found on: after an RTL change it may no longer meet timing, and the script then runs
the *recipe*: placement options 4 and 1, each with four seeds, route option 0, four
builds at a time, stopping at the first that meets timing. If none does, the builds
short by less than 0.75 MHz run again with route option 2. The build that meets timing
becomes the display's saved configuration.

Options (`-h` lists them): `--recipe` searches even if the saved configuration still
meets timing; `--full` runs every recipe build and keeps the fastest;
`--config po=4,seed=244ECECA,route=0` builds one configuration; `--jobs N`, `--place`
and `--seeds` set the number of parallel builds and the recipe's lists. The exit status
is 0 when timing is met, 2 for a bitstream that fails timing and 1 when no bitstream
was built.

Both programming scripts use the board's USB port marked MCU (the onboard BL616
USB-JTAG) through the Gowin Programmer's command line (`programmer_cli`); `USE_OFL=1`
selects `openFPGALoader` instead.

Prebuilt boot-loader bitstreams and the content of an example microSD card are attached to every release
on the [arvern-soc releases page](https://github.com/Arvern-Silicon/arvern-soc/releases);
the repository holds no bitstreams. `tang-console-138k_boot_loader_lcd.zip` and
`tang-console-138k_boot_loader_hdmi.zip` each hold the `.fs` bitstream of the boot loader for
that display: unzip one into `synthesis/gowin/bitstreams/` and program it with
`1_program_fpga.sh` or `2_program_flash.sh` as above. `tang-console-138k_sdcard.zip` is the
content of a FAT32 microSD card: its `MENU.BIN` (the boot menu) and its `APPS` and `MEDIA`
folders go at the card's root.
The card's GPL programs (Freedoom, Flashback, Keen 4, Wolfenstein 3D)
come with their complete source as further assets of the same release,
`tang-console-138k_<program>_source.zip`, made by
[`software/tools/gpl_source_zip.py`](software/tools/gpl_source_zip.py).
Prince of Persia is not on the card, since its resources are not redistributed: its
[README](software/apps/prince/README.md) shows how to fetch them and install it.

On a power adapter, the board's BL616 microcontroller runs its secondary image, which on
a retail board keeps the microSD slot for itself: the boot loader then reports *No SD
card*. [`sd_to_fpga`](software/bl616/sd_to_fpga/README.md) replaces that image with one
that gives the slot to the FPGA. On PC power the slot is always the FPGA's.

## Software

| Directory | Content |
|---|---|
| [`software/bsp`](software/bsp) | `tang_board.h` (the map above), the LED / key / switch driver, the USB HID layer over the `apb_usb_host` driver |
| [`software/lib`](software/lib) | `demo_kit` (display and input helpers), FatFs, LVGL, `sdlink` (serves the SD card over the J-Link), the SEGGER RTT library |
| [`software/bl616`](software/bl616) | [`sd_to_fpga`](software/bl616/sd_to_fpga/README.md), the BL616 image that gives the microSD slot to the FPGA on adapter power |
| [`software/apps`](software/apps) | the boot loader and the boot menu; ports of Commander Keen 4, Flashback, Freedoom, Prince of Persia, Wolfenstein 3D and Zork; an LVGL demo on the Belenos draw unit; the audio player, the picture viewer; the demos of the DE0 build at 480 × 272; the `bench_*` benchmarks of the SDRAM and its caches; tests |

The boot loader and the `tst_*` tests are linked for the program memory, with their
data and stack in the scratch SRAM. The boot menu runs from the last megabyte of the
SDRAM, with its data and stack in the scratch SRAM. Every program the menu starts (the
games, the LVGL demo, the audio player, the picture viewer and the `demo_*` demos) is
linked for the SDRAM: code, data, `.bss` and heap there, the stack in the scratch SRAM.
Each app's `link.ld` sets this. The heaps, and the areas the audio player and the
picture viewer load files into, are much smaller than the SDRAM; raise them as needed.

The IP drivers come from `arvern-ips/<ip>/sw` and `arvern-belenos`, compiled into each
app. The board runs the [boot loader](software/apps/boot_loader/README.md) at power-up. It
copies the [boot menu](software/apps/boot_menu/README.md), `MENU.BIN` at the card's root,
to the last megabyte of the SDRAM and starts it; after a reset, a menu already in the
SDRAM starts at once. Without a menu, the boot loader displays the reason, and the card
can then be written over the J-Link. The menu lists the programs in `/APPS` on the
microSD card, plays music, loads the chosen program into the SDRAM at `0x4000_0000` and
starts it. Its [`tools/sd_install.py`](software/apps/boot_menu/tools/sd_install.py) puts a
program, or the menu itself (`--menu`), on a card.

## Simulation

The simulation runs on Verilator by default (`VERILOG_SIMULATOR=iverilog` selects Icarus
Verilog; `-screen` opens a virtual board window and needs Verilator and SDL2). It also
needs a RISC-V GCC toolchain (`riscv-none-elf-gcc`) for the firmware, and the `arvern`,
`arvern-ips` and `arvern-belenos` repositories checked out next to this one, as the
[repository README](https://arvern-silicon.com/docs/soc/) describes.

```bash
cd sim/rtl_sim/run
./run tst_usb_hid -nodump          # any app with a stimulus in sim/rtl_sim/src
SIMULATION_DEFINES="-D NO_TIMEOUT" ./run demo_mode7 -nodump   # the panel's frames in frame_log/
```

A memory guard kills an Icarus Verilog or Verilator simulation whose resident memory
passes `ARV_SIM_MEM_MB` megabytes (4096 by default), and the run ends with
`ERROR: simulation killed by the memory guard`: a zero-delay loop in the design would
otherwise grow the event queue until the machine runs out of memory. Raise the limit for
a run that needs more, e.g. `ARV_SIM_MEM_MB=8192 ./run <test>`.

Each app that can be simulated has a stimulus file in `sim/rtl_sim/src` that drives the
bench and checks the result. The bench
([`bench/verilog/tb_arvern_fpga.v`](bench/verilog/tb_arvern_fpga.v)) models
the board around the FPGA: a panel that saves its frames, a microSD card, the HDMI
monitor's DDC, a low-speed USB device on each USB port, and the SDRAM module (the
controller bench's `sdram_model`, one per chip, wired as the module is, with its
protocol and timing checks). A program linked for the SDRAM is preloaded there, as the
boot loader or the boot menu would have loaded it ([`sim/rtl_sim/bin/sdram_image.py`](sim/rtl_sim/bin/sdram_image.py)),
and the program memory then holds a jump to its entry point.

At the end of a run the bench prints
the caches' counters (`CACHESTAT`); `-D TB_SDRAM_UNCACHED` in `SIMULATION_DEFINES`
builds the uncached SDRAM ports instead of the caches.
[`tst_sdram`](software/apps/tst_sdram/main.c) is the directed test of the SDRAM and
its caches.
The `bench_*` apps measure them under load: memory access patterns
([`bench_mem`](software/apps/bench_mem/README.md)), MP3, JPEG and PNG decoding
([`bench_media`](software/apps/bench_media/README.md)), MPEG-1 video
([`bench_video`](software/apps/bench_video/README.md)), a Lua interpreter
([`bench_lua`](software/apps/bench_lua/README.md)) and LVGL
([`bench_lvgl`](software/apps/bench_lvgl/README.md)).

[`sim/rtl_sim/bin/soc_regress.py`](sim/rtl_sim/bin/soc_regress.py) runs the board
regression (a quick and a nightly tier, the HDMI build as a variant) and compares the
saved frames with golden image lists.

A run whose firmware marks its frames (`trace_mark`) also writes `perf.csv`: the core
cycles of every frame and how many of them the CPU was busy
([`bench/verilog/perf_marks.v`](bench/verilog/perf_marks.v)). The firmware's
performance markers are built in with `-DSIM_PERF` only. The regression's `perf` tier
runs the benchmark set built that way, and
[`sim/rtl_sim/bin/perf_compare.py`](sim/rtl_sim/bin/perf_compare.py) compares it with the
saved reference in [`sim/rtl_sim/perf_baseline`](sim/rtl_sim/perf_baseline/README.md).

## Debug

[`debug/README.md`](https://arvern-silicon.com/docs/soc/tang_debug/) covers the debug adapters, the OpenOCD and GDB set-up
and the IDE integration for the core's JTAG link on J10.
