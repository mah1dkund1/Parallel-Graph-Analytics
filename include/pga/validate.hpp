// Correctness checks that need no reference answer. Each one returns nothing on
// success, or a description of the first problem found.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "pga/baselines.hpp"
#include "pga/graph.hpp"

namespace pga::validate {

using Result = std::optional<std::string>;

// Directed and undirected: depth(source) = 0, no edge (u, v) from a reached u
// has depth(v) > depth(u) + 1, and every other reached vertex has an incoming
// edge from the level before it.
Result bfs(const Graph& g, vertex_t source, const std::vector<dist_t>& depth);

// dist(source) = 0, no edge can still be relaxed, and every other reached vertex
// has an incoming edge that explains its distance. Without the last rule an
// answer of all zeros would pass. Requires positive weights.
Result sssp(const Graph& g, vertex_t source, const std::vector<dist_t>& dist);

// Labels must split the vertices exactly like the weakly connected components.
// Any label values are accepted. Uses union-find internally, because checking
// only "both ends of an edge match" would accept one label for everything.
Result connected_components(const Graph& g, const std::vector<vertex_t>& label);

// Ranks are positive, sum to 1, and one more iteration barely changes them.
Result pagerank(const Graph& g, const std::vector<double>& rank, double tolerance = 1e-6,
                double damping = 0.85);

}  // namespace pga::validate
