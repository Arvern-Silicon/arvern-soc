# boot_loader — Tang Console 138K boot loader

The program memory's firmware (32 KB), built into the bitstream and
programmed into the flash: it starts the [boot menu](../boot_menu/README.md),
`MENU.BIN` at the microSD card's root, from the last megabyte of the SDRAM.
When there is no menu to start it says why and serves the SD card over the
J-Link, so a menu can be put on the card without taking it out.

## What it does

1. **The menu already in the SDRAM.** After a reset (`KEY[0]`, the
   debugger's), the menu that ran before is usually still at `0x41F00000`: when
   its header and its CRC-32 check out (below), the loader starts it at once,
   without reading the card.
2. **`/MENU.BIN` from the card.** Otherwise it mounts the card, reads
   `MENU.BIN` to `0x41F00000`, checks it the same way and starts it.
3. **No menu.** Otherwise the LEDs, the TTY and the screen say why (no card,
   no `MENU.BIN`, a read error, not a menu image) and the loader serves the
   SD link (below). It tries step 2 again every 2 s, and at the end of an SD
   link session (its `BYE`, or 10 s without a command).

The menu image ([`../boot_menu/link.ld`](../boot_menu/link.ld),
[`tools/menu_image.py`](../boot_menu/tools/menu_image.py)) starts with a
16-byte header: `AMNU`, the image's size (bytes, the header included), the
CRC-32 (zlib's) of the bytes after the header, the entry point. The
loader checks the magic, a size of at most 960 KB (up to the SD link's buffer;
for a file, the file's size) and a multiple of 4, an entry point inside the
image, and the CRC. The running menu never writes the bytes the CRC covers (its data and
stack are in the scratch SRAM, its buffers after the image), so a reset
finds it whole; a program started from the menu may use that megabyte, and
then the menu is read from the card again. Before the jump the loader runs
`FENCE.I` (the D-cache's write buffer drained, the I-cache invalidated).

The display is set up only for the error screen: the menu starts as after
a reset of Belenos. The screen shows the reason in the 8 bpp frame of the
Belenos VRAM, drawn by the core with the 8 x 16 font of
[`font_mono.h`](../../lib/demo_kit/font_mono.h); on the HDMI build the
hot-plug service runs while the loader waits.

| LEDs | Meaning |
|---|---|
| `0x10` | started |
| `0x11` | the menu found in the SDRAM: started |
| `0x12` | reading `MENU.BIN` |
| `0x31` | no card (or no FAT file system on it) |
| `0x32` | no `MENU.BIN` at the card's root |
| `0x33` | a read error in `MENU.BIN` |
| `0x34` | `MENU.BIN` is not a menu image (header, size or CRC-32) |

The status block `ldr` (a symbol in the ELF, magic `BLDR`) holds the
state, the last error, its FatFs result and the number of `MENU.BIN` reads
for a debugger.

## The SD card over the J-Link

Without a menu the loader serves the same link as the menu
([`../../lib/sdlink/sdlink_srv.h`](../../lib/sdlink/sdlink_srv.h)), with
[`../boot_menu/tools/sdlink.py`](../boot_menu/tools/sdlink.py) on the host:

```bash
cd ../boot_menu
tools/sdlink.py ls /
tools/sdlink.py put boot_menu.bin /MENU.BIN      # the loader starts it when the session ends
```

## Build

```bash
make                 # -> boot_loader.elf (+ .ihex, .lst, .size), boot_loader_sim.*, sim/sd_image.*
make clean
```

Built with `-Os`: the code is about 21 KB of the 32 KB (`boot_loader.size`).
It holds the SPI driver and its SD-card layer, FatFs with writing (for the
SD link), the SD link's server, the ACLINT driver for the time, and the
Belenos and board video drivers for the error screen. `TC_OPT` and
`INST_MODE` work as in the other apps (see
[`../demo_leds/README.md`](../demo_leds/README.md)).

## Load & run

```bash
../../../synthesis/gowin/0_create_bitstream.sh boot_loader hdmi    # or lcd
../../../synthesis/gowin/2_program_flash.sh boot_loader_hdmi       # at every power-up
make run              # = run-jtag: into the program memory over the debugger
```

The other transports and the debug targets are those of
[`../demo_leds/README.md`](../demo_leds/README.md).

## Simulation

```bash
cd ../../../sim/rtl_sim/run && ./run boot_loader -nodump
```

`make` writes the simulated card: the boot menu's test card
([`../boot_menu/sim/gen_card.py`](../boot_menu/sim/gen_card.py), its test
programs) with the menu's simulation image at the root as `MENU.NEW`, not
`MENU.BIN` (`make` builds the menu first). The stimulus
([`src/boot_loader.v`](../../../sim/rtl_sim/src/boot_loader.v)) starts with
the slot empty and the SDRAM empty, and plays the host's part of the SD
link by writing and reading the mailbox in the SDRAM model. It checks the
empty slot reported and the link served, the card inserted and the missing
`MENU.BIN` reported, `MENU.NEW` renamed `MENU.BIN` over the link and the
menu started at the session's end, a reset that starts the menu from the
SDRAM without a card access, and a reset after a word of the image was
changed in the SDRAM, which reads `MENU.BIN` again and restores it.
