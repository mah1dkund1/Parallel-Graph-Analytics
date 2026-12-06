# Parallel Graph Analytics

One algorithm, every backend: a CPU framework in C++20 where each graph algorithm
is written once and runs on serial, OpenMP, SIMD and MPI backends.

It extends the abstraction of **Essentials of Parallel Graph Analytics** (Osama,
Porumbescu and Owens, GrAPL 2022, [DOI](https://doi.org/10.1109/IPDPSW55747.2022.00061),
[arXiv](https://arxiv.org/abs/2212.08200)). Semester project for Parallel and
Distributed Computing, group Sentinel.

## What is here

| Backend | `--backend` | Idea |
| --- | --- | --- |
| Best serial code | `baseline` | Queue BFS, Dijkstra, power iteration, union find |
| Serial abstraction | `seq` | The operators on one thread |
| Paper style | `mutex` | Parallel frontier loop with one mutex on the output |
| `omp_bsp` | `omp` | Lock free frontier, vertex or edge balanced, push, pull or automatic |
| `omp_async` | `async` | No barriers, shared worklist |
| `omp_simd` | `simd` | `omp_bsp` with AVX2 and vectorised dense kernels |
| `mpi_bsp` | `pga_mpi` | MPI and OpenMP, with block, hash, equal edges or METIS partitions |

Algorithms: breadth first search, single source shortest paths, PageRank and
weakly connected components. All of them run on every backend.

The measurements are in [docs/results](docs/results/README.md) and the verdict on each
hypothesis in [docs/hypotheses.md](docs/hypotheses.md). The report and slides are in
[report-and-slides](report-and-slides).

Our research paper is available online at <https://zenodo.org/records/24908126> (DOI
[10.5281/zenodo.24908126](https://doi.org/10.5281/zenodo.24908126)).

## Build

Needs Linux or WSL2, GCC 13 or newer, CMake 3.22 or newer and Git. Tested with Ubuntu 24.04,
GCC 13.3, Open MPI 4.1.6 and METIS 5.

```bash
sudo apt update
sudo apt install build-essential cmake git libgtest-dev libopenmpi-dev openmpi-bin libmetis-dev

cmake -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Without `libgtest-dev`, CMake downloads GoogleTest. Without MPI, everything else
still builds. Options: `-DPGA_SANITIZE=ON` (AddressSanitizer and UBSan; MPI tests
are left out), `-DPGA_WERROR=ON`, `-DPGA_MPI=OFF`, `-DPGA_BUILD_TESTS=OFF`.

## Quick start with the included test graph

```bash
./build/pga_run examples/small.txt sssp --backend omp --threads 2
mpirun -n 2 ./build/pga_mpi examples/small.txt bfs
```

### Input format

A text file with one edge per line: the start vertex, the end vertex and, if wanted, a cost,
separated by spaces. Vertices are numbered from 0. Lines starting with `#` are ignored.
Matrix Market files (`.mtx`) and our binary cache (`.bin`) also work.

### Expected output

Each program prints one value per line and ends with `valid yes`, which means the answer
matched the serial one. The first command prints (times differ between computers):

```
vertices 6
edges 8
directed yes
source 0
median_ms 0.018
min_ms 0.018
max_ms 0.018
mteps 0.44
supersteps 4
edges_inspected 11
imbalance 1.000
valid yes
```

`median_ms` is the time in milliseconds and `mteps` is millions of edges per second. MPI runs also
print the share of time spent communicating, the bytes sent and the share of edges cut.

## Run

```bash
# Convert a text graph to the binary cache once (weights are stored in it).
./build/pga_run data/web-Google.txt cc --random-weights --save-cache data/web-Google.bin

./build/pga_run data/web-Google.bin bfs --backend omp --direction auto --threads 4
./build/pga_run data/web-Google.bin sssp --backend async --repeat 10 --warmup 1 --csv out.csv
mpirun -n 4 ./build/pga_mpi data/web-Google.bin pagerank --iterations 20 --partition degree

# Synthetic Graph500 graph with 2^20 vertices.
./build/pga_gen 20 data/kron20.bin
```

Road and social graphs that are undirected need `--undirected` when converted.
Every run is checked against the serial answer: exactly for BFS, shortest paths
and components, and within an L1 distance of 1e-6 for PageRank. Run
`./build/pga_run` without arguments for all options. Put datasets in `data/`,
which Git ignores.

## Datasets and experiments

```bash
scripts/setup_data.sh                     # download and convert the five real graphs (~750 MB)
python3 scripts/run_experiments.py --suite h3 --quick     # a small trial run
python3 scripts/run_experiments.py --suite all --out results/laptop
```

`setup_data.sh` renumbers the vertices of the SNAP graphs so the vertex counts match
the published ones, and stores seeded weights from 1 to 255. The experiment script has
one suite per hypothesis (`h1`..`h7`) plus `weak` for MPI weak scaling. It writes one CSV
file per suite and a `machine.txt` with the hardware and software used, skips runs that
are already in the CSV, and pins OpenMP threads. PageRank always runs 20 iterations.
Before every run it times a small fixed workload on all CPUs; if the machine is more
than 25% slower than its idle reference (another program is running), it waits up to
three minutes and then skips the run and logs it in `busy.log`, so noisy numbers never
reach the CSV. Run the same command again later to fill the gaps. Thread counts above the number of CPUs are skipped, so the same command works on a
laptop and on a bigger lab machine.

Keep ranks times threads at or below the number of cores: waiting OpenMP threads
spin, so an overloaded machine becomes very slow. If you must overload it, set
`OMP_WAIT_POLICY=passive`.

## Running on several computers

All computers need the same Linux user name, the same Open MPI version, this repository
built at the same path, and the same `.bin` graphs in `data/`. The first computer must
reach the others over SSH without a password. List them in a hostfile, the starting
computer first:

```bash
cat > ~/pga-hosts <<EOF
node0 slots=6
node1 slots=4
node2 slots=4
EOF
make cluster-check        # must print the name of every computer
mpirun --hostfile ~/pga-hosts --map-by node --bind-to none -n 3 -x HWLOC_COMPONENTS=-gl \
  ./build/pga_mpi data/web-Google.bin pagerank --iterations 20 --threads 4 --partition metis
make cluster MACHINE=cluster    # all cluster measurements, in docs/results/cluster
```

On WSL2, set `networkingMode=mirrored` in `.wslconfig`. If `mpirun` hangs there, run
`export HWLOC_COMPONENTS=-gl` first.

## Layout

```
include/pga/            public headers
include/pga/backends/   one header per backend
include/pga/algorithms/ algorithms, written once
src/                    graph, I/O, partitioning, baselines, validators, AVX2
apps/                   runners and graph generator
examples/               a small test graph
scripts/                dataset download, experiments and checks
tests/                  unit and MPI tests
docs/                   design notes, results, proposal and sources of the report
report-and-slides/      final report, slides and research paper
```

Read [docs/design.md](docs/design.md) before changing a backend or an algorithm.
[docs/progress.md](docs/progress.md) records what is done and what comes next,
[docs/decisions.md](docs/decisions.md) why, and [docs/results/](docs/results/README.md)
holds the measurements.

## Team

| Member | Main responsibility |
| --- | --- |
| Syed Ahmar Ali | Core abstraction, `omp_bsp`, lock free frontier, load balancing |
| Abdul Mahid | `mpi_bsp`, partitioning, distributed frontier exchange |
| Ahmed Ijaz | Baselines and validators, `omp_async`, `omp_simd`, benchmarks and plots |

Work on a branch, open a pull request, and merge once CI passes and a teammate
has reviewed it.

## Attribution

The design follows the paper above. The authors' repositories
([essentials-cpp](https://github.com/gunrock/essentials-cpp),
[essentials](https://github.com/gunrock/essentials), Apache 2.0) are design
references; no code from them is copied here. Tests use
[GoogleTest](https://github.com/google/googletest), MPI uses
[Open MPI](https://www.open-mpi.org), and one way of splitting graphs uses
[METIS](https://github.com/KarypisLab/METIS). The
[GAP Benchmark Suite](https://github.com/sbeamer/gapbs) was run unmodified for comparison. Graphs
come from [SNAP](https://snap.stanford.edu/data) and [SuiteSparse](https://sparse.tamu.edu);
synthetic graphs follow [Graph500](https://graph500.org).
