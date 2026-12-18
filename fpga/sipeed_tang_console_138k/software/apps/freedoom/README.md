# freedoom — Doom on the Tang Console 138K

id Software's Doom (1993) engine, through doomgeneric, ported to the aRVern
SoC of the Tang Console 138K, with the Freedoom game data: the picture on
Belenos (320 x 200, 8 bpp, scaled to the panel or the HDMI screen), a USB
gamepad, the IWAD read from the microSD card. It is started from the boot
menu ([`../boot_menu/README.md`](../boot_menu/README.md)). The sound effects
and the music play on the sound output the boot menu selected (HDMI, the
onboard speaker or a Pmod I2S2); the music is rendered beforehand on the host
(below) and streamed from the card.

doomgeneric is Chocolate Doom's engine reduced to five platform calls (frame,
time, sleep, keys, title): the original game logic, portable C, and nothing
of an operating system beyond `stdio` files and `malloc`.

## Licence

- **This repository holds none of the engine's source.** `tools/fetch_engine.py`
  downloads doomgeneric (github.com/ozkl/doomgeneric) at a pinned commit,
  checks its files against a SHA-256, and applies the port's changes
  ([`port/doomgeneric.patch`](port/doomgeneric.patch)) into `doomgeneric/`
  (not tracked). doomgeneric is GPL-2.0, as are Chocolate Doom and id
  Software's source it derives from, so the program built here is GPL-2.0.
  The patch itself changes doomgeneric's files and carries lines of them,
  so [`port/doomgeneric.patch`](port/doomgeneric.patch) is GPL-2.0 too. The
  port's own files (`arv/`, `host/`, `sim/`, `tools/`) are BSD-3-Clause,
  which GPL-2.0 accepts. The rest of this repository is not affected.
- **The program's complete source** is attached as an asset on each relevant
  [arvern-soc GitHub release](https://github.com/Arvern-Silicon/arvern-soc/releases),
  alongside the microSD card's content (`tang-console-138k_sdcard.zip`), as
  `tang-console-138k_freedoom_source.zip`: the engine as fetched and
  patched, the port, and the drivers it links, made by
  [`../../tools/gpl_source_zip.py`](../../tools/gpl_source_zip.py).
- The game data is not in this repository either: `tools/fetch_data.py`
  downloads the Freedoom 0.13.0 release (github.com/freedoom/freedoom,
  BSD-style licence, freely redistributable) and checks its SHA-256.
- FatFs (`../../lib/fatfs`) is ChaN's, under its own 1-clause BSD-style
  licence.
- The music renderer (`tools/opl_render`, a host tool) links Chocolate Doom's
  OPL music player and the Nuked OPL3 emulator, which `tools/fetch_opl.py`
  downloads at a pinned release and checks file by file (SHA-256): the tool is
  GPL-2.0 as a whole. Nothing of it goes on the card but the music it renders
  from the IWAD.

## Game data

Freedoom is a complete, free replacement for Doom's data: new levels,
graphics, sounds and music, in the same formats, played by the same engine.

| File on the card | From | Game |
|---|---|---|
| `FDOOM1.WAD` | `freedoom1.wad` | Freedoom: Phase 1: four episodes, played as The Ultimate Doom |
| `FDOOM2.WAD` | `freedoom2.wad` | Freedoom: Phase 2: 32 maps, played as Doom II |

The card is read without long file names, so the IWADs go there under 8.3
names; the patch adds these two names to the engine's list of IWADs. The
program's folder (`/APPS/FREEDOOM`) holds the IWADs side by side, Freedoom's
and any of the user's own (`DOOM.WAD`, `DOOM2.WAD`, `TNT.WAD`, `PLUTONIA.WAD`:
commercial Doom data, which this repository does not provide); the game
picker chooses one at start-up (below).

```bash
tools/fetch_data.py          # data/FDOOM1.WAD, data/FDOOM2.WAD, data/COPYING.TXT
```

## Build and install

