#!/usr/bin/env python3
#----------------------------------------------------------------------------
#          _    _           Family:    aRVern System IPs
#         / \__/ \          Script:    demo_video.py
#        /   /\   \         --------------------------------------------
#    ===/   /=========      Copyright: (c) 2026, aRVern-dev
#      /   / RV \   \       Contact:   arvernsilicon@gmail.com
#     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
#
# SPDX-License-Identifier: BSD-3-Clause
# Full license text is available in the LICENSE file at the repository root.
#----------------------------------------------------------------------------
# Video of a program on the board through a J-Link, at the board's own pace:
# load and start the ELF from a reset (or attach to the running program),
# halt at every frame (a software breakpoint on the function that presents
# one: the core has no triggers) or every --every milliseconds, wait for the GPU queue to drain, read
# the frame the refresh shows with its colours, write it as a PNG and resume.
#
# The ACLINT keeps counting while the core is halted (dcsr.stoptime reaches
# Belenos only), so at every halt the script reads MTIME and writes it back
# before resuming: the program sees no time pass while it is halted, and
# MTIME stamps every frame. A program paced by the clock (games, LVGL) is
# assembled on those stamps (ffmpeg concat, resampled to --fps); a halt still
# costs it a few milliseconds (the J-Link's latency between the halt and the
# MTIME read). A demo_kit demo is paced by the refresh, which keeps running
# while the core is halted: one video frame per frame wait, at --fps.
#
#   demo_video.py [-o out.mp4] [--break SYM] [--every MS] [--seconds S]
#                 [--skip S] [--press BTN@S[/HOLD],..] [--pace frames|clock] [--max-frames N] [--fps 60] [--scale 2] [--frames DIR]
#                 [--keep] [--attach] [--speed KHZ] app
#
# 'app' is a directory under ../apps or an ELF. --break takes a comma-separated
# list. Without --break or --every: blns_wait_frame and wait_fence_frame
# (demo_kit, audio_player), DG_DrawFrame (freedoom),
# SDL_RenderPresent (wolf4SDL), TANG_Present (keen4), flush_cb (lvgl_demo),
# SystemStub_Tang::updateScreen (flashback),
# else a halt every 33 ms. A demo_kit demo stops after one pass through its
# scenes (demo_pass_done); anything else after --seconds of board time.
# Needs JLinkExe, riscv-none-elf-nm and ffmpeg on PATH; the FPGA programmed;
# the program's data on the card when it reads any.
#----------------------------------------------------------------------------
import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
APPS = os.path.join(HERE, "..", "apps")
sys.path.insert(0, os.path.join(APPS, "boot_menu", "tools"))
from sdlink import JLink, SdLinkError                       # noqa: E402  J-Link Commander on a pty

BLNS_BASE = 0x10050000         # tang_board.h BOARD_BLNS_BASE
VRAM_BASE = 0x82000000         # tang_board.h BOARD_VRAM_BASE
GPU_STAT  = BLNS_BASE + 0x104
REG_NR    = 0x58 // 4          # BLNS_ID .. LUT_ROT
LUT_WIN   = BLNS_BASE + 0x800  # LUT bank 0 in the register port (bank 1 at +0x400)
MTIME     = 0x0200BFF8         # tang_board.h BOARD_ACLINT_BASE, CLINT layout
MTIME_HZ  = 5642361            # tang_board.h BOARD_MTIME_HZ
APP_ENTRY = 0x40000000         # every SDRAM program starts there (boot_menu stub.S)
SDRAM_UC  = 0x10000000         # tang_board.h BOARD_SDRAM_UC_BASE - BOARD_SDRAM_BASE
ICACHE    = 0x10046000         # tang_board.h BOARD_ICACHE_BASE (arv_cache.md registers)
DCSR_STOP = 0x600              # dcsr.stopcount | stoptime

