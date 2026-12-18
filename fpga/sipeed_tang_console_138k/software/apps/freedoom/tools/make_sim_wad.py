#!/usr/bin/env python3
#----------------------------------------------------------------------------
#          _    _           Family:    aRVern System IPs
#         / \__/ \          Script:    make_sim_wad.py (freedoom)
#        /   /\   \         --------------------------------------------
#    ===/   /=========      Copyright: (c) 2026, aRVern-dev
#      /   / RV \   \       Contact:   arvernsilicon@gmail.com
#     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
#
# SPDX-License-Identifier: BSD-3-Clause
# Full license text is available in the LICENSE file at the repository root.
#----------------------------------------------------------------------------
# The simulation's IWAD: the full one (28.8 MB) does not fit the simulated
# card, nor would reading it at start-up be quick. Every lump keeps its name
# and place in the directory (the engine looks lumps up by name and number);
# the lumps a run reads keep their contents, the others are left empty. The
# lumps read come from the host build's log of the same run (host/dg_host
# -lumplog), which reads what the Tang build reads for the same arguments.
#
#   tools/make_sim_wad.py IWAD LUMPLOG OUT
#----------------------------------------------------------------------------
import struct, sys


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__ if __doc__ else "usage: make_sim_wad.py IWAD LUMPLOG OUT")
    iwad, log, out = sys.argv[1:]
    w = open(iwad, "rb").read()
    ident, n, diroff = struct.unpack("<4sII", w[:12])
    lumps = [struct.unpack("<II8s", w[diroff + 16 * i:diroff + 16 * i + 16]) for i in range(n)]
    reads = [tuple(map(int, line.split())) for line in open(log) if line.strip()]
    order = sorted(range(n), key=lambda i: lumps[i][0])
    keep = set()
    for pos, length in reads:                       # the lumps a read overlaps
        for i in order:
            lo, size, _ = lumps[i]
            if size and lo < pos + length and pos < lo + size:
                keep.add(i)
    data = bytearray(12)
    entries = []
    for i, (lo, size, name) in enumerate(lumps):
        if i in keep:
            entries.append((len(data), size, name))
            data += w[lo:lo + size]
            data += b"\0" * (-len(data) & 3)
        else:
            entries.append((0, 0, name))
    struct.pack_into("<4sII", data, 0, ident, n, len(data))
    for e in entries:
        data += struct.pack("<II8s", *e)
    open(out, "wb").write(data)
    print("%s: %d of %d lumps kept, %d bytes" % (out, len(keep), n, len(data)))


if __name__ == "__main__":
    main()
