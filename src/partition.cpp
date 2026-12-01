#include "pga/partition.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace pga {
namespace {

Adjacency owned_rows(const Adjacency& a, const Partition& p, int part) {
  Adjacency local;
  local.offsets.assign(a.offsets.size(), 0);
  for (vertex_t v = 0; v < a.num_vertices(); ++v) {
    local.offsets[v + 1] = local.offsets[v] + (p.owner[v] == part ? a.degree(v) : 0);
  }
  local.targets.reserve(local.offsets.back());
  local.weights.reserve(local.offsets.back());
  for (vertex_t v = 0; v < a.num_vertices(); ++v) {
    if (p.owner[v] != part) continue;
    const auto targets = a.neighbors(v);
    const auto weights = a.edge_weights(v);
    local.targets.insert(local.targets.end(), targets.begin(), targets.end());
    local.weights.insert(local.weights.end(), weights.begin(), weights.end());
  }
  return local;
}

}  // namespace

const char* to_string(PartitionKind kind) {
  switch (kind) {
    case PartitionKind::Block: return "block";
    case PartitionKind::Hash: return "hash";
    case PartitionKind::DegreeBalanced: return "degree";
  }
  return "?";
}

PartitionKind parse_partition(const std::string& name) {
  if (name == "block") return PartitionKind::Block;
  if (name == "hash") return PartitionKind::Hash;
  if (name == "degree") return PartitionKind::DegreeBalanced;
  throw std::invalid_argument("unknown partition scheme " + name);
}

std::vector<vertex_t> Partition::owned(int part) const {
  std::vector<vertex_t> result;
  for (vertex_t v = 0; v < num_vertices(); ++v) {
    if (owner[v] == part) result.push_back(v);
  }
  return result;
}

Partition make_partition(PartitionKind kind, int parts, const std::vector<edge_t>& out_offsets,
                         const std::vector<edge_t>* in_offsets) {
  if (parts < 1 || parts > 65535) throw std::invalid_argument("bad number of partitions");
  if (out_offsets.empty()) throw std::invalid_argument("missing CSR offsets");
  const std::size_t n = out_offsets.size() - 1;
  Partition p;
  p.kind = kind;
  p.parts = parts;
  p.owner.resize(n);
  const auto count = static_cast<std::uint64_t>(parts);

  if (kind == PartitionKind::Block) {
    for (std::size_t v = 0; v < n; ++v) {
      p.owner[v] = static_cast<std::uint16_t>(v * count / n);
    }
  } else if (kind == PartitionKind::Hash) {
    for (std::size_t v = 0; v < n; ++v) {
      std::uint64_t x = v + 0x9e3779b97f4a7c15ULL;
      x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
      x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
      p.owner[v] = static_cast<std::uint16_t>((x ^ (x >> 31)) % count);
    }
  } else {
    // The weight of a vertex is its edges plus one, so isolated vertices spread too.
    const auto before = [&](std::size_t v) {
      return out_offsets[v] + (in_offsets ? (*in_offsets)[v] : 0) + v;
    };
    const std::uint64_t total = before(n);
    for (std::size_t v = 0; v < n; ++v) {
      // The midpoint of the vertex's weight decides its part.
      const std::uint64_t middle = before(v) + (before(v + 1) - before(v)) / 2;
      p.owner[v] = static_cast<std::uint16_t>(
          std::min<std::uint64_t>(count - 1, middle * count / total));
    }
  }
  return p;
}

Partition make_partition(PartitionKind kind, int parts, const Graph& g) {
  return make_partition(kind, parts, g.out().offsets,
                        g.directed() ? &g.in().offsets : nullptr);
}

PartitionQuality measure_partition(const Graph& g, const Partition& p) {
  PartitionQuality q;
  if (g.num_edges() == 0) return q;
  std::vector<edge_t> load(static_cast<std::size_t>(p.parts), 0);
  edge_t cut = 0;
  for (vertex_t v = 0; v < g.num_vertices(); ++v) {
    load[p.owner[v]] += g.out().degree(v) + (g.directed() ? g.in().degree(v) : 0);
    for (vertex_t u : g.out().neighbors(v)) cut += p.owner[u] != p.owner[v];
  }
  edge_t total = 0;
  for (edge_t l : load) total += l;
  q.cut_fraction = static_cast<double>(cut) / static_cast<double>(g.num_edges());
  q.edge_imbalance = static_cast<double>(*std::max_element(load.begin(), load.end())) * p.parts /
                     static_cast<double>(total);
  return q;
}

Graph extract_partition(const Graph& g, const Partition& p, int part) {
  if (p.num_vertices() != g.num_vertices()) {
    throw std::invalid_argument("partition does not match the graph");
  }
  Adjacency out = owned_rows(g.out(), p, part);
  Adjacency in = g.directed() ? owned_rows(g.in(), p, part) : Adjacency{};
  return Graph::from_parts(std::move(out), std::move(in), g.directed());
}

}  // namespace pga
