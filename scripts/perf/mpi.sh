#!/bin/bash
P=$(ls /usr/lib/linux-tools/*/perf | head -1)
O=build-docker/perf
EV=cycles,instructions,cache-misses,cache-references
export OMP_WAIT_POLICY=passive OMPI_ALLOW_RUN_AS_ROOT=1 OMPI_ALLOW_RUN_AS_ROOT_CONFIRM=1
G=data/soc-LiveJournal1.bin
common="--dataset t --repeat 3 --warmup 1 --iterations 20 --threads 1"
st(){ name=$1; shift; $P stat -e $EV -o $O/$name.stat -- "$@" > $O/$name.out 2>&1; }
st mpi_1 mpirun --bind-to none -n 1 build-docker/pga_mpi $G pagerank --partition block $common
for p in block metis; do st mpi_8_$p mpirun --bind-to none -n 8 build-docker/pga_mpi $G pagerank --partition $p $common; done
$P record -F 499 -g -o $O/mpi8.data -- mpirun --bind-to none -n 8 build-docker/pga_mpi $G pagerank --partition block $common > $O/mpi8.rec.out 2>&1
$P report -i $O/mpi8.data --no-children --sort dso,symbol --stdio 2>/dev/null | grep -E '^ +[0-9]' | head -25 > $O/mpi8.top.txt
echo done
