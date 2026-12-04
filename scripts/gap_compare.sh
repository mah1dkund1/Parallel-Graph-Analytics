#!/usr/bin/env bash
# Runs the GAP Benchmark Suite (unmodified, built in build/gap/gapbs) on the same graphs.
#   scripts/gap_compare.sh <gap-dir> <edge-list-dir> <out-dir>
# Edge lists: SNAP text without '#' lines, named <dataset>.el. Run with the same CPU
# restriction and thread counts as the OpenMP runs it is compared with. Every run is
# verified by GAP (-v). Output: <out-dir>/<dataset>_<alg>_<threads>.txt
set -euo pipefail
gap=$1; el=$2; out=$3
mkdir -p "$out"
export OMP_PROC_BIND=close OMP_PLACES=cores OMP_WAIT_POLICY=passive
for t in 8 16; do
  export OMP_NUM_THREADS=$t
  for g in web-Google roadNet-CA soc-LiveJournal1 com-orkut; do
    sym=""; [ "$g" = roadNet-CA ] || [ "$g" = com-orkut ] && sym="-s"
    "$gap/bfs" -f "$el/$g.el" $sym -n 16 -v > "$out/${g}_bfs_$t.txt" 2>&1
    "$gap/pr"  -f "$el/$g.el" $sym -i 20 -t 0 -n 5 -v > "$out/${g}_pr_$t.txt" 2>&1
    "$gap/cc"  -f "$el/$g.el" $sym -n 5 -v > "$out/${g}_cc_$t.txt" 2>&1
    echo "done $g $t"
  done
done
