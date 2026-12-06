# GAP Benchmark Suite comparison (trial)

GAP commit 941462c, built unmodified with `make` (g++ -O3 -fopenmp), run by
`scripts/gap_compare.sh` on the same machine as h2 (i7-14700, CPUs 0-15, threads pinned one
per core with OMP_PROC_BIND=close OMP_PLACES=cores, 8 and 16 threads). Raw output of every
run is in this folder. "ours" = `omp` backend, edge balanced, auto direction, median from
`../h2.csv` (10 repeats). "GAP" = its "Average Time" (BFS 16 trials from random sources;
PageRank 5 trials of 20 iterations, tolerance 0; CC 5 trials). Times are in ms.
Different from our setup, so this is a reference point, not a like for like comparison:
- GAP BFS picks random sources, ours uses the highest degree vertex.
- GAP connected components is Afforest (sampling); ours is label propagation.
- GAP PageRank is a pull implementation; ours is the framework's vertex program.
- Graph build time is not included in either number.
GAP's own verification passed for every BFS and CC run. For PageRank the `-t 0` runs show
"FAIL" by construction (the verifier needs error below the tolerance, and the tolerance
was 0); a run with the default tolerance (`*_pr_verify.txt`, 8 threads) passed on all four
graphs, with the same time because it also reaches the 20-iteration limit.
SSSP was not compared (GAP needs a weighted input in its own format).

| dataset | alg | GAP 8 | ours 8 | ours/GAP | GAP 16 | ours 16 | ours/GAP |
|---|---|---|---|---|---|---|---|
| web-Google | bfs | 4.14 | 7.19 | 1.74 | 3.10 | 5.59 | 1.80 |
| web-Google | pagerank | 22.73 | 43.50 | 1.91 | 17.68 | 30.38 | 1.72 |
| web-Google | cc | 5.77 | 20.10 | 3.48 | 4.23 | 13.97 | 3.30 |
| roadNet-CA | bfs | 10.76 | 29.41 | 2.73 | 12.32 | 40.00 | 3.25 |
| roadNet-CA | pagerank | 21.75 | 60.14 | 2.77 | 16.48 | 54.18 | 3.29 |
| roadNet-CA | cc | 6.19 | 269.10 | 43.47 | 4.45 | 206.05 | 46.30 |
| soc-LiveJournal1 | bfs | 18.92 | 30.62 | 1.62 | 14.37 | 22.23 | 1.55 |
| soc-LiveJournal1 | pagerank | 231.14 | 487.35 | 2.11 | 208.00 | 416.49 | 2.00 |
| soc-LiveJournal1 | cc | 22.95 | 94.10 | 4.10 | 15.94 | 74.77 | 4.69 |
| com-orkut | bfs | 16.78 | 25.99 | 1.55 | 14.28 | 21.17 | 1.48 |
| com-orkut | pagerank | 599.94 | 886.35 | 1.48 | 552.73 | 809.52 | 1.46 |
| com-orkut | cc | 14.30 | 113.82 | 7.96 | 11.21 | 100.31 | 8.95 |

Ours is slower than GAP in every row: 1.46x to 3.3x for BFS and PageRank, 3.3x to 9.0x for
connected components on the social graphs, and 43x to 46x for connected components on
roadNet-CA. The connected components gap is mostly an algorithm difference (label
propagation needs many supersteps on a high diameter graph, Afforest does not), so it is
not a measure of the abstraction's cost. Not verified: how much of the BFS and PageRank gap
comes from the abstraction and how much from tuning.
