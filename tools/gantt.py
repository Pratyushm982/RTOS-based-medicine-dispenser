#!/usr/bin/env python3
"""Predict a FreeRTOS-style schedule and draw it as a Gantt (timing) chart.

What it does, in plain words:
  * reads a task list (CSV): each task's priority, how often it runs (period),
    how long its work takes at most (WCET) and its deadline;
  * pretends to be the FreeRTOS scheduler on ONE core, 1 ms at a time:
    "the highest-priority task that has work waiting always runs";
  * draws who ran when (Gantt chart PNG) and prints each task's worst
    response time (release -> finished);
  * also does the same maths by formula (response-time analysis, RTA) so you
    can check the simulation against the hand calculation.

All tasks are released together at t = 0. That is the worst case for
fixed-priority scheduling (the "critical instant"), so the response times
printed here are the worst ones the task set can produce.

Usage:
  python tools/gantt.py docs/design/taskset.csv -o docs/timing/predicted.png
  python tools/gantt.py docs/design/taskset.csv -o zoom.png --show 120

CSV columns: name, priority, period_ms, wcet_ms, deadline_ms, kind, core, notes
  kind = periodic | sporadic. A sporadic task (e.g. the motor) is modelled at
  its minimum gap between runs, which again is its worst case.
Higher priority number = more important (same as FreeRTOS).
"""

from __future__ import annotations

import argparse
import csv
import math
import sys
from dataclasses import dataclass, field
from functools import reduce
from pathlib import Path

# Categorical colours, fixed order (reference palette slots 1-5, then 6-8).
SERIES = ["#257de0", "#f47230", "#00b894", "#f2a600", "#ee7fac",
          "#008a17", "#6a4ce2", "#ec4647"]
CRITICAL = "#dc3c3d"   # deadline miss marker (status colour, always with a label)
INK = "#191919"
INK_2 = "#666666"
GRID = "#e6e6e6"


@dataclass
class Task:
    name: str
    priority: int
    period: int
    wcet: int
    deadline: int
    kind: str
    core: str
    # filled in by simulate()
    worst_response: int = 0
    jobs_done: int = 0
    misses: list = field(default_factory=list)