BUTTONS = {n: 1 << k for k, n in enumerate(["LEFT", "RIGHT", "UP", "DOWN", "A", "B", "X", "Y",
                                             "SELECT", "START", "L", "R"])}   # apb_usb_host_hid.h
PRESENT = ["blns_wait_frame", "DG_DrawFrame", "SDL_RenderPresent", "TANG_Present", "flush_cb",
           "_ZN12_GLOBAL__N_115SystemStub_Tang12updateScreenEi"]   # flashback: SystemStub_Tang::updateScreen


def elf_of(app):
    if app.endswith(".elf"):
        return os.path.abspath(app)
    name = os.path.basename(os.path.normpath(app))
    return os.path.abspath(os.path.join(APPS, name, name + ".elf"))


def symbols(elf):
    out = subprocess.run(["riscv-none-elf-nm", elf], capture_output=True, text=True, check=True).stdout
    found = {}
    for line in out.splitlines():
        f = line.split()
        if len(f) == 3 and f[1] in "TtDdBb":
            found.setdefault(f[2], int(f[0], 16))
    return found


def png_rgb(path, w, h, rgb):
    raw = b"".join(b"\x00" + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    with open(path, "wb") as fh:
        fh.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                 chunk(b"IDAT", zlib.compress(raw, 1)) + chunk(b"IEND", b""))


class Board:
    def __init__(self, speed):
        for attempt in range(5):
            try:
                self.j = JLink(speed)
                break
            except SdLinkError as e:
                if "maximum number of connections" not in str(e) or attempt == 4:
                    raise
                time.sleep(2.0)

    def cmd(self, line, timeout=30.0):
        return self.j.cmd(line, timeout)

    def rd(self, addr, n=1):
        if n <= 8:                                  # mem32 counts in hex: bulk reads go through savebin
            return self.j.rd(addr, n)
        data = self.j.read_bytes(addr, 4 * n)
        return list(struct.unpack("<%dI" % n, data[:4 * n]))

    def wr(self, addr, value):
        self.j.wr(addr, value)

    def read_bytes(self, addr, n):
        return self.j.read_bytes(addr, n)

    def reg(self, name):
        m = re.search(r"%s = 0x([0-9A-Fa-f]+)" % name, self.cmd("rreg %s" % name), re.I)
        return int(m.group(1), 16)

    def halted(self):
        return "not halted" not in self.cmd("IsHalted")

    def mtime(self):
        lo, hi = self.rd(MTIME, 2)
        return hi << 32 | lo

    def set_mtime(self, t):
        lo, hi = t & 0xFFFFFFFF, t >> 32
        if self.rd(MTIME + 4)[0] != hi:
            self.wr(MTIME + 4, hi)
        self.wr(MTIME, lo)

    def close(self):
        self.j.close()


class Breaks:
    """Software breakpoints the debugger sets itself: J-Link's go writes its
    ebreak back through the D-cache, where the I-cache never sees it. Here the
    instruction is written through the uncached alias and its I-cache line
    invalidated; a hit is stepped with the original instruction back"""

    def __init__(self, b, addrs):
        self.b, self.orig = b, {}
        for a in addrs:
            w = b.rd((a & ~3) + SDRAM_UC, 2)
            v = (w[0] | w[1] << 32) >> (8 * (a & 2))
            self.orig[a] = v & 0xFFFF if (v & 3) != 3 else v & 0xFFFFFFFF
            self.put(a, 0x9002 if (v & 3) != 3 else 0x00100073)   # c.ebreak / ebreak

    def put(self, a, ins):
        b = self.b
        b.cmd("w2 %08X %04X" % (a + SDRAM_UC, ins & 0xFFFF))
        if (ins & 3) == 3:
            b.cmd("w2 %08X %04X" % (a + 2 + SDRAM_UC, ins >> 16))
        b.wr(ICACHE + 0x10, a)                      # MAINT_ADDR, MAINT_SIZE, MAINT_CMD = invalidate
        b.wr(ICACHE + 0x14, 4)
        b.wr(ICACHE + 0x18, 1)
        for _ in range(100):
            if not (b.rd(ICACHE + 0x04)[0] >> 2) & 1:  # STATUS.MAINT_BUSY
                break

    def step_over(self, a):
        self.put(a, self.orig[a])
        self.b.cmd("s")
        self.put(a, 0x9002 if (self.orig[a] & 3) != 3 else 0x00100073)

    def remove(self):
        for a, ins in self.orig.items():
            self.put(a, ins)


