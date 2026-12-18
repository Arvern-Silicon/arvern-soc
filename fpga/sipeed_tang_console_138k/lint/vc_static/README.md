# VC Static Lint — arvern_fpga (Tang Console 138K)

Sign-off structural lint for the Tang Console 138K FPGA top: the aRVern core,
the AHB interconnect, the board peripherals, the SDRAM controller and caches,
the ACLINT and the Belenos graphics controller as one elaboration.
It runs in addition to the Verilator lint in
`sim/rtl_sim/run/run_lint`; neither replaces the other.

## Usage

Run from this directory, with `vc_static_shell` on PATH:

```bash
./run_vclint                      # structural + netlist + quick-lint
./run_vclint -lang                # add the LANGUAGE_CHECK stage (slower, noisier)
./run_vclint -top ahb_bus_system  # lint a submodule instead of the whole board
./run_vclint -raw                 # ignore rules.tcl -- report every enabled rule
./run_vclint -i                   # leave vc_static_shell open for interactive triage
./run_vclint -h                   # full option list
```

Reports land in `results/`; the run prints the summary and the file list when it
finishes. There is no fabric axis here: this board's `ahb_bus_system.v`
takes its parameters (SDRAM caches, memory sizes) from `arvern_fpga.v`, and the
flow lints that one configuration.

The configuration linted is the `arvern_fpga.v` defaults: the panel build
(`BOARD_HDMI = 0`), the JTAG DTM (`DEBUG_EN = 1`, `DTM_TYPE = 0`), synchronous
reset (`ASYNC_RST_EN = 0`) and the SDRAM behind the caches (`SDRAM_CACHE_EN = 1`).
`synthesis/gowin/0_create_bitstream.sh` builds the HDMI variant by default
(`BOARD_HDMI = 1` through `GOWIN_PARAM_OVERRIDES`), which this flow does not
elaborate.

## What the flow reads

- **Sources** — `rtl/verilog/filelist.f`, the same single-source list the Gowin
  build and the simulation use, flattened by the shared `flatten_filelist.py`.
- **Vendor primitives** — the Gowin tools supply the `PLL` and `ODDR`
  primitives, so the design filelist instantiates them without a definition.
  `run_vclint` prepends the behavioural models `bench/verilog/PLL.v` and
  `bench/verilog/ODDR.v`, which the Verilator lint also uses, so the clock and
  DDR output ports stay connected and connectivity checking over them stays
  meaningful. The block RAMs (`gowin/spram_be.v` and the RAM wrappers) and the
  pad buffer (`gowin/io_buf.v`) are inferred RTL and are linted as design code.
- **Configuration** — `arvern_fpga.v` fixes its own parameters, so there is no
  elaboration override. `run_vclint` instead harvests the parameter values out
  of that file into `results/rtl_params.tcl` as `RTL_PARAM_<NAME>`, which is
  what `rules.tcl` and `waivers.tcl` branch on.

  This matters on this board, which builds **`ASYNC_RST_EN=0`**: the
  two reset rules are mutually exclusive: `CODING_FF_NO_ASYNC` (every flop must
  be sync-reset) is what belongs here, `CODING_RST_ASYNC_FF` is what belongs on
  the ASIC. Enforcing the wrong one flags every flop on the board. The run log
  must say `reset style SYNC`.

## Status

The target on the default stage set (no `-lang`, rule policy applied, full top):

```
err=0  warn=0  stale=0
```

The waivers cover, beyond the core and ACLINT entries inherited from their own
lint flows:

- `arv_reset_gen` and the `clk_lf` divider in `arvern_fpga.v`: asynchronously
  asserted from the power-on reset in a sync-reset build, because they produce
  the synchronous resets and must run before those release;
- the JTAG (`DTM_TYPE=0`) and cJTAG (`DTM_TYPE=3`) TCK-domain flops, which are
  async-reset by IP design (the probe clock may not be running), each gated on
  the DTM actually built;
- registered feedback through a flop primitive's port map
  (`CODING_INST_CONNECTED_INPUT_OUTPUT`);
- the bidirectional pad buffer `io_buf` (an inout submodule by definition);
- the SDRAM1 header (J10): the probe clock entering on an input-only pad, and
  the constant 3.3 V / GND debug references on pins 1 and 2.

`stale=0` is the signal to protect: it means every waiver in `waivers.tcl`
matched something. A non-zero count means a waiver has gone stale or is scoped
to a configuration that is not being linted.

It is an invariant of the **full-top, rule-policy, default-stage** run only.
The board-specific waivers have no `-lang`-gated entries; the `DO_LANG` block is
the one inherited from the core. It does not hold, and is not meant to,
under `-raw` (no rule policy, so the violation population is different), nor
under `-top <submodule>`, where waivers scoped to RTL outside that subtree
cannot match by construction.

Benign noise in the log: `RDB_FILTER_FAILED: SIGNAL is not a field of the
specified violation tag ...` for a few tags. That is a signal-name-scoped
waiver being offered to tags that carry no Signal field. Those tags are simply
not waived by it, which is the correct outcome — nothing to fix.

## Policy files

- `rules.tcl` — per-tag enable/disable, taken from
  `arvern/lint/vc_static/rules.tcl`; it is house policy, not design-specific.
  Keep the copies in step, and make any divergence a deliberate commented one.
- `waivers.tcl` — design waivers. The arvern and ahb_aclint waivers are
  inherited (their RTL is inside this elaboration) and marked as such; the
  board-specific block is at the bottom. Note that the sync-reset-gated entries
  are the live ones here, the opposite of the ASIC.

Both are commented in place.
