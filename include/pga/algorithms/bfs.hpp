// Breadth first search, written once for every backend.
#pragma once

#include <algorithm>
#include <stdexcept>
#include <vector>

#include "pga/atomics.hpp"
#include "pga/backends/shared.hpp"

namespace pga {

// The depth travels in the message instead of coming from a level counter, so
// the same program is correct when supersteps have no barrier between them.
struct BfsProgram {
  using message_t = dist_t;
  // Level synchronous order makes the first depth final, so pull can stop early.
  static constexpr bool early_exit = true;
  dist_t* depth;

  message_t emit(vertex_t src, weight_t) const { return atomic_load(depth[src]) + 1; }
  bool apply(vertex_t dst, message_t m) { return m < atomic_min(depth[dst], m); }
  static message_t combine(message_t a, message_t b) { return std::min(a, b); }
  static message_t identity() { return unreached; }
  // Used by pull, which only runs level by level.
  bool wants(vertex_t v) const { return atomic_load(depth[v]) == unreached; }
};

// Returns the number of hops from source to every vertex.
template <class Policy>
std::vector<dist_t> bfs(const Policy& policy, const Graph& g, vertex_t source) {
  if (source >= g.num_vertices()) throw std::out_of_range("source is not a vertex");
  std::vector<dist_t> depth(g.num_vertices(), unreached);
  depth[source] = 0;
  BfsProgram program{depth.data()};
  enact(policy, g, make_frontier(policy, g, source), program);
  collect(policy, g, depth);
  return depth;
}

}  // namespace pga
