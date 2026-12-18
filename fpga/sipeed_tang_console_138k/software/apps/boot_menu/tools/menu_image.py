#!/usr/bin/env python3
#----------------------------------------------------------------------------
#          _    _           Family:    aRVern System IPs
#         / \__/ \          Script:    menu_image.py (boot_menu)
#        /   /\   \         --------------------------------------------
#    ===/   /=========      Copyright: (c) 2026, aRVern-dev
#      /   / RV \   \       Contact:   arvernsilicon@gmail.com
#     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
#
# SPDX-License-Identifier: BSD-3-Clause
# Full license text is available in the LICENSE file at the repository root.
#----------------------------------------------------------------------------
"""The menu image from the menu's ELF, after the link:

    menu_image.py boot_menu.elf MENU.BIN

The image runs from 0x41F00000 (link.ld) and starts with its header
(startup.S): "AMNU", its size (bytes, the header included), the CRC-32
(that of zlib) of the bytes after the header, and the entry point. The CRC
is written into the header, in the ELF itself (so that the ELF loaded over
the debugger is an image the boot loader accepts at the next reset) and in
the binary, which is the image byte for byte: what the boot loader reads
from the card's /MENU.BIN to 0x41F00000. Pure Python."""
import struct, sys, zlib

BASE, MAGIC, HDR = 0x41F00000, 0x554E4D41, 16
MAX = 0xF0000                       # up to the SD link's buffer (sdlink_srv.h)


def main():
    elf_path, out_path = sys.argv[1], sys.argv[2]
    elf = bytearray(open(elf_path, "rb").read())
    if elf[:4] != b"\x7fELF" or elf[4] != 1:
        sys.exit("%s: not a 32-bit ELF file" % elf_path)
    phoff, = struct.unpack_from("<I", elf, 28)
    phentsize, phnum = struct.unpack_from("<HH", elf, 42)
    img, hdr_off = bytearray(), None
    for i in range(phnum):
        p_type, p_offset, _, p_paddr, p_filesz = struct.unpack_from("<5I", elf, phoff + i * phentsize)
        if p_type != 1 or p_filesz == 0:            # PT_LOAD with file contents
            continue
        if not (BASE <= p_paddr and p_paddr + p_filesz <= BASE + MAX):
            sys.exit("%s: a segment at 0x%08x (+%d bytes) is outside the menu's 0x%08x..0x%08x"
                     % (elf_path, p_paddr, p_filesz, BASE, BASE + MAX))
        off = p_paddr - BASE
        if off == 0:
            hdr_off = p_offset
        if len(img) < off + p_filesz:
            img.extend(bytes(off + p_filesz - len(img)))
        img[off:off + p_filesz] = elf[p_offset:p_offset + p_filesz]
    if hdr_off is None:
        sys.exit("%s: no segment at 0x%08x (the header)" % (elf_path, BASE))
    magic, size, _, entry = struct.unpack_from("<4I", img, 0)
    if magic != MAGIC or size != len(img) or size % 4:
        sys.exit("%s: header magic 0x%08x size %d, the image %d bytes" % (elf_path, magic, size, len(img)))
    crc = zlib.crc32(img[HDR:])
    struct.pack_into("<I", img, 8, crc)
    struct.pack_into("<I", elf, hdr_off + 8, crc)
    open(elf_path, "wb").write(elf)
    open(out_path, "wb").write(img)
    print("menu_image: %s, %d bytes, CRC-32 %08X, entry 0x%08x" % (out_path, size, crc, entry))


if __name__ == "__main__":
    main()
