#!/usr/bin/env python3
"""Throughput against batch size, one curve per barrier build.

Reads a compare_barrier_speed.sh results.csv and plots, for one benchmark and
thread count, committed transactions per second (commit / elapsed_s): the
median over the repetitions as the curve, the min..max as error bars.

Usage: scripts/plot_smallbank_throughput.py RESULTS_CSV OUT.png [--title T]
                                            [--bench smallbank] [--threads N]
"""
import argparse
import csv
import statistics
from collections import defaultdict

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

# Validated categorical slots 1-3 (light surface), one marker shape each so a
# build is never told apart by color alone.
BUILDS = [
    ("std", "std::barrier", "#2a78d6", "o"),
    ("smc", "SmcBarrier", "#eb6834", "s"),
    ("nobar", "no barrier (original)", "#1baf7a", "^"),
]
SURFACE = "#fcfcfb"
TEXT = "#2b2a27"
MUTED = "#6b6a64"
GRID = "#e4e3de"


def load(path, bench, threads):
    runs = defaultdict(list)  # (build, size) -> [commit/s]
    with open(path) as f:
        for r in csv.DictReader(f):
            if r["bench"] != bench:
                continue
            if threads is not None and int(r["threads"]) != threads:
                continue
            tput = int(r["commit"]) / float(r["elapsed_s"])
            runs[(r["build"], int(r["batch_size"]))].append(tput)
    return runs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("csv")
    ap.add_argument("out")
    ap.add_argument("--title", default="")
    ap.add_argument("--bench", default="smallbank")
    ap.add_argument("--threads", type=int)
    a = ap.parse_args()

    runs = load(a.csv, a.bench, a.threads)
    sizes = sorted({s for _, s in runs})

    fig, ax = plt.subplots(figsize=(7.5, 4.6), dpi=150)
    fig.patch.set_facecolor(SURFACE)
    ax.set_facecolor(SURFACE)

    ends = []  # (median at the largest size, label)
    for build, label, color, marker in BUILDS:
        xs = [s for s in sizes if (build, s) in runs]
        if not xs:
            continue
        vals = [[v / 1e6 for v in runs[(build, s)]] for s in xs]
        med = [statistics.median(v) for v in vals]
        lo = [m - min(v) for m, v in zip(med, vals)]
        hi = [max(v) - m for m, v in zip(med, vals)]
        ax.errorbar(xs, med, yerr=[lo, hi], color=color, marker=marker,
                    markersize=6, markeredgecolor=SURFACE, markeredgewidth=1.5,
                    linewidth=2, elinewidth=1, capsize=3, label=label,
                    zorder=3)
        ends.append((med[-1], label))

    ax.set_xscale("log")
    ax.set_xticks(sizes)
    ax.set_xticklabels([str(s) for s in sizes])
    ax.minorticks_off()
    ax.set_xlim(sizes[0] / 1.4, sizes[-1] * 5)
    ax.set_ylim(bottom=0)

    # direct labels right of the last point, nudged apart so none overlap
    gap = 0.055 * ax.get_ylim()[1]
    ends.sort()
    placed = []
    for y, label in ends:
        if placed and y - placed[-1][0] < gap:
            y = placed[-1][0] + gap
        placed.append((y, label))
    shift = max(0, placed[-1][0] - ax.get_ylim()[1] * 0.98) if placed else 0
    for (y, label), (y0, _) in zip(placed, ends):
        ax.annotate(label, (sizes[-1], y0), xytext=(sizes[-1] * 1.35, y - shift),
                    textcoords="data", ha="left", va="center", fontsize=8.5,
                    color=TEXT)
    ax.set_xlabel("Batch size (transactions per batch, log scale)", color=TEXT)
    ax.set_ylabel("Throughput (M committed txn/s)", color=TEXT)
    if a.title:
        ax.set_title(a.title, color=TEXT, loc="left", fontsize=11)
    ax.grid(axis="y", color=GRID, linewidth=0.8, zorder=0)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color(MUTED)
    ax.tick_params(colors=MUTED)
    leg = ax.legend(frameon=False, loc="upper left", fontsize=9)
    for t in leg.get_texts():
        t.set_color(TEXT)
    fig.text(0.99, 0.01, "median of repetitions; bars: min-max",
             ha="right", va="bottom", fontsize=7.5, color=MUTED)

    fig.tight_layout()
    fig.savefig(a.out, facecolor=SURFACE)


if __name__ == "__main__":
    main()
