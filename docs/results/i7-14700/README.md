# i7-14700, 8 performance cores: all suites

4 December 2026. Docker container restricted to CPUs 0-15 (8 P-cores, 2 hardware threads
each), machine shared with other users. `scripts/check_results.py`: 492 rows, 0 unreliable,
0 with a wrong answer. h1-h6 and h7 for web-Google and most of roadNet-CA used 10 repeats;
the rest of h7 (LiveJournal, Orkut, part of roadNet-CA) and `weak` used 3 repeats, so treat
those rows as **trial** (see the `runs` column). Tables below are medians from the CSV files;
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

## H7: MPI, speedup over 1 rank (2 / 4 / 8 ranks), one machine

Values below 1 mean slower than one rank. Every row of the table shows this except
roadNet-CA pagerank/bfs/sssp/cc with block or degree at 2 ranks (about 1.0 to 1.33).
Rows with 3 repeats: soc-LiveJournal1, com-orkut, part of roadNet-CA (trial).
Block / hash / degree partitioning, time at 1 rank in ms:

| dataset | alg | 1 rank ms | block | hash | degree |
|---|---|---|---|---|---|
| web-Google | pagerank | 260 | 0.82/0.42/0.13 | 0.74/0.30/0.11 | 0.83/0.40/0.14 |
| web-Google | bfs | 41 | 0.72/0.09/0.02 | 0.55/0.09/0.03 | 0.73/0.09/0.03 |
| web-Google | sssp | 235 | 0.62/0.23/0.10 | 0.51/0.21/0.09 | 0.63/0.24/0.09 |
| web-Google | cc | 191 | 0.54/0.22/0.11 | 0.41/0.21/0.10 | 0.59/0.23/0.11 |
| roadNet-CA | pagerank | 315 | 1.33/0.65/0.14 | 0.72/0.31/0.08 | 1.33/0.64/0.14 |
| roadNet-CA | bfs | 61 | 1.08/0.01/0.00 | 0.67/0.01/0.00 | 1.02/0.01/0.00 |
| roadNet-CA | sssp | 1234 | 1.00/0.13/0.04 | 0.31/0.09/0.03 | 1.00/0.13/0.04 |
| roadNet-CA | cc | 1160 | 1.26/0.16/0.06 | 0.17/0.06/0.03 | 1.22/0.18/0.05 |
| soc-LiveJournal1 | pagerank | 2564 | 0.79/0.44/0.23 | 0.61/0.32/0.15 | 0.75/0.43/0.22 |
| soc-LiveJournal1 | bfs | 672 | 0.74/0.43/0.17 | 0.59/0.38/0.15 | 0.75/0.42/0.15 |
| soc-LiveJournal1 | sssp | 3441 | 0.82/0.49/0.25 | 0.50/0.32/0.21 | 0.72/0.39/0.25 |
| soc-LiveJournal1 | cc | 1273 | 0.71/0.39/0.20 | 0.50/0.34/0.18 | 0.67/0.37/0.18 |
| com-orkut | pagerank | 5422 | 0.73/0.44/0.31 | 0.65/0.36/0.21 | 0.72/0.44/0.29 |
| com-orkut | bfs | 1038 | 0.79/0.41/0.22 | 0.48/0.33/0.20 | 0.77/0.42/0.21 |
| com-orkut | sssp | 4936 | 0.74/0.40/0.26 | 0.43/0.27/0.19 | 0.71/0.38/0.23 |
| com-orkut | cc | 1191 | 0.60/0.32/0.20 | 0.33/0.23/0.15 | 0.59/0.33/0.20 |

Hash partitioning is the worst everywhere; block and degree are close. On one machine,
MPI never beat one rank except roadNet-CA at 2 ranks. Not yet explained; it should be
profiled before claiming a cause.

## Weak scaling (Kronecker, 1/2/4/8 ranks, 3 repeats, trial), median ms

| graph (ranks) | pagerank block | pagerank hash | pagerank degree | bfs block | bfs hash | bfs degree |
|---|---|---|---|---|---|---|
| kron18 (1) | 129.4 | 128.3 | 130.1 | 16.7 | 17.3 | 17.2 |
| kron19 (2) | 372.1 | 389.4 | 372.3 | 68.4 | 104.1 | 68.8 |
| kron20 (4) | 1412.8 | 1573.0 | 1363.0 | 303.0 | 395.5 | 307.0 |
| kron21 (8) | 7202.8 | 8444.7 | 6884.0 | 1726.4 | 1849.8 | 1968.4 |

Ideal weak scaling would stay flat; time grows 53x to 56x for PageRank (block 55.7x, degree 52.9x, hash 65.8x) from 1 to 8 ranks. The
communication share rises from 0.9% to about 35-39% (pagerank) and 6% to 46-57% (bfs).
