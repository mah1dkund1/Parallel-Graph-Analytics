# i7-14700, 8 performance cores: H1 to H6 and part of H7

Checkpoint of 4 December 2026. Suites h1 to h6 are complete. Suite h7 (MPI) is partly done: web-Google and roadNet-CA pagerank, bfs, sssp complete; roadNet-CA cc has block with 1 and 2 ranks only; soc-LiveJournal1 and com-orkut not started. Suite weak not started. 10 repeats, 1 warmup. Not committed here: nothing else; rerunning the same command skips finished rows.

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
