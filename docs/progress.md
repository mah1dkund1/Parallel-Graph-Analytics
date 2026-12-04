# Progress log

Last updated: 2 December 2026. The planned eight weeks started on 24 November 2026.

## Status against the proposal

| Item | State |
|---|---|
| Graph storage (CSR and CSC), readers for SNAP and Matrix Market, binary cache | Done |
| Frontiers (sparse and dense), operators, vertex-program abstraction | Done |
| BFS, shortest paths, PageRank, connected components, written once | Done |
| Backends: serial, OpenMP, asynchronous, SIMD, MPI, paper-style mutex baseline | Done |
| Lock-free frontier, edge-balanced advance, push/pull and direction switching | Done |
| MPI with block, hash and degree-balanced partitioning | Done (one machine only) |
| Serial baselines and validators | Done |
| Datasets: five real graphs converted | Done |
| Experiment runner with one suite per hypothesis | Done, tested on a small run |
| **Performance experiments H1 to H7, weak scaling** | **Not run** |
| **METIS partitioning (supervisor request)** | **Not started** |
| ThreadSanitizer run, GAP Benchmark Suite comparison, `perf` profiling | Not started |
| Plot scripts | Not started |
| Final report, slides, demo | Not started |
| Runs on 8 physical cores and on several machines | Needs lab access |

There are **no final measurements yet**. The only timings are small trial runs in
[results/preliminary](results/preliminary/README.md).

## Timeline of work

| Date | What happened |
|---|---|
| 1 Dec | Read the paper, proposal and slides. Built the shared foundation: graph layer, abstraction, serial backend, baselines, validators, tests. |
| 1 Dec | Added OpenMP, asynchronous, SIMD and MPI backends, partitioning, PageRank and components, runners. Found that MPI tests were slow only because of too many threads for the machine (not a deadlock) and fixed it. |
| 1 Dec | Split the work into regular commits and pushed to GitHub. CI passed on the first run. |
| 2 Dec | Downloaded and converted the datasets. Reduced loader memory (Orkut peaks at 3.3 GB). Added the experiment runner and data script. |

## Next steps, in order

1. Run the first full measurements on the laptop and keep the CSV files.
2. Investigate what they show. Candidates from the trial runs: the SIMD kernel is not
   faster than the scalar one, one-thread OpenMP is slower than the serial baseline,
   connected components and MPI are slower than serial.
3. Add METIS as a fourth partitioning scheme (needs `libmetis-dev`).
4. Final experiments, with lab machines for H2 and multi-node MPI.
5. Plot scripts, ThreadSanitizer, GAP comparison.
6. Final report, slides and demo using only recorded results.

## Open questions

- Whether the lab machines allow `mpirun` across nodes and how many cores they have.
- Which course rules apply to AI assistance; the report must disclose it as required.

## First full laptop measurement (4 cores, 8 threads)

- 404 rows over suites h1-h7 and weak, all with a correct answer.
- 11 rows at 8 threads (mostly roadNet-CA) never settled: repeats disagree by more than
  1.5x. They are listed by `scripts/check_results.py` and `unstable.log`; do not quote
  them. H2 at 8 threads needs a lab machine with 8 physical cores.
- One run failed: com-orkut SSSP with 4 MPI ranks timed out after 1800 s (`failures.log`).
- Some large MPI configurations were skipped because the machine was busy (`busy.log`).
- Rejected first-pass rows are kept in `rejected.csv`.

## H2 on 8 performance cores (4 December, i7-14700 lab PC)

- Built in Docker (no compiler on this PC), 86 tests pass, all five datasets converted.
- Suite h2 run with 1, 2, 4, 8, 16 threads pinned to the 8 P-cores: 96 rows, all correct,
  none unstable. Results and table in [results/i7-14700](results/i7-14700/README.md).
- Remaining suites (h1, h3-h7, weak) can be rerun on this machine the same way.

## Checkpoint, 4 December (i7-14700 PC)

