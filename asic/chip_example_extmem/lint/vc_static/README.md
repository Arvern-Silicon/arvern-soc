# VC Static Lint — chip_example_extmem

Sign-off structural lint for the chip_example_extmem ASIC top (module `chip_example`):
the aRVern core, the AHB interconnect, the peripherals, the ACLINT, and the SDRAM
controller with its I/D caches as one elaboration.
It runs in addition to the Verilator lint in
`sim/rtl_sim/run/run_lint`; neither replaces the other.

## Usage

Run from this directory, with `vc_static_shell` on PATH:

```bash
./run_vclint                      # structural + netlist + quick-lint
./run_vclint -lang                # add the LANGUAGE_CHECK stage (slower, noisier)
./run_vclint -top ahb_bus_system  # lint a submodule instead of the whole chip
./run_vclint -raw                 # ignore rules.tcl -- report every enabled rule
./run_vclint -i                   # leave vc_static_shell open for interactive triage
./run_vclint -h                   # full option list
```

Reports land in `results/`, overwritten each run. There is no configuration
sweep: the flow lints the RTL as it stands (the fused interconnect, the only
fabric of this example).

## What the flow reads

- **Sources** — `rtl/verilog/filelist.f`, the same single-source list synthesis
  uses, flattened by the shared `flatten_filelist.py`. Nothing is listed twice.
- **Memory macro** — the real SRAM wrapper is a foundry cell that reaches
  synthesis through `$SRAM_VERILOG_WRAPPER` and is deliberately absent from the
  design filelist. `run_vclint` substitutes `bench/verilog/sram_8kb_wrapper.v`
  so the memory ports stay connected and connectivity checking over the SRAM
  controller interface stays meaningful; findings *inside* the model are waived
  by module scope rather than black-boxed.
- **Configuration** — `chip_example.v` fixes its own parameters, so there is no
  elaboration override and nothing to sweep. `run_vclint` instead harvests the
  parameter values out of that file into `results/rtl_params.tcl` as
  `RTL_PARAM_<NAME>`, which is what `rules.tcl` and `waivers.tcl` branch on.
  This matters most for `ASYNC_RST_EN`: it selects which of the two mutually
  exclusive reset rules is enforced, and getting it wrong flags every flop in
  the chip. Check the run log for `reset style ASYNC` / `reset style SYNC`.

## Status

Clean, default stage set (no `-lang`):

| err | warn | stale | waived |
|-----|------|-------|--------|
|   0 |    0 |     0 |   7173 |
