// 1D vertex partitioning for the distributed backend. No MPI needed here.
#pragma once

#include <string>
#include <vector>

#include "pga/graph.hpp"

namespace pga {

enum class PartitionKind {
  Block,           // contiguous ranges with equal vertex counts
  Hash,            // pseudo-random assignment
  DegreeBalanced,  // contiguous ranges with equal edge counts
  Metis,           // multilevel k-way graph partitioning (minimises the edge cut)
};

const char* to_string(PartitionKind kind);
PartitionKind parse_partition(const std::string& name);  // block | hash | degree | metis

struct Partition {
  PartitionKind kind = PartitionKind::Block;
  int parts = 1;
  std::vector<std::uint16_t> owner;  // one entry per vertex

  vertex_t num_vertices() const { return static_cast<vertex_t>(owner.size()); }
  std::vector<vertex_t> owned(int part) const;  // sorted by id
};

// True if this build was linked with METIS (the Metis scheme needs it).
bool metis_available();

// Offsets of the CSR and, for directed graphs, of the CSC (else nullptr). The
// degree-balanced scheme balances the edges a rank stores: out plus in.
Partition make_partition(PartitionKind kind, int parts, const std::vector<edge_t>& out_offsets,
                         const std::vector<edge_t>* in_offsets = nullptr);
// The Metis scheme needs the edges, so it is only available in this form. It is
// deterministic (fixed seed) and balances edges plus one per vertex, like the
// degree scheme, while it tries to keep the edge cut low.
Partition make_partition(PartitionKind kind, int parts, const Graph& g);

struct PartitionQuality {
  double cut_fraction = 0;    // arcs whose ends have different owners
  double edge_imbalance = 1;  // largest rank's edge count over the mean
};
PartitionQuality measure_partition(const Graph& g, const Partition& p);

// The part of g that one rank stores: all vertices, but only the outgoing and
// incoming edges of the vertices it owns.
Graph extract_partition(const Graph& g, const Partition& p, int part);

}  // namespace pga
