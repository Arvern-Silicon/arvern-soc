# sdlink — the SD card over the J-Link

The board side of the SD link. A host reads and writes the files of the
microSD card through a J-Link while the core runs; the program on the board
performs the file operations with its FatFs. The host writes a command to a
mailbox in the last 512 bytes of the SDRAM (`0x51FFFE00`, in the uncached
alias; the data buffer below it starts at `0x51FF0000` and holds 65 024 bytes)
and the program answers. [`sdlink_srv.h`](sdlink_srv.h) describes the protocol
and the commands (list, stat, read, write, mkdir, rename, delete, CRC-32).

The [boot menu](../../apps/boot_menu/README.md) serves the link in a session shown
in a box on the screen ([`sdlink.c`](../../apps/boot_menu/sdlink.c)); the
[boot loader](../../apps/boot_loader/README.md) serves it when it has no
menu to start. The host tool is
[`boot_menu/tools/sdlink.py`](../../apps/boot_menu/tools/sdlink.py), which drives
J-Link Commander:

```bash
python3 software/apps/boot_menu/tools/sdlink.py ls /APPS     # from fpga/sipeed_tang_console_138k
```

The host reads the mailbox at its fixed address and checks its magic word, which
`sdlink_srv_init()` writes; the mailbox also gives the data buffer's address and size.

A program first calls `sdlink_srv_init()` to announce the mailbox, then
serves the link with three calls: `sdlink_pending()` at each poll returns the
waiting command (0 for none); `sdlink_run()` and `sdlink_answer(status)`
execute and answer it. To refuse a command, call `sdlink_answer()` alone with
an `SDLINK_ERR_*` code.
