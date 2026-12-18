# Host-side debug

Debug-adapter configs, scripts and IDE notes for the aRVern core on this Tang Console
138K build. Nothing here is used by the Gowin flow in `../synthesis/gowin`. The board's own USB
port (BL616) configures the FPGA; the core's debug link is on pins 1–10 of the SDRAM1
header (J10).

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

To change the transport, set `DTM_TYPE` in `arvern_fpga.v` and rebuild
(`./0_create_bitstream.sh demo_leds` in `../synthesis/gowin`, then
`./1_program_fpga.sh demo_leds`). The Gowin flow reads `DTM_TYPE` from the RTL and applies
the matching pad settings (pull-ups, or the pad keeper for cJTAG) and the TCK/TCKC timing
constraint.

## JTAG (default build)

Two programs provide a GDB server on `localhost:3333`:

- **OpenOCD** (the configs here): the core is a standard `riscv` target for any
  OpenOCD built with RISC-V support (Homebrew `open-ocd` 0.12 is). `arvern-tools` is not needed.
- **`arvern-gdbserver`** from [`arvern-tools`](https://github.com/Arvern-Silicon/arvern-tools)
  (expected as a sibling checkout, [`../../../../arvern-tools`](https://github.com/Arvern-Silicon/arvern-tools)) —
  a pure-Python server. See
  [`doc/tools/gdbserver.md`](https://arvern-silicon.com/docs/tools/gdbserver/).

An IDE's *GDB Remote Debug* configuration pointed at `:3333` works with either.

### Wiring — SDRAM1 header (J10)

J10 is the 2 × 20 header along the board's bottom edge (seen from the PMOD / SDRAM-header
side, PMODs on the right): pins 1/2 at its left end, next to USB-C J21 and KEY1, odd pins
on the row along the board edge. The input pads have weak
pull-ups. There is no TRST: the TAP resets through TMS. Connect the adapter's ground to pin 12.

Pins 1–10 have the layout of the DE0-Nano-SoC GPIO_1 header pins 40–31, so one debug
cable fits both boards.

| J10 pin | FPGA pin | JTAG / cJTAG build | UART build | I2C build |
|---|---|---|---|---|
| 1 | R19 | 3.3 V reference (VTref) | — | — |
| 2 | P19 | GND reference | — | — |
| 3 | U21 | JTAG_TMS / CJTAG_TMSC | — | — |
| 4 | T21 | JTAG_TCK / CJTAG_TCKC | — | — |
| 5 | R17 | JTAG_TDI | — | — |
| 6 | P16 | JTAG_TDO | — | — |
| 7 | T18 | — | — | I2C_SDA |
| 8 | R18 | — | — | I2C_SCL |
| 9 | W17 | — | UART_TX (board → adapter RX) | — |
| 10 | V17 | — | UART_RX (adapter TX → board) | — |
| 12 | — | GND | GND | GND |

**3.3 V reference.** J10 has no 3.3 V pin: pin 11 is +5 V, and pins 29/30, +3.3 V / GND on
a DE0 GPIO header, are FPGA pins here (the board leaves out the 0 Ω options R30/R32). The
design therefore drives pin 1 high, where a J-Link's VTref senses 3.3 V, and pin 2 low as
a ground reference beside it. Both are I/O pins (a few mA): references, not a supply.
**Never connect VTref to the +5 V pin (11)**: the J-Link would drive 5 V into the FPGA's
3.3 V pins. A cable shared with the DE0-Nano-SoC stops at pins 1–10, because J10's pins
11/12 (+5 V / GND) do not match the DE0 header's 29/30.

FT232H (MPSSE, **I2C-mode switch OFF**): D0 → TCK, D1 → TDI, D2 ← TDO, D3 → TMS.

J-Link (20-pin): 1 VTref → pin 1, 5 TDI, 7 TMS (TMSC in cJTAG), 9 TCK (TCKC in cJTAG),
13 TDO, 4 GND. nTRST (3), RTCK (11) and RESET (15) stay unconnected; use a fixed TCK speed,
not adaptive clocking. VTref must be connected: without it the J-Link reports no target
voltage and does not drive the pins.

The pin and pad settings are in `../synthesis/gowin/scripts/design.cst`; the header
drawing and the pin map are in the comments of
[`../rtl/verilog/arvern_fpga.v`](../rtl/verilog/arvern_fpga.v).

### Configs

| File | Purpose | OpenOCD needed |
|---|---|---|
| `arvern-ft232h.cfg` | Scan-chain check: reads the IDCODE, validates the IR, exits. | any build |
| `arvern-ft232h-gdb.cfg` | GDB server on `:3333`, halts on attach / resumes on detach. | RISC-V support |
| `arvern-stress.cfg` | Debug Module stress run inside OpenOCD (TCK sweep, SBA integrity and error paths, running-hart access, triggers, run-control soak). Source it *after* the GDB config: `openocd -f arvern-ft232h-gdb.cfg -f arvern-stress.cfg`. On the default build (RV32E, `DM_TRIGGER_NR = 0`) it reads x0–x15 only and skips its watchpoint checks; on a build with triggers, set `STRESS_TRIGGERS` to its `DM_TRIGGER_NR`. | RISC-V support |
| `arvern-rtt.cfg` | Not usable: OpenOCD has no RTT commands for a `riscv` target (see below). | — |

```bash
# Sanity-check the scan chain (expects IDCODE 0x080011F7):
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

Rebuild with `DTM_TYPE = 3`. The link is two wires plus reference and ground:

| J-Link 20-pin | Signal | J10 pin | FPGA pin |
|---|---|---|---|
| 1 · VTref | target voltage | 1 | R19 |
| 7 · TMS | TMSC | 3 | U21 |
| 9 · TCK | TCKC | 4 | T21 |
| 4 (or any even pin 4–20) · GND | ground | 12 | — |

- TCKC and TMSC use the JTAG TCK and TMS pins. In the cJTAG build both pads use the pad
  keeper (`synthesis.tcl`): TMSC is undriven while TCKC is high, and the keeper holds its
  level, as the OScan1 protocol requires.
- TCKC runs between 500 kHz (the J-Link's cJTAG floor) and 3.75 MHz, the rate `design.sdc`
  constrains. The DTM's escape detector oversamples TMSC on the 33.854 MHz system clock and
  needs `f_clk ≥ 8 × f_TCKC`, a bound of 4.23 MHz
  ([`arv_dtm.md`](https://arvern-silicon.com/docs/ips/arv_dtm/)).

Then start Ozone and select cJTAG as the target interface when connecting to the J-Link.
The J-Link GDB Server works the same way, with cJTAG selected as its target interface.
OpenOCD over cJTAG is not validated, and `arvern-tools` does not drive cJTAG.

## UART and I2C

Rebuild with `DTM_TYPE = 1` (UART) or `2` (I2C). The host
side is `arvern-tools`; adapter wiring and selection are in its
[`doc/adapters.md`](https://arvern-silicon.com/docs/tools/adapters/),
and the `demo_leds` Makefile has `run-uart` / `run-i2c` / `debug-uart` / `debug-i2c` targets.

| J10 pin | FPGA pin | FPGA signal | Pad |
|---|---|---|---|
| 9 | W17 | UART_TX (board → adapter RX) | push-pull output |
| 10 | V17 | UART_RX (adapter TX → board) | weak pull-up |
| 7 | T18 | I2C_SDA | open-drain |
| 8 | R18 | I2C_SCL | open-drain |
| 12 | — | GND | — |

The I2C DTM answers at 7-bit address `0x30`.

At the 33.854 MHz system clock, 400 kHz is the fastest I2C speed: the I2C DTM needs
`f_clk ≥ 40 × f_SCL`. The UART DTM re-arms on a low that lasts more than 30.97 ms at this
clock, longer than the 30 ms break the tools send by default; the `run-uart` and
`debug-uart` targets pass `--break-baud 150`, which gives 60 ms. Run by hand, every tool
(`arvern-loader`, `arvern-cli`, `arvern-gdbserver`, `arvern-minidebug`) takes the same option.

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
| **SEGGER tools** | `JLinkRTTViewer`, `JLinkRTTClient`, Ozone | They need a J-Link on the debug pins of the bitstream's DTM (J10 pins 1 and 3–6 on the default JTAG build, pins 1, 3 and 4 with cJTAG, `DTM_TYPE = 3`). |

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
