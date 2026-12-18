#!/usr/bin/env python3
#----------------------------------------------------------------------------
#          _    _           Family:    aRVern System IPs
#         / \__/ \          Script:    fetch_opl.py (freedoom)
#        /   /\   \         --------------------------------------------
#    ===/   /=========      Copyright: (c) 2026, aRVern-dev
#      /   / RV \   \       Contact:   arvernsilicon@gmail.com
#     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
#
# SPDX-License-Identifier: BSD-3-Clause
# Full license text is available in the LICENSE file at the repository root.
#----------------------------------------------------------------------------
# Fetches the music player of the host tool tools/opl_render (render_music),
# which this repository does not hold: Chocolate Doom (GPL-2.0) at a pinned
# release, only the files the tool compiles (its OPL music player
# i_oplmusic.c with the MIDI and MUS readers, the Nuked OPL3 emulator and the
# OPL callback queue, and the headers they include), each checked against
# its SHA-256, unmodified.
#
#   tools/fetch_opl.py [OUT_DIR]       (default: tools/opl_render/choco/)
#
# OUT_DIR is replaced. The tool links them, so render_music is GPL-2.0; it
# runs on the host only and nothing of it goes on the card but its output.
#----------------------------------------------------------------------------
import hashlib, io, os, shutil, sys, tarfile, urllib.request

COMMIT = "410d96855b5df5410ff591a90efeafa889119224"          # chocolate-doom-3.1.1
URL = "https://codeload.github.com/chocolate-doom/chocolate-doom/tar.gz/" + COMMIT
FILES = {
    "opl/opl_queue.c": "6bad487968bec7cd66732cc3751071e57c228a558496c2c0d5d23221b3534664",
    "opl/opl_queue.h": "1fdc0259467f6801457ba1adbd5943eb335ee6ba34a7944808deeaf24952ba49",
    "opl/opl.h":       "82133cff253a2fcce4feee87e0820bf962e7fced247d9920a2cda74196d68315",
    "opl/opl3.c":      "879237b086d3c6533816f167f81017e3f785f366ef45cb93186475c127d534a7",
    "opl/opl3.h":      "de85ea1afe034d5461e9bb7518e569c5cbc5da59133f49242916dc68d70f4e11",
    "src/d_event.h":   "0ad57c989ee4993a2440e9de5e341102eda48e2ae62c9e05869c9f6156b6d64a",
    "src/d_mode.h":    "bb4ab32d1681e14ff286bb2d3255448709a48d0bb787ab805f31d851972f0ab6",
    "src/d_ticcmd.h":  "96bebe68c88b81a8fb35bfb6e8d74870d792107e1ceabc1c69069ed257aff851",
    "src/deh_main.h":  "c3608548c5809ee23c135e718935f6a3a12c5c7f80c1f7194c284154cee7435c",
    "src/deh_str.h":   "e8e8c414ce1761da10cdc7b127bc0b35855a035201e0fd008d5601bc4d63bd2f",
    "src/doomtype.h":  "5eee86b85b84951444ca4bc2e9b8a91ea5ff65fad054ef33fbeb07081daafa52",
    "src/i_oplmusic.c": "599a3513dbc7f71873f9e1ad2833c776f179d06591c5f6978dcec52ff8ae9ac6",
    "src/i_sound.h":   "22104d94364ed3c7316069a67ba0f7a6a49e064cc8e617494dcd838809e3abdc",
    "src/i_swap.h":    "b9868c3dfa27daea5c81352cfd6604c75fefcb35b79bf37753c21a5bf6108a2a",
    "src/i_system.h":  "42d67b5f34f7a521750283daed9c65e821e44d15b2443468d19a3e4c376e31c6",
    "src/m_misc.h":    "fdbf5fb4a5acb566da0882c3241fae7dab768b6ccf4f97e2e1ebabf9e95b3032",
    "src/memio.c":     "1edbd3d198dd64afbb3c201555f7d8a6377193dc00880f1062b2845ef1d64432",
    "src/memio.h":     "3dff35a40b042f831d0b2505b6238c8ff96663ea527aae3614d23ee1870fcc92",
    "src/midifile.c":  "17c83a9b306c919334dda009f966af0f2d6daeb5687419b3099c5cb821ac4609",
    "src/midifile.h":  "6df63dc0eb22cdb4082caf342ab68bc24d1c8b3e21de22396d8cc806a6d7d13b",
    "src/mus2mid.c":   "c20f0550c5b29aee602c56844f6dfd65a8092b5fe82b3af7a2dadb99ece1ac4c",
    "src/mus2mid.h":   "a1eee41f5dd505882a5cbb6a5c57eb7885103e056f4dba15865b7a0014e9f9a3",
    "src/sha1.h":      "cda0dd9326ef9bcf5622076fab20e7e420c8dfe2d173a9859cc7cddefb78804b",
    "src/w_file.h":    "a0cedb16de9ccea00fc4cd1bb7e7c8b0efc5b843920dd3fd171af9485e9eedad",
    "src/w_wad.h":     "1a9badbaa1498a59524f490ab9f4ce6518a80c9cc787a6534fdbe00d4241d900",
    "src/z_zone.h":    "220da4aa080e0b087029d84033ae66a9553caab6b05051bba6a7c0e95867bddc",
}

here = os.path.dirname(os.path.abspath(__file__))
out = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(here, "opl_render", "choco")
print("fetching " + URL)
data = urllib.request.urlopen(URL).read()
got = {}
with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as tar:
    for m in tar.getmembers():
        rel = m.name.split("/", 1)[1] if "/" in m.name else ""
        if m.isfile() and rel in FILES:
            got[rel] = tar.extractfile(m).read()
missing = sorted(set(FILES) - set(got))
if missing:
    sys.exit("not in the archive: " + ", ".join(missing))
for rel, body in got.items():
    if hashlib.sha256(body).hexdigest() != FILES[rel]:
        sys.exit("SHA-256 mismatch: " + rel)
if os.path.isdir(out):
    shutil.rmtree(out)
for rel, body in sorted(got.items()):
    p = os.path.join(out, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "wb") as f:
        f.write(body)
with open(os.path.join(out, ".fetched"), "w") as f:
    f.write("chocolate-doom %s, %d files checked\n" % (COMMIT, len(got)))
print("%d files in %s" % (len(got), out))
