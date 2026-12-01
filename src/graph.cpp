#include "pga/graph.hpp"

#include <algorithm>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace pga {
namespace {

// Counting sort of edges into compressed form, then sort each neighbour list.
Adjacency compress(vertex_t n, const std::vector<Edge>& edges) {
  Adjacency a;
  a.offsets.assign(static_cast<std::size_t>(n) + 1, 0);
  for (const Edge& e : edges) ++a.offsets[e.src + 1];
  for (std::size_t v = 0; v < n; ++v) a.offsets[v + 1] += a.offsets[v];

  std::vector<std::pair<vertex_t, weight_t>> slots(edges.size());
  std::vector<edge_t> cursor(a.offsets.begin(), a.offsets.end() - 1);
  for (const Edge& e : edges) slots[cursor[e.src]++] = {e.dst, e.weight};

  a.targets.resize(edges.size());
  a.weights.resize(edges.size());
  for (std::size_t v = 0; v < n; ++v) {
    std::sort(slots.begin() + a.offsets[v], slots.begin() + a.offsets[v + 1]);
  }
  for (std::size_t i = 0; i < slots.size(); ++i) {
    std::tie(a.targets[i], a.weights[i]) = slots[i];
  }
  return a;
}

// Drops repeated targets. Lists are sorted by (target, weight), so the first
// copy kept is the lightest one.
void deduplicate(Adjacency& a) {
  edge_t write = 0;
  edge_t begin = 0;
  for (vertex_t v = 0; v < a.num_vertices(); ++v) {
    const edge_t end = a.offsets[v + 1];
    const edge_t first = write;
    for (edge_t e = begin; e < end; ++e) {
      if (write > first && a.targets[write - 1] == a.targets[e]) continue;
      a.targets[write] = a.targets[e];
      a.weights[write] = a.weights[e];
      ++write;
    }
    a.offsets[v + 1] = write;
    begin = end;
  }
  a.targets.resize(write);
  a.weights.resize(write);
}

Adjacency transpose(const Adjacency& a) {
  const vertex_t n = a.num_vertices();
  Adjacency t;
  t.offsets.assign(static_cast<std::size_t>(n) + 1, 0);
  for (vertex_t dst : a.targets) ++t.offsets[dst + 1];
  for (std::size_t v = 0; v < n; ++v) t.offsets[v + 1] += t.offsets[v];

  t.targets.resize(a.targets.size());
  t.weights.resize(a.weights.size());
  std::vector<edge_t> cursor(t.offsets.begin(), t.offsets.end() - 1);
  // Visiting sources in order leaves every incoming list sorted.
  for (vertex_t src = 0; src < n; ++src) {
    for (edge_t e = a.offsets[src]; e < a.offsets[src + 1]; ++e) {
      const edge_t slot = cursor[a.targets[e]]++;
      t.targets[slot] = src;
      t.weights[slot] = a.weights[e];
    }
  }
  return t;
}

std::uint64_t mix(std::uint64_t x) {  // splitmix64 finaliser
  x += 0x9e3779b97f4a7c15ULL;
  x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
  x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
  return x ^ (x >> 31);
}

}  // namespace

Graph Graph::from_edges(vertex_t num_vertices, std::vector<Edge> edges,
                        const BuildOptions& options) {
  for (const Edge& e : edges) {
    if (e.src >= num_vertices || e.dst >= num_vertices) {
      throw std::out_of_range("edge endpoint is not a vertex of the graph");
    }
  }
  if (options.remove_self_loops) {
    std::erase_if(edges, [](const Edge& e) { return e.src == e.dst; });
  }
  if (options.symmetrize) {
    const std::size_t original = edges.size();
    edges.reserve(original * 2);
    for (std::size_t i = 0; i < original; ++i) {
      const Edge e = edges[i];
      if (e.src != e.dst) edges.push_back({e.dst, e.src, e.weight});
    }
  }
  Adjacency out = compress(num_vertices, edges);
  edges = {};  // release memory before building the transpose
  if (options.remove_duplicates) deduplicate(out);
  return from_csr(std::move(out), !options.symmetrize);
}

Graph Graph::from_csr(Adjacency out, bool directed) {
  const bool consistent = !out.offsets.empty() && out.offsets.front() == 0 &&
                          std::is_sorted(out.offsets.begin(), out.offsets.end()) &&
                          out.offsets.back() == out.targets.size() &&
                          out.targets.size() == out.weights.size();
  if (!consistent) throw std::invalid_argument("inconsistent CSR arrays");
  const vertex_t n = out.num_vertices();
  if (std::any_of(out.targets.begin(), out.targets.end(), [n](vertex_t v) { return v >= n; })) {
    throw std::invalid_argument("CSR target is not a vertex of the graph");
  }
  Graph g;
  g.directed_ = directed;
  g.out_ = std::move(out);
  if (directed) g.in_ = transpose(g.out_);
  return g;
}

Graph with_random_weights(const Graph& g, std::uint64_t seed, weight_t max_weight) {
  if (max_weight == 0) throw std::invalid_argument("max_weight must be at least 1");
  Adjacency out = g.out();
  for (vertex_t u = 0; u < out.num_vertices(); ++u) {
    for (edge_t e = out.offsets[u]; e < out.offsets[u + 1]; ++e) {
      vertex_t a = u;
      vertex_t b = out.targets[e];
      if (!g.directed() && a > b) std::swap(a, b);
      const std::uint64_t key = (static_cast<std::uint64_t>(a) << 32) | b;
      out.weights[e] = static_cast<weight_t>(1 + mix(key ^ mix(seed)) % max_weight);
    }
  }
  return Graph::from_csr(std::move(out), g.directed());
}

}  // namespace pga
