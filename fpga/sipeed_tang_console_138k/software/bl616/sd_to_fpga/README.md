# sd_to_fpga: the microSD slot for the FPGA on adapter power

The Tang Console 138K has a second processor next to the FPGA, a Bouffalo
BL616 microcontroller. Behind the board's debug USB-C port it is the USB
debugger (JTAG and UART for the FPGA). It also drives the switch in front of
the microSD slot (a CH445P): the slot goes either to the FPGA or to the BL616.

The BL616's flash holds two images:

| Address | Image | Runs when |
|---|---|---|
| `0x0` | the board's debugger firmware | always first |
| `0x40000` | a secondary image | the board is powered without a PC (a power adapter) |

The retail Tang Console ships with TangCore at `0x40000`, a game-console
firmware that mounts the microSD card itself. On adapter power the slot is then
the BL616's, and the aRVern boot loader reports *No SD card*. On PC power the
debugger firmware runs alone and the slot stays the FPGA's.

`sd_to_fpga` is a secondary image that does nothing but give the slot to the
FPGA: it drives `TF_SDIO_SEL` (BL616 GPIO16) low, leaves the slot's BL616-side
lines (GPIO10 to GPIO15) as inputs, and idles. With it at `0x40000` the aRVern
SoC reads its card on adapter power as on PC power.

It replaces the image at `0x40000`: on a retail board, TangCore no longer starts.
Back it up first (below); `flash.sh restore` puts it back.

## Installing it

You need Bouffalo's SDK (its flash tool) and the board in the BL616's update
mode. The flash tool for macOS is an x86-64 program (on Apple silicon it needs
Rosetta 2).

1. **Update mode.** Disconnect every cable from the board. Hold the BL616's
   **BOOT** button, connect the debug USB-C port to the computer, then release
   the button. The port shows up as a USB CDC serial port
   (`/dev/cu.usbmodem…` on macOS, `/dev/ttyACM…` on Linux, a COM port on
   Windows), instead of the debugger's two serial ports.
   On the retail console, BOOT is on the **underside** of the board, next to the
   debug USB-C port. The buttons on the edge and on the cover are not BOOT.
2. **Back up** the two images:

   ```
   BL_SDK_BASE=<sdk> ./flash.sh <port> backup
   ```

   `backup/flash_0x00000.bin` is the debugger firmware, `backup/flash_0x40000.bin`
   the secondary image (TangCore on a retail board). Keep them.
3. **Write** `bin/sd_to_fpga_bl616.bin` (pre-built; `bin/SHA256.txt` gives its
   checksum) at `0x40000`:

   ```
   BL_SDK_BASE=<sdk> ./flash.sh <port> write
   ```

   The debugger firmware at `0x0` is not touched.
4. Disconnect the board. On adapter power the aRVern boot loader now finds the
   card; on PC power nothing changes.

To undo: `./flash.sh <port> restore` writes `backup/flash_0x40000.bin` back,
and `./flash.sh <port> erase` leaves no secondary image at all.

## Building it

```
export BL_SDK_BASE=<sdk>
make CHIP=bl616 BOARD=bl616dk
```

with Bouffalo's RISC-V GCC (`riscv64-unknown-elf-gcc`) on the `PATH` and GNU
Make 4 or later (the SDK's build uses `$(file …)`). The image is
`build/build_out/sd_to_fpga_bl616.bin`; copy it to `bin/` to flash it with
`flash.sh`. Only that file goes to the board: the build also produces a boot2
image, a partition table and eFuse data, which belong to a whole-chip flash and
must not be written.
