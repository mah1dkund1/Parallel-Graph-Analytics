#include "pga/graph.hpp"

#include <algorithm>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace pga {
namespace {

// Counting sort of edges into compressed form, then sort each neighbour list.
// With `both_ways`, every edge is stored in both directions without first
// building the reversed list, which halves the peak memory of large inputs.
Adjacency compress(vertex_t n, const std::vector<Edge>& edges, bool both_ways) {
  Adjacency a;
  a.offsets.assign(static_cast<std::size_t>(n) + 1, 0);
  for (const Edge& e : edges) {
    ++a.offsets[e.src + 1];
    if (both_ways && e.src != e.dst) ++a.offsets[e.dst + 1];
  }
  for (std::size_t v = 0; v < n; ++v) a.offsets[v + 1] += a.offsets[v];

  a.targets.resize(a.offsets.back());
  a.weights.resize(a.offsets.back());
  std::vector<edge_t> cursor(a.offsets.begin(), a.offsets.end() - 1);
  for (const Edge& e : edges) {
    const edge_t slot = cursor[e.src]++;
    a.targets[slot] = e.dst;
    a.weights[slot] = e.weight;
    if (both_ways && e.src != e.dst) {
      const edge_t back = cursor[e.dst]++;
      a.targets[back] = e.src;
      a.weights[back] = e.weight;
    }
  }

  // Sort every list by (target, weight) through a small scratch copy.
  std::vector<std::pair<vertex_t, weight_t>> row;
  for (std::size_t v = 0; v < n; ++v) {
    const edge_t begin = a.offsets[v], end = a.offsets[v + 1];
    if (end - begin < 2) continue;
    row.clear();
    for (edge_t e = begin; e < end; ++e) row.emplace_back(a.targets[e], a.weights[e]);
    std::sort(row.begin(), row.end());
    for (edge_t e = begin; e < end; ++e) std::tie(a.targets[e], a.weights[e]) = row[e - begin];
  }
  return a;
}

// Renumbers the vertices that have an edge to 0, 1, 2, ... in increasing order
// of their old ids. Returns the new vertex count.
vertex_t compact_ids(std::vector<Edge>& edges, vertex_t n) {
  std::vector<vertex_t> label(n, 0);
  for (const Edge& e : edges) label[e.src] = label[e.dst] = 1;
  vertex_t next = 0;
  for (vertex_t v = 0; v < n; ++v) label[v] = label[v] ? next++ : 0;
  for (Edge& e : edges) {
    e.src = label[e.src];
    e.dst = label[e.dst];
  }
  return next;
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
  if (options.compact_ids) num_vertices = compact_ids(edges, num_vertices);
  Adjacency out = compress(num_vertices, edges, options.symmetrize);
  edges = {};  // release memory before building the transpose
  if (options.remove_duplicates) deduplicate(out);
  return from_csr(std::move(out), !options.symmetrize);
}

namespace {

void check_adjacency(const Adjacency& a) {
  const bool consistent = !a.offsets.empty() && a.offsets.front() == 0 &&
                          std::is_sorted(a.offsets.begin(), a.offsets.end()) &&
                          a.offsets.back() == a.targets.size() &&
                          a.targets.size() == a.weights.size();
  if (!consistent) throw std::invalid_argument("inconsistent CSR arrays");
  const vertex_t n = a.num_vertices();
  if (std::any_of(a.targets.begin(), a.targets.end(), [n](vertex_t v) { return v >= n; })) {
    throw std::invalid_argument("CSR target is not a vertex of the graph");
  }
}

}  // namespace

Graph Graph::from_csr(Adjacency out, bool directed) {
  check_adjacency(out);
  Graph g;
  g.directed_ = directed;
  g.out_ = std::move(out);
  if (directed) g.in_ = transpose(g.out_);
  return g;
}

Graph Graph::from_parts(Adjacency out, Adjacency in, bool directed) {
  check_adjacency(out);
  if (directed) {
    check_adjacency(in);
    if (in.num_vertices() != out.num_vertices()) {
      throw std::invalid_argument("CSR and CSC disagree on the vertex count");
    }
  } else if (in.num_edges() != 0) {
    throw std::invalid_argument("an undirected graph stores a single adjacency");
  }
  Graph g;
  g.directed_ = directed;
  g.out_ = std::move(out);
  if (directed) g.in_ = std::move(in);
  return g;
}

Graph with_random_weights(Graph g, std::uint64_t seed, weight_t max_weight) {
  if (max_weight == 0) throw std::invalid_argument("max_weight must be at least 1");
  const bool directed = g.directed_;
  const auto assign = [&](Adjacency& a, bool incoming) {
    for (vertex_t v = 0; v < a.num_vertices(); ++v) {
      for (edge_t e = a.offsets[v]; e < a.offsets[v + 1]; ++e) {
        vertex_t src = v;
        vertex_t dst = a.targets[e];
        if (incoming) std::swap(src, dst);
        if (!directed && src > dst) std::swap(src, dst);
        const std::uint64_t key = (static_cast<std::uint64_t>(src) << 32) | dst;
        a.weights[e] = static_cast<weight_t>(1 + mix(key ^ mix(seed)) % max_weight);
      }
    }
  };
  assign(g.out_, false);
  if (directed) assign(g.in_, true);
  return g;
}

}  // namespace pga
