#!/usr/bin/env python3
"""Summarize Stelvio benchmark logs and generate repeatable camera shots.

Usage: python StelvioBenchmark.py OLD.csv NEW.csv [--output path]
Input replay CSVs must contain tick,time,x,...; output shot rows use the
Stelvio.shots format (tick eyeAlong eyeSide eyeUp aimAlong aimSide aimUp FOV).
"""
from __future__ import annotations

import argparse
import csv
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_SHOTS = ROOT / "Saved/StelvioReview/Bench/Stelvio.shots"
CAMERAS = [(120, 1.3, 0, 1.55, 26, 0, -5.9, 96),
           (1750, 0, 0, 0, 0, 0, 0, 0),
           (7328, 0, 0, 0, 0, 0, 0, 0),
           (10550, 0, 0, 0, 0, 0, 0, 0),
           (120, 1.3, 0, 1.55, 26, 0, -5.9, 96)]

def load(path):
    with path.open(newline="", encoding="utf-8-sig") as f:
        rows = list(csv.DictReader(f))
    if not rows or not {"tick", "time", "x"}.issubset(rows[0]):
        raise ValueError(f"{path}: expected CSV columns tick,time,x")
    return rows

def bench(path):
    text = path.read_text(encoding="utf-8", errors="replace")
    logs = re.findall(r"ALPINE_BENCH tick=(\d+) frames=(\d+) fps=([\d.]+).*?mean=([\d.]+).*?p50=([\d.]+).*?p95=([\d.]+).*?p99=([\d.]+).*?max=([\d.]+)", text)
    for m in logs:
        print("ALPINE_BENCH tick=%d frames=%d fps=%.2f mean=%.3f p50=%.3f p95=%.3f p99=%.3f max=%.3f" %
              (int(m[0]), int(m[1]), *map(float, m[2:])))
    if len(logs)!=3:
        raise ValueError(f"{path}: expected three moving shots")

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("old_csv", type=Path); ap.add_argument("new_csv", type=Path)
    ap.add_argument("--output", type=Path, default=DEFAULT_SHOTS)
    ap.add_argument("--logs", nargs="*", type=Path, default=[])
    args = ap.parse_args()
    for path in args.logs:
        bench(path)
    old, new = load(args.old_csv), load(args.new_csv)
    # Select the closest replay row by x for each baseline location, preserving
    # canonical ticks when the new run has no exact match.
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", encoding="utf-8", newline="\n") as f:
        f.write("# Stelvio Modern repeatable benchmark cameras; generated from old/new replay CSVs\n")
        f.write("# tick eyeAlong eyeSide eyeUp aimAlong aimSide aimUp horizontalFov\n")
        for cam in CAMERAS:
            tick, *values = cam
            anchor = min(old, key=lambda r: abs(int(r["tick"]) - tick))
            target_x = float(anchor["x"])
            match = min(new, key=lambda r: abs(float(r["x"]) - target_x))
            f.write("%d %s\n" % (int(match["tick"]), " ".join(str(v) for v in values)))

if __name__ == "__main__":
    main()
