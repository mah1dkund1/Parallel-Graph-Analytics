# perf profiles (i7-14700, container with CAP_PERFMON, CPUs 0-15)

Scripts: `scripts/perf/profile.sh` (originally two scripts; run inside the pga-perf image as
root with `--cap-add=PERFMON --cap-add=SYS_ADMIN`). One run each, soc-LiveJournal1,
3 repeats + 1 warmup. **Counters cover the whole process** (graph loading and, for pga_mpi,
the serial reference on rank 0 as well as the timed runs), so they show tendencies, not exact
per kernel costs. Treat as trial. Counter values are `cpu_core` (P core) events.

## H6: why SIMD is not faster (PageRank, 1 thread)

| | scalar (omp) | SIMD |
|---|---|---|
| median ms | 2477.5 | 2364.9 |
| instructions | 63.5 G | 52.8 G |
| cycles | 67.6 G | 64.4 G |
| IPC | 0.94 | 0.82 |
| cache misses / references | 19.7% | 19.4% |

The gather kernel executes 17% fewer instructions but also has a lower IPC, so cycles drop
only 5%. About a fifth of all cache references miss for both. The loop is limited by the
irregular loads (`rank[neighbour]`), not by the number of arithmetic instructions, so
vectorising the addition cannot help much. Supported by these counters; not proven by a
per loop breakdown.

## H3: vertex mapped vs edge balanced (connected components, 16 threads)

| | vertex | edge |
|---|---|---|
| median ms | 133.1 | 157.5 |
| instructions | 25.9 G | 29.3 G |
| IPC | 0.55 | 0.65 |
| cache misses / references | 31.8% | 36.2% |

Edge balanced advance executes 13% more instructions (the splitting work) and is 18% slower
here. The whole process cycles are dominated by 16 threads waiting, so they are not compared.

## MPI: where the time goes (PageRank, 20 iterations, block unless stated)

| | 1 rank | 8 ranks block | 8 ranks metis |
|---|---|---|---|
| median ms | 2313.4 | 1832.6 | 1466.6 |
| comm_share (slowest rank) | 0.018 | 0.721 | 0.607 |
| edge cut | 0 | 0.5735 | 0.1883 |
| cycles | 68.3 G | 461.7 G | 413.7 G |
| instructions | 69.2 G | 853.7 G | 539.9 G |
| cache misses / references | 20.5% | 49.2% | 62.0% |

8 ranks use 6.8x the cycles of one rank for 1.26x less time. `perf record` of the 8-rank run
(`mpi8.top.txt`): the largest single symbols are the neighbour sum kernel (18%), the Open MPI
shared memory transport `mca_btl_vader` (about 17% across addresses) and `opal_progress`
(6.6%), i.e. a large part of the CPU time is spent in message passing and polling, in line
with the 72% communication share. METIS lowers the edge cut by 67% and the time by 20%
relative to block. The extra instructions at 8 ranks include polling loops, so the
instruction count and IPC (1.85) overstate useful work.