def load_tasks(path: Path) -> list[Task]:
    tasks: list[Task] = []
    with path.open(newline="", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            try:
                t = Task(
                    name=row["name"].strip(),
                    priority=int(row["priority"]),
                    period=int(row["period_ms"]),
                    wcet=int(row["wcet_ms"]),
                    deadline=int(row["deadline_ms"]),
                    kind=row.get("kind", "periodic").strip() or "periodic",
                    core=row.get("core", "1").strip() or "1",
                )
            except (KeyError, ValueError) as e:
                sys.exit(f"error: bad row {row}: {e}")
            if t.period <= 0 or t.wcet <= 0 or t.deadline <= 0:
                sys.exit(f"error: {t.name}: period, wcet and deadline must be > 0")
            if t.deadline > t.period:
                sys.exit(f"error: {t.name}: deadline must be <= period")
            tasks.append(t)
    if not tasks:
        sys.exit("error: no tasks in CSV")
    if len({t.core for t in tasks}) > 1:
        sys.exit("error: all tasks must be on the same core (this tool models one CPU)")
    # Most important first; this is also the row order in the chart.
    tasks.sort(key=lambda t: -t.priority)
    return tasks


def hyperperiod(tasks: list[Task]) -> int:
    """After this many ms the whole pattern repeats (least common multiple)."""
    return reduce(math.lcm, (t.period for t in tasks))


def simulate(tasks: list[Task], horizon: int):
    """Fixed-priority preemptive scheduling, 1 ms per step.

    Returns (segments, releases):
      segments: {task name: [(start, length), ...]} when each task held the CPU
      releases: {task name: [release times]}
    Equal priorities: the job released first runs first (FreeRTOS would
    time-slice them every tick; for worst-case numbers this is close enough).
    """
    jobs = []  # each: [task, release, remaining, abs_deadline]
    segments = {t.name: [] for t in tasks}
    releases = {t.name: [] for t in tasks}
    running_prev = None

    for now in range(horizon):
        for t in tasks:
            if now % t.period == 0:
                jobs.append([t, now, t.wcet, now + t.deadline])
                releases[t.name].append(now)

        ready = [j for j in jobs if j[2] > 0]
        if not ready:
            running_prev = None
            continue
        job = min(ready, key=lambda j: (-j[0].priority, j[1]))
        task = job[0]

        segs = segments[task.name]
        if running_prev is job and segs:
            start, length = segs[-1]
            segs[-1] = (start, length + 1)
        else:
            segs.append((now, 1))
        running_prev = job

        job[2] -= 1
        if job[2] == 0:
            finish = now + 1
            response = finish - job[1]
            task.worst_response = max(task.worst_response, response)
            task.jobs_done += 1
            if finish > job[3]:
                task.misses.append((job[1], finish))
            jobs.remove(job)

    # Jobs still unfinished at the end and already past their deadline.
    for task, release, _remaining, abs_deadline in jobs:
        if horizon > abs_deadline:
            task.misses.append((release, None))
    return segments, releases


def response_time_analysis(tasks: list[Task]) -> dict[str, int | None]:
    """Classic RTA:  R = C + sum over higher-priority tasks j of ceil(R / Tj) * Cj.

    Start with R = C and repeat until R stops changing. Tasks with the SAME
    priority are counted as interference too (safe side). None = never settles
    below the deadline -> unschedulable.
    """
    result: dict[str, int | None] = {}
    for t in tasks:
        others = [o for o in tasks if o is not t and o.priority >= t.priority]
        r = t.wcet
        while True:
            r_next = t.wcet + sum(math.ceil(r / o.period) * o.wcet for o in others)
            if r_next == r:
                result[t.name] = r
                break
            if r_next > t.deadline:
                result[t.name] = None
                break
            r = r_next
    return result


def rm_bound(n: int) -> float:
    """Liu & Layland: n tasks are always schedulable under rate-monotonic
    priorities if total utilisation <= n(2^(1/n) - 1)."""
    return n * (2 ** (1 / n) - 1)


def draw(tasks, segments, releases, show_ms, out: Path, title: str, utilisation: float):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    n = len(tasks)
    fig_h = 1.2 + 0.62 * n
    fig, ax = plt.subplots(figsize=(11, fig_h), dpi=150)
    fig.patch.set_facecolor("#ffffff")
    ax.set_facecolor("#ffffff")

    bar_h = 0.56
    for i, t in enumerate(tasks):
        y = n - 1 - i                      # most important task on top
        colour = SERIES[i % len(SERIES)]
        segs = [(s, l) for s, l in segments[t.name] if s < show_ms]
        ax.broken_barh(segs, (y - bar_h / 2, bar_h), facecolors=colour,
                       edgecolors="#ffffff", linewidth=1)
        # release arrows: "this job became ready here"
        rel = [r for r in releases[t.name] if r <= show_ms]
        ax.scatter(rel, [y - bar_h / 2 - 0.06] * len(rel), marker="^", s=22,
                   color=INK_2, zorder=3, clip_on=False, linewidths=0)
        for release, finish in t.misses:
            x = finish if finish is not None else show_ms
            if x <= show_ms:
                ax.scatter([x], [y], marker="x", s=60, color=CRITICAL, zorder=4)
                ax.annotate("deadline miss", (x, y + bar_h / 2), xytext=(3, 2),
                            textcoords="offset points", fontsize=7, color=INK)

    ax.set_yticks(range(n))
    ax.set_yticklabels([f"{t.name}  (prio {t.priority})" for t in reversed(tasks)],
                       fontsize=9, color=INK)
    ax.set_ylim(-0.8, n - 0.3)
    ax.set_xlim(0, show_ms)
    ax.set_xlabel("time since all tasks released (ms)", fontsize=9, color=INK_2)
    ax.tick_params(axis="x", colors=INK_2, labelsize=8)
    ax.tick_params(axis="y", length=0)
    ax.grid(axis="x", color=GRID, linewidth=0.8)
    ax.set_axisbelow(True)
    for side in ("top", "right", "left"):
        ax.spines[side].set_visible(False)
    ax.spines["bottom"].set_color(GRID)

    ax.set_title(title, loc="left", fontsize=11, color=INK, pad=14)
    ax.text(0, 1.01, f"Predicted schedule, one core, fixed-priority preemptive. "
                     f"CPU load {utilisation:.1%}.  ▲ = job released, bar = task on the CPU",
            transform=ax.transAxes, fontsize=8, color=INK_2)

    fig.tight_layout()
    out.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out)
    plt.close(fig)


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("csv", type=Path, help="task set CSV")
    p.add_argument("-o", "--out", type=Path, default=Path("docs/timing/predicted.png"),
                   help="output PNG (default: docs/timing/predicted.png)")
    p.add_argument("--until", type=int, default=None,
                   help="simulate this many ms (default: one hyperperiod)")
    p.add_argument("--show", type=int, default=None,
                   help="only draw the first N ms (zoom); default: everything simulated")
    p.add_argument("--title", default=None, help="chart title")
    p.add_argument("--no-plot", action="store_true", help="print numbers only")
    args = p.parse_args()

    tasks = load_tasks(args.csv)
    hp = hyperperiod(tasks)
    horizon = args.until or hp
    segments, releases = simulate(tasks, horizon)
    rta = response_time_analysis(tasks)

    u = sum(t.wcet / t.period for t in tasks)
    bound = rm_bound(len(tasks))

    print(f"Task set: {args.csv}  ({len(tasks)} tasks, one core)")
    print(f"Hyperperiod: {hp} ms, simulated: {horizon} ms")
    print(f"CPU utilisation U = {u:.3f} ({u:.1%});  RM bound for n={len(tasks)}: {bound:.3f}"
          f"  -> {'below bound' if u <= bound else 'ABOVE bound (RM test inconclusive)'}")
    print()
    hdr = f"{'task':<10} {'prio':>4} {'T':>6} {'C':>5} {'D':>6} {'U':>7} {'R sim':>6} {'R RTA':>6}  result"
    print(hdr)
    print("-" * len(hdr))
    all_ok = True
    for t in tasks:
        r_rta = rta[t.name]
        r_rta_s = str(r_rta) if r_rta is not None else "none"
        ok = not t.misses and r_rta is not None
        all_ok &= ok
        match = "" if r_rta is None or r_rta == t.worst_response else "  (sim != RTA!)"
        print(f"{t.name:<10} {t.priority:>4} {t.period:>6} {t.wcet:>5} {t.deadline:>6} "
              f"{t.wcet / t.period:>7.3f} {t.worst_response:>6} {r_rta_s:>6}  "
              f"{'OK' if ok else 'DEADLINE MISS'}{match}")
    print()
    print("T = period, C = worst-case work time (WCET), D = deadline, all in ms.")
    print("R sim = worst response time seen in the simulation; R RTA = by formula.")

    if not args.no_plot:
        show = min(args.show or horizon, horizon)
        title = args.title or f"Predicted timing: {args.csv.stem}"
        draw(tasks, segments, releases, show, args.out, title, u)
        print(f"\nWrote {args.out}")
    return 0 if all_ok else 1


if __name__ == "__main__":
    sys.exit(main())
