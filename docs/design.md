# Design notes

## Layers

Algorithms call operators with a policy object. The type of the policy selects
the backend and its fields tune it. `backends/seq.hpp` lists the operators and is
the reference implementation. `enact` is the loop with its convergence test; it
belongs to the backend because the asynchronous one has no supersteps and the
MPI one must agree on termination across ranks.

## Vertex programs

The paper's edge function reads `dist[src]` and writes `dist[dst]` together,
which needs shared memory. Here a program has two halves joined by a message
(`program.hpp`):

| Function | Runs where | Does |
| --- | --- | --- |
| `emit(src, w)` | owner of `src` | reads the state of `src`, returns a message |
| `apply(dst, m)` | owner of `dst` | atomically updates `dst`, returns true if it changed |
| `combine(a, b)` | anywhere | merges two messages for one vertex |
| `identity()` | anywhere | neutral element of `combine` |
| `wants(v)` | owner of `v` | pull only: can `v` still change? |

Rules: delivery order must not matter, there is no global level counter, and
shared state is touched only through the atomic helpers. Messages are trivially
copyable, so MPI sends them as bytes.

PageRank updates every vertex in every iteration, so it uses `compute`,
`reduce_sum`, `sync_values` and `neighbor_sum` instead of a frontier.

## OpenMP backend

- Each thread collects new vertices in its own buffer. A prefix sum over the
  buffer sizes gives each thread its offset, and all threads copy at once.
- An atomic bitmap keeps each vertex in the output frontier once.
- Edge balancing takes a prefix sum of frontier degrees and cuts the edges into
  equal ranges, so threads can share one high degree vertex.
- Pull gives each thread whole 64-bit words of the output bitmap.
- Automatic direction switching follows Beamer et al. for BFS, which can stop at
  the first active neighbour. Other programs read every incoming edge, so they
  pull only when the frontier holds more than half of all edges.
- Supersteps with little work run on one thread.

## Asynchronous backend

Threads take chunks from a first in first out worklist. A flag per vertex keeps
it queued at most once; the flag is cleared before the vertex is read, so no
update is lost. A counter of queued and running vertices detects termination.
The worklist is protected by a mutex taken once per chunk. PageRank reuses the
OpenMP operators.

## SIMD backend

AVX2 gather sums the neighbour values in PageRank, `omp simd` covers per vertex
loops and the filter predicate, and AVX2 skips empty words when a bitmap becomes
a list. Sparse push and pull run the same code as `omp_bsp`.

## MPI backend

- Each rank stores the edges of the vertices it owns. A cached graph is read in
  parts, so no rank holds the whole edge set.
- Vertex arrays are full length, indexed by global id, and only owned entries are
  valid until `collect` gathers the answer. This costs O(V) memory per rank.
- Updates for remote vertices are merged per destination with `combine`, then
  exchanged with `MPI_Alltoallv`.
- `MPI_Allreduce` of the frontier sizes ends the loop.
- PageRank exchanges the values of remote in neighbours before each gather.
- Only push traversal is distributed.

## Deviations from the proposal

- The paper style baseline uses OpenMP threads instead of `std::for_each` with a
  parallel execution policy, so that thread counts can be set.
- `omp_simd` and `omp_async` share OpenMP operators where their own technique
  does not apply.
- ThreadSanitizer is not part of CI: it reports false races with GCC's OpenMP
  runtime. Use Clang with its OpenMP runtime and the Archer tool.

## Correctness rules

- BFS on directed graphs: `depth(v) <= depth(u) + 1` for each edge from a reached
  `u`. "Depths differ by at most one" holds only for undirected graphs.
- Shortest paths: besides "no edge can be relaxed", each reached vertex needs an
  incoming edge that explains its distance.
- Components: ends of an edge share a label, and different components have
  different labels.
- PageRank: the rank of vertices without outgoing edges is spread over all
  vertices.

## Dependence analysis

| Loop | Dependence | How it is handled |
| --- | --- | --- |
| Over the frontier (push) | Two sources may update one target | Atomic minimum; the order does not matter |
| Adding to the next frontier | Shared list | One list per thread, joined with a prefix sum |
| Duplicate check | Shared bitmap word | Atomic bit: only the first thread adds the vertex |
| Over vertices (pull) | None on the target | Each vertex is written by one thread |
| PageRank sum over neighbours | Reads old ranks, writes new ones | Two arrays, so every vertex is independent |
| Sums over all vertices | Shared total | OpenMP reduction |
| Between supersteps | The next frontier needs the last one | Barrier (removed in the asynchronous backend) |
| Between MPI ranks | Remote vertices | Messages exchanged after every superstep |
