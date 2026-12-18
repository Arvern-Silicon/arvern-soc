# The first 30 minutes on the Tang Console 138K

From a new board to a game on the screen, then to a breakpoint in your own firmware: flash
the prebuilt bitstream, fill a microSD card, start the boot menu, then connect a debug
adapter and step through a program in GDB. Nothing is built in the FPGA tools; the
firmware build needs only the RISC-V GCC.

## What you need

| Item | Notes |
|---|---|
| Sipeed Tang Console 138K | with the Sipeed SDRAM module on its SDRAM0 header (J9): the programs run from it |
| A display | an HDMI monitor or TV, or the Sipeed 480 × 272 RGB panel |
| A microSD card | FAT32 |
| A USB gamepad or keyboard | in one of the board's two USB host ports |
| A USB-C cable | to the board's USB-C port marked MCU, for FPGA programming |
| A debug adapter (step 5) | a SEGGER J-Link, or an FT232H board, and six jumper wires |
| On the host | the Gowin Programmer (`programmer_cli`, part of Gowin EDA) or `openFPGALoader`; Python 3.10 or later; the xPack RISC-V GCC (`riscv-none-elf-gcc` and `riscv-none-elf-gdb`) for step 5 |

## 1 · Download (5 minutes)

From the [arvern-soc releases](https://github.com/Arvern-Silicon/arvern-soc/releases),
download:

- `tang-console-138k_boot_loader_hdmi.zip`, or `tang-console-138k_boot_loader_lcd.zip`
  for the panel: the bitstream;
- `tang-console-138k_sdcard.zip`: the content of the microSD card (games with their
  freely distributable data, demos, the audio player, the picture viewer, music and
  pictures).

Clone the repositories side by side; step 5 builds firmware from them:

```bash
git clone https://github.com/Arvern-Silicon/arvern-soc.git
git clone https://github.com/Arvern-Silicon/arvern-ips.git
git clone https://github.com/Arvern-Silicon/arvern-belenos.git
git clone https://github.com/Arvern-Silicon/arvern-tools.git     # only for an FT232H
```

## 2 · Prepare the microSD card (5 minutes)

Unzip `tang-console-138k_sdcard.zip` at the root of the FAT32 card: `MENU.BIN` (the boot
menu) and the `APPS` and `MEDIA` folders go there. `README.TXT` on the card describes the
layout; [`sd_install.py`](../software/apps/boot_menu/tools/sd_install.py) adds your own
programs later ([boot menu](../software/apps/boot_menu/README.md#the-card)).

## 3 · Flash the bitstream (5 minutes)

Connect the board's USB-C port marked MCU to the host. Then:

```bash
cd arvern-soc/fpga/sipeed_tang_console_138k/synthesis/gowin
mkdir -p bitstreams && unzip ~/Downloads/tang-console-138k_boot_loader_hdmi.zip -d bitstreams
./2_program_flash.sh boot_loader              # HDMI; ./2_program_flash.sh boot_loader lcd for the panel
```

The flash holds the bitstream: the board starts the boot menu at every power-up.
`./1_program_fpga.sh boot_loader` loads the FPGA only, until the next power-off. Both
scripts use the Gowin Programmer, found on the `PATH` or through `GOWIN_HOME`;
`USE_OFL=1 ./2_program_flash.sh boot_loader` uses `openFPGALoader` instead.

## 4 · Play (5 minutes)

Insert the card, plug in the gamepad or the keyboard, and press `KEY0` (or power the board
again). The boot loader reads `MENU.BIN` from the card and starts the boot menu:

| Gamepad | Keyboard | |
|---|---|---|
| up / down | arrows | move the selection |
| A or Start | Enter or Space | start the program, or open a folder of programs |
| B | Esc | back out of a folder |
| Y | F2 | music on / off |
| L / R | `-` / `=` | volume |

To play Doom, pick **Doom Engine** in the list. Its game picker offers Freedoom: Phase 1
and Freedoom: Phase 2, the free game data that comes with the card
([Doom engine page](../software/apps/freedoom/README.md)).

`KEY0` resets the board and brings the menu back from any program. The
[boot menu page](../software/apps/boot_menu/README.md#using-it) has every control, the
sound outputs, and what the screen shows when the card cannot be read.

If the board runs from a power adapter rather than a PC and the boot loader reports
*No SD card*, the board's BL616 microcontroller has kept the microSD slot for itself:
[`sd_to_fpga`](../software/bl616/sd_to_fpga/README.md) gives it to the FPGA.

## 5 · Step through firmware (10 minutes)

The bitstream's core carries the JTAG debug transport on pins 1–10 of the SDRAM1 header
(J10), the 2 × 20 header along the board's bottom edge. The [debug
page](https://arvern-silicon.com/docs/soc/tang_debug/#wiring--sdram1-header-j10)
locates pin 1 and has the other transports.

### Wire the adapter

| J10 pin | Signal | J-Link (20-pin) | FT232H (I2C-mode switch off) |
|---|---|---|---|
| 1 | 3.3 V reference | 1 · VTref | — |
| 3 | TMS | 7 · TMS | D3 |
| 4 | TCK | 9 · TCK | D0 |
| 5 | TDI | 5 · TDI | D1 |
| 6 | TDO | 13 · TDO | D2 |
| 12 | GND | 4 · GND | GND |

**Never connect anything to J10 pin 11: it is +5 V.** Pin 1 is a 3.3 V reference driven by
the FPGA for the J-Link's VTref, not a supply.

### Build a program for debugging

`demo_leds` animates the two LEDs of the SoM and needs nothing else. Its Makefile takes
the instruction set of the bitstream's core from the RTL:

```bash
cd arvern-soc/fpga/sipeed_tang_console_138k/software/apps/demo_leds
make TC_OPT=-Og              # -Og: the source view follows the code
```

### Start a GDB server

With a J-Link, the SEGGER J-Link GDB Server:

```bash
JLinkGDBServer -device RISC-V -if JTAG -speed 4000 -port 3333 -nogui
```

With an FT232H, `arvern-gdbserver` from `arvern-tools`
([install](https://arvern-silicon.com/docs/tools/)) or OpenOCD
([configs](https://arvern-silicon.com/docs/soc/tang_debug/#configs)):

```bash
cd arvern-soc/fpga/sipeed_tang_console_138k/debug
./run-gdbserver.sh                    # arvern-gdbserver; --openocd for OpenOCD
```

Either way the server listens on `localhost:3333`.

### Load and step

In a second terminal, from `software/apps/demo_leds`:

```bash
riscv-none-elf-gdb -x ../../../debug/arvern.gdbinit demo_leds.elf
```

The script connects, halts the core (in the boot menu), loads the program into the
SDRAM over the debug link and stops at its first instruction, with a temporary
breakpoint on `main`. Then, for instance:

```
(gdb) continue               # runs to main
(gdb) break show_start       # called when a light show starts, every 9 s
(gdb) continue               # the first show starts at once: n = 0
(gdb) continue               # the next one, 9 s later
(gdb) print n                # 1
(gdb) finish                 # back in show_step
(gdb) print show             # 1
(gdb) p/x $mcause            # any CSR by name
(gdb) delete
(gdb) continue               # the LEDs run on
```

The core keeps running while GDB waits: `Ctrl-C` halts it wherever it is. `reload`
loads the program again. `KEY0` brings the boot menu back.

### In VS Code or CLion

Point the IDE's remote-GDB configuration at `localhost:3333`, with
`riscv-none-elf-gdb` and `demo_leds.elf`: the [IDE
page](https://arvern-silicon.com/docs/soc/tang_ide/) has a ready `launch.json`
and the CLion settings. With an FT232H, `make debug` in `demo_leds` opens
[`arvern-minidebug`](https://arvern-silicon.com/docs/tools/minidebug/), a
debugger window with source view, registers, memory and live variables, without GDB.

## Where next

- [The board page](../README.md): the SoC, its memory map, building your own bitstream.
- [The boot menu](../software/apps/boot_menu/README.md): installing your own program on
  the card, and reading and writing the card over the J-Link while the menu runs.
- [The debug page](https://arvern-silicon.com/docs/soc/tang_debug/): the UART,
  I2C and cJTAG transports, and the SEGGER RTT terminal.
- [The demos](https://arvern-silicon.com/demos/): what the programs on the card
  look like.
