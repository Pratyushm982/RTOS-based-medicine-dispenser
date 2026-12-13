#!/usr/bin/env python3
"""Measure task timing from a Wokwi logic-analyzer capture (.vcd).

Each task drives its own trace pin HIGH while it is inside a job. So, per channel:
  * pulse width  = how long one job took from start to finish, including any
                   time it was preempted or waiting on a lock (= response time);
  * rising-edge spacing = how regularly the task starts (period and jitter).

It prints a table and can draw a "measured" timing chart (PNG) in the same
style as tools/gantt.py, so predicted and measured can sit side by side.

  python tools/vcd_report.py captures/esp32.vcd
  python tools/vcd_report.py captures/esp32.vcd -o docs/timing/measured.png --from 3400 --to 3700
  python tools/vcd_report.py captures/esp32.vcd --latency clock:alarm

Pulses that are already high at t = 0 are the ESP32 boot (pins not set up
yet) and are ignored.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

SERIES = ["#257de0", "#f47230", "#00b894", "#f2a600", "#ee7fac", "#008a17", "#6a4ce2", "#ec4647"]
INK, INK_2, GRID = "#191919", "#666666", "#e6e6e6"
UNITS = {"s": 1e3, "ms": 1.0, "us": 1e-3, "ns": 1e-6, "ps": 1e-9, "fs": 1e-12}


def parse_vcd(path: Path):
    """Return ({name: [(rise_ms, fall_ms), ...]}, end_ms, channel order)."""
    text = path.read_text(encoding="utf-8", errors="replace")
    header, _, body = text.partition("$enddefinitions")
    if not _:
        sys.exit(f"error: {path} is not a VCD file")

    tokens = header.split()
    scale_ms = 1e-6
    ids: dict[str, str] = {}
    order: list[str] = []
    i = 0
    while i < len(tokens):
        if tokens[i] == "$timescale":
            spec = ""
            i += 1
            while tokens[i] != "$end":
                spec += tokens[i]
                i += 1
            num = "".join(c for c in spec if c.isdigit()) or "1"
            unit = spec[len(num):] if spec.startswith(num) else spec.lstrip("0123456789")
            scale_ms = int(num) * UNITS.get(unit, 1e-6)
        elif tokens[i] == "$var":
            # $var wire 1 <id> <name> $end
            ident, name = tokens[i + 3], tokens[i + 4]
            ids[ident] = name
            order.append(name)
            i += 5
        i += 1

    level = {n: 0 for n in order}
    rise_at: dict[str, float | None] = {n: None for n in order}
    pulses: dict[str, list[tuple[float, float]]] = {n: [] for n in order}
    now = 0.0
    for line in body.splitlines():
        line = line.strip()
        if not line or line.startswith("$"):
            continue
        if line[0] == "#":
            now = int(line[1:]) * scale_ms
            continue
        if line[0] in "01xXzZ" and len(line) > 1:
            name = ids.get(line[1:])
            if name is None:
                continue
            v = 1 if line[0] == "1" else 0
            if v and not level[name]:
                rise_at[name] = now
            elif not v and level[name]:
                start = rise_at[name]
                if start is not None and start > 0:  # skip the boot-time "high"
                    pulses[name].append((start, now))
                rise_at[name] = None
            level[name] = v
    # A pin still high when the capture stopped: count it up to the end
    # (e.g. the alarm LED is still on because the dose is still open).
    for name in order:
        start = rise_at[name]
        if level[name] and start is not None and start > 0:
            pulses[name].append((start, now))
    return pulses, now, order


def stats(values):
    if not values:
        return None
    return min(values), sum(values) / len(values), max(values)


def fmt(x):
    if x is None:
        return "-"
    return f"{x:.3f}" if x < 10 else f"{x:.1f}"


def draw(pulses, order, t0, t1, out: Path, title: str):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    rows = [n for n in order]
    n = len(rows)
    fig, ax = plt.subplots(figsize=(11, 1.2 + 0.55 * n), dpi=150)
    bar_h = 0.56
    for i, name in enumerate(rows):
        y = n - 1 - i
        segs = [(max(a, t0), min(b, t1) - max(a, t0)) for a, b in pulses[name] if b >= t0 and a <= t1]
        # make very short pulses visible (min width 0.4 % of the window)
        min_w = (t1 - t0) * 0.004
        segs = [(a, max(w, min_w)) for a, w in segs]
        ax.broken_barh(segs, (y - bar_h / 2, bar_h), facecolors=SERIES[i % len(SERIES)],
                       edgecolors="#ffffff", linewidth=0.6)
    ax.set_yticks(range(n))
    ax.set_yticklabels(list(reversed(rows)), fontsize=9, color=INK)
    ax.set_ylim(-0.8, n - 0.3)
    ax.set_xlim(t0, t1)
    ax.set_xlabel("time since simulation start (ms)", fontsize=9, color=INK_2)
    ax.tick_params(axis="x", colors=INK_2, labelsize=8)
    ax.tick_params(axis="y", length=0)
    ax.grid(axis="x", color=GRID, linewidth=0.8)
    ax.set_axisbelow(True)
    for side in ("top", "right", "left"):
        ax.spines[side].set_visible(False)
    ax.spines["bottom"].set_color(GRID)
    ax.set_title(title, loc="left", fontsize=11, color=INK, pad=14)
    ax.text(0, 1.01, "Measured in the Wokwi logic analyzer. Bar = task inside a job "
                     "(trace pin high), including time preempted or waiting.",
            transform=ax.transAxes, fontsize=8, color=INK_2)
    fig.tight_layout()
    out.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out)
    plt.close(fig)


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("vcd", type=Path)
    p.add_argument("-o", "--out", type=Path, help="write a timing chart PNG")
    p.add_argument("--from", dest="t0", type=float, default=None, help="chart start (ms)")
    p.add_argument("--to", dest="t1", type=float, default=None, help="chart end (ms)")
    p.add_argument("--title", default=None)
    p.add_argument("--latency", action="append", default=[], metavar="FROM:TO",
                   help="for each rising edge of TO, time since the last rising edge of FROM")
    args = p.parse_args()

    pulses, end_ms, order = parse_vcd(args.vcd)
    print(f"Capture: {args.vcd}  ({end_ms / 1000:.2f} s)")
    print()
    hdr = (f"{'channel':<10} {'pulses':>6}  {'width min':>9} {'avg':>8} {'max':>8}   "
           f"{'period min':>10} {'avg':>8} {'max':>8}   (ms)")
    print(hdr)
    print("-" * len(hdr))
    for name in order:
        ps = pulses[name]
        w = stats([b - a for a, b in ps])
        rises = [a for a, _ in ps]
        per = stats([b - a for a, b in zip(rises, rises[1:])])
        print(f"{name:<10} {len(ps):>6}  {fmt(w[0] if w else None):>9} {fmt(w[1] if w else None):>8} "
              f"{fmt(w[2] if w else None):>8}   {fmt(per[0] if per else None):>10} "
              f"{fmt(per[1] if per else None):>8} {fmt(per[2] if per else None):>8}")
    print()
    print("width = one job from start to end (incl. preemption/waiting); period = start-to-start.")

    for spec in args.latency:
        src, _, dst = spec.partition(":")
        if src not in pulses or dst not in pulses:
            print(f"latency {spec}: unknown channel")
            continue
        src_r = [a for a, _ in pulses[src]]
        for t, _ in pulses[dst]:
            before = [s for s in src_r if s <= t]
            if before:
                print(f"latency {src}->{dst}: {dst} rose at {t:.1f} ms, "
                      f"{t - before[-1]:.2f} ms after {src}")

    for name in order:
        ws = [(b - a, a) for a, b in pulses[name]]
        if ws:
            w, at = max(ws)
            print(f"longest {name} pulse: {w:.3f} ms starting at {at:.1f} ms")

    if args.out:
        t0 = args.t0 if args.t0 is not None else 0.0
        t1 = args.t1 if args.t1 is not None else end_ms
        draw(pulses, order, t0, t1, args.out, args.title or f"Measured timing: {args.vcd.stem}")
        print(f"\nWrote {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
