# bench_media — media decoding benchmark from the SDRAM

A streaming and DSP workload for the SDRAM and its caches: three media compiled
into the image ([`media.c`](media.c)) are decoded as fast as they go, with no output
device, by the decoders of the [audio player](../audio_player/README.md) and the
[picture viewer](../picture_viewer/README.md), used as they are.

## What it does

| Phase | Medium | Work |
|---|---|---|
| 1 `mp3` | stereo MPEG-1 Layer III | bit reservoir, Huffman, IMDCT, synthesis filterbank |
| 2 `jpeg` | baseline JPEG, 4:2:0, 400 x 300 | Huffman, 8 x 8 IDCT, colour conversion into an SDRAM buffer |
| 3 `png` | 8-bit RGB PNG, 256 x 200 | inflate with its 32 KB window, the row filters, into the same buffer |

Each phase returns a checksum of its output (FNV-1a over 32-bit words: the PCM
frames, or the picture as RGB888 rows), its units (MP3 frames, picture rows) and
the picture's size, printed on the TTY and compared with the host reference's
results in [`main.c`](main.c). The LEDs show `0x10 + n` while phase n runs, `0x55`
when every result matched, `0xE0 | n` at the first mismatch or decoder error.

The program, the media, the decoders' work memory and the decoded picture are in
the SDRAM ([`link.ld`](link.ld)), the stack in the scratch SRAM; the board image is
the one the boot menu loads.

## Build

```bash
make                 # -> bench_media.elf (board), bench_media_sim.elf (-DSIMULATION)
make host_ref        # the same decoders and media built for the host: main.c's expect table
make spike           # the same phases on spike: checksums and minstret per phase
make media           # regenerates media.c (gen_media.py: needs lame and Pillow)
```

[`gen_media.py`](gen_media.py) makes the media, all synthetic: chords, a bass line
and noise bursts encoded by lame; gradients, shapes, stripes and a texture saved
by Pillow. `media.c` is committed, so the build needs neither tool. Its bytes
depend on the lame and Pillow versions: after a regeneration the expected results
in `main.c` come from `make host_ref` again.

## Simulation

```bash
cd ../../../sim/rtl_sim/run && ./run bench_media -nodump
SIMULATION_FW_DEFINES=-DSIM_PERF ./run bench_media -nodump    # one perf.csv event per phase
```

The bench preloads the program into the SDRAM model. The stimulus
([`src/bench_media.v`](../../../sim/rtl_sim/src/bench_media.v)) echoes the TTY and
passes on the LEDs' `0x55`; the bench prints the caches' counters (`CACHESTAT`) at
the end. The benchmark is not part of the `soc_regress.py` tiers.

## Licence

BSD-3-Clause, as the rest of this repository, the decoders borrowed from
`audio_player` and `picture_viewer` included.