```bash
make                         # fetches and patches the engine, then
                             # freedoom.elf (hardware), freedoom_sim.elf (simulation)
../boot_menu/tools/sd_install.py freedoom.elf /Volumes/<CARD> --name FREEDOOM \
    --title "Doom Engine" --desc "Freedoom: Phase 1 and 2" --add data/FDOOM1.WAD --add data/FDOOM2.WAD
make -C tools/opl_render music IWAD=../../data/FDOOM1.WAD OUT=out/phase1   # the music
mkdir -p /Volumes/<CARD>/APPS/FREEDOOM/FDOOM1 /Volumes/<CARD>/APPS/FREEDOOM/FDOOM2
cp tools/opl_render/out/phase1/*.ADP /Volumes/<CARD>/APPS/FREEDOOM/FDOOM1/
make -C tools/opl_render music IWAD=../../data/FDOOM2.WAD OUT=out/phase2
cp tools/opl_render/out/phase2/*.ADP /Volumes/<CARD>/APPS/FREEDOOM/FDOOM2/
```

Phase 2 is not a superset of Phase 1: they are two games with different levels.
At start-up the **game picker** ([`arv/wad_pick.c`](arv/wad_pick.c)) shows
each IWAD of the program's folder with its own title screen, palette and
font, its name in a band at the bottom: left and right choose, A or Start
plays. The order is id's games first (Doom, Doom II, Final Doom), then
Freedoom's, then any other IWAD by file name; the choice is kept in
`LASTWAD.TXT` and preselected the next time, and a single IWAD starts at
once. The engine then runs in the game's own folder, the IWAD's name
without `.WAD` (`FDOOM1/`, `DOOM2/`, made when missing): its configuration,
its saved games (`SAVEGAME/`) and its songs, so that the games share nothing.
A Doom IWAD of the user's own is one more `--add` (or a copy into the
folder), its songs rendered the same way into its own folder.
`host/pick_preview` writes the frames the picker would show, for a look at
them on the host (`make -C host pick_preview`, then
`host/pick_preview OUTDIR FDOOM1.WAD ...` in the folder of the IWADs).

The top `Makefile` fetches the engine once (again when the patch changes)
and builds both images in `arv/` (`obj/`, `obj_sim/`). Target: the RV32E
core of the Tang (`rv32emc` with Zba, Zbb, Zbs, Zbc, Zcb; newlib and libgcc
from the `rv32ec/ilp32e` multilib), `-O2` with link-time optimisation. The program runs from the SDRAM:
an image of about 470 KB that the boot menu loads, its `.bss`, then the heap
up to the boot menu's last megabyte, with the engine's 8 MB zone and the 6 MB music
buffer. The 32 KB
scratch SRAM holds the light tables (8.5 KB, read for every pixel the CPU
draws), the small data (`.sdata`/`.sbss`, reached from `gp` in one
instruction), the Belenos driver's state and the stack.

To change the engine: edit `doomgeneric/`, then `tools/fetch_engine.py
--make-patch` writes `port/doomgeneric.patch` from it (against a fresh
download of the pinned commit).

## Controls

| Gamepad | Game | Menus |
|---|---|---|
| D-pad | move, turn | move the cursor |
| A | fire | select (Enter) |
| B | open, use | answer yes |
| X (held) | run | |
| Y | next weapon | |
| L / R | strafe | |
| Start | menu (Esc) | back |
| Select | automap | |

The sound follows the game's own settings: **Options > Sound Volume > Sfx
Volume** and **Music Volume**. Sfx Volume at 0 starts no sound at all; Music
Volume at 0 (or the game paused) stops the music where it is, nothing read or
decoded: either costs no CPU time. The settings are kept in the configuration
file in the game's folder (`DEFAULT.CFG`), read at start and written with each
saved game and at Quit Game (the board is usually switched off without
quitting, so each saved game writes it too); the gamepad's key bindings are not in it. **Quit Game** (Start, Quit
Game, then B for yes) goes back to the boot menu, without a reset.

## Sound

[`arv/i_sound_arv.c`](arv/i_sound_arv.c) is the engine's sound-effects and music
module (`DG_ARV_SOUND`, below):

