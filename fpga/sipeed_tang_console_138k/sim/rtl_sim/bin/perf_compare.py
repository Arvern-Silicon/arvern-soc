#!/usr/bin/env python3
# ----------------------------------------------------------------------------
#          _    _           Family:    aRVern System IPs
#         / \__/ \          File:      perf_compare.py
#        /   /\   \         --------------------------------------------
#    ===/   /=========      Copyright: (c) 2026, aRVern-dev
#      /   / RV \   \       Contact:   arvernsilicon@gmail.com
#     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
#
# SPDX-License-Identifier: BSD-3-Clause
# Full license text is available in the LICENSE file at the repository root.
# ----------------------------------------------------------------------------
# The performance reports of the board simulation (perf.csv, written by the
# bench's bench/verilog/perf_marks.v): a summary of one set, or two sets
# compared, test by test, with the change in %.
#
# A set is a directory: its <run>.csv files (a saved set, e.g. perf_baseline/)
# and the run_<run>/perf.csv of the runs there (sim/rtl_sim after a
# regression); or a single CSV. A run is named after its file or run
# directory (run_lvgl_demo_lockstep/ -> lvgl_demo_lockstep).
#
#   perf_compare.py SET                     the summary of a set
#   perf_compare.py BEFORE AFTER            per run: before, after, change
#   perf_compare.py SET --save DIR          copy the set's CSVs to DIR/<run>.csv
#   perf_compare.py ... --markdown          the tables in Markdown
#
# The median sits beside the average: a game's level loads are a few frames
# of millions of cycles that move the average.
#
# Rows: the frames (the "first" interval, reset to the first frame marker,
# is left out) and each event id (boot_menu: 1 load, 2 launch;
# picture_viewer: the picture's number). busy % = the busy cycles over the
# cycles of the frames (or events).
# ----------------------------------------------------------------------------

import argparse
import csv
import shutil
import sys
from pathlib import Path

# What a frame marker counts, per application (default: a frame)
UNITS = {"keen4": "present", "prince": "present", "wolf4SDL": "present",
         "zork": "turn", "lvgl_demo": "frame"}
EVENTS = {("boot_menu", 1): "load", ("boot_menu", 2): "launch"}
DEFAULT_EVENT = "picture"


def load_csv(path):
    """The rows of one perf.csv: {(kind, id): [(cycles, busy), ...]} with
    kind "frame" (id 0) or "event" (id = the event's), and the test."""
    test, rows = None, {}
    with open(path, newline="") as fh:
        lines = []
        for ln in fh:
            if ln.startswith("# perf:"):
                test = ln.split(":", 1)[1].strip()
            elif not ln.startswith("#"):
                lines.append(ln)
    for r in csv.DictReader(lines):
        if r["kind"] == "frame":
            key = ("frame", 0)
        elif r["kind"] == "event":
            key = ("event", int(r["mark"]))
        else:
            continue
        rows.setdefault(key, []).append((int(r["cycles"]), int(r["busy"])))
    return test, rows


def load_set(src):
    """{run name: (path, test, rows)} of a directory or a single CSV."""
    src = Path(src)
    files = {}
    if src.is_file():
        files[src.stem if src.name != "perf.csv" else src.parent.name.removeprefix("run_")] = src
    else:
        for f in sorted(src.glob("*.csv")):
            files[f.stem] = f
        for f in sorted(src.glob("run_*/perf.csv")):
            files[f.parent.name.removeprefix("run_")] = f
    out = {}
    for name, f in files.items():
        test, rows = load_csv(f)
        out[name] = (f, test or name, rows)
    return out


def unit(test, key):
    if key[0] == "frame":
        return UNITS.get(test, "frame")
    return EVENTS.get((test, key[1]), DEFAULT_EVENT) + f" {key[1]}"


