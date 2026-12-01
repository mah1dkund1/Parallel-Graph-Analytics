// Weakly connected components by label propagation, written once for every
// backend. Each vertex ends with the smallest vertex id of its component.
#pragma once

#include <algorithm>
#include <limits>
#include <numeric>
#include <vector>

#include "pga/atomics.hpp"
#include "pga/backends/shared.hpp"

namespace pga {

struct CcProgram {
  using message_t = vertex_t;
  static constexpr bool bidirectional = true;  // edge direction is ignored
  vertex_t* label;

  message_t emit(vertex_t src, weight_t) const { return atomic_load(label[src]); }
  bool apply(vertex_t dst, message_t m) { return m < atomic_min(label[dst], m); }
  static message_t combine(message_t a, message_t b) { return std::min(a, b); }
  static message_t identity() { return std::numeric_limits<vertex_t>::max(); }
  bool wants(vertex_t) const { return true; }
};

template <class Policy>
std::vector<vertex_t> connected_components(const Policy& policy, const Graph& g) {
  std::vector<vertex_t> label(g.num_vertices());
  std::iota(label.begin(), label.end(), vertex_t{0});
  CcProgram program{label.data()};
  enact(policy, g, make_full_frontier(policy, g), program);
  collect(policy, g, label);
  return label;
}

}  // namespace pga
