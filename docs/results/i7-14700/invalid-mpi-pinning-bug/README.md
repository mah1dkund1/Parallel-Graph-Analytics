# Invalid: do not quote

These h7 and weak results were produced while the runner set OMP_PROC_BIND=close and
OMP_PLACES=cores for every MPI rank. Each rank then bound its OpenMP thread to the same
core, so ranks shared one CPU. Check, soc-LiveJournal1 PageRank, block, 3 repeats:
1 rank 2319 ms; 4 ranks 2056 ms without pinning, 5708 ms with the runner's pinning.
Kept only as a record of the mistake. Replaced by results/i7-14700/h7.csv and weak.csv.
