# i7-14700, 8 performance cores: all suites

4 December 2026. Docker container restricted to CPUs 0-15 (8 P-cores, 2 hardware threads
each), machine shared with other users. `scripts/check_results.py`: 492 rows, 0 unreliable,
0 with a wrong answer (564 rows including the MPI rerun). All suites used 10 repeats. Tables below are medians from the CSV files;
ratios above 1 mean the first-named variant is slower.

## H2: OpenMP strong scaling

Suite h2 only, 10 repeats, median. Run inside a Docker container (ubuntu 24.04, g++,
Open MPI) restricted with `--cpuset-cpus=0-15`, i.e. the 8 P-cores and their 8
hyperthreads. 16 threads therefore means 2 threads per core, not 16 cores.
The machine was shared with other users (load about 1), so these are still
measurements on a not fully idle machine; the runner's quiet-machine check passed for
every row (0 unstable, 0 skipped, 0 wrong answers).

Speedup over the serial baseline (baseline median / OpenMP median):

| dataset | algorithm | 1 | 2 | 4 | 8 | 16 |
|---|---|---|---|---|---|---|
| web-Google | bfs | 0.47 | 0.87 | 1.66 | 3.08 | 3.96 |
| web-Google | sssp | 0.65 | 1.34 | 2.64 | 5.01 | 5.83 |
| web-Google | cc | 0.13 | 0.25 | 0.49 | 0.92 | 1.33 |
| web-Google | pagerank | 0.72 | 1.29 | 2.62 | 4.53 | 6.49 |
| roadNet-CA | bfs | 0.68 | 0.80 | 1.03 | 1.11 | 0.82 |
| roadNet-CA | sssp | 0.16 | 0.35 | 0.63 | 0.98 | 1.11 |
| roadNet-CA | cc | 0.01 | 0.02 | 0.04 | 0.08 | 0.11 |
| roadNet-CA | pagerank | 0.66 | 1.15 | 2.14 | 3.54 | 3.93 |
| soc-LiveJournal1 | bfs | 2.11 | 3.81 | 7.30 | 13.49 | 18.59 |
| soc-LiveJournal1 | sssp | 0.98 | 1.87 | 3.60 | 6.83 | 9.60 |
| soc-LiveJournal1 | cc | 0.32 | 0.57 | 1.05 | 1.82 | 2.29 |
| soc-LiveJournal1 | pagerank | 0.80 | 1.43 | 2.53 | 4.16 | 4.87 |
| com-orkut | bfs | 4.62 | 8.07 | 14.39 | 24.05 | 29.52 |
| com-orkut | sssp | 0.71 | 1.36 | 2.67 | 5.14 | 6.93 |
| com-orkut | cc | 0.51 | 0.96 | 1.88 | 3.45 | 3.92 |
| com-orkut | pagerank | 0.96 | 1.78 | 3.35 | 5.99 | 6.56 |

Observations (from the table only): BFS on the large graphs scales best (orkut 24x at
8 threads); cc and sssp on roadNet-CA do not beat serial even at 16 threads (high
diameter, many tiny supersteps); one-thread OpenMP is slower than serial for most
cases, as already seen on the laptop.

## H1: mutex frontier time / lock-free frontier time (threads 1, 4, 8, 16)

| dataset | alg | 1 | 4 | 8 | 16 |
|---|---|---|---|---|---|
| web-Google | bfs | 0.99 | 8.49 | 16.26 | 17.06 |
| web-Google | sssp | 0.87 | 6.17 | 12.72 | 15.64 |
| roadNet-CA | bfs | 1.12 | 10.65 | 12.95 | 12.04 |
| roadNet-CA | sssp | 0.83 | 17.34 | 27.28 | 35.52 |
| soc-LiveJournal1 | bfs | 0.95 | 4.50 | 8.52 | 12.45 |
| soc-LiveJournal1 | sssp | 1.03 | 3.12 | 6.38 | 8.57 |
| com-orkut | bfs | 0.98 | 2.13 | 4.06 | 4.98 |
| com-orkut | sssp | 1.83 | 3.20 | 5.13 | 6.57 |

