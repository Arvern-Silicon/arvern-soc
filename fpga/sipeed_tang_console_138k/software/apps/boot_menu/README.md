# boot_menu — Tang Console 138K program menu

Lists the programs on the microSD card, lets you pick one and starts it. It
is `MENU.BIN` at the card's root, which the [boot loader](../boot_loader/README.md)
of the bitstream reads to the last megabyte of the SDRAM and starts: it is what
the board shows at power-up; the mode button brings it back at any time. The cross-toolchain
and ISA are read from the RTL-generated `march_config.sh`, so the build always
matches the core you synthesised.

## Using it

| Control | Action |
|---|---|
| gamepad up / down, keyboard up / down arrows | move the selection: from the last entry to the first and the other way round; held, it speeds up after a second and stops at the end |
| gamepad left / right, keyboard left / right arrows or Page Up / Page Down | a page (eight entries) up / down |
| keyboard Home / End | the first / last entry |
| gamepad A or Start, keyboard Enter or Space | start the program, open a folder of programs, or go back out of one (`<< Back`) |
| gamepad B, keyboard Esc | in a folder of programs: back to the main list |
| keyboard letter or digit | the next program whose title starts with it |
| gamepad Y, keyboard F2 | music on / off (the sound effects stay) |
| gamepad X, keyboard F3 | the sound output: HDMI → speaker → Pmod I2S2 (no HDMI in the panel build) |
| gamepad L / R, keyboard `-` / `=` (or keypad `-` / `+`) | volume down / up, 0 to 8 (6 by default) |
| gamepad Select, keyboard F1 | the system information page (Select, B, A, F1, Esc, Enter or a `KEY[1]` press closes it) |
| any key or button, `KEY[1]` | skip the boot animation |
| `KEY[1]` press | next program (wraps around) |
| `KEY[1]` held 0.6 s | start the program (open the folder, go back) |
| `KEY[0]` | reset: back to the menu (the boot loader starts it again from the SDRAM, or reads it again) |
| mode button (SW2) | reload the FPGA from the flash: back to the menu |
| a program's own quit (e.g. Quit Game in freedoom) | back to the menu, straight to the list (below) |

The help line at the bottom shows the controls of what is plugged in: a
gamepad's, a keyboard's (both: in turn every four seconds), or `KEY[1]`'s
when there is neither; it changes as a device comes or goes.

