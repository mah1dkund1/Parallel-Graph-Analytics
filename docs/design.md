# Design notes

## Layers

Algorithms call `enact`, which repeats operators until the frontier is empty. The
execution policy (a tag type) selects the implementation. `backends/seq.hpp` is
the reference: a new backend adds a tag in `policy.hpp` and provides the same
functions for it: `make_frontier`, `make_full_frontier`, `compute`, `filter`,
`advance_push`, `advance_pull` and `enact`.

## Vertex programs

The paper's edge function reads `dist[src]` and writes `dist[dst]` together,
which needs shared memory. Here a program has two halves joined by a message
(`program.hpp`):

| Function | Runs where | Does |
| --- | --- | --- |
| `emit(src, w)` | owner of `src` | reads the state of `src`, returns a message |
| `apply(dst, m)` | owner of `dst` | atomically updates `dst`, returns true if it changed |
| `combine(a, b)` | anywhere | merges two messages for one vertex |
| `wants(v)` | owner of `v` | pull only: can `v` still change? |

Rules:

1. Delivery order must not matter, and there is no global level counter. The test
   `Programs.ResultDoesNotDependOnMessageOrder` checks this for BFS and SSSP.
2. Touch shared state only through `atomic_load`, `atomic_min` or similar.
3. Messages must be trivially copyable, so MPI can send them as bytes.

## Plan for MPI

- Each rank stores the edges of the vertices it owns.
- Vertex arrays stay full length (indexed by global id), but only owned entries
  are valid. Algorithm code needs no index translation, at a cost of O(V) memory
  per rank. The final answer is collected from the owners.
- Algorithms will need one more policy hook to collect that answer, since
  `bfs` and `sssp` currently return their local array.
- `make_frontier` adds the source only on its owner. `enact` stops when an
  `MPI_Allreduce` of the frontier sizes gives zero.
- Pull needs the activity of remote sources, so the dense frontier must be
  exchanged each superstep.

## Open points for later work

- **Pull and BFS.** `wants` stops at the first update, which is correct only when
  supersteps are level synchronous. SSSP pull needs `wants` to stay true.
- **Direction switching** changes the loop, so it belongs in `enact`.
- **PageRank** is not monotone: it should use `compute` plus pull over all
  vertices, with `double` ranks. Backends are compared within a tolerance.
- **Connected Components** means weakly connected: on directed graphs, labels
  must travel along both CSR and CSC.
- **`omp_simd`** may reuse the `omp_bsp` operators where vectorising does not pay.
- **ThreadSanitizer** can report false races with GCC's OpenMP runtime. Clang
  with its OpenMP runtime and the Archer tool avoids most of them.
- **Performance counters** from `perf` may be unavailable inside WSL2.

## Correctness rules

These replace or sharpen the ones in the proposal:

- BFS on directed graphs: `depth(v) <= depth(u) + 1` for each edge from a reached
  `u`. "Depths differ by at most one" holds only for undirected graphs.
- SSSP: besides "no edge can be relaxed", each reached vertex needs an incoming
  edge that explains its distance.
- Components: ends of an edge share a label, and different components have
  different labels.
- PageRank: the rank of vertices without outgoing edges is spread over all
  vertices.