## H3: vertex-mapped time / edge-balanced time, 16 threads (>1: edge-balanced faster)

| dataset | bfs | sssp | cc | pagerank |
|---|---|---|---|---|
| com-orkut | 0.87 | 0.93 | 0.76 | 1.05 |
| roadNet-CA | 0.69 | 1.02 | 1.35 | 0.94 |
| soc-LiveJournal1 | 0.84 | 0.84 | 0.87 | 1.03 |
| web-Google | 0.85 | 0.88 | 0.81 | 0.99 |

Edge-balanced advance is mostly not faster than vertex-mapped here.

## H4: push time / pull time and push time / automatic time (>1: faster than push)

| dataset | bfs pull | bfs auto | sssp pull | sssp auto | cc pull | cc auto |
|---|---|---|---|---|---|---|
| com-orkut | 2.21 | 4.96 | 0.75 | 1.37 | 1.11 | 1.20 |
| roadNet-CA | 0.05 | 0.77 | 0.14 | 0.86 | 0.22 | 0.93 |
| soc-LiveJournal1 | 1.52 | 3.19 | 0.91 | 1.61 | 0.98 | 2.08 |
| web-Google | 0.41 | 1.12 | 0.62 | 0.95 | 1.20 | 2.05 |

## H5: bulk-synchronous time / asynchronous time, 16 threads (>1: async faster)

| dataset | sssp | cc | bfs |
|---|---|---|---|
| com-orkut | 0.98 | 2.94 | 1.24 |
| roadNet-CA | 0.46 | 0.55 | 2.41 |
| soc-LiveJournal1 | 0.92 | 3.62 | 1.18 |
| web-Google | 0.84 | 1.39 | 0.95 |

## H6: SIMD versus scalar, PageRank, one thread (median ms)

| dataset | scalar | SIMD |
|---|---|---|
| web-Google | 273.98 | 271.72 |
| roadNet-CA | 322.69 | 332.80 |
| soc-LiveJournal1 | 2563.88 | 2436.76 |
| com-orkut | 5540.28 | 5091.71 |

SIMD is between 0.97x and 1.09x of scalar: no meaningful gain.

## H7: MPI on one machine, speedup over 1 rank (2 / 4 / 8 ranks)

10 repeats everywhere. Values above 1 are faster than one rank. 1 rank = pga_mpi with one
process, 1 thread. Ranks are not pinned (see the note below).

| dataset | alg | 1 rank ms | block | hash | degree | metis |
|---|---|---|---|---|---|---|
| web-Google | pagerank | 260 | 1.31/1.57/1.26 | 1.16/1.04/0.66 | 1.32/1.60/1.28 | 1.47/1.59/1.21 |
| web-Google | bfs | 40 | 1.03/1.23/1.51 | 0.77/0.99/1.25 | 1.04/1.22/1.50 | 1.38/1.81/2.26 |
| web-Google | sssp | 237 | 0.92/1.08/1.41 | 0.72/0.88/1.19 | 0.93/1.06/1.40 | 1.47/2.08/3.11 |
| web-Google | cc | 191 | 0.78/0.77/0.96 | 0.57/0.69/0.84 | 0.86/0.79/0.98 | 1.30/1.96/2.88 |
| roadNet-CA | pagerank | 316 | 1.73/2.64/3.30 | 0.90/0.58/0.39 | 1.73/2.67/3.29 | 1.71/2.62/3.12 |
| roadNet-CA | bfs | 61 | 1.35/1.56/1.66 | 0.84/1.28/1.52 | 1.35/1.54/1.66 | 1.07/1.32/1.45 |
| roadNet-CA | sssp | 1237 | 1.33/1.81/2.35 | 0.48/0.63/0.76 | 1.33/1.78/2.32 | 1.08/1.34/1.45 |
| roadNet-CA | cc | 1173 | 1.74/2.89/4.85 | 0.28/0.28/0.32 | 1.73/2.89/4.58 | 1.75/3.15/5.00 |
| soc-LiveJournal1 | pagerank | 2685 | 1.23/1.29/1.38 | 0.99/0.87/0.65 | 1.16/1.19/1.31 | 1.28/1.62/1.59 |
| soc-LiveJournal1 | bfs | 649 | 0.97/1.16/1.47 | 0.86/1.16/1.40 | 1.01/1.22/1.33 | 1.16/1.55/2.00 |
| soc-LiveJournal1 | sssp | 3445 | 1.09/1.31/1.42 | 0.72/0.90/1.09 | 0.96/1.06/1.28 | 1.16/1.63/1.98 |
| soc-LiveJournal1 | cc | 1277 | 0.97/1.12/1.26 | 0.72/0.99/1.09 | 0.94/1.04/1.18 | 1.04/1.34/1.69 |
| com-orkut | pagerank | 5598 | 1.22/1.58/1.76 | 1.29/1.27/1.01 | 1.36/1.57/1.67 | 1.60/1.99/2.16 |
| com-orkut | bfs | 1042 | 1.27/1.26/1.36 | 0.75/1.05/1.28 | 1.21/1.26/1.39 | 1.10/1.14/1.37 |
| com-orkut | sssp | 4955 | 1.17/1.22/1.33 | 0.67/0.82/0.96 | 1.11/1.14/1.22 | 1.19/1.19/1.44 |
| com-orkut | cc | 1188 | 1.05/1.03/1.15 | 0.51/0.74/0.90 | 0.96/1.04/1.18 | 1.14/1.03/1.02 |

