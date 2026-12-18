# Host-side debug

Debug-adapter configs, scripts and IDE notes for the aRVern core on this DE0-Nano-SoC
build. Nothing here is used by the Quartus flow in `../synthesis/altera`.

## Which transport the board carries

The debug transport is selected at build time by `DTM_TYPE` in
[`../rtl/verilog/arvern_fpga.v`](../rtl/verilog/arvern_fpga.v). **The default build is
JTAG (`DTM_TYPE = 0`)**, and most of this page (FT232H wiring, OpenOCD configs,
`run-gdbserver.sh`, `ide-setup.md`) targets that build.

| `DTM_TYPE` | Transport | Host side |
|---|---|---|
| 0 *(default)* | JTAG | OpenOCD with any adapter it supports, a J-Link, or [`arvern-tools`](https://github.com/Arvern-Silicon/arvern-tools) (FT232H) |
| 1 | UART | `arvern-tools` |
| 2 | I2C | `arvern-tools` |
| 3 | cJTAG | a J-Link in its cJTAG mode, with SEGGER Ozone or the J-Link GDB Server (OpenOCD not validated, not `arvern-tools`) |

Prebuilt bitstreams of the demos for the default JTAG transport are attached to each
release on the [arvern-soc releases page](https://github.com/Arvern-Silicon/arvern-soc/releases);
`de0-nano-soc_leds_jtag.zip` is the one used below. The repository holds no bitstreams,
and the other transports need a rebuild (below).
`de0-nano-soc_leds_jtag.zip` holds three files with the same base name: the `.sof`
bitstream, loaded over JTAG and lost at power-off, and the `.jic` and `.cdf`, the
configuration-flash image and its programming chain, which survive power cycles. Unzip it into `../synthesis/altera/bitstreams/` and program it:

```bash
cd ../synthesis/altera
./1_program_fpga.sh de0-nano-soc_leds_jtag     # try it: load the .sof
./3_program_flash.sh de0-nano-soc_leds_jtag    # keep it: write the .jic to the flash
```

`1_program_fpga.sh` needs openFPGALoader and `quartus_cpf` (Quartus on the `PATH`, or
`QUARTUS_PFX`), which converts the `.sof` to the `.svf` it loads.
`3_program_flash.sh` needs a Quartus Programmer with USB access (Windows or Linux); on
macOS, open the `.cdf` in the standalone Quartus Prime Programmer on another machine.

For another transport, set `DTM_TYPE` in `arvern_fpga.v` and rebuild (`./0_create_bitstream.sh demo_leds`, which
writes `bitstreams/demo_leds.sof`, then `./1_program_fpga.sh demo_leds`). The Quartus flow reads
`DTM_TYPE` from the RTL and applies the matching pad settings (pull-ups, or bus-hold for
cJTAG) and the TCK/TCKC timing constraint.

## JTAG (default build)

Two programs provide a GDB server on `localhost:3333`:

- **OpenOCD** (the configs here): the core is a standard `riscv` target for any
  OpenOCD built with RISC-V support (Homebrew `open-ocd` 0.12 is). `arvern-tools` is not needed.
- **`arvern-gdbserver`** from [`arvern-tools`](https://github.com/Arvern-Silicon/arvern-tools)
  (expected as a sibling checkout, [`../../../../arvern-tools`](https://github.com/Arvern-Silicon/arvern-tools)) —
  a pure-Python server. See
  [`doc/tools/gdbserver.md`](https://arvern-silicon.com/docs/tools/gdbserver/).

An IDE's *GDB Remote Debug* configuration pointed at `:3333` works with either.

### Wiring — Adafruit FT232H → GPIO_1 header

FT232H in MPSSE mode, **I2C-mode switch OFF**. Connect the grounds (pin 12 or 30). There is no TRST: the TAP
resets through TMS.

Pins 31–40 have the layout of the Tang Console 138K SDRAM1 header (J10) pins 10–1, so one
debug cable fits both boards. Pin 40 is driven high (a 3.3 V reference for an adapter's
VTref) and pin 39 low (a ground reference): I/O pins, a few mA, not a supply. A cable shared
between the boards stops at pins 31–40: pins 29/30 (+3.3 V / GND) do not match J10's
12/11 (GND / +5 V).

| GPIO_1 header pin | FPGA signal | FT232H |
|---|---|---|
| 37 · `GPIO_1[32]` | JTAG_TCK | D0 |
| 38 · `GPIO_1[33]` | JTAG_TMS | D3 |
| 36 · `GPIO_1[31]` | JTAG_TDI | D1 |
| 35 · `GPIO_1[30]` | JTAG_TDO | D2 |
| 12 or 30 | GND | GND |

### Wiring — J-Link (JTAG) → GPIO_1 header

For Ozone or the J-Link GDB Server with JTAG selected as the target interface. VTref
must be connected: without it the J-Link reports no target voltage and does not drive
the pins.

| J-Link 20-pin | Signal | GPIO_1 header pin | FPGA pin |
|---|---|---|---|
| 1 · VTref | target voltage | 40 · `GPIO_1[35]` (3.3 V reference) | AC22 |
| 5 · TDI | JTAG_TDI | 36 · `GPIO_1[31]` | AH18 |
| 7 · TMS | JTAG_TMS | 38 · `GPIO_1[33]` | AE23 |
| 9 · TCK | JTAG_TCK | 37 · `GPIO_1[32]` | AD23 |
| 13 · TDO | JTAG_TDO | 35 · `GPIO_1[30]` | AG21 |
| 4 (or any even pin 4–20) · GND | ground | 30 · GND | — |

nTRST (3), RTCK (11) and RESET (15) stay unconnected; use a fixed TCK speed, not adaptive
clocking.

The pin and pad settings are in `../synthesis/altera/scripts/synthesis.tcl` (weak
pull-ups on TMS/TDI/TDO in the JTAG build); the header map is in the comments of
`../rtl/verilog/arvern_fpga.v`.

### Configs

| File | Purpose | OpenOCD needed |
|---|---|---|
| `arvern-ft232h.cfg` | Scan-chain check: reads the IDCODE, validates the IR, exits. | any build |
| `arvern-ft232h-gdb.cfg` | GDB server on `:3333`, halts on attach / resumes on detach. | RISC-V support |
| `arvern-stress.cfg` | Debug Module stress run inside OpenOCD (TCK sweep, SBA integrity and error paths, running-hart access, triggers, run-control soak). Source it *after* the GDB config: `openocd -f arvern-ft232h-gdb.cfg -f arvern-stress.cfg`. On the default build (RV32E, two triggers: `DM_TRIGGER_NR = 2`) it reads x0–x15 only; on a build with another trigger count, set `STRESS_TRIGGERS` to its `DM_TRIGGER_NR`. | RISC-V support |
| `arvern-rtt.cfg` | Not usable: OpenOCD has no RTT commands for a `riscv` target (see below). | — |

```bash
# Sanity-check the scan chain (expects IDCODE 0x080001F7):
openocd -f arvern-ft232h.cfg

# Run the GDB server (Ctrl-C to stop); point CLion / gdb at localhost:3333:
openocd -f arvern-ft232h-gdb.cfg
```

The GDB config accesses memory through **System Bus Access (SBA)** (`riscv
set_mem_access sysbus`), because the core's Debug Module has no program buffer, and
resets through the Debug Module's `ndmreset` (`reset_config none`), because no
SRST/TRST pin is wired. Raise `adapter speed` (kHz) once the link is stable; the
bitstream is constrained for a TCK of up to 25 MHz (`design.sdc`).

## cJTAG with a J-Link

Rebuild `demo_leds` with `DTM_TYPE = 3` and program it. The link is two wires plus
reference and ground:

| J-Link 20-pin | Signal | GPIO_1 header pin | FPGA pin |
|---|---|---|---|
| 1 · VTref | target voltage | 40 · `GPIO_1[35]` (3.3 V reference) | AC22 |
| 7 · TMS | TMSC | 38 · `GPIO_1[33]` | AE23 |
| 9 · TCK | TCKC | 37 · `GPIO_1[32]` | AD23 |
| 4 (or any even pin 4–20) · GND | ground | 30 · GND | — |

- TCKC and TMSC use the JTAG TCK and TMS pins. In the cJTAG build both pads use the
  Cyclone V bus-hold circuit (`synthesis.tcl`): TMSC is undriven while TCKC is high, and
  the keeper holds its level, as the OScan1 protocol requires.
- TCKC runs between 500 kHz (the J-Link's cJTAG floor) and 6.25 MHz. The upper limit is
  the DTM's escape detector, which oversamples TMSC on the 50 MHz clock and needs
  `f_clk ≥ 8 × f_TCKC` (`design.sdc`;
  [`arv_dtm.md`](https://arvern-silicon.com/docs/ips/arv_dtm/)).

Then start Ozone and select cJTAG as the target interface when connecting to the J-Link.
The J-Link GDB Server works the same way, with cJTAG selected as its target interface.
OpenOCD over cJTAG is not validated, and `arvern-tools` does not drive cJTAG.

## UART and I2C

Rebuild `demo_leds` with `DTM_TYPE = 1` (UART) or `2` (I2C) and program it. The host
side is `arvern-tools`; adapter wiring and selection are in its
[`doc/adapters.md`](https://arvern-silicon.com/docs/tools/adapters/),
and the `demo_leds` Makefile has `run-uart` / `run-i2c` / `debug-uart` / `debug-i2c` targets.

| GPIO_1 header pin | FPGA signal | Pad |
|---|---|---|
| 32 · `GPIO_1[27]` | UART_TX (board → adapter RX) | push-pull output |
| 31 · `GPIO_1[26]` | UART_RX (adapter TX → board) | weak pull-up (UART build) |
| 33 · `GPIO_1[28]` | I2C_SCL | open-drain, weak pull-up (I2C build) |
| 34 · `GPIO_1[29]` | I2C_SDA | open-drain, weak pull-up (I2C build) |
| 12 or 30 | GND | — |

The I2C DTM answers at 7-bit address `0x30`.

## RTT terminal

Firmware built against [`software/lib/segger`](../software/lib/segger) exposes a
SEGGER RTT terminal — `printf` from the target with no UART, no pins, and no
halting, plus a host→target channel for sending it commands. The host finds the
`"SEGGER RTT"` control block and reads/writes the ring buffers over SBA while the
core runs.

> **OpenOCD cannot do this for aRVern.** It registers the `rtt setup` / `rtt
> start` commands **per target type**, and `riscv` is not one of them (OpenOCD
> 0.12, Homebrew and xPack builds). Use one of the three hosts below.

| Host | How | Notes |
|---|---|---|
| **`arvern-minidebug`** | the **RTT** tab → *Attach* | Resolves the control block from the loaded ELF's `_SEGGER_RTT` symbol, so nothing needs configuring. |
| **`arvern-gdbserver`** | `--rtt-port 19021`, then `nc localhost 19021` | Works **while GDB holds the adapter** — the only way to see `printf` during an IDE debug session. Scans SRAM for the block (the server never sees your ELF). |
| **SEGGER tools** | `JLinkRTTViewer`, `JLinkRTTClient`, Ozone | They need a J-Link on the debug pins of the bitstream's DTM (JTAG pins 35–38 and 40 on the default build, cJTAG pins 37, 38 and 40 with `DTM_TYPE = 3`). |

Use one host at a time: reading advances the buffer's read pointer, so two hosts
polling the same block take bytes from each other.

The control block lives in `.bss` and is filled in at runtime by
`SEGGER_RTT_Init()`, so it only exists **after the firmware has run** — at the
reset vector it is still zeroed. Load, run, then attach. If nothing
appears, the hart is usually halted.

## Scripts & IDE helpers

| File | Purpose |
|---|---|
| `run-gdbserver.sh` | Starts a GDB server on `:3333` for the JTAG build: `arvern-gdbserver` by default, with any server flag passed through (e.g. `./run-gdbserver.sh --jtag-freq 15000000`), or OpenOCD with `--openocd` (`arvern-ft232h-gdb.cfg` then sets the TCK rate and the port). |
| `arvern.gdbinit` | Command-line GDB script: connect to `:3333`, `load`, stop at `main`, plus `reload` / `regs` / `trap` helpers. `riscv-none-elf-gdb -x arvern.gdbinit …/demo_leds.elf`. Not for IDEs, which open their own connection (see `ide-setup.md`). |
| `ide-setup.md` | Copy-paste VSCode `launch.json` and CLion *GDB Remote Debug* settings pointing at `:3333`. |

Both servers, as configured here, halt on attach (OpenOCD through the `gdb-attach` hook in
`arvern-ft232h-gdb.cfg`; stock OpenOCD does not) and expose the CSRs and a virtual
`priv` register, so `arvern.gdbinit`'s `$mstatus`/`$mcause`/`$priv` helpers work against
either backend.

Full DTM/adapter reference:
[`arv_dtm_jtag.md`](https://arvern-silicon.com/docs/ips/arv_dtm_jtag/)
and [`arv_dtm_cjtag.md`](https://arvern-silicon.com/docs/ips/arv_dtm_cjtag/)
in `arvern-ips` (sibling checkout: [`../../../../arvern-ips/arv_dtm/doc/`](https://arvern-silicon.com/docs/ips/arv_dtm/)).
