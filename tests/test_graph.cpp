#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "pga/generators.hpp"

namespace {

using pga::Graph;
using pga::vertex_t;

std::vector<vertex_t> list(std::span<const vertex_t> s) { return {s.begin(), s.end()}; }

TEST(Graph, BuildsCsrAndCsc) {
  const Graph g = Graph::from_edges(4, {{0, 2, 5}, {0, 1, 7}, {1, 2, 1}, {3, 0, 2}});
  EXPECT_EQ(g.num_edges(), 4u);
  EXPECT_EQ(list(g.out().neighbors(0)), (std::vector<vertex_t>{1, 2}));
  EXPECT_EQ(g.out().edge_weights(0)[0], 7u);
  EXPECT_EQ(list(g.in().neighbors(2)), (std::vector<vertex_t>{0, 1}));
  EXPECT_EQ(g.in().edge_weights(0)[0], 2u);
  EXPECT_EQ(g.out().degree(2), 0u);
}

TEST(Graph, RemovesSelfLoopsAndKeepsLightestDuplicate) {
  const Graph g = Graph::from_edges(3, {{0, 1, 9}, {0, 0, 1}, {0, 1, 4}, {1, 2, 3}});
  EXPECT_EQ(g.num_edges(), 2u);
  EXPECT_EQ(g.out().edge_weights(0)[0], 4u);
}

TEST(Graph, SymmetrizeSharesOneAdjacency) {
  pga::BuildOptions options;
  options.symmetrize = true;
  const Graph g = Graph::from_edges(3, {{0, 1}, {1, 0}, {1, 2}}, options);
  EXPECT_FALSE(g.directed());
  EXPECT_EQ(g.num_edges(), 4u);
  EXPECT_EQ(&g.in(), &g.out());
}

TEST(Graph, RejectsBadInput) {
  EXPECT_THROW(Graph::from_edges(2, {{0, 2}}), std::out_of_range);
}

TEST(Graph, EmptyGraph) {
  const Graph g = Graph::from_edges(0, {});
  EXPECT_EQ(g.num_vertices(), 0u);
  EXPECT_EQ(g.num_edges(), 0u);
}

TEST(Weights, DeterministicInRangeAndSymmetric) {
  const Graph base = pga::gen::random(200, 1000, 1, false);
  const Graph a = pga::with_random_weights(base, 42);
  EXPECT_EQ(a.out(), pga::with_random_weights(base, 42).out());
  EXPECT_NE(a.out().weights, pga::with_random_weights(base, 43).out().weights);
  for (vertex_t u = 0; u < a.num_vertices(); ++u) {
    const auto targets = a.out().neighbors(u);
    for (std::size_t i = 0; i < targets.size(); ++i) {
      const auto w = a.out().edge_weights(u)[i];
      ASSERT_GE(w, 1u);
      ASSERT_LE(w, 255u);
      const auto back = a.out().neighbors(targets[i]);
      const auto j = std::find(back.begin(), back.end(), u) - back.begin();
      ASSERT_EQ(a.out().edge_weights(targets[i])[j], w);
    }
  }
}

}  // namespace