Edge cut / load imbalance at 8 ranks (BFS runs; the partition does not depend on the algorithm):

| dataset | block | hash | degree | metis |
|---|---|---|---|---|
| web-Google | 0.8753 / 1.11 | 0.8753 / 1.02 | 0.8757 / 1.01 | 0.0102 / 1.02 |
| roadNet-CA | 0.0076 / 1.05 | 0.8749 / 1.00 | 0.0074 / 1.01 | 0.0004 / 1.01 |
| soc-LiveJournal1 | 0.5735 / 3.26 | 0.8750 / 1.01 | 0.6890 / 1.03 | 0.1883 / 1.03 |
| com-orkut | 0.6690 / 1.54 | 0.8750 / 1.01 | 0.6945 / 1.01 | 0.2297 / 1.03 |

Observations from the table only: speedups are small (best 5.0x, roadNet-CA cc, METIS, 8
ranks) and several configurations are slower than one rank; hash is the worst scheme almost
everywhere. At 8 ranks METIS is the fastest scheme in 10 of 16 rows; block or degree win the
other 6 (roadNet-CA pagerank, bfs, sssp; web-Google pagerank; Orkut bfs and cc), by 2% to 63%.
METIS cuts 66% to 99% fewer edges than block (8 ranks) but the time gain is much smaller. Why
is not explained yet and needs profiling.

## Weak scaling (Kronecker, ranks double with the scale), median ms

| graph (ranks) | pagerank block | hash | degree | metis | bfs block | hash | degree | metis |
|---|---|---|---|---|---|---|---|---|
| kron18 (1) | 129.0 | 129.4 | 130.0 | 128.4 | 17.1 | 17.0 | 17.0 | 16.9 |
| kron19 (2) | 191.4 | 206.2 | 191.6 | 217.0 | 34.5 | 67.9 | 34.7 | 67.0 |
| kron20 (4) | 355.1 | 451.8 | 354.0 | 439.1 | 74.0 | 109.7 | 74.0 | 118.3 |
| kron21 (8) | 934.8 | 1464.9 | 930.4 | 1355.4 | 200.6 | 229.6 | 200.1 | 234.5 |

Ideal weak scaling stays flat. PageRank block goes from 129.0 ms (1 rank) to 934.8 ms
(8 ranks), 7.2x; BFS block from 17.1 to 200.6 ms, 11.7x.

## Note on the MPI rerun

The first MPI results were invalid (runner bug that put all ranks on one core); see
[invalid-mpi-pinning-bug](invalid-mpi-pinning-bug/README.md). The numbers above come from
the fixed runner.
