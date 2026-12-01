// Breadth-first search, written once for every backend.
#pragma once

#include <algorithm>
#include <stdexcept>
#include <vector>

#include "pga/atomics.hpp"
#include "pga/backends/seq.hpp"

namespace pga {

// The depth travels in the message instead of coming from a level counter, so
// the same program is correct when supersteps have no barrier between them.
struct BfsProgram {
  using message_t = dist_t;
  dist_t* depth;

  message_t emit(vertex_t src, weight_t) const { return atomic_load(depth[src]) + 1; }
  bool apply(vertex_t dst, message_t m) { return m < atomic_min(depth[dst], m); }
  static message_t combine(message_t a, message_t b) { return std::min(a, b); }
  // Valid for level-synchronous pull only: the first depth found is the final one.
  bool wants(vertex_t v) const { return atomic_load(depth[v]) == unreached; }
};

// Returns the number of hops from source to every vertex.
// A distributed backend must also collect the owned entries at the end.
template <class Policy>
std::vector<dist_t> bfs(Policy policy, const Graph& g, vertex_t source) {
  if (source >= g.num_vertices()) throw std::out_of_range("source is not a vertex");
  std::vector<dist_t> depth(g.num_vertices(), unreached);
  depth[source] = 0;
  BfsProgram program{depth.data()};
  enact(policy, g, make_frontier(policy, g, source), program);
  return depth;
}

}  // namespace pga
