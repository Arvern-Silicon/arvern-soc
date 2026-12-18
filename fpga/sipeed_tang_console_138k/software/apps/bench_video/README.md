# bench_video — MPEG-1 decoding benchmark from the SDRAM

A video workload for the SDRAM and the D-cache: an MPEG-1 clip compiled into the
image ([`video.c`](video.c): Freedoom gameplay, 480 x 272, I, P and B pictures) is
decoded by pl_mpeg as fast as it goes, with no output device. Besides the
bitstream and VLC decoding and the 8 x 8 IDCT, motion compensation reads two
reference frames of about 196 KB each, far larger than the D-cache, and every frame
is converted to RGB888 into an SDRAM buffer, as a player would before display.

## What it does

The clip's nine pictures (`I B B P B B P B B`) are decoded in three phases of three
frames ([`bench.h`](bench.h), [`bench.c`](bench.c)). Each phase folds its frames
into a checksum (FNV-1a over 32-bit words), printed on the TTY with the frame count
and the decoded size and compared with the host reference's results in
[`main.c`](main.c). The LEDs show `0x10 + n` while phase n runs, `0x55` when every
result matched, `0xE0 | n` at the first mismatch or decoder error.

The program, the clip, the decoder's state and frames and the RGB frame are in the
SDRAM ([`link.ld`](link.ld)), the stack in the scratch SRAM; the board image is the
one the boot menu loads.

## Build

```bash
make                 # -> bench_video.elf (board), bench_video_sim.elf (-DSIMULATION)
make host_ref        # the same decoder and clip built for the host: main.c's expect table
make spike           # the same phases on spike: checksums and minstret per phase
make video           # regenerates video.c (gen_video.py)
```

This repository does not hold the decoder: the first `make` runs
[`tools/fetch_plm.py`](tools/fetch_plm.py), which downloads `pl_mpeg.h` at a pinned
commit, checks its SHA-256 and applies [`port/pl_mpeg.patch`](port/pl_mpeg.patch)
into `pl_mpeg/` (not tracked). The patch keeps a buffer over fixed memory from
discarding its read bytes, which would move the rest of the stream at every
picture.

[`gen_video.py`](gen_video.py) renders the clip with the
[freedoom](../freedoom/README.md) app's host build from its IWAD (the first demo)
and encodes it with ffmpeg (groups of 12 pictures, two B pictures between
references). `video.c` is committed, so the build needs neither. Its bytes depend
on the ffmpeg version: after a regeneration the expected results in `main.c` come
from `make host_ref` again.

## Simulation

```bash
cd ../../../sim/rtl_sim/run && ./run bench_video -nodump
SIMULATION_FW_DEFINES=-DSIM_PERF ./run bench_video -nodump    # one perf.csv event per phase
```

The bench preloads the program into the SDRAM model. The stimulus
([`src/bench_video.v`](../../../sim/rtl_sim/src/bench_video.v)) echoes the TTY and
passes on the LEDs' `0x55`; the bench prints the caches' counters (`CACHESTAT`) at
the end. The benchmark is not part of the `soc_regress.py` tiers.

## Licence

- pl_mpeg is MIT; it is fetched, not held here, and the patch carries lines of it.
- The clip is rendered from the Freedoom game data (BSD-style licence, see
  [freedoom](../freedoom/README.md#licence)).
- The rest is BSD-3-Clause, as the rest of this repository.
