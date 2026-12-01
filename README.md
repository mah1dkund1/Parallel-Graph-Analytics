# Parallel Graph Analytics

One algorithm, every backend: a CPU framework in C++20 where each graph algorithm
is written once and runs on serial, OpenMP, SIMD and MPI backends.

It extends the abstraction of *Essentials of Parallel Graph Analytics* (Osama,
Porumbescu and Owens, GrAPL 2022, [DOI](https://doi.org/10.1109/IPDPSW55747.2022.00061),
[arXiv](https://arxiv.org/abs/2212.08200)). Semester project for Parallel and
Distributed Computing, group Sentinel.

## Status

| Part | State |
| --- | --- |
| CSR and CSC graph, edge list, Matrix Market, binary cache | Done |
| Seeded SSSP weights, test graph generators | Done |
| Sparse and dense frontiers | Done |
| Operators `compute`, `filter`, `advance_push`, `advance_pull` | Serial only |
| BFS and SSSP on the abstraction | Done (`seq`) |
| PageRank and Connected Components on the abstraction | To do |
| Serial baselines and validators for all four algorithms | Done |
| `omp_bsp`, lock-free frontier, load balancing, direction switching | To do |
| `omp_async`, `omp_simd`, benchmark harness | To do |
| Paper-style mutex baseline | To do |
| `mpi_bsp` and partitioning | To do |

No performance results yet.

## Build

Needs Linux or WSL2, GCC 13 or newer, CMake 3.22 or newer and Git.

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build git libgtest-dev libopenmpi-dev openmpi-bin

cmake -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Without `libgtest-dev`, CMake downloads GoogleTest. Options:
`-DPGA_SANITIZE=ON` (AddressSanitizer and UBSan), `-DPGA_WERROR=ON`,
`-DPGA_BUILD_TESTS=OFF`.

## Run

```bash
./build/pga_run data/roadNet-CA.txt sssp --undirected --random-weights --backend seq
./build/pga_run data/web-Google.txt pagerank --save-cache data/web-Google.bin
```

The runner prints the graph size, the run time of one run and whether the answer
passed the validator. Put datasets in `data/`, which Git ignores. A binary cache
keeps the direction and weights it was saved with.

## Layout

```
include/pga/            public headers
include/pga/backends/   one header per execution policy
include/pga/algorithms/ algorithms, written once
src/                    graph, I/O, baselines, validators
apps/                   command-line runner
tests/                  unit tests
docs/                   design notes, proposal and slides
```

Read [docs/design.md](docs/design.md) before writing a backend or an algorithm.

## Team

| Member | Main responsibility |
| --- | --- |
| Syed Ahmar Ali | Core abstraction, `omp_bsp`, lock-free frontier, load balancing |
| Abdul Mahid | `mpi_bsp`, partitioning, distributed frontier exchange |
| Ahmed Ijaz | Baselines and validators, `omp_async`, `omp_simd`, benchmarks and plots |

Work on a branch, open a pull request, and merge once CI passes and a teammate
has reviewed it.

## Attribution

The design follows the paper above. The authors' repositories
([essentials-cpp](https://github.com/gunrock/essentials-cpp),
[essentials](https://github.com/gunrock/essentials), Apache 2.0) are design
references; no code from them is copied here. Tests use
[GoogleTest](https://github.com/google/googletest).
