// Graph storage: CSR for outgoing edges (push) and CSC for incoming edges (pull).
#pragma once

#include <span>
#include <vector>

#include "pga/types.hpp"

namespace pga {

struct Edge {
  vertex_t src;
  vertex_t dst;
  weight_t weight = 1;
};

// One compressed adjacency structure. The neighbours of v are
// targets[offsets[v] .. offsets[v + 1]), sorted by id.
struct Adjacency {
  std::vector<edge_t> offsets{0};
  std::vector<vertex_t> targets;
  std::vector<weight_t> weights;

  vertex_t num_vertices() const { return static_cast<vertex_t>(offsets.size() - 1); }
  edge_t num_edges() const { return static_cast<edge_t>(targets.size()); }
  edge_t degree(vertex_t v) const { return offsets[v + 1] - offsets[v]; }

  std::span<const vertex_t> neighbors(vertex_t v) const {
    return {targets.data() + offsets[v], static_cast<std::size_t>(degree(v))};
  }
  std::span<const weight_t> edge_weights(vertex_t v) const {
    return {weights.data() + offsets[v], static_cast<std::size_t>(degree(v))};
  }

  bool operator==(const Adjacency&) const = default;
};

struct BuildOptions {
  bool symmetrize = false;         // add (v, u) for every (u, v): undirected graph
  bool remove_self_loops = true;
  bool remove_duplicates = true;   // parallel edges keep the smallest weight
  bool compact_ids = false;        // renumber, dropping vertices without any edge
};

class Graph {
 public:
  Graph() = default;

  // Builds CSR and CSC. Every endpoint must be < num_vertices.
  static Graph from_edges(vertex_t num_vertices, std::vector<Edge> edges,
                          const BuildOptions& options = {});

  // Rebuilds a graph from an outgoing CSR, computing the CSC if directed.
  static Graph from_csr(Adjacency out, bool directed);

  // Takes both halves as they are (binary cache and MPI partitions). A partition
  // keeps every vertex but only the edges of the vertices it owns, so out and in
  // need not mirror each other. `in` must be empty when the graph is undirected.
  static Graph from_parts(Adjacency out, Adjacency in, bool directed);

  vertex_t num_vertices() const { return out_.num_vertices(); }
  edge_t num_edges() const { return out_.num_edges(); }  // stored arcs
  bool directed() const { return directed_; }

  const Adjacency& out() const { return out_; }
  // An undirected graph stores one copy: its CSC equals its CSR.
  const Adjacency& in() const { return directed_ ? in_ : out_; }

 private:
  friend Graph with_random_weights(Graph g, std::uint64_t seed, weight_t max_weight);

  Adjacency out_;
  Adjacency in_;  // empty when undirected
  bool directed_ = true;
};

// Replaces every weight with a pseudo-random integer in [1, max_weight]. The
// weight depends only on (seed, src, dst), so every backend and every MPI rank
// gets the same value. Undirected graphs get the same weight in both directions.
// Pass an rvalue to reuse the arrays instead of copying a large graph.
Graph with_random_weights(Graph g, std::uint64_t seed = 42, weight_t max_weight = 255);

}  // namespace pga
