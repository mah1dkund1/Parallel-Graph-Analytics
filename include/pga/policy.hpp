// Execution policies. A policy is a small object: its type selects the operator
// implementations and its fields tune them. Algorithm code never changes.
//
// The MPI policy lives in pga/backends/mpi.hpp, so that only MPI programs need
// MPI headers.
#pragma once

#include <cstdint>

namespace pga {

// Counters an operator fills in when the policy carries a Stats object.
struct Stats {
  std::uint64_t supersteps = 0;
  std::uint64_t pull_supersteps = 0;
  std::uint64_t edges_inspected = 0;
  std::uint64_t activations = 0;  // vertices added to a frontier or worklist
  double advance_seconds = 0;     // traversal operators and neighbor_sum
  double max_thread_edges = 0;    // sum over supersteps of the busiest thread
  double mean_thread_edges = 0;   // sum over supersteps of the average thread
  double comm_seconds = 0;        // MPI exchange and reductions
  std::uint64_t bytes_sent = 0;   // MPI payload leaving this rank

  // 1 means perfectly balanced.
  double imbalance() const {
    return mean_thread_edges > 0 ? max_thread_edges / mean_thread_edges : 1.0;
  }
};

namespace policy {

// One thread, no abstractions beyond the operators: the reference backend.
struct Seq {
  Stats* stats = nullptr;
};
inline constexpr Seq seq{};

// The design of the paper: parallel loop over the frontier, one mutex around the
// output frontier, atomic updates, no duplicate removal.
struct PaperMutex {
  int threads = 0;  // 0: OpenMP default
  Stats* stats = nullptr;
};

enum class Balance {
  Vertex,  // threads take chunks of frontier vertices
  Edge,    // threads take equal ranges of frontier edges
};

enum class Direction { Push, Pull, Auto };

// Bulk synchronous OpenMP: lock-free output frontier, barrier per superstep.
struct OmpBsp {
  int threads = 0;
  Balance balance = Balance::Edge;
  Direction direction = Direction::Push;
  Stats* stats = nullptr;
  // Direction switching thresholds (Beamer et al., values used by GAP).
  double alpha = 15;  // push to pull when frontier edges > unexplored edges / alpha
  double beta = 18;   // pull to push when frontier vertices < vertices / beta
};

// OmpBsp with vectorised dense kernels (AVX2). Sparse traversal is shared with
// OmpBsp, where vectorising does not pay.
struct OmpSimd : OmpBsp {};

// No barriers: threads take chunks from a shared worklist until it is empty.
struct OmpAsync {
  int threads = 0;
  std::size_t chunk = 128;
  Stats* stats = nullptr;
};

}  // namespace policy
}  // namespace pga
