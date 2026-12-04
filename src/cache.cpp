// Binary graph cache. Layout: magic, n, m, directed, then the CSR arrays
// (offsets, targets, weights) and, for directed graphs, the CSC arrays. Storing
// both lets an MPI rank read only the rows it owns.
#include <array>
#include <fstream>
#include <stdexcept>
#include <utility>

#include "pga/io.hpp"
#include "pga/partition.hpp"

namespace pga {
namespace {

constexpr std::array<char, 8> magic{'P', 'G', 'A', 'C', 'S', 'R', '0', '2'};
constexpr std::uint64_t header_bytes = 8 + 8 + 8 + 1;
constexpr std::uint64_t edge_bytes = sizeof(vertex_t) + sizeof(weight_t);

[[noreturn]] void fail(const std::string& message) { throw std::runtime_error(message); }

template <class T>
void write_array(std::ofstream& file, const std::vector<T>& values) {
  file.write(reinterpret_cast<const char*>(values.data()),
             static_cast<std::streamsize>(values.size() * sizeof(T)));
}

template <class T>
void read_at(std::ifstream& file, std::uint64_t position, T* data, std::uint64_t count) {
  file.seekg(static_cast<std::streamoff>(position));
  file.read(reinterpret_cast<char*>(data), static_cast<std::streamsize>(count * sizeof(T)));
}

struct Cache {
  std::ifstream file;
  std::uint64_t n = 0;
  std::uint64_t m = 0;
  bool directed = false;

  std::uint64_t section_bytes() const { return (n + 1) * sizeof(edge_t) + m * edge_bytes; }
  std::uint64_t section_start(int half) const {
    return header_bytes + static_cast<std::uint64_t>(half) * section_bytes();
  }
};

Cache open_cache(const std::string& path) {
  Cache c;
  c.file.open(path, std::ios::binary | std::ios::ate);
  if (!c.file) fail("cannot open " + path);
  const auto size = static_cast<std::uint64_t>(c.file.tellg());
  std::array<char, 8> found{};
  std::uint8_t directed = 0;
  read_at(c.file, 0, found.data(), found.size());
  read_at(c.file, 8, &c.n, 1);
  read_at(c.file, 16, &c.m, 1);
  read_at(c.file, 24, &directed, 1);
  if (!c.file || found != magic) fail(path + " is not a graph cache file");
  c.directed = directed != 0;
  // Check the size before allocating, so a damaged header cannot ask for huge arrays.
  if (c.n >= std::numeric_limits<vertex_t>::max() || c.m > size / edge_bytes ||
      size != header_bytes + (c.directed ? 2 : 1) * c.section_bytes()) {
    fail(path + " is truncated or corrupt");
  }
  return c;
}

std::vector<edge_t> read_offsets(Cache& c, int half) {
  std::vector<edge_t> offsets(c.n + 1);
  read_at(c.file, c.section_start(half), offsets.data(), offsets.size());
  if (!c.file || offsets.front() != 0 || offsets.back() != c.m) fail("corrupt cache offsets");
  for (std::size_t v = 0; v < c.n; ++v) {
    if (offsets[v] > offsets[v + 1]) fail("corrupt cache offsets");
  }
  return offsets;
}

// Reads the rows of the vertices that `keep` accepts, one contiguous run at a time.
template <class Keep>
Adjacency read_rows(Cache& c, int half, const std::vector<edge_t>& offsets, Keep keep) {
  Adjacency a;
  a.offsets.assign(c.n + 1, 0);
  for (std::size_t v = 0; v < c.n; ++v) {
    a.offsets[v + 1] = a.offsets[v] + (keep(v) ? offsets[v + 1] - offsets[v] : 0);
  }
  a.targets.resize(a.offsets.back());
  a.weights.resize(a.offsets.back());
  const std::uint64_t targets_at = c.section_start(half) + (c.n + 1) * sizeof(edge_t);
  const std::uint64_t weights_at = targets_at + c.m * sizeof(vertex_t);
  for (std::size_t v = 0; v < c.n;) {
    if (!keep(v)) {
      ++v;
      continue;
    }
    std::size_t end = v + 1;
    while (end < c.n && keep(end)) ++end;
    const edge_t first = offsets[v];
    const edge_t count = offsets[end] - first;
    if (count > 0) {
      read_at(c.file, targets_at + first * sizeof(vertex_t), a.targets.data() + a.offsets[v],
              count);
      read_at(c.file, weights_at + first * sizeof(weight_t), a.weights.data() + a.offsets[v],
              count);
    }
    v = end;
  }
  if (!c.file) fail("error while reading the cache");
  return a;
}

}  // namespace

void save_binary(const Graph& g, const std::string& path) {
  std::ofstream file(path, std::ios::binary);
  if (!file) fail("cannot write " + path);
  const std::uint64_t n = g.num_vertices();
  const std::uint64_t m = g.num_edges();
  const std::uint8_t directed = g.directed() ? 1 : 0;
  file.write(magic.data(), magic.size());
  file.write(reinterpret_cast<const char*>(&n), sizeof n);
  file.write(reinterpret_cast<const char*>(&m), sizeof m);
  file.write(reinterpret_cast<const char*>(&directed), sizeof directed);
  const auto write = [&](const Adjacency& a) {
    write_array(file, a.offsets);
    write_array(file, a.targets);
    write_array(file, a.weights);
  };
  write(g.out());
  if (g.directed()) {
    if (g.in().num_edges() != m) fail("cannot cache a partitioned graph");
    write(g.in());
  }
  file.flush();
  if (!file) fail("error while writing " + path);
}

Graph load_binary(const std::string& path) {
  Cache c = open_cache(path);
  const auto all = [](std::size_t) { return true; };
  Adjacency out = read_rows(c, 0, read_offsets(c, 0), all);
  Adjacency in = c.directed ? read_rows(c, 1, read_offsets(c, 1), all) : Adjacency{};
  return Graph::from_parts(std::move(out), std::move(in), c.directed);
}

namespace {

PartitionedGraph read_part(Cache& c, const std::vector<edge_t>& out_offsets,
                           const std::vector<edge_t>& in_offsets, Partition partition, int part) {
  PartitionedGraph result;
  result.partition = std::move(partition);
  const auto mine = [&](std::size_t v) { return result.partition.owner[v] == part; };
  Adjacency out = read_rows(c, 0, out_offsets, mine);
  Adjacency in = c.directed ? read_rows(c, 1, in_offsets, mine) : Adjacency{};
  result.graph = Graph::from_parts(std::move(out), std::move(in), c.directed);
  return result;
}

}  // namespace

PartitionedGraph load_binary_partition(const std::string& path, PartitionKind kind, int parts,
                                       int part) {
  Cache c = open_cache(path);
  const std::vector<edge_t> out_offsets = read_offsets(c, 0);
  std::vector<edge_t> in_offsets;
  if (c.directed) in_offsets = read_offsets(c, 1);
  return read_part(c, out_offsets, in_offsets,
                   make_partition(kind, parts, out_offsets, c.directed ? &in_offsets : nullptr),
                   part);
}

PartitionedGraph load_binary_partition(const std::string& path, Partition partition, int part) {
  Cache c = open_cache(path);
  const std::vector<edge_t> out_offsets = read_offsets(c, 0);
  std::vector<edge_t> in_offsets;
  if (c.directed) in_offsets = read_offsets(c, 1);
  if (partition.owner.size() + 1 != out_offsets.size()) {
    throw std::invalid_argument("partition does not match the graph");
  }
  return read_part(c, out_offsets, in_offsets, std::move(partition), part);
}

}  // namespace pga
