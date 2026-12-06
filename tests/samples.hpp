// Graphs used by the shared memory and the MPI tests.
#pragma once

#include <utility>
#include <vector>

#include "pga/generators.hpp"

namespace test {

inline std::vector<pga::Graph> sample_graphs() {
  namespace gen = pga::gen;
  std::vector<pga::Graph> graphs;
  graphs.push_back(gen::path(10));
  graphs.push_back(gen::path(10, true));
  graphs.push_back(gen::cycle(9, true));
  graphs.push_back(gen::star(20));
  graphs.push_back(gen::figure3());
  graphs.push_back(pga::Graph::from_edges(1, {}));
  graphs.push_back(pga::Graph::from_edges(7, {{1, 0}, {1, 2}, {4, 3}}));
  for (std::uint64_t seed = 0; seed < 6; ++seed) {
    graphs.push_back(gen::random(300, 900, seed, seed % 2 == 0));
  }
  // Large enough that the OpenMP operators start thread teams.
  graphs.push_back(gen::star(5000));
  graphs.push_back(gen::path(3000));
  graphs.push_back(gen::random(4000, 30000, 11, true));
  graphs.push_back(gen::random(6000, 9000, 12, false));
  graphs.push_back(pga::with_random_weights(gen::kronecker(12)));
  return graphs;
}

}  // namespace test