- **Sounds.** The IWAD's sound lumps (DMX: format 3, sample rate, length; the first
  and last 16 bytes skipped, as DMX does), played from the engine's zone where it
  loads them: locked while a channel plays them, released afterwards.
- **Mixing.** One channel per engine channel (`snd_channels`, at most 8), each
  stepped from its sound's rate to the mixing rate and weighted left and right from
  the engine's volume and stereo separation, summed and clipped to 16 bits.
- **Output.** 22.04 kHz, each sample sent twice per 44.08 kHz I2S frame (an HDMI
  audio rate). The I2S controller's FIFO-low interrupt mixes one sample per two free
  FIFO words and is off while no channel plays (the I2S controller sends zeros from an
  empty FIFO), so silence costs no CPU time. `arv_snd_busy` and `arv_snd_irqs`
  count the interrupt's timer ticks and calls (their ratio to the elapsed time is
  its CPU share).
- **Music.** Each song (a `D_*` lump) is a file of the game's folder, `<LUMP>.ADP`:
  IMA ADPCM, mono, 4 bits per sample at the mixing rate, loaded whole into one
  6 MB SDRAM buffer: 64 KB when the song starts (during the level's loading), then
  16 KB per frame until it is all in, the file closed after. The interrupt decodes
  one sample per output sample into both sides, weighted by the music volume, and
  loops in memory; a song started again (a level restarted) is not read again. The engine passes the module the song's lump data; the
  module takes the song's name from the lump that data is cached from. A song without its file plays as silence.
- **Rendering the music.** [`tools/opl_render`](tools/opl_render/render_music.c)
  plays every song of an IWAD once, offline, through Chocolate Doom's OPL music
  player (the IWAD's `GENMIDI` instruments, the DMX voice allocation) on the Nuked
  OPL3 emulator, and writes `<LUMP>.ADP` (and with `--wav`, a WAV file to listen
  to). Freedoom's songs take about 70 MB per phase.
- **Host.** The host build compiles the same module: `dg_host -wav FILE` writes the
  mixed effects (and the music, with the `.ADP` files in the folder it runs in) as a
  22.04 kHz stereo WAV file.

## Files

| Path | Contents |
|---|---|
| `arv/dg_tang.c` | the platform layer: Belenos video (the engine draws into VRAM frame B, a GPU copy presents it), the ACLINT clock, the gamepads, the game picker's loop, `main` |
| `arv/wad_pick.c` | the game picker's portable part: which files are IWADs, their names and order, the frame drawn from the WAD (title screen, font) |
| `arv/dg_gpu.c` | the engine's drawers on Belenos: the floor and ceiling spans as textured spans, through a cache of flats and the light tables in VRAM |
| `arv/i_sound_arv.c` | the sound effects: the engine's sound module, its mixer and the I2S output (above) |
| `arv/syscalls.c` | newlib system calls on FatFs: the program's folder on the card and its listing, fast seeks in the IWAD, the saved games (`mkdir`, `rename`) |
| `arv/startup.S`, `arv/link.ld` | start-up (caches on) and memory map; `dg_frame_buffer` is VRAM frame B |
| `port/doomgeneric.patch` | the port's changes to the engine (below) |
| `tools/fetch_engine.py` | fetches, checks and patches the engine; `--make-patch` |
| `tools/fetch_data.py` | fetches and checks the Freedoom release |
| `tools/make_sim_wad.py` | the simulation's IWAD (below) |
| `tools/fetch_opl.py`, `tools/opl_render/` | the music renderer (host): fetches Chocolate Doom's OPL music player, renders an IWAD's songs to `.ADP` files |
| `host/` | the same engine on the host, headless (`dg_host`): frame dumps, a log of the IWAD reads, the sound effects as a WAV file; the game picker's frames (`pick_preview`) |
| `sim/` | the simulation: stimulus, card model and image |

## Changes to the engine

`port/doomgeneric.patch`:

- **`DG_DIRECT_FB`**: the engine draws into a frame buffer the platform
  places (VRAM frame B) instead of a heap buffer converted to 32-bit pixels
  each frame; `I_FinishUpdate` calls `DG_DrawFrame`, which presents it.
- **`DG_COLORMAPS_SECTION`**: a copy of the light tables in a section of the
  platform's choice: the scratch SRAM here.
- **`FixedDiv`** (`m_fixed.c`): the 16.16 division as two 32-bit divisions
  (a 64-by-32 long division) instead of a 64-bit one, which the RV32E C library
  does in software; the same result for every input. Each step's remainder is
  a multiply-subtract (the compiler would otherwise issue a second division).
- **`DG_INLINE_FIXEDMUL`** (`m_fixed.h`): `FixedMul` inline.
- **`DG_NO_RANGECHECK`** (`doomdef.h`): the engine's debugging range checks
  left out (the host build keeps them).
- **`DG_DRAW_HOOKS`** (`r_main.c`, `r_plane.c`, `r_draw.[ch]`): the platform
  replaces the drawers the engine picks (`DG_SetDrawFuncs`) and finishes its
  planes before the masked things are drawn over them (`DG_PlanesDone`);
  `ds_lumpnum` names the flat of a span, whose data the engine may purge
  after its plane; `DG_FrameStart` (`d_main.c`) comes before the engine draws
  into its frame, so the platform may present the previous one meanwhile.
- **Inner loops** (`r_draw.c`, `p_sight.c`): the column and span drawers keep
  the light table and the texture in locals (a byte store may alias any
  global), the column drawer steps four pixels per iteration with the texel
  index in the top bits of its fraction; `P_DivlineSide` is inline.
- **8.3 IWAD names** (`d_iwad.c`): `fdoom2.wad`, `fdoom1.wad`.
- **`DG_ARV_SOUND`** (`i_sound.c`): the port's sound module
  (`arv_sound_module`) in the engine's list of sound modules, and its music
  module (`arv_music_module`), both in `arv/i_sound_arv.c`.
- **`DG_SAVEGAME_DIR`** (`m_config.c`): the saved games in a folder of an
  8.3 name (`SAVEGAME/`) instead of `.savegame/`.
- **`DG_SAVE_DEFAULT_NAME`** (`m_menu.c`): an empty save slot named after
  the map (`E1M3`, `MAP07`), so that the gamepad saves with A alone.
- **`DG_CONFIG_FILE`** (`m_config.c`, `g_game.c`): the configuration file
  read and written (doomgeneric leaves both out), as `./default.cfg`, without
  the key bindings (a key without a keyboard scan code would load back
  unbound), and written with each saved game too.
- **`DG_QUIT_EXIT`** (`i_system.c`): `I_Quit` ends in `exit(0)`, which the
  platform turns into the way back to the boot menu (`arv/syscalls.c`).
- **Textures on demand** (`r_data.c`): a texture's column tables are made the
  first time it is drawn, or when a level precaches its textures, instead of
  for every texture at start-up; and only the 8-byte header of each sprite is
  read at start-up, not the whole sprite. Without this change, start-up reads
  every wall patch and every sprite of the IWAD (about 14 MB of Phase 1, at the
  card's pace); with it, the first 300 frames of the first demo read about 1 MB.

## Simulation

```bash
make sim-card                # sim/sd_image.*: the card with the trimmed IWAD
cd ../../../sim/rtl_sim/run && ./run freedoom -nodump
```

The simulation build plays the first demo as a timedemo (every tic drawn,
whatever the clock), from a Phase 1 IWAD trimmed to what it reads: every
lump keeps its name and place in the directory, the lumps the run reads keep
their contents, the others are empty (3.4 MB instead of 28.8 MB). The lumps
read come from the host build's log of the same run (`host/dg_host
-lumplog`); the host renders the same 300 frames from the trimmed IWAD as
from the full one. The stimulus ([`sim/freedoom.v`](sim/freedoom.v)) counts
the presented frames the firmware reports on the TTY, saves the first panel
frame after each, and stops after 30.
