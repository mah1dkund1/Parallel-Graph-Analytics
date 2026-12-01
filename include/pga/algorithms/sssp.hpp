// Single-source shortest paths (frontier based), written once for every backend.
#pragma once

#include <algorithm>
#include <stdexcept>
#include <vector>

#include "pga/atomics.hpp"
#include "pga/backends/seq.hpp"

namespace pga {

struct SsspProgram {
  using message_t = dist_t;
  dist_t* dist;

  // Saturates at "unreached" so very long paths cannot wrap around.
  message_t emit(vertex_t src, weight_t w) const {
    const dist_t d = atomic_load(dist[src]);
    return w < unreached - d ? d + w : unreached;
  }
  bool apply(vertex_t dst, message_t m) { return m < atomic_min(dist[dst], m); }
  static message_t combine(message_t a, message_t b) { return std::min(a, b); }
};

// Returns the shortest distance from source to every vertex.
// A distributed backend must also collect the owned entries at the end.
template <class Policy>
std::vector<dist_t> sssp(Policy policy, const Graph& g, vertex_t source) {
  if (source >= g.num_vertices()) throw std::out_of_range("source is not a vertex");
  std::vector<dist_t> dist(g.num_vertices(), unreached);
  dist[source] = 0;
  SsspProgram program{dist.data()};
  enact(policy, g, make_frontier(policy, g, source), program);
  return dist;
}

}  // namespace pga
