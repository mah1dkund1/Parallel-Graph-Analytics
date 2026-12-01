#include "pga/validate.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace pga::validate {
namespace {

std::string at(vertex_t v) { return " at vertex " + std::to_string(v); }

// BFS is SSSP with every weight equal to 1, so both share this check.
Result shortest_paths(const Graph& g, vertex_t source, const std::vector<dist_t>& dist,
                      bool unit_weights) {
  if (dist.size() != g.num_vertices()) return "result has the wrong size";
  if (source >= g.num_vertices()) return "source is not a vertex";
  if (dist[source] != 0) return "source distance is not 0";

  std::vector<bool> explained(g.num_vertices(), false);
  explained[source] = true;
  for (vertex_t u = 0; u < g.num_vertices(); ++u) {
    if (dist[u] == unreached) continue;
    const auto targets = g.out().neighbors(u);
    const auto weights = g.out().edge_weights(u);
    for (std::size_t i = 0; i < targets.size(); ++i) {
      const vertex_t v = targets[i];
      const std::uint64_t through_u =
          std::uint64_t{dist[u]} + (unit_weights ? weight_t{1} : weights[i]);
      if (dist[v] > through_u) return "an edge can still be relaxed" + at(v);
      if (dist[v] == through_u) explained[v] = true;
    }
  }
  for (vertex_t v = 0; v < g.num_vertices(); ++v) {
    if (dist[v] != unreached && !explained[v]) return "no edge gives this distance" + at(v);
  }
  return std::nullopt;
}

}  // namespace

Result bfs(const Graph& g, vertex_t source, const std::vector<dist_t>& depth) {
  return shortest_paths(g, source, depth, true);
}

Result sssp(const Graph& g, vertex_t source, const std::vector<dist_t>& dist) {
  return shortest_paths(g, source, dist, false);
}

Result connected_components(const Graph& g, const std::vector<vertex_t>& label) {
  if (label.size() != g.num_vertices()) return "result has the wrong size";
  const std::vector<vertex_t> reference = baseline::connected_components(g);
  // The partitions match if there is a one-to-one map between the two labellings.
  constexpr vertex_t unset = std::numeric_limits<vertex_t>::max();
  std::vector<vertex_t> of_root(g.num_vertices(), unset);
  std::vector<std::pair<vertex_t, vertex_t>> used;
  for (vertex_t v = 0; v < g.num_vertices(); ++v) {
    const vertex_t root = reference[v];
    if (root == v) {
      of_root[root] = label[v];
      used.emplace_back(label[v], v);
    } else if (of_root[root] != label[v]) {
      return "one component has two labels" + at(v);
    }
  }
  std::sort(used.begin(), used.end());
  for (std::size_t i = 1; i < used.size(); ++i) {
    if (used[i].first == used[i - 1].first) {
      return "two components share a label" + at(used[i].second);
    }
  }
  return std::nullopt;
}

Result pagerank(const Graph& g, const std::vector<double>& rank, double tolerance,
                double damping) {
  const vertex_t n = g.num_vertices();
  if (rank.size() != n) return "result has the wrong size";
  if (n == 0) return std::nullopt;
  double total = 0.0, dangling = 0.0;
  for (vertex_t v = 0; v < n; ++v) {
    if (!(rank[v] > 0.0)) return "rank is not positive" + at(v);
    total += rank[v];
    if (g.out().degree(v) == 0) dangling += rank[v];
  }
  if (std::abs(total - 1.0) > tolerance) return "ranks sum to " + std::to_string(total);
  double residual = 0.0;
  for (vertex_t v = 0; v < n; ++v) {
    double sum = 0.0;
    for (vertex_t u : g.in().neighbors(v)) sum += rank[u] / static_cast<double>(g.out().degree(u));
    residual += std::abs((1.0 - damping + damping * dangling) / n + damping * sum - rank[v]);
  }
  if (residual > tolerance) return "ranks have not converged, residual " + std::to_string(residual);
  return std::nullopt;
}

}  // namespace pga::validate
