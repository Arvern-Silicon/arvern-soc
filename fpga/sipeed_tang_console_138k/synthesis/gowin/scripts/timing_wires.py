#!/usr/bin/env python3
"""Where the time of the failing setup paths goes: the routing of a Gowin place & route.

  python3 timing_wires.py [--clk sys_clk] [--min 1.5] [--paths 8] [--detail K] <impl/pnr dir> ...

Reads the timing report (*_tr_content.html; design.sdc asks it for the worst paths
to distinct endpoints) of one or more builds, and prints:

  paths    per build: the failing paths of the clock, then for the worst ones the
           slack, the delay in nets and in cells, the longest net
  nets     the nets of at least --min ns on those paths, merged over the builds by
           the driver -> load module pair: the worst delay, the driver's fanout,
           how many paths and builds. A net recurring in every build is structural
           (a large fanout, memories spread over the device, a module placed far
           from its partner); one seen in a single build is the placement's luck
  detours  a module entered and left between two cells of another one (A -> B -> A)
           on a failing path. When the RTL has no such connection, synthesis moved
           logic across the boundary (one LUT shared by distant loads)
  --detail K: every cell and net of path K of the first build

Several builds: the same design in other configurations (WORK_p<po>_s<seed>_r<route>), or
before and after a change."""
import collections, glob, html, os, re, sys

args = sys.argv[1:]
opt = {"--clk": "sys_clk", "--min": "1.5", "--paths": "8", "--detail": None}
while args and args[0] in opt:
    opt[args[0]] = args[1]
    args = args[2:]
clk, min_ns, n_show = opt["--clk"], float(opt["--min"]), int(opt["--paths"])
dirs = args or ["WORK/arvern_fpga/impl/pnr"]


def report_lines(d):
    f = glob.glob(os.path.join(d, "*_tr_content.html"))
    if not f:
        sys.exit("no *_tr_content.html in %s" % d)
    t = open(f[0], errors="replace").read()
    t = re.sub(r"<br\s*/?>|</tr>|</p>|</td>", "\n", t)
    t = html.unescape(re.sub(r"<[^>]+>", " ", t))
    return [l for l in (re.sub(r"\s+", " ", x).strip() for x in t.splitlines()) if l]


def module(pin):
    """The instance path of a pin's cell, the bus-system levels left out, three levels deep."""
    p = [x for x in pin.split("/")[:-2] if x not in ("ahb_bus_system_inst", "ahb_interconnect_inst")]
    return "/".join(p[:3]) if p else "(top)"


def short(pin, n=2):
    return "/".join(pin.split("/")[-n - 1:])


def failing_paths(L):
    """The setup paths of the clock with a negative slack: (slack, from, to, rows); a row is
    (arrival, delay, type, fanout, pin). The first occurrence of a start/end pair is kept."""
    out, seen = [], set()
    for i, l in enumerate(L):
        if not (re.fullmatch(r"Path\d+", l) and i + 15 < len(L) and L[i + 1] == "Path Summary:"):
            continue
        try:
            slack = float(L[i + 3])
        except ValueError:
            continue
        if slack >= 0 or L[i + 13] != clk + ":[R]" or L[i + 15] != clk + ":[R]":
            continue
        if (L[i + 9], L[i + 11]) in seen:
            continue
        seen.add((L[i + 9], L[i + 11]))
        end = next((k for k in range(i, len(L)) if "Required Path" in L[k]), len(L))
        rows = []
        for k in range(i, end):
            if L[k] in ("tNET", "tINS", "tC2Q", "tCL"):
                try:
                    rows.append((float(L[k - 2]), float(L[k - 1]), L[k], L[k + 2], L[k + 4]))
                except (ValueError, IndexError):
                    pass
        if rows:
            out.append((slack, L[i + 9], L[i + 11], rows))
    return out


def data_nets(rows):
    """The nets of the data path (the clock tree's net to the launching register left out)."""
    return [(j, r) for j, r in enumerate(rows) if r[2] == "tNET" and j > 0 and not r[4].endswith("/CLK")]


class Seen:
    """A net or detour across the paths: occurrences, the worst delay, its fanout and example, the builds."""
    def __init__(self):
        self.n, self.worst, self.fo, self.ex, self.builds = 0, 0.0, "", "", set()


nets = collections.defaultdict(Seen)
detours = collections.defaultdict(Seen)
first = None
print("== paths")
for b, d in enumerate(dirs):
    P = failing_paths(report_lines(d))
    first = first if first is not None else P
    print("%s: %d failing %s setup paths" % (d, len(P), clk))
    for slack, fr, to, rows in P[:n_show]:
        nd = sum(r[1] for _, r in data_nets(rows))
        cd = sum(r[1] for r in rows if r[2] in ("tINS", "tC2Q"))
        j, big = max(data_nets(rows), key=lambda x: x[1][1])
        print("  %7.3f  nets %5.2f  cells %5.2f  (%2.0f %% routing)  longest %.2f ns fo=%s -> %s"
              % (slack, nd, cd, 100 * nd / max(nd + cd, 1e-9), big[1], rows[j - 1][3], short(big[4], 3)))
    for slack, fr, to, rows in P:
        for j, r in data_nets(rows):
            if r[1] >= min_ns:
                drv = rows[j - 1]
                e = nets[(module(drv[4]), module(r[4]))]
                e.n += 1
                e.builds.add(b)
                if r[1] > e.worst:
                    e.worst, e.fo, e.ex = r[1], drv[3], "%s -> %s" % (short(drv[4]), short(r[4]))
        cells = [(module(r[4]), k) for k, r in enumerate(rows) if r[2] in ("tINS", "tC2Q")]
        runs = []                                   # consecutive cells of one module: (module, first, last row)
        for m, k in cells:
            if runs and runs[-1][0] == m:
                runs[-1][2] = k
            else:
                runs.append([m, k, k])
        for a, x, c in zip(runs, runs[1:], runs[2:]):
            if a[0] == c[0] != x[0]:
                cost = sum(rows[k][1] for k in range(a[2] + 1, c[1] + 1))
                e = detours[(a[0], x[0])]
                e.n += 1
                e.builds.add(b)
                if cost > e.worst:
                    e.worst, e.ex = cost, "%s -> %s -> %s" % (
                        short(rows[a[2]][4]), short(rows[x[2]][4]), short(rows[c[1]][4]))

nb = len(dirs)
print("\n== nets of %.1f ns or more, by driver -> load module (worst first)" % min_ns)
for (a, c), e in sorted(nets.items(), key=lambda x: -x[1].worst):
    print("%5.2f ns  fo=%-4s paths %-3d builds %d/%d  %s -> %s\n           %s"
          % (e.worst, e.fo, e.n, len(e.builds), nb, a, c, e.ex))

print("\n== detours: module B between two cells of module A (check the RTL for a real connection)")
if not detours:
    print("  none")
for (a, x), e in sorted(detours.items(), key=lambda x: -x[1].worst):
    print("%5.2f ns  paths %-3d builds %d/%d  %s -> %s -> back\n           %s"
          % (e.worst, e.n, len(e.builds), nb, a, x, e.ex))

if opt["--detail"] is not None and first:
    k = int(opt["--detail"])
    slack, fr, to, rows = first[k - 1]
    print("\n== path %d of %s: slack %.3f\n   %s -> %s" % (k, dirs[0], slack, fr, to))
    for at, dl, ty, fo, pin in rows:
        print("  %7.3f %6.3f %-4s fo=%-4s %s" % (at, dl, ty, fo, pin))
