# VC Static Lint — arvern_fpga (DE0-Nano-SoC)

Sign-off structural lint for the DE0-Nano-SoC FPGA top: the aRVern core,
the AHB interconnect, the board peripherals, the ACLINT and the Belenos graphics
controller as one elaboration.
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
finishes. There is no fabric axis here: unlike the ASIC's, this board's
`ahb_bus_system.v` has no build-time variants.

## What the flow reads

- **Sources** — `rtl/verilog/filelist.f`, the same single-source list Quartus
  and the simulation use, flattened by the shared `flatten_filelist.py`.
- **Vendor primitives** — Quartus supplies `altsyncram` and
  `cyclonev_io_ibuf/obuf` natively, so the design filelist carries neither.
  `run_vclint` substitutes `bench/verilog/altsyncram.v` and
  `bench/verilog/cyclonev_io.v` — the same models the Verilator lint uses — so
  the memory ports and the bidirectional pads stay connected and connectivity
  checking over them stays meaningful. Findings *inside* the models are waived
  by module scope rather than black-boxed.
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

Clean on the default stage set (no `-lang`): 0 errors, 0 warnings, `stale=0`. The
reasoning for every waiver is in `waivers.tcl` and `rules.tcl`; in short:

- **Rule policy** — `CODING_TREE_NO_FEEDTHROU` (AHB fabric wiring) sits in the
  hierarchy/topology disable block of `rules.tcl`, alongside `CODING_HW_SNAKE_PATH`.
- **Waivers** — `reset_gen` and the cJTAG TCKC domain are async-reset by
  necessity in a sync-reset build; registered feedback through `arv_ipdff`
  port maps; and the bidirectional pad ring (`io_buf`, GPIO_1), which an
  ASIC-oriented ruleset objects to on principle.

`stale=0` is the signal to protect: it means every waiver in `waivers.tcl`
matched something. A non-zero count means a waiver has gone stale or is scoped
to a configuration that is not being linted.

It is an invariant of the **full-top, rule-policy, default-stage** run only.
The `-lang` stage is validated on the ASIC side (`stale=0` there) but not on
this board: passing `-lang` here may need the `DO_LANG`-gated waiver block
adjudicated. It does not hold, and is not meant to,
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
