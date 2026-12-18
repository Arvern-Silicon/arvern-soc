#!/usr/bin/env python3
#----------------------------------------------------------------------------
#          _    _           Family:    aRVern System IPs
#         / \__/ \          Script:    gpl_source_zip.py
#        /   /\   \         --------------------------------------------
#    ===/   /=========      Copyright: (c) 2026, aRVern-dev
#      /   / RV \   \       Contact:   arvernsilicon@gmail.com
#     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
#
# SPDX-License-Identifier: BSD-3-Clause
# Full license text is available in the LICENSE file at the repository root.
#----------------------------------------------------------------------------
# The complete corresponding source of a GPL program on the microSD card, as
# one zip to attach to a release next to the card's content: the GNU GPL asks
# whoever distributes the program to offer its source with it.
#
# The zip keeps the side-by-side layout of the repositories, so that `make`
# in the program's folder builds the same program:
#   arvern-soc/fpga/sipeed_tang_console_138k/software/apps/<APP>/
#       the port (the files git tracks) and, for a port that fetches its
#       engine, the engine as fetched and patched (doomgeneric/, reminiscence/)
#   arvern-soc/fpga/sipeed_tang_console_138k/software/{bsp,lib/fatfs}/
#   arvern-ips/<ip>/sw/, arvern-belenos/sw/   the drivers the program links
#   each repository's LICENSE, and SOURCE.TXT (what is in the zip, how to build)
# No game data goes in: the user's own, or downloaded by tools/fetch_data.py.
#
#   gpl_source_zip.py APP [APP ...] [-o OUT_DIR]     (default: the current folder)
#   gpl_source_zip.py --all [-o OUT_DIR]
#
# A fetched engine must match the port's patch (its .fetched stamp): run the
# port's tools/fetch_engine.py first if it does not.
#----------------------------------------------------------------------------
import argparse, hashlib, os, subprocess, sys, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
SOFTWARE = os.path.normpath(os.path.join(HERE, ".."))
SOC = os.path.normpath(os.path.join(SOFTWARE, "..", "..", ".."))       # arvern-soc
ROOT = os.path.dirname(SOC)                                              # the repositories, side by side
BOARD_REL = "fpga/sipeed_tang_console_138k/software"

IPS_COMMON = ["ahb_aclint", "ahb_plic", "apb_i2s", "apb_spi", "apb_usb_host"]

# app: (licence, fetched engine folder and its patch, or None, extra arvern-ips drivers)
APPS = {
    "freedoom":  ("GPL-2.0",           ("doomgeneric", "port/doomgeneric.patch"), []),
    "flashback": ("GPL-3.0-or-later",  ("reminiscence", "port/reminiscence.patch"), []),
    "keen4":     ("GPL-2.0",           None, ["apb_gpio"]),
    "prince":    ("GPL-3.0",           None, ["apb_gpio"]),
    "wolf4SDL":  ("GPL-2.0",           None, ["apb_gpio"]),
}
SKIP_DIRS = {"obj", "obj_sim", "__pycache__", ".git"}
SKIP_EXT = (".o", ".elf", ".ihex", ".map", ".bin", ".mem")


def git_files(repo, sub):
    """Files git tracks under repo/sub, relative to repo."""
    out = subprocess.run(["git", "-C", repo, "ls-files", "-z", "--", sub],
                         check=True, capture_output=True).stdout.decode()
    return [f for f in out.split("\0") if f]


def walk_files(top):
    for root, dirs, files in os.walk(top):
        dirs[:] = sorted(d for d in dirs if d not in SKIP_DIRS)
        for f in sorted(files):
            if not f.endswith(SKIP_EXT):
                yield os.path.join(root, f)


