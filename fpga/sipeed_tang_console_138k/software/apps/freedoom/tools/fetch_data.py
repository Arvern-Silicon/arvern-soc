#!/usr/bin/env python3
#----------------------------------------------------------------------------
#          _    _           Family:    aRVern System IPs
#         / \__/ \          Script:    fetch_data.py (freedoom)
#        /   /\   \         --------------------------------------------
#    ===/   /=========      Copyright: (c) 2026, aRVern-dev
#      /   / RV \   \       Contact:   arvernsilicon@gmail.com
#     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
#
# SPDX-License-Identifier: BSD-3-Clause
# Full license text is available in the LICENSE file at the repository root.
#----------------------------------------------------------------------------
# Fetches the game data, which this repository does not hold: Freedoom 0.13.0
# (BSD-style licence, freely redistributable), the release archive and every
# file kept checked against their SHA-256:
#   FDOOM1.WAD     freedoom1.wad, Freedoom: Phase 1 (four episodes, as The
#                  Ultimate Doom)
#   FDOOM2.WAD     freedoom2.wad, Freedoom: Phase 2 (32 maps, as Doom II)
#   COPYING.TXT    the licence
# under 8.3 names (the card's FAT volume is read without long file names;
# port/doomgeneric.patch adds these names to the engine's IWAD list).
#
#   tools/fetch_data.py [OUT_DIR]       (default: data/)
#
# Put the *.WAD files of OUT_DIR in the card's /APPS/FREEDOOM (the game picker
# offers every IWAD there at start-up, the user's own Doom IWADs first).
#----------------------------------------------------------------------------
import hashlib, io, os, sys, urllib.request, zipfile

URL = "https://github.com/freedoom/freedoom/releases/download/v0.13.0/freedoom-0.13.0.zip"
ZIP_SHA256 = "3f9b264f3e3ce503b4fb7f6bdcb1f419d93c7b546f4df3e874dd878db9688f59"
FILES = {     # name in the archive: (name on the card, SHA-256)
    "freedoom1.wad": ("FDOOM1.WAD",  "7323bcc168c5a45ff10749b339960e98314740a734c30d4b9f3337001f9e703d"),
    "freedoom2.wad": ("FDOOM2.WAD",  "a8772e088847032510d97ba2312406a6998f21cbab44d4ff10696faa9c0ecd4b"),
    "COPYING.txt":   ("COPYING.TXT", "7c62f2c520769c798774f416637eec4921e5f0aafdac1245ae7c8a8cf65fe102"),
}
HERE = os.path.dirname(os.path.abspath(__file__))


def sha256(b):
    return hashlib.sha256(b).hexdigest()


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "data")
    os.makedirs(out, exist_ok=True)
    print("fetching %s" % URL)
    with urllib.request.urlopen(URL) as r:
        z = r.read()
    if sha256(z) != ZIP_SHA256:
        sys.exit("unexpected archive (SHA-256 %s)" % sha256(z))
    with zipfile.ZipFile(io.BytesIO(z)) as zf:
        names = {os.path.basename(n): n for n in zf.namelist()}
        for name, (card, digest) in FILES.items():
            data = zf.read(names[name])
            if sha256(data) != digest:
                sys.exit("%s: unexpected SHA-256 %s" % (name, sha256(data)))
            open(os.path.join(out, card), "wb").write(data)
    print("data in %s" % out)


if __name__ == "__main__":
    main()
