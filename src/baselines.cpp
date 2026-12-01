#include "pga/baselines.hpp"

#include <cmath>
#include <functional>
#include <numeric>
#include <queue>
#include <stdexcept>
#include <utility>

namespace pga::baseline {
namespace {

void check_source(const Graph& g, vertex_t source) {
  if (source >= g.num_vertices()) throw std::out_of_range("source is not a vertex");
}

vertex_t find_root(std::vector<vertex_t>& parent, vertex_t v) {
  while (parent[v] != v) {
    parent[v] = parent[parent[v]];  // path halving
    v = parent[v];
  }
  return v;
}

}  // namespace

std::vector<dist_t> bfs(const Graph& g, vertex_t source) {
  check_source(g, source);
  std::vector<dist_t> depth(g.num_vertices(), unreached);
  std::vector<vertex_t> queue{source};
  queue.reserve(g.num_vertices());
  depth[source] = 0;
  for (std::size_t head = 0; head < queue.size(); ++head) {
    const vertex_t u = queue[head];
    for (vertex_t v : g.out().neighbors(u)) {
      if (depth[v] == unreached) {
        depth[v] = depth[u] + 1;
        queue.push_back(v);
      }
    }
  }
  return depth;
}

std::vector<dist_t> sssp(const Graph& g, vertex_t source) {
  check_source(g, source);
  std::vector<dist_t> dist(g.num_vertices(), unreached);
  using Item = std::pair<dist_t, vertex_t>;
  std::priority_queue<Item, std::vector<Item>, std::greater<>> heap;
  dist[source] = 0;
  heap.emplace(0, source);
  while (!heap.empty()) {
    const auto [d, u] = heap.top();
    heap.pop();
    if (d != dist[u]) continue;  // outdated entry
    const auto targets = g.out().neighbors(u);
    const auto weights = g.out().edge_weights(u);
    for (std::size_t i = 0; i < targets.size(); ++i) {
      const std::uint64_t candidate = std::uint64_t{d} + weights[i];
      if (candidate < dist[targets[i]]) {
        dist[targets[i]] = static_cast<dist_t>(candidate);
        heap.emplace(dist[targets[i]], targets[i]);
      }
    }
  }
  return dist;
}

std::vector<vertex_t> connected_components(const Graph& g) {
  std::vector<vertex_t> parent(g.num_vertices());
  std::iota(parent.begin(), parent.end(), vertex_t{0});
  for (vertex_t u = 0; u < g.num_vertices(); ++u) {
    for (vertex_t v : g.out().neighbors(u)) {
      const vertex_t a = find_root(parent, u);
      const vertex_t b = find_root(parent, v);
      // Hang the larger root under the smaller one: the root stays the minimum.
      if (a < b) parent[b] = a;
      if (b < a) parent[a] = b;
    }
  }
  for (vertex_t v = 0; v < g.num_vertices(); ++v) parent[v] = find_root(parent, v);
  return parent;
}

std::vector<double> pagerank(const Graph& g, const PageRankOptions& options) {
  const vertex_t n = g.num_vertices();
  if (n == 0) return {};
  std::vector<double> rank(n, 1.0 / n), next(n), share(n);
  for (int iteration = 0; iteration < options.max_iterations; ++iteration) {
    double dangling = 0.0;
    for (vertex_t v = 0; v < n; ++v) {
      const edge_t degree = g.out().degree(v);
      if (degree == 0) dangling += rank[v];
      share[v] = degree == 0 ? 0.0 : rank[v] / static_cast<double>(degree);
    }
    const double base = (1.0 - options.damping + options.damping * dangling) / n;
    double change = 0.0;
    for (vertex_t v = 0; v < n; ++v) {
      double sum = 0.0;
      for (vertex_t u : g.in().neighbors(v)) sum += share[u];
      next[v] = base + options.damping * sum;
      change += std::abs(next[v] - rank[v]);
    }
    rank.swap(next);
    if (change < options.tolerance) break;
  }
  return rank;
}

}  // namespace pga::baseline
