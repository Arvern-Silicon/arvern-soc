# flashback — Flashback on the Tang Console 138K

Delphine Software's Flashback (1992), through REminiscence, a re-implementation
of the game's engine, ported to the aRVern SoC of the Tang Console 138K: the
picture on Belenos (256 x 224, 8 bpp, scaled to the panel or the HDMI screen),
a USB gamepad, the game's files read from the microSD card. It is started from
the boot menu ([`../boot_menu/README.md`](../boot_menu/README.md)). The sound
effects and the jingles play on the sound output the boot menu selected (HDMI,
the onboard speaker or a Pmod I2S2).

REminiscence is portable C++ behind one platform interface, `SystemStub`
(video, input, time, audio): the port implements that interface and leaves the
game's logic as it is.

## Licence

- **This repository holds none of the engine's source.** `tools/fetch_engine.py`
  downloads REminiscence 0.2.1 (the release Debian distributes), checks the
  archive and its files against a SHA-256, and applies the port's changes
  ([`port/reminiscence.patch`](port/reminiscence.patch)) into `reminiscence/`
  (not tracked). REminiscence is GPL-3.0-or-later, so the program built here is
  GPL-3.0-or-later. The patch itself changes REminiscence's files and carries
  lines of them, so [`port/reminiscence.patch`](port/reminiscence.patch) is
  GPL-3.0-or-later too. The port's own files (`arv/`, `host/`, `tools/`) are
  BSD-3-Clause, which GPL-3.0 accepts. The rest of this repository is not
  affected.
- **The program's complete source** is attached as an asset on each relevant
  [arvern-soc GitHub release](https://github.com/Arvern-Silicon/arvern-soc/releases),
  alongside the microSD card's content (`tang-console-138k_sdcard.zip`), as
  `tang-console-138k_flashback_source.zip`: the engine as fetched and
  patched, the port, and the drivers it links, made by
  [`../../tools/gpl_source_zip.py`](../../tools/gpl_source_zip.py).
- The game data is not in this repository either: it is the user's own copy of
  the game, which goes on the card only.
- FatFs (`../../lib/fatfs`) is ChaN's, under its own 1-clause BSD-style
  licence.

## Game data

The engine reads the files of the DOS release (floppy or CD): `LEVEL1.MAP`
and the other level files, `GLOBAL.FIB`, `PERSO.SPR`, the cutscenes (`*.CMD`,
`*.POL`), `ENGCINE.TXT` and `ENGCINE.BIN` (or the French, German or Spanish
ones), and the rest of the game's `DATA` folder. They go on the card in the
program's folder, under `DATA/`:

| On the card | From |
|---|---|
| `/APPS/FLASHBCK/APP.BIN`, `APP.CRC`, `APP.TXT` | the program (below) |
| `/APPS/FLASHBCK/APP.IMG` | the title screen, the boot menu's preview (below) |
| `/APPS/FLASHBCK/DATA/*` | the game's DATA folder, as it is |

The card is read without long file names: the DOS release's names are 8.3
already. The saved games (`RS<level>_<slot>.SAV`) are written to the program's
folder.

## Build and install

```bash
make                       # flashback.elf (and flashback_sim.elf); the engine fetched on the first build
../boot_menu/tools/sd_install.py flashback.elf $CARD --name FLASHBCK --title "Flashback" \
                           --desc "Delphine Software, 1992"
cp -R /path/to/flashback/DATA $CARD/APPS/FLASHBCK/
```

Or over the J-Link while the boot menu runs:
`../boot_menu/tools/sdlink.py sync /path/to/flashback/DATA /APPS/FLASHBCK/DATA`.

The boot menu's preview is the title screen, taken from the host build
(`host/`, below) in a folder holding the game's `DATA/`: the intro skipped,
frame 195 is the title screen.

```bash
FB_MS=20000 FB_DUMP=frames FB_EVERY=15 \
FB_INPUT="13000:backspace:200,15000:backspace:200,17000:backspace:200" ../host/flashback_host
../boot_menu/tools/sd_install.py flashback.elf $CARD --name FLASHBCK --image frames/f00195.ppm
```

To change the engine: edit `reminiscence/`, then `tools/fetch_engine.py --make-patch`.

## Controls

| Gamepad | Game |
|---|---|
| D-pad | move, climb, crouch |
| A | Space: the action (jump, fire, use) |
| B | Shift: run, draw the gun |
| X | Enter: use the selected item |
| Y | Backspace: the inventory, skip a cutscene |
| Start | Escape: the options (continue, load, save) |
| Select + Start | back to the boot menu (on release) |

## How it works

- **Video.** The engine draws into its own 256 x 224 page and reports the
  8 x 8 blocks it changed; the port copies those into VRAM frame B, and each
  screen update applies the palette (the LUT bank not shown, so the change is
  tear-free) and has the GPU copy frame B to frame A, the frame displayed, in
  the vertical blanking. The engine's palette is kept as its own 6-bit values.
  The cross-fade between screens needs true colour: the new screen comes at
  once. The screen shake is not shown.
- **Input.** The buttons of a gamepad on either USB-A port; a press sets the
  engine's flag and a release clears it, as its keyboard events do.
- **Time.** The machine timer, in milliseconds; the engine paces itself
  (30 ms per game frame, 75 ms per cutscene frame).
- **Audio.** The I2S interrupt calls the engine's mixer (signed 8-bit mono at
  22.04 kHz), each sample sent twice per 44.08 kHz I2S frame as 16-bit stereo;
  the engine's audio lock turns the interrupts off around its changes.