def stats(v):
    c = [x for x, _ in v]
    b = [y for _, y in v]
    m = sorted(c)
    med = m[len(m) // 2] if len(m) % 2 else (m[len(m) // 2 - 1] + m[len(m) // 2]) / 2
    return {"n": len(c), "avg": sum(c) / len(c), "min": min(c), "max": max(c), "med": med,
            "busy": sum(b) / len(b), "busy_pct": 100.0 * sum(b) / sum(c) if sum(c) else 0.0}


def table(head, rows, markdown):
    if markdown:
        out = ["| " + " | ".join(head) + " |", "|" + "|".join("---" for _ in head) + "|"]
        out += ["| " + " | ".join(str(x) for x in r) + " |" for r in rows]
        return "\n".join(out)
    w = [max(len(str(x)) for x in [h] + [r[i] for r in rows]) for i, h in enumerate(head)]
    fmt = "  ".join("{:<%d}" % w[0] if i == 0 else "{:>%d}" % w[i] for i in range(len(head)))
    out = [fmt.format(*head)] + [fmt.format(*[str(x) for x in r]) for r in rows]
    return "\n".join(out)


def keys_sorted(rows):
    return sorted(rows, key=lambda k: (k[0] != "frame", k[1]))


def summary(s, markdown):
    head = ["run", "unit", "n", "avg cycles", "median", "min", "max", "busy avg", "busy %"]
    out = []
    for name, (_, test, rows) in sorted(s.items()):
        if not rows:
            out.append([name, "-", 0, "-", "-", "-", "-", "-", "-"])
        for k in keys_sorted(rows):
            st = stats(rows[k])
            out.append([name, unit(test, k), st["n"], f"{st['avg']:.0f}", f"{st['med']:.0f}", st["min"], st["max"],
                        f"{st['busy']:.0f}", f"{st['busy_pct']:.1f}"])
    return table(head, out, markdown)


def pct(a, b):
    return f"{100.0 * (b - a) / a:+.1f}%" if a else "-"


def compare(before, after, markdown):
    head = ["run", "unit", "n before", "n after", "avg before", "avg after", "change",
            "median before", "median after", "change", "busy before", "busy after", "change"]
    out = []
    for name in sorted(set(before) | set(after)):
        rb = before.get(name, (None, name, {}))[2]
        ra = after.get(name, (None, name, {}))[2]
        test = (before.get(name) or after.get(name))[1]
        for k in keys_sorted(set(rb) | set(ra)):
            sb = stats(rb[k]) if k in rb else None
            sa = stats(ra[k]) if k in ra else None
            out.append([name, unit(test, k),
                        sb["n"] if sb else "-", sa["n"] if sa else "-",
                        f"{sb['avg']:.0f}" if sb else "-", f"{sa['avg']:.0f}" if sa else "-",
                        pct(sb["avg"], sa["avg"]) if sb and sa else "-",
                        f"{sb['med']:.0f}" if sb else "-", f"{sa['med']:.0f}" if sa else "-",
                        pct(sb["med"], sa["med"]) if sb and sa else "-",
                        f"{sb['busy']:.0f}" if sb else "-", f"{sa['busy']:.0f}" if sa else "-",
                        pct(sb["busy"], sa["busy"]) if sb and sa else "-"])
    return table(head, out, markdown)


def main():
    ap = argparse.ArgumentParser(description="board simulation performance reports (perf.csv)")
    ap.add_argument("sets", nargs="+", metavar="SET", help="one set (summary) or two (before, after)")
    ap.add_argument("--save", metavar="DIR", help="copy the set's CSVs to DIR/<run>.csv")
    ap.add_argument("--markdown", action="store_true")
    args = ap.parse_args()
    if len(args.sets) > 2:
        ap.error("one or two sets")
    sets = [load_set(s) for s in args.sets]
    if not any(sets):
        print("no perf.csv found", file=sys.stderr)
        return 1
    if args.save:
        d = Path(args.save)
        d.mkdir(parents=True, exist_ok=True)
        for name, (f, _, _) in sets[0].items():
            shutil.copyfile(f, d / f"{name}.csv")
        print(f"saved {len(sets[0])} reports to {d}")
    if len(sets) == 1:
        print(summary(sets[0], args.markdown))
    else:
        print(compare(sets[0], sets[1], args.markdown))
    return 0


if __name__ == "__main__":
    sys.exit(main())
