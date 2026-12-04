#!/bin/bash
# Runs inside the container with the PERFMON capability, CPUs 0-15 only.
P=$(ls /usr/lib/linux-tools/*/perf | head -1)
O=build-docker/perf
EV=cycles,instructions,cache-misses,cache-references,branch-misses
export OMP_WAIT_POLICY=passive
G=data/soc-LiveJournal1.bin
common="--dataset t --repeat 3 --warmup 1 --iterations 20"
st(){ name=$1; shift; echo "== $name" ; $P stat -e $EV -o $O/$name.stat -- "$@" > $O/$name.out 2>&1; }
# H6: scalar vs simd, one thread, pagerank (no pinning)
for b in omp simd; do st h6_$b build-docker/pga_run $G pagerank --backend $b --threads 1 $common; done
# H3: vertex vs edge, 16 threads, cc and pagerank
for bal in vertex edge; do st h3_cc_$bal build-docker/pga_run $G cc --backend omp --balance $bal --threads 16 --repeat 3 --warmup 1 --dataset t; done
# MPI: 1 rank vs 8 ranks, block and metis
st mpi_1 mpirun --bind-to none -n 1 build-docker/pga_mpi $G pagerank --threads 1 --partition block $common
for p in block metis; do st mpi_8_$p mpirun --bind-to none -n 8 build-docker/pga_mpi $G pagerank --threads 1 --partition $p $common; done
# where the time goes: record 8 ranks (block)
$P record -F 499 -g -o $O/mpi8.data -- mpirun --bind-to none -n 8 build-docker/pga_mpi $G pagerank --threads 1 --partition block $common > $O/mpi8.rec.out 2>&1
$P report -i $O/mpi8.data --no-children --sort dso,symbol --stdio 2>/dev/null | grep -v '^#' | grep -E '^ +[0-9]' | head -25 > $O/mpi8.top.txt
echo done
