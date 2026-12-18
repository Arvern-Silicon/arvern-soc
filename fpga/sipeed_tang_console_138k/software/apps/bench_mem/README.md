# bench_mem — SDRAM memory microbenchmarks

Microbenchmarks of the memory path seen from the core: the program, its data and
its work memory all in the SDRAM behind the I- and D-caches. Each test has a fixed
number of operations, so its cycles divided by that number give the cost of one
load, store or fetch, and a sweep of working-set sizes shows where each cache stops
holding the data or the code.

## What it does

The tests ([`bench.h`](bench.h), [`bench.c`](bench.c)), one after the other:

| Test | Measures |
|---|---|
| `chase 1K` ... `chase 1M` | dependent loads through a random cycle of 32-byte nodes: load latency against the working set |
| `seqchase 1M` | the same list in address order: the line fill, streaming and prefetch helping |
| `read 4K`, `read 1M` | independent 32-bit loads in address order (read bandwidth) |
| `write 1M` | 32-bit stores in address order (the write path) |
| `copy 256K` | a load and a store per word |
| `code 1K` ... `code 128K` | calls through 1 KB blocks of straight-line code ([`blocks.S`](blocks.S)): instruction fetch against the code size |

Test n runs its set-up (building its data, a first pass that brings it into the
caches as far as it fits) with the LEDs at `0x80 | n`, then its measured part with
the LEDs at `n`. Each measured part returns a checksum, printed on the TTY with its
operation count and compared with the host reference ([`expect.h`](expect.h)).
The LEDs show `0x55` when every result matched, `0xE0 | n` at the first mismatch.

The program is linked for the SDRAM ([`link.ld`](link.ld)), the stack in the
scratch SRAM; the board image is the one the boot menu loads.

## Build

```bash
make                 # -> bench_mem.elf (board), bench_mem_sim.elf (-DSIMULATION)
make host_ref        # the same tests built for the host: the checksums
make expect          # rewrites expect.h from the host reference
make spike           # the same tests on spike: checksums and minstret per test
```

## Simulation

```bash
cd ../../../sim/rtl_sim/run && ./run bench_mem -nodump
```

The bench preloads the program into the SDRAM model. The stimulus
([`src/bench_mem.v`](../../../sim/rtl_sim/src/bench_mem.v)) echoes the TTY and
passes on the LEDs' `0x55`; the bench prints the caches' counters (`CACHESTAT`) at
the end. For the cost of each test alone:

- `SIMULATION_PLUSARGS=+perf_led` writes a row of `cache_perf.csv` at every change
  of the LEDs ([`cache_perf.v`](../../../bench/verilog/cache_perf.v)): each set-up
  and each measured part with its cycles, instructions and cache events;
- `SIMULATION_FW_DEFINES=-DSIM_PERF` brackets each measured part with an event of
  the bench's marker (`trace_mark`), one row per test in `perf.csv`.

The benchmark is not part of the `soc_regress.py` tiers.

## Licence

BSD-3-Clause, as the rest of this repository.