def check_engine(app_dir, engine, patch):
    stamp = os.path.join(app_dir, engine, ".fetched")
    if not os.path.isfile(stamp):
        sys.exit("%s/%s is missing: run tools/fetch_engine.py in %s" % (os.path.basename(app_dir), engine, app_dir))
    with open(os.path.join(app_dir, patch), "rb") as fh:
        digest = hashlib.sha256(fh.read()).hexdigest()
    with open(stamp) as fh:
        if digest not in fh.read():
            sys.exit("%s/%s was fetched with another %s: run tools/fetch_engine.py again"
                     % (os.path.basename(app_dir), engine, patch))


def source_txt(app, licence, engine):
    lines = [
        "%s for the aRVern SoC on the Sipeed Tang Console 138K: complete source" % app,
        "",
        "The program %s.elf on the microSD card is under %s. This archive is its" % (app, licence),
        "complete corresponding source, with the repositories side by side as the",
        "build expects them.",
        "",
        "Build (xPack RISC-V GCC, riscv-none-elf-gcc, on the PATH):",
        "  cd arvern-soc/%s/apps/%s" % (BOARD_REL, app),
        "  make",
        "",
    ]
    if engine:
        lines += ["The engine in %s/ is the upstream release fetched and patched by" % engine[0],
                  "tools/fetch_engine.py (%s), included here as built." % engine[1], ""]
    lines += ["The game data is not included: see the program's README.md.",
              "Licences: the program's README.md (section Licence), and each repository's LICENSE.",
              "Repositories: https://github.com/Arvern-Silicon", ""]
    return "\n".join(lines)


def make_zip(app, out_dir):
    licence, engine, extra_ips = APPS[app]
    app_rel = "%s/apps/%s" % (BOARD_REL, app)
    app_dir = os.path.join(SOC, app_rel)
    if engine:
        check_engine(app_dir, *engine)
    entries = []                                     # (path on disk, path in the zip)
    for f in git_files(SOC, app_rel) + git_files(SOC, BOARD_REL + "/bsp") + git_files(SOC, BOARD_REL + "/lib/fatfs"):
        entries.append((os.path.join(SOC, f), "arvern-soc/" + f))
    if engine:
        for p in walk_files(os.path.join(app_dir, engine[0])):
            entries.append((p, "arvern-soc/" + os.path.relpath(p, SOC).replace(os.sep, "/")))
    ips = os.path.join(ROOT, "arvern-ips")
    for ip in IPS_COMMON + extra_ips:
        for f in git_files(ips, ip + "/sw"):
            entries.append((os.path.join(ips, f), "arvern-ips/" + f))
    blns = os.path.join(ROOT, "arvern-belenos")
    for f in git_files(blns, "sw"):
        entries.append((os.path.join(blns, f), "arvern-belenos/" + f))
    for repo in ("arvern-soc", "arvern-ips", "arvern-belenos"):
        entries.append((os.path.join(ROOT, repo, "LICENSE"), repo + "/LICENSE"))
    out = os.path.join(out_dir, "tang-console-138k_%s_source.zip" % app)
    top = "%s_source/" % app
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr(top + "SOURCE.TXT", source_txt(app, licence, engine))
        for disk, name in sorted(set(entries), key=lambda e: e[1]):
            z.write(disk, top + name)
    print("%s: %d files, %d KB" % (out, len(set(entries)) + 1, os.path.getsize(out) // 1024))


def main():
    ap = argparse.ArgumentParser(description="Complete source zip of a GPL program on the card")
    ap.add_argument("apps", nargs="*")
    ap.add_argument("--all", action="store_true")
    ap.add_argument("-o", dest="out", default=".")
    a = ap.parse_args()
    apps = sorted(APPS) if a.all else a.apps
    if not apps or any(x not in APPS for x in apps):
        sys.exit("usage: gpl_source_zip.py APP [APP ...] | --all  [-o OUT_DIR]   (APP: %s)" % ", ".join(sorted(APPS)))
    os.makedirs(a.out, exist_ok=True)
    for app in apps:
        make_zip(app, a.out)


if __name__ == "__main__":
    main()
