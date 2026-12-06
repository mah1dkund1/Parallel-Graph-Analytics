// Best serial algorithms, written without the abstraction. They give reference
// answers and the denominator of every speedup.
#pragma once

#include <vector>

#include "pga/graph.hpp"

namespace pga::baseline {

std::vector<dist_t> bfs(const Graph& g, vertex_t source);   // queue based
std::vector<dist_t> sssp(const Graph& g, vertex_t source);  // Dijkstra, binary heap

// Weakly connected components (edge direction ignored), by union find. The
// label of a vertex is the smallest vertex id in its component.
std::vector<vertex_t> connected_components(const Graph& g);

struct PageRankOptions {
  double damping = 0.85;
  double tolerance = 1e-9;  // stop when the L1 change drops below this
  int max_iterations = 200;
};

// Power iteration. The rank of vertices without outgoing edges is spread evenly
// over all vertices, so the ranks always sum to 1.
std::vector<double> pagerank(const Graph& g, const PageRankOptions& options = {});

}  // namespace pga::baseline
