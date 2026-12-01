#include "pga/generators.hpp"

#include <random>
#include <utility>

namespace pga::gen {
namespace {

Graph build(vertex_t n, std::vector<Edge> edges, bool directed) {
  BuildOptions options;
  options.symmetrize = !directed;
  return Graph::from_edges(n, std::move(edges), options);
}

}  // namespace

Graph path(vertex_t n, bool directed) {
  std::vector<Edge> edges;
  for (vertex_t v = 1; v < n; ++v) edges.push_back({v - 1, v});
  return build(n, std::move(edges), directed);
}

Graph cycle(vertex_t n, bool directed) {
  std::vector<Edge> edges;
  for (vertex_t v = 0; v < n; ++v) edges.push_back({v, (v + 1) % n});
  return build(n, std::move(edges), directed);
}

Graph star(vertex_t n) {
  std::vector<Edge> edges;
  for (vertex_t v = 1; v < n; ++v) edges.push_back({0, v});
  return build(n, std::move(edges), false);
}

Graph random(vertex_t n, std::size_t count, std::uint64_t seed, bool directed) {
  // mt19937_64 output is fixed by the standard; the distribution classes are not.
  std::mt19937_64 rng(seed);
  std::vector<Edge> edges;
  if (n > 0) {
    edges.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
      const auto u = static_cast<vertex_t>(rng() % n);
      const auto v = static_cast<vertex_t>(rng() % n);
      edges.push_back({u, v, static_cast<weight_t>(1 + rng() % 255)});
    }
  }
  return build(n, std::move(edges), directed);
}

Graph figure3() {
  enum : vertex_t { A, B, C, D, E, F, G, H };
  return build(8,
               {{A, B, 2},
                {A, C, 5},
                {B, C, 1},
                {B, D, 4},
                {C, D, 2},
                {C, E, 3},
                {D, E, 1},
                {D, F, 6},
                {E, G, 2},
                {F, H, 1},
                {G, H, 3}},
               false);
}

}  // namespace pga::gen
