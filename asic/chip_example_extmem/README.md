<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)"
            srcset="https://raw.githubusercontent.com/Arvern-Silicon/arvern/main/doc/img/aRVern_dark_title.png">
    <img src="https://raw.githubusercontent.com/Arvern-Silicon/arvern/main/doc/img/aRVern_light_title.png" alt="aRVern" width="400">
  </picture>
</p>

# chip_example_extmem: an ASIC synthesis trial vehicle with external memory

*The aRVern core with the AHB interconnect, the ROM / SRAM controllers, the ACLINT,
the Belenos graphics controller and an SDR SDRAM behind instruction and data caches at
chip level, with realistic I/O, DFT signals and memory macros, for synthesis and
implementation trials.*

> **This is not a functional chip.** It ships no firmware, no functional simulation
> and no verified pin-out, and it is not meant to be taped out or run as is. For a
> working system, use one of the [FPGA examples](https://arvern-silicon.com/docs/soc/#examples-in-this-repository).

The top level is [`rtl/verilog/chip_example.v`](rtl/verilog/chip_example.v); the bus
system, with the address map, is
[`rtl/verilog/ahb_bus_system.v`](rtl/verilog/ahb_bus_system.v). This example's
synthesis results are the timing reference for the core's architecture: a critical path
reported by an FPGA tool is checked here before the RTL is changed for it. This variant of
[`chip_example`](https://arvern-silicon.com/docs/soc/chip_example/) adds the external-memory paths to that
reference: from the caches' RAMs, through the core, to the SDRAM pins.

---

## The core

The core has the configuration of
[`chip_example`](https://arvern-silicon.com/docs/soc/chip_example/#the-core), the largest one, with the
cache sideband added (`CACHE_IF_EN = 1`, see [External memory](#external-memory)).
The parameters are at the top of [`chip_example.v`](rtl/verilog/chip_example.v).

## Clocks and DFT

The clocks, their default constraints and the DFT signal are those of
[`chip_example`](https://arvern-silicon.com/docs/soc/chip_example/#clocks-and-dft).

## Memory and address map

| Base | Size | Region |
|---|---|---|
| `0x0200_0000` | 64 KB | ACLINT (MSWI / MTIMER / SSWI) |
| `0x1004_0000` | 128 B | AHB peripheral #0 |
| `0x1004_1000` | 128 B | AHB peripheral #1 |
| `0x1004_2000` | 128 B | AHB peripheral #2 |
| `0x1004_3000` | 4 KB | Belenos registers |
| `0x2000_0000` | 32 KB | ROM |
| `0x4000_0000` | 32 MB | SDRAM, cached (executable) |
| `0x5000_0000` | 32 MB | SDRAM, uncached alias |
| `0x8000_0000` | 32 KB | executable SRAM |
| `0x8100_0000` | 32 KB | non-executable SRAM |
| `0x8200_0000` | 128 KB | Belenos VRAM window |

The AHB peripherals, the interrupts and the 8 KB SRAM macro wrapper are those of
[`chip_example`](https://arvern-silicon.com/docs/soc/chip_example/#memory-and-address-map);
[`bench/verilog/sram_8kb_wrapper.v`](bench/verilog/sram_8kb_wrapper.v) is the
behavioural stand-in, for lint only.

## External memory

[`rtl/verilog/sdram_mem_system.v`](rtl/verilog/sdram_mem_system.v) puts an SDR SDRAM
(16-bit, 4 banks, one chip select) behind both buses:

- `arv_sdram_controller` with two request ports and the bus clock as its memory clock;
- with `CACHE_EN = 1` (the default), `arv_icache` on the instruction bus and
  `arv_dcache` on the data bus, one controller port each, with their APB4 register
  blocks on chip ports and the core's cache sideband (`CACHE_IF_EN = 1`); with
  `CACHE_EN = 0`, one uncached AHB port per bus.

The cache parameters that matter for timing are at the top of the module: sizes,
write-back capability, hit mode (`LATE`, `REG`), micro-tag count, prefetch.

The caches' tag and data RAMs are built from the same 8 KB macro wrapper
([`rtl/verilog/cache_ram_macro.v`](rtl/verilog/cache_ram_macro.v): one tag and one
data macro per way). The macro's output follows a write, which the caches' RAM
port does not allow, so this wrapper is for synthesis only.

`ahb_x_split` ([ahb_interconnect](https://arvern-silicon.com/docs/ips/ahb_interconnect/#executable-manager-split)) splits the core's instruction
bus in front of the fused interconnect: fetches from the SDRAM region go to the I-cache,
all others to the fabric. The `0x5000_0000` alias is the caches' uncached alias (`HADDR`
bit 28); the SDRAM receives the word address with that bit cleared.

## Belenos

Belenos has the configuration of [`chip_example`](https://arvern-silicon.com/docs/soc/chip_example/#belenos).

## The AHB fabric

The bus system is built with the fused interconnect: the fused ROM / SRAM controllers,
one memory serving the instruction and data ports. The other fabric variants are in
[`chip_example`](https://arvern-silicon.com/docs/soc/chip_example/).

---

## Synthesis (Design Compiler)

```bash
cd synthesis/synopsys
cp libraries/setup_lib_example.tcl libraries/setup_lib_default.tcl   # once: fill in your library paths
./run_syn                                   # the default library flavor
./run_syn -lib <flavor>                     # another library flavor
./run_syn -opt timing                       # every failing path optimised (see below)
./run_syn_sweep -tag <name> -local          # one run, its reports kept as a named snapshot
```

`-opt` works as in
[`chip_example`](https://arvern-silicon.com/docs/soc/chip_example/#synthesis-design-compiler):
`timing` to compare RTL changes, the default `area` for area.

[`rt_timing_review.tcl`](synthesis/synopsys/rt_timing_review.tcl) reads a run's
`chip_example.ddc` (in `RTC_DIR`, default `results`) and reports on five blocks: the
I-cache, the D-cache, their RAMs, the SDRAM controller and the core. For each, it lists
the violating endpoints into, out of and inside the block, the worst paths of each kind,
and the full paths of the worst ones. Run it in `synthesis/synopsys` with
`LIB_FLAVOR=<flavor> dc_shell -f rt_timing_review.tcl`, where `<flavor>` is the run's
library flavour (`lib_default` when `run_syn` was run without `-lib`); `RTC_DIR` and
`LIB_FLAVOR` are environment variables.

Library flavours (`libraries/setup_<flavor>.tcl`) work as in
[`chip_example`](https://arvern-silicon.com/docs/soc/chip_example/#synthesis-design-compiler).

`run_syn` writes its reports to `results/` (wiped on every run); `run_syn_sweep`
copies the run's text reports to `results_sweep/<tag>/fused/`, and
[`summarize_timing.py`](synthesis/synopsys/summarize_timing.py) compares two snapshots,
for instance before and after an RTL change. Extra reports cover the Belenos paths,
the SRAM paths and the worst violations.

## Lint

```bash
cd sim/rtl_sim/run && ./run_lint           # Verilator
cd lint/vc_static && ./run_vclint          # VC Static (see its README)
```

`run_lint` uses the behavioural SRAM wrapper. [`lint/vc_static`](lint/vc_static/README.md) is the sign-off
structural lint with Synopsys VC Static.