- **Files.** newlib on FatFs (`arv/syscalls.c`); the engine's directory scan
  through `opendir`/`readdir` on FatFs (`arv/dirent_fatfs.c`). The program's
  folder is the one the boot menu started (`/APPS/LAST.TXT`), else
  `/APPS/FLASHBCK`.
- **C++.** No exceptions, no run-time type information; `arv/cxxrt.cpp` is the
  run-time the engine needs (`new` returns zeroed memory: the SDRAM is not
  cleared at power-up). `startup.S` calls `arv_premain` (the board, the
  constructors, the program's folder) before the engine's `main`.
- **Back to the boot menu.** The engine's quit, an engine error (its message on
  the TTY) or Select + Start.

## Files

| Path | What |
|---|---|
| `tools/fetch_engine.py` | fetches, checks and patches the engine into `reminiscence/` |
| `port/reminiscence.patch` | the port's changes to the engine |
| `arv/systemstub_tang.cpp` | the platform: video, input, time, the audio calls |
| `arv/audio_tang.c` | the I2S interrupt and the engine's mixer |
| `arv/cxxrt.cpp` | operator new / delete, the pure-virtual trap |
| `arv/dirent_fatfs.c`, `arv/include/dirent.h` | directory reading on FatFs |
| `arv/premain.c` | the board, the constructors, the program's folder |
| `arv/syscalls.c`, `arv/startup.S`, `arv/link.ld` | newlib on FatFs, the start-up, the memory map |
| `host/` | the engine and the port's changes built for the host, headless (`host/systemstub_host.cpp`) |

## Changes to the engine

- The saved games' files open plainly when the engine is built without zlib
  (its compressed-file mode is otherwise passed on to `fopen`).
- The saved games have 8.3 names (`RS<level>_<slot>.SAV`): the card has no long
  names.
- The debugging messages are compiled out (`NDEBUG`): they sit in the drawing
  loops.

## Host build

`host/` builds the patched engine for the development machine with a headless
`SystemStub`: game time advances with the engine's own waits, so a run is
repeatable. Run it in a folder holding the game's `DATA/`:

```bash
make -C host                           # host/flashback_host (make -C host asan: address checks)
FB_MS=30000 FB_DUMP=frames FB_EVERY=10 FB_INPUT="9000:enter,12000:enter" ../host/flashback_host
```

`FB_MS` is the game time to run, `FB_DUMP` a folder for the frames (PPM),
`FB_INPUT` the buttons pressed (`ms:key[:hold_ms]`, keys `enter space shift
backspace escape up down left right`). The run ends with the frame count and
the peak heap.
