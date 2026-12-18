# bench_lvgl — LVGL cache benchmark

A GUI workload for the SDRAM and the I/D caches, in simulation only: the
[LVGL demo](../lvgl_demo/README.md), its sources, LVGL configuration, start-up and
linker script taken as they are from `../lvgl_demo`, built in its benchmark mode.
This directory holds only the [`Makefile`](Makefile).

## What it does

The demo renders its screen with its attract mode (the pointer clicks the button,
flips the switch, drags the slider). The defines of the build:

- `LVGL_SIM_BENCH`: LVGL's clock moves by one refresh period per pass of the main
  loop, so every build, whatever its caches, renders the same frames. After each
  rendered frame the loop waits only for the GPU, and after `BENCH_FRAMES` frames
  (48 by default) it prints `lvgl_demo: bench done` on the TTY.
- `SIM_PERF`: the bench's markers, a frame mark (`trace_mark`) per rendered frame
  and the GPU wait as the wait marker (`trace_wait`): one row per frame in
  `perf.csv` with its cycles and busy cycles, and one in `cache_perf.csv` with the
  caches' events ([`cache_perf.v`](../../../bench/verilog/cache_perf.v)).

The program runs from the SDRAM, as `lvgl_demo` does
([`../lvgl_demo/link.ld`](../lvgl_demo/link.ld)). The ISA is the one set in the
`Makefile`, as in `lvgl_demo`.

## Build

```bash
make                         # -> bench_lvgl_sim.elf, .ihex, .map
make BENCH_FRAMES=96         # another number of frames
```

## Simulation

```bash
cd ../../../sim/rtl_sim/run && ./run bench_lvgl -nodump
```

The bench preloads the program into the SDRAM model. The stimulus
([`src/bench_lvgl.v`](../../../sim/rtl_sim/src/bench_lvgl.v)) echoes the TTY and, at
the end of each GPU wait, prints `FRAMESUM <n> <sum>`: a signature of the
480 x 272 RGB565 frame in the VRAM, to compare the frames of two builds. It passes
on `lvgl_demo: bench done` with no trap reported; the bench prints the caches'
counters (`CACHESTAT`) at the end. The benchmark is not part of the
`soc_regress.py` tiers.

## Licence

- LVGL is MIT ([`../../lib/lvgl/LICENCE.txt`](../../lib/lvgl/LICENCE.txt)).
- The rest is BSD-3-Clause, as the rest of this repository.
