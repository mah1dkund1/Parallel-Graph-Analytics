# i7-14700, 8 performance cores: all suites

4 December 2026. Docker container restricted to CPUs 0-15 (8 P-cores, 2 hardware threads
each), machine shared with other users. `scripts/check_results.py`: 492 rows, 0 unreliable,
0 with a wrong answer (before the MPI rerun). h1-h6 used 10 repeats. Tables below are medians from the CSV files;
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

## H7 and weak scaling

The first H7 and weak-scaling results were wrong: the runner pinned every MPI rank to the
same core. They are kept in [invalid-mpi-pinning-bug](invalid-mpi-pinning-bug/README.md) and
must not be quoted. The runner is fixed and both suites are being rerun (tables to follow).