The mode button is the FPGA's `RECONFIG_N`: it brings the menu back only when
the boot loader's bitstream is the one in the flash (`2_program_flash.sh`); after
`1_program_fpga.sh` it reloads whatever the flash holds. On the HDMI build,
holding `KEY[1]` for a second also restarts the HDMI link; the link
recovers on its own when the monitor comes back (see
[`../../lib/demo_kit/README.md`](https://arvern-silicon.com/docs/soc/demo_kit/)).

## The card

One folder per program under `/APPS`, 8.3 upper-case names:

```
/APPS/WOLF3D/APP.BIN     the program
/APPS/WOLF3D/APP.TXT     optional: a title line, a description line
/APPS/WOLF3D/APP.IMG     optional: the preview shown beside the list
/APPS/WOLF3D/APP.CRC     optional: the CRC-32 of APP.BIN, checked while loading
/APPS/WOLF3D/...         the program's own files
```

A folder without an `APP.BIN` that holds program folders is a *folder of
programs* (one level, directly under `/APPS`), for instance the demos:

```
/APPS/DEMOS/APP.TXT          optional: its title and description in the list
/APPS/DEMOS/APP.IMG          optional: its preview
/APPS/DEMOS/LOGO/APP.BIN     a program in it, with its own files as above
```

The list shows the programs first, then the folders of programs (`>>` in the
size column); opening one lists its programs under a `<< Back` entry.

`APP.BIN` is the SDRAM image of the app's hardware ELF from `0x40000000`
(the app linked for the SDRAM), up to 16 MB. Any other folder
without an `APP.BIN` is not listed. `APP.CRC` holds its CRC-32 (zlib's, as in
`zip` or `crc32`), eight hex digits; the loader computes the image's CRC
while reading it and, on a mismatch, does not start it: the screen says so,
the LEDs show `0x26`, and `KEY[0]` or the mode button brings the menu back. Without an `APP.CRC` (or with one that is not eight
hex digits) nothing is checked. [`tools/sd_install.py`](tools/sd_install.py)
writes these files from an ELF onto the mounted card:

```bash
CARD=/Volumes/<CARD>                # the mounted card
tools/sd_install.py ../wolf4SDL/wolf4SDL.elf $CARD --name WOLF3D --title "Wolfenstein 3D" \
                    --desc "id Software, 1992"
tools/sd_install.py ../demo_arvern_logo/demo_arvern_logo.elf $CARD --name LOGO --title "aRVern logo demo" \
                    --image logo.png --in DEMOS
```

The menu itself goes at the root, from the hardware build's image
(`make`: `boot_menu.bin`, its header and CRC-32 checked):

```bash
tools/sd_install.py --menu boot_menu.bin $CARD          # -> $CARD/MENU.BIN
```

`--in FOLDER` installs into a folder of programs (`/APPS/DEMOS/LOGO`),
giving the folder an `APP.TXT` with its name as the title if it has none.
`--image PICTURE` converts a picture (PNG, JPEG, ...; it needs Pillow) into
the program's preview, `APP.IMG`: fitted into 128 x 96, reduced to 112
colours. `--add FILE` (repeatable) copies other files the app reads into its
folder.
Use the hardware ELF (`<app>.elf`), not the simulation one (`<app>_sim.elf`).
The menu reads the folders in name order and shows up to 32 programs.

The menu writes `/APPS/LAST.TXT` when it starts a program (only when its
content changes): the program's folder on the first line (`WOLF3D`, or
`DEMOS/LOGO` in a folder of programs, which then opens at power-up), then `music=1`
(or `0`), `volume=6` (0 to 8) and one sound output per display build,
`output_hdmi=0` and `output_panel=2` (0 HDMI, 1 speaker, 2 Pmod I2S2): a card
moved between the HDMI and the panel bitstreams keeps each build's choice. At
power-up the program named there is selected and the music, the volume and
this build's sound output are set from it (the other build's line is kept as
it is); without its line the output is the build's default, HDMI in the HDMI
build and the Pmod I2S2 in the panel build. The title band shows the output
and the volume (`HDMI 6`, `Spkr 6`, `Pmod 6`, the digit a `-` while the
music is off). The programs started from the menu play on the output it
selected (board I/O `AUDIO_OUT`, kept through the launch). A card that refuses the
write (read-only, full) is left as it is.

`APP.IMG` is a 12-byte header, `AIMG`, the width and the height (16 bits
each, little-endian, at most 128 x 96), the number of colours N (one byte, 1
to 112) and three zero bytes; then N colours of three bytes (red, green,
blue); then width x height bytes, row by row from the top, each a colour
number below N. The menu shows it centred in the panel right of the list
once the selection has stayed on the program for a quarter of a second, in
LUT entries 128-239; without one (or with an invalid one), and for a
folder or the way back, the panel shows soft coloured blobs (three sine
waves summed, in a ramp of one of eight hues), the hue and the pattern taken
from the folder's name: each entry keeps its own.

## The card over the J-Link

