#!/usr/bin/env bash
# Prints each perf result as a clean table, one screen per experiment, for screenshots.
#   scripts/perf/show.sh h6|h3|mpi|top [perf-result-dir]
d="${2:-$(cd "$(dirname "$0")/../.." && pwd)/docs/results/i7-14700/perf}"
if [ ! -f "$d/h6_omp.stat" ]; then
  echo "no perf results in $d" >&2
  echo "run 'make perf' (or 'make docker-perf') first, or show the committed results with:" >&2
  echo "  scripts/perf/show.sh ${1:-h6} docs/results/i7-14700/perf" >&2
  exit 1
fi
val() { grep -E "$2" "$d/$1.stat" | awk '{gsub(",","",$1); print $1}' | head -1; }
ms()  { grep -E '^median_ms' "$d/$1.out" | awk '{print $2}'; }
row() { # name label
  c=$(val $1 'cpu_core/cycles/'); i=$(val $1 'cpu_core/instructions/'); m=$(val $1 'cpu_core/cache-misses/')
  r=$(val $1 'cpu_core/cache-references/')
  printf '%-22s %10s ms %9.1f G cyc %9.1f G ins  IPC %.2f  cache-miss %5.1f%%\n' "$2" "$(ms $1)" \
    "$(echo "$c/1000000000" | bc -l)" "$(echo "$i/1000000000" | bc -l)" "$(echo "$i/$c" | bc -l)" "$(echo "100*$m/$r" | bc -l)"
}
case "${1:-}" in
  h6) echo "H6  SIMD vs scalar, PageRank, soc-LiveJournal1, 1 thread"; row h6_omp "scalar (omp)"; row h6_simd "SIMD (AVX2)";;
  h3) echo "H3  vertex vs edge-balanced, CC, soc-LiveJournal1, 16 threads"; row h3_cc_vertex "vertex-mapped"; row h3_cc_edge "edge-balanced";;
  mpi) echo "MPI  PageRank, 20 iterations, soc-LiveJournal1"
       row mpi_1 "1 rank"; row mpi_8_block "8 ranks, block"; row mpi_8_metis "8 ranks, metis"
       for f in mpi_1 mpi_8_block mpi_8_metis; do printf '%-22s comm_share %s  edge_cut %s\n' $f "$(grep comm_share $d/$f.out | awk '{print $2}')" "$(grep edge_cut $d/$f.out | awk '{print $2}')"; done;;
  top) echo "perf record, 8 ranks, block: top symbols"; grep -E '^ +[0-9]+\.[0-9]+%' "$d/mpi8.top.txt" | cut -c1-110;;
  *) echo "usage: $0 h6|h3|mpi|top" >&2; exit 1;;
esac
