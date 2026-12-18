#!/usr/bin/env python3
#----------------------------------------------------------------------------
#          _    _           Family:    aRVern System IPs
#         / \__/ \          Script:    fetch_plm.py (bench_video)
#        /   /\   \         --------------------------------------------
#    ===/   /=========      Copyright: (c) 2026, aRVern-dev
#      /   / RV \   \       Contact:   arvernsilicon@gmail.com
#     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
#
# SPDX-License-Identifier: BSD-3-Clause
# Full license text is available in the LICENSE file at the repository root.
#----------------------------------------------------------------------------
# Fetches the MPEG-1 decoder, which this repository does not hold: pl_mpeg
# (MIT, a single header) at a pinned commit, checked against its SHA-256,
# then patched with the port's change (port/pl_mpeg.patch: a buffer over
# fixed memory never discards its read bytes, which would move the rest of
# the stream at every picture).
#
#   tools/fetch_plm.py [OUT_DIR]          (default: pl_mpeg/)
#----------------------------------------------------------------------------
import hashlib, os, subprocess, sys, tempfile, urllib.request

COMMIT = "c871f2be022ece7ef4f64230b4fb8e1fb9eb6023"
URL = "https://raw.githubusercontent.com/phoboslab/pl_mpeg/%s/pl_mpeg.h" % COMMIT
SHA256 = "3a8cb30c83c2a1147719c30fe0c8b93da2987aa43140077c575b39aaa75fc2c9"
HERE = os.path.dirname(os.path.abspath(__file__))
PATCH = os.path.join(HERE, "..", "port", "pl_mpeg.patch")


def main():
    out = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "pl_mpeg"))
    print("fetching %s" % URL)
    with urllib.request.urlopen(URL) as r:
        data = r.read()
    digest = hashlib.sha256(data).hexdigest()
    if digest != SHA256:
        sys.exit("unexpected pl_mpeg.h (SHA-256 %s)" % digest)
    with tempfile.TemporaryDirectory() as tmp:
        with open(os.path.join(tmp, "pl_mpeg.h"), "wb") as fh:
            fh.write(data)
        subprocess.run(["patch", "-p1", "-s", "-d", tmp, "-i", PATCH], check=True)
        os.makedirs(out, exist_ok=True)
        with open(os.path.join(tmp, "pl_mpeg.h"), "rb") as fh:
            data = fh.read()
    with open(os.path.join(out, "pl_mpeg.h"), "wb") as fh:
        fh.write(data)
    print("pl_mpeg.h in %s" % out)


if __name__ == "__main__":
    main()
