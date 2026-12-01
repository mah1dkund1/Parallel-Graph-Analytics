#include "pga/generators.hpp"

#include <numeric>
#include <random>
#include <stdexcept>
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

Graph kronecker(unsigned scale, unsigned edge_factor, std::uint64_t seed) {
  if (scale == 0 || scale > 30) throw std::invalid_argument("scale must be between 1 and 30");
  std::mt19937_64 rng(seed);
  const vertex_t n = vertex_t{1} << scale;
  std::vector<vertex_t> label(n);
  std::iota(label.begin(), label.end(), vertex_t{0});
  for (vertex_t i = n - 1; i > 0; --i) std::swap(label[i], label[rng() % (i + 1)]);

  const std::size_t count = static_cast<std::size_t>(edge_factor) << scale;
  std::vector<Edge> edges;
  edges.reserve(count);
  const auto draw = [&rng] { return static_cast<double>(rng() >> 11) * 0x1.0p-53; };
  for (std::size_t i = 0; i < count; ++i) {
    vertex_t u = 0, v = 0;
    for (unsigned bit = 0; bit < scale; ++bit) {
      const double r = draw();
      const bool down = r >= 0.57 + 0.19;                            // quadrants C, D
      const bool right = (r >= 0.57 && r < 0.76) || r >= 0.95;       // quadrants B, D
      u = (u << 1) | static_cast<vertex_t>(down);
      v = (v << 1) | static_cast<vertex_t>(right);
    }
    edges.push_back({label[u], label[v], 1});
  }
  return build(n, std::move(edges), false);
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
