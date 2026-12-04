// Graph readers and the binary cache.
#pragma once

#include <iosfwd>
#include <string>

#include "pga/graph.hpp"
#include "pga/partition.hpp"

namespace pga {

// SNAP edge list: "src dst [weight]" per line, '#' or '%' starts a comment.
// Ids are used as given, so the vertex count is the largest id plus one.
Graph read_edge_list(std::istream& in, const BuildOptions& options = {});

// Matrix Market coordinate format (SuiteSparse). Ids are 1-based. A
// "symmetric" header forces an undirected graph. Integer values become edge
// weights; real or pattern files get weight 1.
Graph read_matrix_market(std::istream& in, BuildOptions options = {});

void save_binary(const Graph& g, const std::string& path);
Graph load_binary(const std::string& path);

struct PartitionedGraph {
  Graph graph;  // only the edges of the vertices this part owns
  Partition partition;
};
// The same, for a partition that was computed elsewhere (the metis scheme).
PartitionedGraph load_binary_partition(const std::string& path, Partition partition, int part);
// Reads one part of a cached graph without loading the other parts' edges.
PartitionedGraph load_binary_partition(const std::string& path, PartitionKind kind, int parts,
                                       int part);

// Chooses the reader from the extension: .mtx, .bin, otherwise edge list.
Graph load_graph(const std::string& path, const BuildOptions& options = {});

}  // namespace pga
