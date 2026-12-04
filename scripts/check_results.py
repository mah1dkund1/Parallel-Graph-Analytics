#!/usr/bin/env python3
"""Checks the CSV files written by run_experiments.py and flags unreliable rows.

A row is unreliable when its repeats disagree: the median is more than --spread times
the fastest repeat, or the slowest repeat is more than three times the median. Such
timings usually mean that something else used the machine.

  scripts/check_results.py results/laptop            # report only
  scripts/check_results.py results/laptop --drop     # move them to rejected.csv

--drop removes the flagged rows from their file and appends them to rejected.csv in
the same folder, so nothing is lost. Run run_experiments.py again afterwards to
measure those configurations once more.
"""
import argparse
import csv
import glob
import os
import sys


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    ap.add_argument("folder")
    ap.add_argument("--spread", type=float, default=1.5)
    ap.add_argument("--drop", action="store_true")
    args = ap.parse_args()

    files = sorted(f for f in glob.glob(os.path.join(args.folder, "*.csv"))
                   if os.path.basename(f) != "rejected.csv")
    if not files:
        sys.exit(f"no CSV files in {args.folder}")
    flagged = {}
    total = invalid = 0
    for path in files:
        with open(path, newline="") as f:
            reader = csv.DictReader(f)
            header = reader.fieldnames
            rows = list(reader)
        keep = []
        for r in rows:
            total += 1
            low, med, high = float(r["min_ms"]), float(r["median_ms"]), float(r["max_ms"])
            if r["valid"] != "1":
                invalid += 1
                print(f"INVALID ANSWER: {os.path.basename(path)} {r['dataset']} "
                      f"{r['algorithm']} {r['backend']}")
            reasons = []
            if med > args.spread * low:
                reasons.append(f"median/min {med / low:.2f}")
            if high > 3 * med:
                reasons.append(f"max/median {high / med:.2f}")
            if reasons:
                flagged.setdefault(path, []).append((r, reasons))
            else:
                keep.append(r)
        if args.drop and path in flagged:
            rejected = os.path.join(args.folder, "rejected.csv")
            fresh = not os.path.exists(rejected)
            with open(rejected, "a", newline="") as f:
                writer = csv.DictWriter(f, fieldnames=["suite"] + header)
                if fresh:
                    writer.writeheader()
                for r, _ in flagged[path]:
                    writer.writerow({"suite": os.path.basename(path)[:-4], **r})
            with open(path, "w", newline="") as f:
                writer = csv.DictWriter(f, fieldnames=header)
                writer.writeheader()
                writer.writerows(keep)

    count = sum(len(v) for v in flagged.values())
    for path, items in flagged.items():
        for r, reasons in items:
            print(f"{os.path.basename(path)}: {r['dataset']} {r['algorithm']} {r['backend']} "
                  f"threads {r['threads']} ranks {r['ranks']} {r['partition']} "
                  f"{r['balance']} {r['direction']}: {', '.join(reasons)}")
    print(f"{total} rows, {count} unreliable, {invalid} with a wrong answer"
          f"{' (moved to rejected.csv)' if args.drop and count else ''}")
    return 1 if invalid else 0


if __name__ == "__main__":
    sys.exit(main())
