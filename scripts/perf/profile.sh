#!/usr/bin/env bash
# Reruns the perf profiles of docs/results/<machine>/perf: H6 (SIMD), H3 (edge balancing)
# and MPI (1 vs 8 ranks, block vs metis, plus a perf record of 8 ranks).
#
#   scripts/perf/profile.sh [build-dir] [out-dir] [graph]
#
# defaults: build, perf-out, data/soc-LiveJournal1.bin. Run it from the repository root,
# on a quiet machine, restricted to the physical cores (taskset -c 0-15 ... or docker
# --cpuset-cpus). It needs the perf tool and permission to use hardware counters:
# native: sudo sysctl kernel.perf_event_paranoid=1 (or run as root);
# docker: --cap-add=PERFMON --cap-add=SYS_ADMIN (see docs/REPRODUCE.md).
set -uo pipefail
B=${1:-build}; O=${2:-perf-out}; G=${3:-data/soc-LiveJournal1.bin}
# On Ubuntu /usr/bin/perf is a wrapper that refuses to run when its version does not match the
# kernel; the real binary under /usr/lib/linux-tools works for these counters.
P=$(ls /usr/lib/linux-tools/*/perf 2>/dev/null | head -1)
[ -n "$P" ] || P=$(command -v perf)
[ -n "$P" ] || { echo "perf not found" >&2; exit 1; }
mkdir -p "$O"
EV=cycles,instructions,cache-misses,cache-references
export OMP_WAIT_POLICY=passive
# mpirun refuses to run as root unless told (containers run as root).
export OMPI_ALLOW_RUN_AS_ROOT=1 OMPI_ALLOW_RUN_AS_ROOT_CONFIRM=1
common="--dataset t --repeat 3 --warmup 1 --iterations 20"
st() { name=$1; shift; echo "== $name"; "$P" stat -e $EV -o "$O/$name.stat" -- "$@" > "$O/$name.out" 2>&1; }

# H6: scalar against SIMD, PageRank, one thread
for b in omp simd; do st h6_$b "$B/pga_run" "$G" pagerank --backend $b --threads 1 $common; done
# H3: vertex-mapped against edge-balanced, connected components, 16 threads
for bal in vertex edge; do
  st h3_cc_$bal "$B/pga_run" "$G" cc --backend omp --balance $bal --threads 16 --repeat 3 --warmup 1 --dataset t
done
# MPI: 1 rank against 8 ranks (block, metis)
st mpi_1 mpirun --bind-to none -n 1 "$B/pga_mpi" "$G" pagerank --partition block --threads 1 $common
for p in block metis; do
  st mpi_8_$p mpirun --bind-to none -n 8 "$B/pga_mpi" "$G" pagerank --partition $p --threads 1 $common
done
# where the time goes: sampled profile of the 8-rank block run
"$P" record -F 499 -g -o "$O/mpi8.data" -- mpirun --bind-to none -n 8 "$B/pga_mpi" "$G" pagerank \
  --partition block --threads 1 $common > "$O/mpi8.rec.out" 2>&1
"$P" report -i "$O/mpi8.data" --no-children --sort dso,symbol --stdio 2>/dev/null \
  | grep -E '^ +[0-9]' | head -25 > "$O/mpi8.top.txt"
echo "done: results in $O (print them with scripts/perf/show.sh <h6|h3|mpi|top> $O)"
