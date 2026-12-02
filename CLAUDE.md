# Context for AI assistants working on this repository

Read this first, then [docs/progress.md](docs/progress.md) (what is done and what is
next) and [docs/decisions.md](docs/decisions.md) (why things are the way they are).

## The project

Semester project for Parallel and Distributed Computing (group Sentinel, section D,
Paper 10). The paper *Essentials of Parallel Graph Analytics* (Osama, Porumbescu,
Owens, GrAPL 2022) proposes writing a graph algorithm once and running it on different
parallel setups, but only implements shared-memory shortest paths and measures nothing.

This repository is a C++20 CPU framework that runs four algorithms (BFS, single-source
shortest paths, PageRank, weakly connected components) on these backends: serial,
OpenMP (bulk synchronous), OpenMP asynchronous, OpenMP with SIMD, and MPI. The goal is
working code plus measured evidence for seven hypotheses, H1 to H7, in
`docs/sentinel_D_paper-10_proposal.pdf`. A hypothesis may turn out false; the report
must then say so and explain why.

The supervisor asked for METIS partitioning to be tried even though the proposal lists
it as a stretch goal. Treat it as required.

## Rules that matter

- **Never invent or round up results.** Report only numbers produced by the experiment
  scripts and stored under `docs/results/`. Say "trial" for anything measured with few
  repetitions or on a busy machine.
- **Correctness before speed.** Every backend result is compared with the serial
  baseline and an independent validator. Do not weaken a check to make a run pass.
- **Keep commits regular in size**: one coherent change with its tests, roughly
  100 to 600 lines. Build and run the tests before each commit; push after it.
- Do not commit datasets (`data/` is ignored) or build output.
- Update `docs/progress.md` and `docs/decisions.md` when work or a decision changes.

## Layout

```
include/pga/            headers: graph, frontier, program (vertex programs), policy
include/pga/backends/   seq, omp, simd, async, mutex (paper baseline), mpi
include/pga/algorithms/ bfs, sssp, cc, pagerank: written once, used by every backend
src/                    graph, I/O, cache, partitioning, baselines, validators, AVX2
apps/                   pga_run, pga_mpi, pga_convert, pga_gen
scripts/                setup_data.sh, run_experiments.py
tests/                  gtest unit tests and an MPI test program
docs/                   design, progress, decisions, results, proposal and slides
```

## Build and test

```bash
cmake -B build -DPGA_WERROR=ON
cmake --build build -j
OMP_WAIT_POLICY=passive ctest --test-dir build --output-on-failure   # 86 tests
```

- `-DPGA_SANITIZE=ON` adds AddressSanitizer and UBSan and leaves out the MPI tests
  (Open MPI crashes in `MPI_Init` under AddressSanitizer on the development machine).
  Check MPI code with `-DCMAKE_CXX_FLAGS=-fsanitize=undefined` instead.
- Run `ctest` with stdin redirected (`< /dev/null`) when the shell script itself is
  piped in: `mpirun` otherwise consumes the rest of the script.
- Keep ranks times threads at or below the number of CPUs. Open MPI plus spinning
  OpenMP threads on an overloaded machine is hundreds of times slower. If it cannot
  be avoided, set `OMP_WAIT_POLICY=passive` and `mpirun --bind-to none`.

## Development machine notes

- Windows 11 with WSL2 Ubuntu; 4 physical cores, 8 logical CPUs, 7.6 GB for WSL.
- No `sudo` in the assistant's shell. CMake 3.31 and GoogleTest were unpacked under
  `~/.cache/pga-tools`; the datasets converted for experiments are in
  `~/.cache/pga-tools/data` and `data/`.
- The laptop is noisy: repeating the same trial gave times that differ by up to 2x.
  Final numbers need a quiet machine, many repetitions and the median.
- Hypothesis H2 needs 8 physical cores and the multi-node MPI runs need several
  machines, so those must be run on lab hardware with the same scripts.
- The network is slow and drops often: use resumable downloads.

## Tool habits for assistants

- Shell heredocs lose backslashes in some tools. For C++ `#pragma` lines that end in a
  backslash, edit with the editor tool, not a script.
- Large outputs from `ctest` hide failures; filter with
  `grep -vE '^ +Start|   Passed'`.