- h1 to h6 finished on 8 P-cores (10 repeats): 362 rows incl. partial h7, 0 unreliable, 0 wrong.
- h7 (MPI) partial, weak not run. On the small graphs more ranks is slower on one machine
  (roadNet-CA 1 rank 6 s, 8 ranks 220 s per configuration), so MPI cost is the main finding so far.
  Estimated remaining: 8-12 h at 10 repeats, 3-5 h at 3 repeats (extrapolated, not measured).
- To continue on another 8-core device: see the continuation prompt in the chat history of this
  checkpoint; short version: build, convert data, run `run_experiments.py --suite h7` then `weak`.

## All suites finished on the i7-14700 PC (5 December)

- h1-h7 and weak done; 492 rows, 0 unreliable, 0 wrong. h7 (LiveJournal, Orkut, part of
  roadNet-CA) and weak used 3 repeats: trial. Tables in results/i7-14700/README.md.
- H7 and weak: MPI on one machine is slower than 1 rank nearly everywhere. Cause not yet
  profiled (communication share grows with ranks in weak scaling).
- Next: explain H3/H6/H7 results (perf, -fopt-info-vec), METIS, GAP comparison, ThreadSanitizer,
  plots, report.

## Correction, 5 December: MPI results were invalid

- Found while checking why MPI was slower than one rank: the runner set OMP_PROC_BIND=close
  for every rank, so all ranks shared one core (LiveJournal PageRank, 4 ranks: 5708 ms
  pinned, 2056 ms unpinned, 1 rank 2319 ms). Fixed in run_experiments.py (no OpenMP pinning
  for MPI jobs). Old h7/weak moved to results/i7-14700/invalid-mpi-pinning-bug. The earlier
  note "MPI never beats one rank" is withdrawn. h7 and weak are being rerun.
- h1-h6 are single-process and were not affected.

## METIS added (5 December)

- New scheme `--partition metis` in pga_mpi, tests added (89 tests pass). Quality on 4 ranks
  (edge cut, one run each, not timing): web-Google block 0.751 / hash 0.750 / degree 0.751 /
  metis 0.0086; roadNet-CA 0.0043 / 0.7501 / 0.0040 / 0.0002; soc-LiveJournal1 0.3653 / 0.7500 /
  0.5637 / 0.1028. Load imbalance of metis 1.007 to 1.026. Answers valid.
- METIS run time is large on big graphs (LiveJournal about 40 s per launch on rank 0).
- The runner now includes metis in its default partitions; h7 and weak need a rerun for metis only.

## MPI rerun and METIS results (5 December)

- h7 (4 schemes) and weak finished with the fixed runner: 564 rows in total, 0 unreliable, 0 wrong,
  all 10 repeats. Tables in results/i7-14700/README.md.
- On one machine MPI now gives modest speedups (best 5.0x) and is still slower than one rank in
  several configurations. METIS gives the lowest cut and is usually the fastest scheme, but the time
  gain is far smaller than the cut reduction; the cause is not explained yet.
- Next: profile the MPI runs (perf), SIMD loop report, GAP comparison, ThreadSanitizer, plots, report.

## perf profiles and what is still open (5 December)

- perf profiles for H6, H3 and MPI are in results/i7-14700/perf (trial, whole-process counters).
- **GAP Benchmark Suite comparison: not done.** Cloning and building it was blocked in this
  session; it still has to be done, on the machine the other results come from or on any quiet
  machine with its own result folder (a speedup against GAP is only comparable with the OpenMP
  results measured on the same machine).
- Reproducible build environment: docker/Dockerfile and docker/README.md.

## GAP comparison done (5 December)

- results/i7-14700/gap/README.md: GAP is 1.5x to 3.3x faster than our OpenMP backend on BFS and
  PageRank, and 3.3x to 46x faster on connected components (algorithm difference). Trial.
- Open: ThreadSanitizer, dependence analysis, plots, report, slides, demo.

## Makefile (5 December)

- `make help` lists targets for build, test, data, every suite, perf profiles (rerun and tested
  through Docker: results match the committed ones within noise), GAP and the Docker variants.
- Left to do, none of it needs the i7-14700 PC: ThreadSanitizer (Clang + Archer), dependence
  analysis table, plot scripts, verdict per hypothesis against the slide targets, multi-node
  MPI (lab or the three laptops), report, slides, demo.

