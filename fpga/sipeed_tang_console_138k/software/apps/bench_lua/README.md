# bench_lua — Lua 5.4 benchmark from the SDRAM

An interpreter workload for the SDRAM and its caches: Lua 5.4.9 runs four scripts
compiled into the image, one after the other in one Lua state (the base, string,
table, math and coroutine libraries; no I/O, no `os`), each with its own memory
behaviour.

## What it does

| Script | Work | Stresses |
|---|---|---|
| 1 `fib` | recursive calls | the interpreter's call path (I-side) |
| 2 `tables` | table build and lookups, string keys, a full GC | the D-side, pointer chasing |
| 3 `strings` | `string.format`, `table.concat`, `gsub` | allocation |
| 4 `numeric` | integer and float loops | the interpreter's dispatch loop |

Each script prints its result on the TTY, and [`main.c`](main.c) compares the line
with the reference interpreter's output (Lua 5.4.9 on the host), held in `main.c`.
The LEDs show `0x10 + n` while script n runs, `0x55` when every result matched,
`0xE0 | n` at the first mismatch or Lua error. The hash seed is fixed and there is
no clock, so every run is the same.

The program is linked for the SDRAM ([`link.ld`](link.ld)) with a 4 MB heap after
`.bss` for `malloc`, the stack in the scratch SRAM; the board image is the one the
boot menu loads. [`syscalls.c`](syscalls.c) gives newlib-nano the heap and sends
`stdout` and `stderr` to the TTY; there are no files and no time.

## Build

```bash
make                 # -> bench_lua.elf (board), bench_lua_sim.elf (-DSIMULATION)
```

The interpreter is vendored in `lua/`: the `src/` of the Lua 5.4.9 release,
unmodified, with `lua.c`, `luac.c`, `liolib.c`, `loslib.c`, `loadlib.c` and
`linit.c` left out ([`lua/COPYRIGHT`](lua/COPYRIGHT)).

## Simulation

```bash
cd ../../../sim/rtl_sim/run && ./run bench_lua -nodump
SIMULATION_FW_DEFINES=-DSIM_PERF ./run bench_lua -nodump    # one perf.csv event per script
```

The bench preloads the program into the SDRAM model. The stimulus
([`src/bench_lua.v`](../../../sim/rtl_sim/src/bench_lua.v)) echoes the TTY and
passes on the LEDs' `0x55`; the bench prints the caches' counters (`CACHESTAT`) at
the end. The benchmark is not part of the `soc_regress.py` tiers.

## Licence

- Lua is Lua.org, PUC-Rio's, under the MIT-style licence quoted in
  [`lua/COPYRIGHT`](lua/COPYRIGHT).
- The rest is BSD-3-Clause, as the rest of this repository.