While the menu runs, a host reads and writes the card's files through a
J-Link, the core never halted (the board keeps the card; nothing is
swapped): [`tools/sdlink.py`](tools/sdlink.py) fills a mailbox at the top of
the SDRAM ([`sdlink_srv.h`](../../lib/sdlink/sdlink_srv.h), at `0x51FFFE00` in
its uncached alias, with a 63.5 KB buffer below it) and the menu does the file
operations with its FatFs (the server, [`sdlink_srv.c`](../../lib/sdlink/sdlink_srv.c),
in the menu's session, [`sdlink.c`](sdlink.c)). While a session lasts the menu shows a
"J-Link: SD card" panel with the file, the amount written and, while a file
is written, a progress bar and its percentage (the host gives the file's size
in the mailbox's `total` word), and ignores
its inputs; at its end (or 10 s without a command) it reads the card again.

```bash
tools/sdlink.py ls /APPS
tools/sdlink.py get /APPS/LAST.TXT
tools/sdlink.py put wolf4SDL.bin /APPS/WOLF3D/APP.BIN
tools/sdlink.py mkdir /MEDIA/MUSIC
tools/sdlink.py rm /APPS/OLD/APP.BIN
tools/sdlink.py sync card/APPS /APPS                          # what differs (size, CRC-32)
tools/sdlink.py put boot_menu.bin /MENU.BIN                     # a new menu: at the next reset
```

The boot loader serves the same link when it has no menu to start (no
`MENU.BIN`, or a damaged one): `tools/sdlink.py put boot_menu.bin /MENU.BIN`
gives it one, which it starts at the session's end.

A file is written under a temporary name in its folder, checked against its
CRC-32 computed by the menu, then renamed, so an interrupted copy never
leaves a half-written file under its name. The script drives J-Link
Commander (`JLinkExe`, through a pseudo-terminal) and needs nothing else;
it writes at about 74 KB/s with a 4 MHz JTAG clock (`--speed`).

Without a card (or without a FAT file system on it) the menu says so and
tries again every 2 s. While the list is shown it reads the card's first
sector every 2 s: a card taken out loses its power and answers again only
after a new initialisation, so the read fails and the menu goes back to
mounting; the card put back, or another card, is then read again. The card
detect pin is not used: it does not follow the card on this board.

## How it works

- The menu draws in an 8 bpp frame of the Belenos VRAM (480 x 272, scaled
  on the HDMI monitor), with an 8 x 16 font
  ([`font_mono.h`](../../lib/demo_kit/font_mono.h)). The Belenos GPU draws
  the rectangles (fills; the gradient background one per band of rows of
  the same colour), the text and the 2-bit wordmark and subtitle (colour
  expansions whose source, in the menu image, is pushed behind the
  command), the same pixels as the CPU's; the CPU draws the logos, the
  preview pictures and the stars of the drift, after waiting for the GPU.
  The menu reads the card through FatFs
  ([`../../lib/fatfs`](../../lib/fatfs)). The title band shows the small
  aRVern logo and the wordmark of the logo demo
  ([`logo_data.h`](logo_data.h), taken from
  [`../demo_arvern_logo/logo_data.h`](../demo_arvern_logo/logo_data.h) by
  `make logo`, [`tools/logo_subset.py`](tools/logo_subset.py), with the large
  logo and the subtitle of the boot animation), in LUT entries 64-115 after
  the menu's own colours.
- **Boot animation.** At power-up ([`intro.c`](intro.c), after the first two
  scenes of the logo demo): the logo painted one colour layer at a time over
  a gradient, the wordmark typed in, the subtitle, then pulses of light
  running along the circuit traces while they power up and the project's
  address (github.com/Arvern-Silicon) fades in, and a fade to black into the
  menu; about six seconds, with the boot chime. Any key, button or `KEY[1]`
  skips it (the press does nothing else; the chime fades out). On HDMI it
  starts after two seconds of a black screen and a silent stream: a monitor
  plays the sound a few seconds after it shows the picture.
- **Stars and glass.** The menu sits on glass panels (a dark fill, a thin
  edge, a lighter top line): the list (eight programs a page, with a
  scroll bar whose arrows light while entries are hidden that way) and the
  preview beside it, the selection's position under it (`7/11`), the
  description and the help line, each as wide as its text; the messages, the information page and the loading screen take
  their own panels. Behind them a field of 480 stars drifts towards the
  viewer over a dark blue gradient ([`gfx.c`](gfx.c)): points in a box
  projected once a frame, near ones drawn 2 x 2 and brighter, each frame
  erasing what the previous one drew (the gradient depends on the row
  only, so any rectangle or text can be drawn over it and restored). Each
  panel's area, and the title band's, is registered, and no star is drawn
  or erased inside one. Starting a program is a jump to hyperspace: for
  0.7 s the stars speed up into streaks around the loading panel. The
  selection bar glows. The palette is composed once a frame (the animated
  entries, then the fade) into the LUT bank the refresh is not showing,
  without waiting: Belenos's `FRAME_CNT` tells when a frame has passed.
  The menu fades in from black at power-up (half a second) and fades out
  with the confirm sound when a program starts, all except the title of the
  program being loaded and its progress bar, which the loader then fills. The simulation
  build draws the panels but no stars.
- **Sound.** The boot animation plays a chime of about seven seconds, an
  original in E: over a sub, a detuned low pad glides up an octave while a
  band of noise sweeps open, glass tones climb into the reverb, an Eadd9
  chord blooms as the traces power up, sparkles follow and the reverb rings
  out (eleven sine voices, some with an octave or a twelfth added, with
  attack and decay; a state-variable filter on the noise; a reverb of four
  damped combs and two all-passes). It plays at the default volume: the
  saved settings are read from the card after the animation. A short
  chiptune, which waits for the chime to ring out, then loops while the menu is shown; moving the
  selection blips, starting a program plays a rising arpeggio, an error
  (a program refused, the card gone) a low two-tone. The synthesiser
  ([`synth.c`](synth.c)) has four voices, integer only: a 25 % pulse lead, a
  triangle bass, a noise drum and a square for the effects, with
  exponential envelopes updated every 64 samples. The I2S controller streams it
  at 44.08 kHz (MCLK / LRCK ratio 384, each rendered 22.04 kHz sample sent
  twice, MCLK on for the Pmod's D/A) to the selected sound output: HDMI
  audio, the onboard speaker or a Pmod I2S2 on PMOD1. The I2S `TX_LOW` interrupt (PLIC source 17, FIFO at or below 8 of
  its 16 words) renders the free words, so the sound goes on through card
  reads and frame waits, at about 7 % of the CPU (some 60 instructions a
  sample).
- **USB ports.** Two icons in the title band, left of the volume, show what
  the USB-A ports hold (left J15, right J16), from the port's state and the
  HID decoder's device kind: a keyboard, a mouse or a gamepad (light grey),
  a device being enumerated (a grey socket), a device the port does not
  support or failed to enumerate, full-speed devices included (an orange
  cross), nothing (a dim socket). Plugging a device in plays a rising
  chime, pulling it out a falling one, an unsupported device the error tone.
- **System information.** Select (F1) replaces the list with a page of ten
  lines: the core (`marchid`, the release from `mimpid`, the `misa` letters,
  the privilege modes) and, on aRVern, its build from `marv_cfg` (`0xFFF`:
  compressed and bit-manipulation levels, multiplier and divider, PMP and
  HPM counts, `Zicntr`, debug and its triggers, custom CSRs); the clocks;
  the memories; the display; the menu's build date; the card's volume (size, FAT type, cluster size); and what
  the USB ports hold, with the device's vendor and product IDs.
- **Memory.** The menu runs from the last megabyte of the SDRAM
  (`0x41F00000`, through the I-cache), its data and stack in the scratch
  SRAM; its larger buffers (the star field, the list of programs) follow
  its image there (`.sdram_bss`, [`link.ld`](link.ld)). The image
  (`boot_menu.bin`, `MENU.BIN` on the card) starts with a header that the
  boot loader checks: `AMNU`, the image's size, the CRC-32 of the rest, the
  entry point ([`startup.S`](startup.S); the CRC is filled in after the link
  by [`tools/menu_image.py`](tools/menu_image.py), in the ELF too); then
  `BACK` and the menu's second entry, the way back from a program. The
  running menu never writes the bytes the CRC covers, so after a reset the
  boot loader finds it whole and starts it at once; a program that used
  that megabyte makes the loader read `MENU.BIN` again. A program is loaded
  into the SDRAM at `0x40000000` and runs there; the menu stays where it is.
- **Loading.** The menu checks the program's size, writes `LAST.TXT`, opens
  `APP.BIN` and reads `APP.CRC`, jumps to hyperspace, lets the confirm sound
  and the fade play out (at most 0.3 s), erases the stars, stops the sound, waits for the GPU and turns the
  interrupts off; then the loader ([`loader.c`](loader.c)) reads the image
  straight into the SDRAM (through the D-cache, write-through), filling the
  progress bar and computing the CRC on the way, and blanks the picture
  (both palettes black, the VRAM zero: `tang_video_blank`), so that the
  program sets up its own from black. The launch routine
  ([`stub.S`](stub.S)) runs FENCE.I (the D-cache's write buffer drained, the
  I-cache invalidated) and jumps to `0x40000000`. A read error or a CRC
  mismatch stops there: the LEDs show `0x24` or `0x26`, the TTY says so, and
  `KEY[0]` or the mode button brings the menu back.
- The SoC is not reset in between: a program starts with the peripherals as
  the menu left them and sets up the ones it uses: the display on, the
  card's file system closed, the I2S controller stopped with empty FIFOs, its
  interrupt enables and threshold at their reset values (its clock and
  format settings stay), the sound output as selected (board I/O
  `AUDIO_OUT`), PLIC source 17
  disabled at priority 0, `mie` clear, `mstatus.MIE` clear and `mtvec` at
  its value from reset.
- **Back from a program.** A program goes back to the menu without a reset
  through the menu's second entry ([`../../bsp/tang_menu.h`](../../bsp/tang_menu.h):
  `tang_return_to_menu()` turns the interrupts off, checks `AMNU` and `BACK`
  and jumps). The entry turns the interrupts off, sets `mtvec` back to its
  value from reset and runs the menu's start-up again; the menu blanks the
  program's picture first, sets up the display, the sound, the PLIC and the
  gamepads as at a start, and goes straight to the list, without the intro,
  the program it started selected. Before going back, the program finishes
  its pending work on these peripherals (its GPU work).

The status block `menu` (a symbol in the ELF, magic `BMNU`) holds the state,
the last error, the selection, the size of the image being loaded and its CRC-32 (computed and expected) for a debugger; `audio`
(magic `AUDO`) the stream's state, samples written, underruns and
interrupts. The LED register shows `0x80` |
the selection, `0x40` while loading, `0x20` | an error code (1 no card, 2 no
`/APPS`, 3 no program, 4 read error, 5 program too large, 6 CRC mismatch).

## Build

```bash
make                 # -> boot_menu.elf (+ .ihex, .lst, .size, .bin: the menu image), boot_menu_sim.*, sim/sd_image.*
make clean
```

`TC_OPT` and `INST_MODE` work as in the other apps (see
[`../demo_leds/README.md`](../demo_leds/README.md)).

## Load & run

```bash
tools/sd_install.py --menu boot_menu.bin $CARD     # on the card: started by the boot loader
make run              # = run-jtag: JTAG/FT232H  (DTM_TYPE=0, the default)
```

`make run` loads the ELF into the SDRAM over the debugger and resets the
core: the boot loader finds the menu there (its header's CRC is in the ELF)
and starts it, the card's `MENU.BIN` untouched. The bitstream is the boot
loader's ([`../boot_loader/README.md`](../boot_loader/README.md)).

The other transports and the debug targets are those of
[`../demo_leds/README.md`](../demo_leds/README.md).

## Simulation

```bash
cd ../../../sim/rtl_sim/run && ./run boot_menu -nodump
```

The bench preloads the menu image in the SDRAM and the program memory jumps
to its entry point (as the boot loader would); the boot loader's test
([`../boot_loader/README.md`](../boot_loader/README.md)) reads it from a
card. `make` writes the simulated card, [`sim/gen_card.py`](sim/gen_card.py): a
2 MB FAT12 image with two test programs ([`sim/apptest.S`](sim/apptest.S),
each checking the sum of its own image in the SDRAM: APPA of a few bytes,
APPB of about 159 KB; APPA has an `APP.CRC`,
APPB one with `make APPB_CRC=1`, so the CRC check runs on the load the test
starts), a folder without `APP.BIN` and an `APP.BIN` over the size limit (by its
directory entry). The stimulus
([`src/boot_menu.v`](../../../sim/rtl_sim/src/boot_menu.v)) drives `KEY[1]`
alone and the card's presence: it checks an empty slot at reset and the
card then inserted, the listing, the selection moves and wrap, the refusal
of the oversized program, the card taken out and put back while the list is
shown, and that the larger program loads and runs with a correct image
(the menu also writes `/APPS/LAST.TXT` before it). In the simulation build
the input is polled at a fixed short interval instead of once a frame, every
phase of the boot animation lasts one frame, the fades are a frame or two
and the tune plays twenty times faster.
