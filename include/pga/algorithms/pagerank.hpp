// PageRank by power iteration, written once for every backend. Every vertex is
// active in every iteration, so it uses the dense operators instead of a
// frontier. The rank of vertices without outgoing edges is spread evenly.
#pragma once

#include <cmath>
#include <vector>

#include "pga/backends/shared.hpp"
#include "pga/baselines.hpp"

namespace pga {

template <class Policy>
std::vector<double> pagerank(const Policy& policy, const Graph& g,
                             const baseline::PageRankOptions& options = {}) {
  const vertex_t n = g.num_vertices();
  if (n == 0) return {};
  const double damping = options.damping;
  std::vector<double> rank(n, 1.0 / n), share(n, 0.0), sum(n, 0.0);
  int iteration = 0;
  while (iteration < options.max_iterations) {
    const double dangling = reduce_sum(
        policy, g, [&](vertex_t v) { return g.out().degree(v) == 0 ? rank[v] : 0.0; });
    compute(policy, g, [&](vertex_t v) {
      const edge_t degree = g.out().degree(v);
      share[v] = degree == 0 ? 0.0 : rank[v] / static_cast<double>(degree);
    });
    sync_values(policy, g, share);
    neighbor_sum(policy, g, share, sum);
    const double base = (1.0 - damping + damping * dangling) / n;
    const double change = reduce_sum(policy, g, [&](vertex_t v) {
      const double next = base + damping * sum[v];
      const double difference = std::abs(next - rank[v]);
      rank[v] = next;
      return difference;
    });
    ++iteration;
    if (change < options.tolerance) break;
  }
  if constexpr (requires { policy.stats->supersteps; }) {
    if (policy.stats) policy.stats->supersteps += static_cast<std::uint64_t>(iteration);
  }
  collect(policy, g, rank);
  return rank;
}

}  // namespace pga
