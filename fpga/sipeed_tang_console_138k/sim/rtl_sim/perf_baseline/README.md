# Performance reference

The reference for the board's performance: the core cycles of every frame (or event) of
the benchmark set, measured in the cycle-accurate board simulation (Verilator) of the
default build (the `arvern_fpga.v` parameters: programs in the SDRAM behind the I/D
caches), RGB panel. The perf tier of the regression measures a changed design the same
way, and `bin/perf_compare.py` compares it with this set, row by row. Refresh
the set when a change to the default build is accepted (see [Re-run and
compare](#re-run-and-compare)).

The simulation is deterministic: a run repeated on the same build gives the same
report, row for row.

The firmware's performance markers are built in only with `SIM_PERF`, the regression's
`<test>@perf` variant (`run_<test>_perf/`). Without it the simulation images are those
the golden lists were made with: zork's and lvgl_demo's golden lists hold pictures
caught while text is being drawn, and a few extra stores in the firmware are enough to
move them.

## What is measured

The bench's reporter ([`bench/verilog/perf_marks.v`](../../../bench/verilog/perf_marks.v))
watches the firmware's stores to two words, found in the ELF by `run/run`. The
firmware stores them only in its `SIM_PERF` build, except `trace_mark` in demo_kit,
prince and zork, which exists in every simulation build:

- `trace_mark`: a store of n (0 < n < 0x80000000) is a frame boundary. The row is the
  number of core clock cycles since the previous one (the CPU's `hclk`, 33.85 MHz). A
  store of 0x80000000 | id begins an event, and 0xC0000000 | id ends it. The row is the
  number of cycles between the two. A store of 0 (the start-up clearing the .bss) is not a
  marker.
- `trace_wait`: 1 when the CPU enters a wait, 0 when it leaves it. A frame boundary also
  ends a wait. **busy** = the cycles of the frame less the cycles spent waiting. For
  demo_kit this is its load meter's measure: the time between frame waits, with the
  GPU fence waits of `wait_fence_frame` counted as waits.

The stores are taken at the CPU's load/store port, so a data cache cannot hide them.
The interval from the reset to the first frame boundary (`first` in the CSV) is not
in the statistics. A firmware without `trace_mark` gets no report, and nothing is
printed.

| test | frame marker (unit) | wait marker |
|---|---|---|
| demo_* (demo_kit), audio_player | each frame wait (frame) | the frame wait, GPU fence waits included |
| boot_menu | demo_kit's frames; events 1 `load` (`loader_run` to the jump in `stub.S`) and 2 `launch` (the start confirmed, fade included, to the jump) | demo_kit |
| picture_viewer | events, one per picture shown, from the file's opening to the picture on the screen (id = the picture's number) | none (busy = cycles) |
| wolf4SDL | each `SDL_RenderPresent` (present) | `SDL_Delay` |
| keen4 | each present (`arv_board_poll`) | `TANG_WaitVBLs` |
| prince | each present (`arv_board_poll`) | the delay (`psdl_backend_delay_ms`) and the wait for the flip |
| zork | each line input (turn); without `SIM_PERF`, each `arv_board_poll` | each key wait |
| lvgl_demo | the main-loop pass that rendered a frame | the main loop's `board_poll` wait |

GPU completion waits (`blns_gpu_wait`) count as busy everywhere except in demo_kit's
`wait_fence_frame`. The games' simulation builds run the game clock 500 times faster,
so they rarely wait: their busy is close to 100 %.

## Results

Cycles at 33.85 MHz (555 347 cycles = one 60 Hz panel frame). The median sits beside
the average because a game's level loads are a few frames of millions of cycles.

| run | unit | n | avg cycles | median | min | max | busy avg | busy % |
|---|---|---|---|---|---|---|---|---|
| audio_player_perf | frame | 35 | 1380424 | 1110693 | 1109665 | 2776726 | 1220534 | 88.4 |
| boot_menu_perf | frame | 1 | 555342 | 555342 | 555342 | 555342 | 3507 | 0.6 |
| boot_menu_perf | load 1 | 1 | 5205997 | 5205997 | 5205997 | 5205997 | 5205997 | 100.0 |
| boot_menu_perf | launch 2 | 1 | 5255149 | 5255149 | 5255149 | 5255149 | 5255149 | 100.0 |
| demo_arvern_logo_perf | frame | 88 | 555341 | 555343 | 555193 | 555365 | 19577 | 3.5 |
| demo_effects_perf | frame | 181 | 935798 | 555346 | 555237 | 5553416 | 588128 | 62.8 |
| demo_mode7_perf | frame | 51 | 555340 | 555343 | 555221 | 555365 | 101832 | 18.3 |
| demo_raycaster_perf | frame | 23 | 555337 | 555341 | 555225 | 555361 | 168773 | 30.4 |
| demo_text_perf | frame | 116 | 555341 | 555342 | 555213 | 555363 | 16932 | 3.0 |
| demo_ui_perf | frame | 75 | 552842 | 555359 | 279109 | 816041 | 79751 | 14.4 |
| demo_water_perf | frame | 81 | 1067683 | 1071771 | 893401 | 1072830 | 1067571 | 100.0 |
| keen4_perf | present | 209 | 541417 | 192697 | 2326 | 10615152 | 539688 | 99.7 |
| lvgl_demo_lockstep | frame | 45 | 2603939 | 2776634 | 1665996 | 3332139 | 1217871 | 46.8 |
| lvgl_demo_perf | frame | 46 | 1386101 | 1379374 | 816354 | 2356796 | 1385698 | 100.0 |
| picture_viewer_perf | picture 1 | 2 | 2559966 | 2559966 | 2557043 | 2562889 | 2559966 | 100.0 |
| picture_viewer_perf | picture 2 | 1 | 2821380 | 2821380 | 2821380 | 2821380 | 2821380 | 100.0 |
| picture_viewer_perf | picture 3 | 1 | 2780019 | 2780019 | 2780019 | 2780019 | 2780019 | 100.0 |
| picture_viewer_perf | picture 4 | 1 | 2648144 | 2648144 | 2648144 | 2648144 | 2648144 | 100.0 |
| picture_viewer_perf | picture 5 | 1 | 5378011 | 5378011 | 5378011 | 5378011 | 5378011 | 100.0 |
| picture_viewer_perf | picture 6 | 1 | 2844868 | 2844868 | 2844868 | 2844868 | 2844868 | 100.0 |
| picture_viewer_perf | picture 7 | 1 | 2778302 | 2778302 | 2778302 | 2778302 | 2778302 | 100.0 |
| picture_viewer_perf | picture 8 | 1 | 181721 | 181721 | 181721 | 181721 | 181721 | 100.0 |
| picture_viewer_perf | picture 9 | 1 | 32977992 | 32977992 | 32977992 | 32977992 | 32977992 | 100.0 |
| picture_viewer_perf | picture 10 | 1 | 25424605 | 25424605 | 25424605 | 25424605 | 25424605 | 100.0 |
| picture_viewer_perf | picture 11 | 1 | 48958414 | 48958414 | 48958414 | 48958414 | 48958414 | 100.0 |
| picture_viewer_perf | picture 12 | 1 | 22434776 | 22434776 | 22434776 | 22434776 | 22434776 | 100.0 |
| picture_viewer_perf | picture 13 | 1 | 34757444 | 34757444 | 34757444 | 34757444 | 34757444 | 100.0 |
| prince_perf | present | 149 | 594428 | 555336 | 387263 | 4164876 | 137551 | 23.1 |
| wolf4SDL_perf | present | 3422 | 308198 | 115436 | 33581 | 25398944 | 303934 | 98.6 |
| zork_perf | turn | 5 | 13514168 | 12170071 | 11131458 | 19630511 | 470018 | 3.5 |

`n`: the frames (or that event's occurrences) counted; the interval from the reset to
the first frame boundary is not among them. `busy %` = the busy cycles over all the
cycles of the rows. The per-row data are in `<run>.csv`.

## Reading the numbers

- **Most demos wait for the panel.** demo_text, demo_arvern_logo, demo_mode7,
  demo_raycaster and demo_ui finish every frame within one 60 Hz frame (555 347
  cycles), so their frame time is the panel's, and only busy will move: busy is the
  number to compare for them. demo_effects shows the same, apart from its multi-frame
  waits (`wait_frames(n)`, up to ten frames in one interval), which set its average
  and maximum.
- **CPU-bound.** demo_water (about 1.07 M cycles, two panel frames, 100 % busy),
  audio_player (88 % busy) and lvgl_demo (100 % busy) are limited by the CPU, and a
  faster memory path shows up in their frame time directly. lvgl_demo@lockstep waits
  for three panel frames after each rendered frame (47 % busy), so its busy is the
  measure.
- **Games.** The simulation builds run the game clock 500 times faster, so wolf4SDL and
  keen4 almost never wait (98 to 100 % busy). Their few level-load frames, of millions
  of cycles each, set the averages, so use the medians. prince waits for the flip of its
  two displayed frames (23 % busy), so its presents follow the panel's 555 k cycles.
- **Events.** boot_menu's program load (`load`, about 5.2 M cycles for the test image
  APPB) and the launch with its fade (`launch`) are one event each. picture_viewer
  gives one event per picture shown (14 events, 13 pictures). They run from 0.18 M
  cycles (picture 8, the cut JPEG, refused) to 49 M cycles (picture 11, a 520 x 296
  PNG shrunk). Picture 1 shows twice, at the start and after the wrap. picture_viewer
  has no wait marker: busy = cycles.
- **zork.** Each turn is about 12 M cycles, set by the stimulus's typing. Only about
  0.47 M cycles of that are interpreter work (busy, 3.5 %).
- **Enough frames?** The runs are deterministic, so the averages carry no noise. What
  matters is how representative they are:
  - The demo_kit demos run every scene for FRAMES(n) / 32 frames (11 to 181 frames per
    run). Each scene contributes a few frames, enough to compare per frame. For a
    per-scene average with more weight, run longer with
    `SIMULATION_FW_DEFINES="-DSIM_PERF ..."`.
  - zork (5 turns), boot_menu (1 load) and picture_viewer (13 pictures) give few rows,
    but each is the same work in every build.
  - The games' averages hinge on a handful of loading frames: compare medians.

## Re-run and compare

From `fpga/sipeed_tang_console_138k/sim/rtl_sim`:

```sh
python3 bin/soc_regress.py --tier perf -j 3     # the benchmark set: run_<test>_perf/perf.csv
python3 bin/perf_compare.py perf_baseline .     # this reference vs the new runs, in %
python3 bin/perf_compare.py .                   # the summary of the new runs
python3 bin/perf_compare.py . --save <dir>      # keep them as a set (perf_baseline: the new reference)
```

Each test's Verilator build uses every core, so keep `-j` small. A simulation itself
stays under 10 MB resident (3 to 6 MB here). wolf4SDL takes 1.5 to 2 hours,
demo_effects about 20 minutes and the others 2 to 15 minutes.

The perf tier is the RGB panel build. `lvgl_demo@lockstep` is the perf build of
lvgl_demo with `LVGL_SIM_LOCKSTEP`: LVGL's clock steps one refresh period per main-loop
pass, so frame n is the same scene in every build. Its runs go one after the other
with lvgl_demo's other runs, because each one rebuilds the simulation image. A single
test:
`python3 bin/soc_regress.py zork@perf`, then `bin/perf_compare.py run_zork_perf/perf.csv`.
By hand: `SIMULATION_FW_DEFINES=-DSIM_PERF ./run zork -nodump` in a run directory.
Add `+perf_rows` to `SIMULATION_PLUSARGS` to print every row as well.

Which rows compare frame by frame:

- The same work per frame in any build: the demo_kit demos (counted frames, a fixed
  script), audio_player (a frame per stretch of samples played), lvgl_demo@lockstep,
  boot_menu's events and the picture_viewer pictures.
- Scenes that move with time, so after a speed-up frame n shows other content: wolf4SDL,
  keen4, prince and the plain lvgl_demo. Compare only their averages and medians. A
  faster CPU may also draw more or fewer frames in the stimulus's time.
- zork's turns: their length is set by the stimulus's keystroke timing. Only busy
  means something there.
