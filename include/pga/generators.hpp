// Small graphs with known structure, for tests and debugging.
#pragma once

#include "pga/graph.hpp"

namespace pga::gen {

Graph path(vertex_t n, bool directed = false);
Graph cycle(vertex_t n, bool directed = false);
Graph star(vertex_t n);  // vertex 0 joined to all others
Graph random(vertex_t n, std::size_t edges, std::uint64_t seed, bool directed = true);

// The weighted graph of Figure 3 in the proposal. Vertices A..H are 0..7.
Graph figure3();

}  // namespace pga::gen
