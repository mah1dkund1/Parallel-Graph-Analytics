# Preliminary trial runs

**These are trials, not findings.** They test the experiment scripts and show where
to look. Do not quote them in the report.

- Graph: web-Google only (875,713 vertices, 5.1 million arcs).
- 1 warm up and 2 measured runs per configuration (the final plan is 10).
- Laptop with 4 physical cores and a busy desktop; WSL2.
- Files: `trial-web-google/h6.csv`, `h7.csv` and `machine.txt` (hardware and settings).
- Every run matched the serial answer (`valid` is 1 in all rows).

## How noisy is the machine?

The same SIMD versus scalar PageRank trial was run twice, minutes apart:

| Run | OpenMP, 1 thread | SIMD, 1 thread |
|---|---|---|
| First trial (a conversion job had just finished) | 784 ms | 997 ms |
| Trial stored here | 413 ms | 469 ms |

Differences of nearly 2x between identical runs mean that the final experiments need a
quiet machine, more repetitions, and care when comparing close numbers.

## What the stored trial shows (median ms, 20 PageRank iterations)

| Configuration | Time |
|---|---|
| OpenMP, 1 thread | 413 |
| SIMD, 1 thread | 469 |
| MPI, 1 rank, block partition | 379 |
| MPI, 2 ranks, block | 357 |
| MPI, 4 ranks, block | 700 |
| MPI, 4 ranks, hash | 1,116 |

For 4 ranks the share of time spent communicating was 52% (block) and 48% (hash), and
the fraction of edges crossing ranks was 75% in both. In this trial the
SIMD kernel was not faster than the scalar one, and adding MPI ranks beyond 2 made
things slower. Whether that holds under proper measurement, and why, is for the real
experiments to settle (hypotheses H6 and H7).

Also in the stored files: BFS, shortest paths and components on 1, 2 and 4 ranks with
block and hash partitions.
