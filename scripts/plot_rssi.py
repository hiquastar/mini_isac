#!/usr/bin/env python3
"""Summarise and plot the RSSI log written by isac_server.

Each CSV row is: timestamp,name,mac,rssi,std,motion

Examples:
  python3 scripts/plot_rssi.py logs/rssi.csv
  python3 scripts/plot_rssi.py logs/empty.csv logs/walking.csv --out docs/rssi.png
  python3 scripts/plot_rssi.py logs/rssi.csv --no-plot

With two files (empty room first, then walking) it also suggests a
threshold halfway between the two average std values.
"""

import argparse
import csv
import os
import statistics
from collections import defaultdict


def load(path):
    """Return {client name: list of rows} with time in seconds from the start."""
    clients = defaultdict(list)
    start = None
    with open(path, newline="") as f:
        for row in csv.DictReader(f):
            t = float(row["timestamp"])
            start = t if start is None else start
            clients[row["name"]].append({
                "t": t - start,
                "rssi": int(row["rssi"]),
                "std": float(row["std"]),
                "motion": row["motion"] == "1",
            })
    return clients


def print_summary(path, clients):
    print(f"\n{path}")
    print(f"  {'client':<12} {'readings':>8} {'mean rssi':>10} {'mean std':>9} {'max std':>8} {'motion':>7}")
    for name, rows in clients.items():
        stds = [r["std"] for r in rows]
        motion = sum(r["motion"] for r in rows) / len(rows)
        print(f"  {name:<12} {len(rows):>8} {statistics.mean(r['rssi'] for r in rows):>10.1f} "
              f"{statistics.mean(stds):>9.2f} {max(stds):>8.2f} {motion:>6.0%}")


def mean_std(clients):
    return statistics.mean(r["std"] for rows in clients.values() for r in rows)


def plot(files, out, threshold):
    import matplotlib
    matplotlib.use("Agg")  # save to a file, no window needed
    import matplotlib.pyplot as plt

    fig, (ax_rssi, ax_std) = plt.subplots(2, 1, sharex=True, figsize=(10, 6))
    for path, clients in files:
        label_file = len(files) > 1
        for name, rows in clients.items():
            label = f"{path.split('/')[-1]}: {name}" if label_file else name
            t = [r["t"] for r in rows]
            ax_rssi.plot(t, [r["rssi"] for r in rows], label=label)
            ax_std.plot(t, [r["std"] for r in rows], label=label)
            hits = [r for r in rows if r["motion"]]
            ax_std.scatter([r["t"] for r in hits], [r["std"] for r in hits],
                           color="red", s=12, zorder=3)

    ax_std.axhline(threshold, color="gray", linestyle="--", label=f"threshold {threshold} dB")
    ax_rssi.set_ylabel("RSSI (dBm)")
    ax_std.set_ylabel("std of last 20 (dB)")
    ax_std.set_xlabel("time (s), red dots = motion")
    ax_rssi.legend(loc="upper right", fontsize=8)
    ax_std.legend(loc="upper right", fontsize=8)
    ax_rssi.set_title("WiFi RSSI per client")
    fig.tight_layout()
    os.makedirs(os.path.dirname(out) or ".", exist_ok=True)
    fig.savefig(out, dpi=120)
    print(f"\nplot saved to {out}")


def main():
    parser = argparse.ArgumentParser(description="Summarise and plot logs/rssi.csv")
    parser.add_argument("csv", nargs="*", default=["logs/rssi.csv"])
    parser.add_argument("--out", default="logs/rssi.png", help="where to save the plot")
    parser.add_argument("--threshold", type=float, default=3.0, help="line to draw on the std plot")
    parser.add_argument("--no-plot", action="store_true", help="only print the summary")
    args = parser.parse_args()

    files = [(path, load(path)) for path in args.csv]
    for path, clients in files:
        print_summary(path, clients)

    if len(files) == 2:
        empty, walking = mean_std(files[0][1]), mean_std(files[1][1])
        print(f"\nmean std: {empty:.2f} dB (first file), {walking:.2f} dB (second file)")
        print(f"suggested threshold: {(empty + walking) / 2:.1f} dB")

    if not args.no_plot:
        plot(files, args.out, args.threshold)


if __name__ == "__main__":
    main()
