#!/usr/bin/env python3
#----------------------------------------------------------------------------
#          _    _           Family:    aRVern System IPs
#         / \__/ \          Script:    fetch_engine.py (flashback)
#        /   /\   \         --------------------------------------------
#    ===/   /=========      Copyright: (c) 2026, aRVern-dev
#      /   / RV \   \       Contact:   arvernsilicon@gmail.com
#     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
#
# SPDX-License-Identifier: BSD-3-Clause
# Full license text is available in the LICENSE file at the repository root.
#----------------------------------------------------------------------------
# Fetches the Flashback engine, which this repository does not hold:
# REminiscence 0.2.1 (GPL-3.0-or-later), the release Debian distributes,
# checked against the SHA-256 of its archive and of its files, then patched
# with the port's changes (port/reminiscence.patch).
#
#   tools/fetch_engine.py [OUT_DIR]       (default: reminiscence/)
#   tools/fetch_engine.py --make-patch    port/reminiscence.patch from the
#                                         edited reminiscence/ folder
#   tools/fetch_engine.py --digest DIR    the digest of a source folder
#
# OUT_DIR is replaced; OUT_DIR/.fetched records the patch it was made with.
# To change the engine: edit reminiscence/, then --make-patch.
#----------------------------------------------------------------------------
import difflib, hashlib, io, os, shutil, subprocess, sys, tarfile, tempfile, urllib.request

VERSION = "0.2.1"
URL = "https://deb.debian.org/debian/pool/contrib/r/reminiscence/reminiscence_0.2.1.orig.tar.bz2"
ARCHIVE_SHA256 = "3168ffb7cd29e72a150e22edc6f0891001288f4c89d7900cbac8864ce763c2bd"
TREE_SHA256 = "a5ce87ec8cde941c90527da801e3a53d4a7fa8a6c815ea3c61c4914399af906c"
HERE = os.path.dirname(os.path.abspath(__file__))
PATCH = os.path.join(HERE, "..", "port", "reminiscence.patch")
ENGINE = os.path.join(HERE, "..", "reminiscence")
STAMP = ".fetched"


def tree_digest(top):
    """SHA-256 over the sorted (relative path, file SHA-256) pairs of a folder."""
    h = hashlib.sha256()
    for root, dirs, files in os.walk(top):
        dirs.sort()
        for f in sorted(files):
            p = os.path.join(root, f)
            rel = os.path.relpath(p, top).replace(os.sep, "/")
            with open(p, "rb") as fh:
                h.update(("%s %s\n" % (rel, hashlib.sha256(fh.read()).hexdigest())).encode())
    return h.hexdigest()


def fetch_pristine(tmp):
    """The upstream source folder, checked, in tmp; returns its path."""
    print("fetching %s" % URL)
    with urllib.request.urlopen(URL) as r:
        tbz = r.read()
    digest = hashlib.sha256(tbz).hexdigest()
    if digest != ARCHIVE_SHA256:
        sys.exit("unexpected archive (SHA-256 %s)" % digest)
    with tarfile.open(fileobj=io.BytesIO(tbz), mode="r:bz2") as tf:
        top = tf.getmembers()[0].name.split("/")[0]
        for m in tf.getmembers():
            if not (m.isfile() or m.isdir()) or m.name.startswith("/") or ".." in m.name.split("/"):
                sys.exit("unexpected archive member %s" % m.name)
        tf.extractall(tmp)
    src = os.path.join(tmp, top)
    digest = tree_digest(src)
    if digest != TREE_SHA256:
        sys.exit("unexpected source (tree SHA-256 %s)" % digest)
    return src


def make_patch():
    """Unified diff of every file the edited engine folder changes or adds."""
    if not os.path.isdir(ENGINE):
        sys.exit("no %s: run tools/fetch_engine.py first" % ENGINE)
    out = []
    with tempfile.TemporaryDirectory() as tmp:
        src = fetch_pristine(tmp)
        for root, dirs, files in os.walk(ENGINE):
            dirs.sort()
            for f in sorted(files):
                rel = os.path.relpath(os.path.join(root, f), ENGINE).replace(os.sep, "/")
                if rel == STAMP:
                    continue
                new = open(os.path.join(ENGINE, rel), "rb").read()
                orig_path = os.path.join(src, rel)
                old = open(orig_path, "rb").read() if os.path.exists(orig_path) else b""
                if new == old:
                    continue
                out += difflib.unified_diff(old.decode("latin-1").splitlines(True),
                                            new.decode("latin-1").splitlines(True),
                                            "a/" + rel if old else "/dev/null", "b/" + rel)
    with open(PATCH, "w", encoding="latin-1", newline="") as fh:
        fh.writelines(out)
    print("%s: %d lines" % (PATCH, len(out)))


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--digest":
        print(tree_digest(sys.argv[2]))
        return
    if len(sys.argv) == 2 and sys.argv[1] == "--make-patch":
        make_patch()
        return
    out = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else ENGINE)
    with tempfile.TemporaryDirectory() as tmp:
        src = fetch_pristine(tmp)
        if os.path.getsize(PATCH):
            subprocess.run(["patch", "-p1", "-s", "-d", src, "-i", PATCH], check=True)
        if os.path.isdir(out):
            shutil.rmtree(out)
        shutil.copytree(src, out)
    with open(PATCH, "rb") as fh:
        stamp = hashlib.sha256(fh.read()).hexdigest()
    with open(os.path.join(out, STAMP), "w") as fh:
        fh.write("REminiscence %s, port/reminiscence.patch %s\n" % (VERSION, stamp))
    print("engine in %s" % out)


if __name__ == "__main__":
    main()
