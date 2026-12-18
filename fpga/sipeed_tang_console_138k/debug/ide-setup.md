# IDE remote-debug setup (`:3333`)

OpenOCD (`arvern-ft232h-gdb.cfg`) and `arvern-gdbserver` (`run-gdbserver.sh`) both
provide a GDB server on `localhost:3333` for the board's default JTAG build (`DTM_TYPE = 0`; for the other transports see [`README.md`](README.md)). Start
one of those, then point the IDE's remote-GDB configuration at that port. Use the RISC-V bare-metal GDB
(`riscv-none-elf-gdb`); build the ELF with `-Og` or `-O0` so that stepping follows the source
(`make TC_OPT=-Og` in `../software/apps/demo_leds`).

## VSCode

**Native (`cppdbg`, ms-vscode.cpptools)** — `.vscode/launch.json`, with
`fpga/sipeed_tang_console_138k` opened as the workspace folder:

```jsonc
{
  "version": "0.2.0",
  "configurations": [
    {
      "name": "aRVern: GDB on :3333",
      "type": "cppdbg",
      "request": "launch",
      "program": "${workspaceFolder}/software/apps/demo_leds/demo_leds.elf",
      "cwd": "${workspaceFolder}",
      "MIMode": "gdb",
      "miDebuggerPath": "riscv-none-elf-gdb",
      "miDebuggerServerAddress": "localhost:3333",
      "setupCommands": [
        { "text": "set architecture riscv:rv32" },
        { "text": "-enable-pretty-printing" }
      ],
      "postRemoteConnectCommands": [
        { "text": "monitor reset halt" },
        { "text": "load" }
      ],
      "stopAtConnect": true
    }
  ]
}
```

## CLion

**Run ▸ Edit Configurations… ▸ + ▸ GDB Remote Debug**:

| Field | Value |
|---|---|
| **'target remote' args** | `localhost:3333` |
| **GDB** | `riscv-none-elf-gdb` (or *Bundled*, if the bundled GDB supports RISC-V) |
| **Symbol file** | `…/software/apps/demo_leds/demo_leds.elf` |

Then make `monitor reset halt` and `load` run on connect with a project `.gdbinit`
(GDB loads it only from a directory on its `auto-load safe-path`). GDB reads the file
before CLion connects, so the commands go in a hook on `target remote`:

```
define target hookpost-remote
  monitor reset halt
  load
end
```

Do **not** source [`arvern.gdbinit`](arvern.gdbinit)
from CLion: it opens its own connection to `:3333`. It is for command-line GDB
(`riscv-none-elf-gdb -x arvern.gdbinit …/demo_leds.elf`).

> **The reset command must be `monitor reset halt`, never a bare `monitor reset`.**
> OpenOCD's no-argument `reset` means **`reset run`**, so the hart restarts and *runs*;
> the `Z0` (insert breakpoint) packet the IDE sends immediately afterwards then fails:
>
> ```
> Warn : target arvern.cpu is not halted (add breakpoint)
> Error: can't add breakpoint: target running
> ```
>
> CLion emits this reset itself, from **Settings ▸ Build, Execution, Deployment ▸ Debug
> Profiles ▸ Device Settings ▸ "Reset device commands"** (with *reset after upload*).
> Its default is `monitor reset`, and GDB servers disagree on what a bare `reset`
> does:
>
> | GDB server | bare `monitor reset` |
> |---|---|
> | [`arvern-gdbserver`](https://github.com/Arvern-Silicon/arvern-tools) | **halts** (every reset variant does) |
> | SEGGER J-Link GDB Server | **halts** — *"Resets and halts the target CPU"*; you resume with `monitor go` |
> | OpenOCD | **runs** — no-argument `reset` is `reset run` |
>
> So **set it to `monitor reset halt`**, which OpenOCD and `arvern-gdbserver` both
> accept. The setting is IDE-wide: check it again when you switch to another board or
> server.
>
> Keep *reset after upload* enabled: resuming after an upload would run with a PC
> pointing into code that was just overwritten.
>
> To see which form the IDE sends, read an OpenOCD `-d3` log: `qRcmd,7265736574` is
> `reset`, `qRcmd,72657365742068616c74` is `reset halt`.
>
> If the reset command cannot be edited, adding this to the cfg *after* `init` (OpenOCD
> does not register `reset` until then) makes the no-argument form halt while leaving
> explicit `reset run` / `reset halt` untouched:
>
> ```tcl
> rename reset ocd_reset_orig
> proc reset {args} {
>     if {[llength $args] == 0} { ocd_reset_orig halt } else { eval ocd_reset_orig $args }
> }
> ```
>
> Prefer fixing the IDE's reset command to redefining a standard OpenOCD command.

> Attaching does **not** reset the hart (the `gdb-attach` event only halts it), so GDB
> stops wherever the program happens to be. A breakpoint *behind* that PC will never be
> hit — `break main` on an already-running `demo_leds` looks like a hang, because the demo
> spins inside `main` and never re-enters it. `monitor reset halt` before setting
> breakpoints avoids this, which is why the connect commands above start with it.

> If CLion/VSCode cannot find `riscv-none-elf-gdb` (common on macOS when launched
> from the Dock), give the absolute path to it or start the IDE from a terminal
> that has the toolchain `bin/` on `PATH`.

See [`arvern-tools/doc/tools/gdbserver.md`](https://arvern-silicon.com/docs/tools/gdbserver/)
(sibling checkout: [`../../../../arvern-tools/doc/tools/gdbserver.md`](https://arvern-silicon.com/docs/tools/gdbserver/))
for the server side (monitor commands, CSR/`priv` registers, reset semantics).