def palette(b, r, pal_addr):
    """The 256 colours of an indexed frame: the LUT bank REFR_BANK selects with
    LUT_ROT applied; with the LUT off, demo_kit's pal[], else RGB332"""
    lutcfg, rot = r[0x50 // 4], r[0x54 // 4]
    if lutcfg & 1:
        lut = b.rd(LUT_WIN + ((lutcfg >> 1) & 1) * 0x400, 256)
        first, last, off = rot & 255, (rot >> 8) & 255, (rot >> 16) & 255
        if first <= last and off:
            def look(v):
                if not first <= v <= last:
                    return v
                e = v + off
                return (e - (last - first + 1)) & 255 if e > last else e
            lut = [lut[look(v)] for v in range(256)]
    elif pal_addr is not None:
        lut = b.rd(pal_addr, 256)
    else:
        lut = [((v >> 5) * 255 // 7) << 16 | (((v >> 2) & 7) * 255 // 7) << 8 | (v & 3) * 255 // 3
               for v in range(256)]
    return [bytes(((p >> 16) & 255, (p >> 8) & 255, p & 255)) for p in lut]


def geometry(r):
    mode  = r[0x10 // 4] & 7
    bpp   = (1, 2, 4, 8, 16)[mode] if mode <= 4 else 8
    w, h  = r[0x20 // 4] & 0xFFFF, r[0x20 // 4] >> 16
    dbl   = (r[0x24 // 4] >> 4) & 1
    fbase = r[0x40 // 4 + (r[0x30 // 4] & 3)]
    return bpp, w, h, dbl, fbase


def frame(b, pal_addr):
    """(w, h, RGB bytes) of the frame the refresh shows, read until the
    display registers are the same before and after the pixels"""
    bpp = w = h = dbl = fbase = fw = fh = bit0 = 0
    vram, pal = b"", None
    for _ in range(8):
        r = b.rd(BLNS_BASE, REG_NR)
        bpp, w, h, dbl, fbase = geometry(r)
        fw, fh = ((w + 1) // 2, (h + 1) // 2) if dbl else (w, h)
        bit0 = fbase * bpp
        a0   = bit0 // 32 * 4
        nby  = ((bit0 % 32 + fw * fh * bpp + 31) // 32) * 4
        vram = b.read_bytes(VRAM_BASE + a0, nby)
        pal  = palette(b, r, pal_addr) if bpp <= 8 else None
        if geometry(b.rd(BLNS_BASE, REG_NR)) == (bpp, w, h, dbl, fbase):
            break
    bit0 %= 32
    if bpp == 16:
        px = []
        for k in range(fw * fh):
            v = vram[bit0 // 8 + 2 * k] | (vram[bit0 // 8 + 2 * k + 1] << 8)
            px.append(bytes((((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31)))
    elif bpp == 8:
        px = [pal[v] for v in vram[bit0 // 8:bit0 // 8 + fw * fh]]
    else:
        m = (1 << bpp) - 1
        px = [pal[(vram[(bit0 + k * bpp) // 8] >> ((bit0 + k * bpp) % 8)) & m] for k in range(fw * fh)]
    if dbl:
        rows = [b"".join(p * 2 for p in px[y * fw:(y + 1) * fw])[:w * 3] for y in range(fh)]
        return w, h, b"".join(rows[y // 2] for y in range(h))
    return w, h, b"".join(px)


def wait_halt(b, timeout):
    end = time.time() + timeout
    while time.time() < end:
        if b.halted():
            return True
        time.sleep(0.002)
    return False


def gpu_drain(b):
    for _ in range(200):
        st = b.rd(GPU_STAT)[0]
        if (st >> 16) & 1 and not (st >> 20) & 3:
            return


def assemble(ffmpeg, fdir, stamps, fps, scale, out):
    """The PNGs on their MTIME stamps, resampled to fps"""
    lst = os.path.join(fdir, "frames.txt")
    with open(lst, "w") as fh:
        for k, t in enumerate(stamps):
            d = (stamps[k + 1] - t) if k + 1 < len(stamps) else 1.0 / fps
            fh.write("file 'f%06d.png'\nduration %.6f\n" % (k, max(d, 1e-4)))
        fh.write("file 'f%06d.png'\n" % (len(stamps) - 1))
    k = max(1, scale)
    subprocess.run([ffmpeg, "-y", "-loglevel", "error", "-f", "concat", "-safe", "0", "-i", lst,
                    "-vf", f"fps={fps},scale=iw*{k}:ih*{k}:flags=neighbor", "-c:v", "libx264",
                    "-pix_fmt", "yuv420p", "-crf", "16", out], check=True)


def main():
    ap = argparse.ArgumentParser(description="Video of a program on the board over J-Link")
    ap.add_argument("app")
    ap.add_argument("-o", "--out", default="", help="video file (default: <app>.mp4)")
    ap.add_argument("--break", dest="brk", default="", help="function presenting a frame (default: by app)")
    ap.add_argument("--every", type=float, default=0.0, help="halt every MS ms of board time instead")
    ap.add_argument("--seconds", type=float, default=30.0, help="board time to record (default 30)")
    ap.add_argument("--skip", type=float, default=0.0, help="seconds to run freely before recording")
    ap.add_argument("--press", default="",
                    help="gamepad presses during --skip: BUTTON@SECONDS[/HOLD],... (held 0.25 s by default; "
                         "the program's arv_pad_inject)")
    ap.add_argument("--pace", choices=["frames", "clock"], default="",
                    help="frames: one video frame per frame wait (demo_kit default); clock: MTIME stamps")
    ap.add_argument("--max-frames", type=int, default=0, help="stop after N frames")
    ap.add_argument("--fps", type=int, default=60, help="video frame rate (default 60)")
    ap.add_argument("--scale", type=int, default=2, help="pixel scale of the video (default 2)")
    ap.add_argument("--frames", default="", help="directory for the PNGs (default: a temporary one)")
    ap.add_argument("--keep", action="store_true", help="keep the PNGs")
    ap.add_argument("--attach", action="store_true", help="capture the running program, no load")
    ap.add_argument("--timeout", type=float, default=10.0, help="longest frame, seconds of wall time")
    ap.add_argument("--speed", type=int, default=25000, help="JTAG clock in kHz (default 25000)")
    ap.add_argument("--ffmpeg", default="ffmpeg", help="ffmpeg executable (default: on PATH)")
    args = ap.parse_args()

    elf  = elf_of(args.app)
    name = os.path.splitext(os.path.basename(elf))[0]
    out  = args.out or f"{name}.mp4"
    sym  = symbols(elf)
    brk  = None
    if not args.every:
        brk = args.brk or next((s for s in PRESENT if s in sym), None)
        if brk == "blns_wait_frame" and "wait_fence_frame" in sym:
            brk += ",wait_fence_frame"              # demo_kit's other frame wait
        for s in (brk or "").split(","):
            if s not in sym:
                sys.exit(f"{elf}: no symbol {s}")
    every = args.every or (0.0 if brk else 33.0)
    pace  = args.pace or ("frames" if brk and brk.startswith("blns_wait_frame") else "clock")
    done_at = sym.get("demo_pass_done")
    fdir = args.frames or tempfile.mkdtemp(prefix=f"{name}_frames_")
    os.makedirs(fdir, exist_ok=True)

    b = Board(args.speed)
    b.cmd("h")
    if not args.attach:
        b.cmd("r")                                  # SoC reset, halted at the reset vector:
        b.cmd(f"loadfile {elf}", 300.0)             # caches off, the image goes to the SDRAM
        b.cmd(f"SetPC 0x{APP_ENTRY:08X}")
    b.cmd("wreg DCSR, 0x%08X" % (b.reg("DCSR") & ~DCSR_STOP))  # Belenos keeps refreshing
    bps = None
    print(f"{name}: {'break on ' + brk if brk else 'a halt every %g ms' % every}, "
          f"{args.seconds:g} s of board time", flush=True)

    stamps, frames, t_wall, t_last = [], 0, time.time(), None
    try:
        if args.skip:                               # free run, then halt wherever it is
            presses = []
            for p in filter(None, args.press.split(",")):
                btn, at = p.split("@")
                at, _, hold = at.partition("/")
                presses += [(float(at), BUTTONS[btn.upper()]), (float(at) + float(hold or 0.25), 0)]
            if presses and "arv_pad_inject" not in sym:
                sys.exit(f"{elf}: no arv_pad_inject for --press")
            b.cmd("g")
            t_run = time.time()
            for at, v in sorted(presses):
                time.sleep(max(0.0, at - (time.time() - t_run)))
                b.cmd("h")
                b.wr(sym["arv_pad_inject"], v)
                b.cmd("g")
            time.sleep(max(0.0, args.skip - (time.time() - t_run)))
            b.cmd("h")
        if brk:                                     # the core has no triggers: software breakpoints
            bps = Breaks(b, [sym[s] for s in brk.split(",")] + ([done_at] if done_at is not None else []))
        t0 = b.mtime()
        b.cmd("g")
        while not args.max_frames or frames < args.max_frames:
            if brk:
                if not wait_halt(b, args.timeout):
                    print(f"no frame within {args.timeout} s: stopping")
                    break
            else:
                time.sleep(every / 1000.0)
                b.cmd("h")
            t = b.mtime()                           # board time: frozen from here to 'g'
            if done_at is not None and b.reg("PC") == done_at:
                print("one pass done")
                break
            tb = (t - t0) / MTIME_HZ if pace == "clock" else frames / args.fps
            gpu_drain(b)
            w, h, rgb = frame(b, sym.get("pal"))
            png_rgb(os.path.join(fdir, f"f{frames:06d}.png"), w, h, rgb)
            stamps.append(tb)
            frames += 1
            if frames % 50 == 0:
                el = time.time() - t_wall
                print(f"{frames} frames, board {tb:.1f} s, wall {el:.0f} s ({el / frames:.2f} s/frame)",
                      flush=True)
            if tb >= args.seconds:
                break
            if brk:
                pc = b.reg("PC")
                if pc in bps.orig:
                    bps.step_over(pc)
            b.set_mtime(t)
            b.cmd("g")
    finally:
        try:
            b.cmd("h")
            if bps:
                bps.remove()
        except SdLinkError:
            pass
        b.cmd("g")
        b.close()

    print(f"{frames} frames captured in {time.time() - t_wall:.0f} s"
          + (f", {stamps[-1]:.1f} s of board time" if stamps else ""))
    if frames:
        open(os.path.join(fdir, "stamps.txt"), "w").write("".join("%.6f\n" % s for s in stamps))
        assemble(args.ffmpeg, fdir, stamps, args.fps, args.scale, out)
        print(f"{out}: {stamps[-1]:.1f} s at {args.fps} fps")
    if not args.keep and not args.frames:
        shutil.rmtree(fdir)


if __name__ == "__main__":
    main()
