# Decisions

Each entry gives the choice, the reason and what it costs.

## Design

**1. Split the paper's edge function into `emit` and `apply`.**
The paper's lambda reads `dist[src]` and writes `dist[dst]` together, which needs shared
memory. With a message in between, the same algorithm code runs under MPI, where
`apply` runs on the owner of the destination. A test delivers messages in random order
to check that BFS and shortest paths do not depend on delivery order.
Cost: programs must obey rules (atomic `apply`, a `combine` and an `identity`, no
global level counter).

**2. The backend owns the loop (`enact`).**
Asynchronous execution has no supersteps, and MPI must agree on termination across
ranks, so the convergence test belongs to the policy.

**3. PageRank uses dense operators, not a frontier.**
Every vertex is active in every iteration. `compute`, `reduce_sum`, `sync_values` and
`neighbor_sum` express it for every backend. The asynchronous backend reuses the OpenMP
operators for it, because it has nothing to gain there; this is stated, not hidden.

**4. Vertex arrays are full length on every MPI rank.**
Algorithms index by global id with no translation. Only owned entries are valid until
`collect` gathers the answer. Cost: O(V) memory per rank.

**5. MPI uses push only.**
Updates for remote vertices are merged per destination with `combine`, then sent with
`MPI_Alltoallv`. Pull would need remote frontier bits every step.

**6. Direction switching follows Beamer et al. for BFS only.**
BFS can stop at the first active neighbour. Other programs read every incoming edge,
so they switch to pull only if the frontier holds more than half of all edges.

**7. The paper-style baseline uses OpenMP threads, not `std::for_each` with a parallel
policy,** so thread counts can be controlled like in the other backends. It keeps the
single mutex, atomic updates and no duplicate removal.

**8. The asynchronous worklist is a first-in first-out queue of chunks behind one mutex,**
taken once per chunk. A per-vertex flag keeps each vertex queued at most once; the flag
is cleared before the vertex is read, so no update is lost.

## Correctness

**9. BFS validation is directed-aware.** The proposal says depths across an edge differ
by at most one, which is only true for undirected graphs. We check
`depth(v) <= depth(u) + 1` for each edge out of a reached vertex.

**10. Shortest-path validation also requires an explaining edge.** "No edge can be
relaxed" alone accepts an answer of all zeros.

**11. Components are weakly connected, and labels are checked as a partition.** On
directed graphs messages travel along both edge directions.

**12. PageRank spreads the rank of vertices without outgoing edges evenly,** so ranks
always sum to 1. Benchmarks run exactly 20 iterations (tolerance 0) and compare with
the serial result at L1 distance below 1e-6; floating-point sums depend on order.

## Data and experiments

**13. Vertex ids of SNAP graphs are renumbered** so vertex counts match the published
ones. LiveJournal still has slightly fewer (4,846,609 against 4,847,571) because
self-loops and duplicate edges are removed.

**14. Weights are seeded integers from 1 to 255,** computed from the endpoints, so every
backend and MPI rank agrees, and undirected edges get one weight.

**15. The binary cache stores CSR and CSC,** so an MPI rank can read only the rows it
owns. Memory at load: Orkut peaks at 3.3 GB.

**16. Weak scaling uses Kronecker scales 18 to 21,** not the 20 to 24 of the proposal,
because 2^24 vertices do not fit on the development laptop.

**17. Source vertex is the largest out-degree vertex,** so the search reaches most of
the graph. One source per graph is used for timing.

**18. Median of repeated runs after a warm-up; threads pinned** (`OMP_PROC_BIND=close`).
Runs needing more CPUs than the machine has are skipped, not oversubscribed.

## Process

**19. METIS is in scope** because the supervisor asked for it, although the proposal lists it as a stretch goal.

**20. No results are reported unless they come from the scripts and are stored in
`docs/results/`.** Trial runs are labelled as trials.

**21. Commits are regular in size and pushed after each,** with the project history
reflecting real work dates; nothing is backdated.

**22. ThreadSanitizer is not in CI.** With GCC's OpenMP runtime it reports false
races. Use Clang with its OpenMP runtime and the Archer tool.

**23. AddressSanitizer builds skip the MPI tests,** because Open MPI crashes in
`MPI_Init` under it on the development machine; MPI code is checked with UBSan.

**24. METIS is the only new partitioning scheme.** It uses METIS_PartGraphKway on the
symmetrised adjacency (out plus in neighbours, no self loops), vertex weight = edges
plus one (same balance target as the degree scheme), fixed seed so the result is
reproducible. Rank 0 computes it once while it holds the full graph and broadcasts the
owner array; other ranks then read only their part of the cache. The partition time is
outside the timed region. METIS is optional at build time (`PGA_METIS`, needs
`libmetis-dev`); without it the scheme reports an error.

**25. MPI ranks are not pinned by OpenMP settings.** Setting OMP_PROC_BIND for every rank
put all ranks on one core and made the first MPI measurements meaningless (see the
correction in progress.md).

**26. Cluster runs use one rank per computer.** Each rank runs 4 threads, the number of
cores of the smaller machines, so adding a computer adds the same number of threads. The
`onenode` suite repeats the same ranks and threads on the first computer alone; the
difference is the cost of the network. The computers run WSL2 with mirrored networking,
where `mpirun` hangs because hwloc probes X displays; `HWLOC_COMPONENTS=-gl` turns that
probe off and is set for the tests and the cluster runs.

**27. Times come from the raw hardware clock.** Before the cluster runs, the normal Linux
clock was found to run 8 percent slow on one computer and 8 percent fast on another, because
time synchronisation under WSL2 was correcting it. `CLOCK_MONOTONIC_RAW` agreed with the
Windows clock to 0.01 percent on all three, so every timer uses it.
