#!/usr/bin/env python3
# ----------------------------------------------------------------------------
#          _    _           Family:    aRVern System IPs
#         / \__/ \          File:      sdram_image.py
#        /   /\   \         --------------------------------------------
#    ===/   /=========      Copyright: (c) 2026, aRVern-dev
#      /   / RV \   \       Contact:   arvernsilicon@gmail.com
#     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
#
# SPDX-License-Identifier: BSD-3-Clause
# Full license text is available in the LICENSE file at the repository root.
# ----------------------------------------------------------------------------
# A program image (Intel HEX) for the bench's memories (tb_arvern_fpga.v):
#   pmem.mem                       the program memory's part (0x20000000, up
#                                  to --rom-size bytes), a $readmemh word image
#                                  ("@<word address>" and words) for
#                                  bin/mem_banks.py
# and the part from 0x40000000 (the SDRAM):
#   sdram_cs0.mem, sdram_cs1.mem   $readmemh images of each chip's array,
#                                  "@<index> <halfword>", index = {bank, row,
#                                  column} as arv_sdram_controller addresses it
#                                  (word address = {cs, bank, row, column
#                                  word}, the low half at column {word, 0})
# When the image has code in the SDRAM and nothing in the program memory,
# pmem.mem holds a jump to its entry point (the start address record; else
# 0x40000000), what the boot loader or the boot menu does after loading it.
#
#   sdram_image.py <ihex> --rom-size <bytes> [--nr-cs 1] [--pmem pmem.mem]
# ----------------------------------------------------------------------------
import argparse

SDRAM_BASE = 0x40000000
ROW_W, COL_W = 13, 9

ap = argparse.ArgumentParser()
ap.add_argument("ihex")
ap.add_argument("--nr-cs", type=int, default=1)
ap.add_argument("--rom-size", type=int, required=True, help="program memory size (bytes)")
ap.add_argument("--pmem", default="pmem.mem", help="program memory image written")
a = ap.parse_args()

size = a.nr_cs * 32 * 1024 * 1024
data = {}                                   # byte address -> byte
upper = 0
entry = SDRAM_BASE
with open(a.ihex) as f:
    for line in f:
        line = line.strip()
        if not line.startswith(":"):
            continue
        n = int(line[1:3], 16)
        off = int(line[3:7], 16)
        typ = int(line[7:9], 16)
        rec = bytes.fromhex(line[9:9 + 2 * n])
        if typ == 0:
            base = upper + off
            for i, b in enumerate(rec):
                data[base + i] = b
        elif typ == 4:
            upper = int.from_bytes(rec, "big") << 16
        elif typ == 2:
            upper = int.from_bytes(rec, "big") << 4
        elif typ == 5:
            entry = int.from_bytes(rec, "big")

words = {}
pwords = {}
for ad, b in data.items():
    if SDRAM_BASE <= ad < SDRAM_BASE + size:
        w = (ad - SDRAM_BASE) >> 2
        words[w] = words.get(w, 0) | (b << (8 * (ad & 3)))
    elif 0x20000000 <= ad < 0x20000000 + a.rom_size:
        w = (ad - 0x20000000) >> 2
        pwords[w] = pwords.get(w, 0) | (b << (8 * (ad & 3)))
    else:
        raise SystemExit("sdram_image: a byte at 0x%08x is outside the program memory and the SDRAM" % ad)
pmem_used = bool(pwords)

out = [[], []]
for w in sorted(words):
    cs = (w >> (2 + ROW_W + COL_W - 1)) & 1 if a.nr_cs > 1 else 0
    bank = (w >> (ROW_W + COL_W - 1)) & 3
    row = (w >> (COL_W - 1)) & ((1 << ROW_W) - 1)
    colw = w & ((1 << (COL_W - 1)) - 1)
    idx = (bank << (ROW_W + COL_W)) | (row << COL_W) | (colw << 1)
    out[cs].append("@%x %04x" % (idx, words[w] & 0xFFFF))
    out[cs].append("@%x %04x" % (idx + 1, words[w] >> 16))
for cs in range(2):
    with open("sdram_cs%d.mem" % cs, "w") as f:
        f.write("// SDRAM chip %d image (sdram_image.py)\n" % cs)
        f.write("\n".join(out[cs]) + ("\n" if out[cs] else ""))

stub = bool(words) and not pmem_used
if stub:
    hi, lo = (entry + 0x800) & 0xFFFFF000, entry & 0xFFF
    pwords = {0: hi | 0x2b7,                     # lui  t0, %hi(entry)
              1: (lo << 20) | 0x28067}           # jalr x0, %lo(entry)(t0)
with open(a.pmem, "w") as f:
    last = None
    for w in sorted(pwords):
        if last is None or w != last + 1:
            f.write("@%08x\n" % w)
        f.write("%08x\n" % pwords[w])
        last = w
print("sdram_image: %d words in the program memory, %d in the SDRAM%s" %
      (len(pwords), len(words), " (program memory: a jump to 0x%08x)" % entry if stub else ""))
