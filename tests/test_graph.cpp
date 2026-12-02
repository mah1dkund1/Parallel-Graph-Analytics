#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "pga/frontier.hpp"
#include "pga/generators.hpp"
#include "pga/io.hpp"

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

TEST(Graph, CompactIdsDropsVertexWithoutEdges) {
  pga::BuildOptions options;
  options.compact_ids = true;
  // Vertices 1, 3 and 4 have no edge.
  const Graph g = Graph::from_edges(6, {{5, 0, 3}, {2, 5, 4}}, options);
  ASSERT_EQ(g.num_vertices(), 3u);
  EXPECT_EQ(list(g.out().neighbors(0)), (std::vector<vertex_t>{}));    // old vertex 0
  EXPECT_EQ(list(g.out().neighbors(1)), (std::vector<vertex_t>{2}));   // old 2 -> old 5
  EXPECT_EQ(list(g.out().neighbors(2)), (std::vector<vertex_t>{0}));   // old 5 -> old 0
}

TEST(Graph, SymmetrizeMatchesExplicitReverseEdges) {
  const auto base = pga::gen::random(300, 1500, 21, true);
  std::vector<pga::Edge> both;
  for (vertex_t u = 0; u < base.num_vertices(); ++u) {
    for (std::size_t i = 0; i < base.out().neighbors(u).size(); ++i) {
      const vertex_t v = base.out().neighbors(u)[i];
      const pga::weight_t w = base.out().edge_weights(u)[i];
      both.push_back({u, v, w});
      both.push_back({v, u, w});
    }
  }
  pga::BuildOptions options;
  options.symmetrize = true;
  std::vector<pga::Edge> once;
  for (vertex_t u = 0; u < base.num_vertices(); ++u) {
    for (std::size_t i = 0; i < base.out().neighbors(u).size(); ++i) {
      once.push_back({u, base.out().neighbors(u)[i], base.out().edge_weights(u)[i]});
    }
  }
  EXPECT_EQ(Graph::from_edges(300, once, options).out(),
            Graph::from_edges(300, both, pga::BuildOptions{}).out());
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

TEST(Io, EdgeList) {
  std::istringstream text("# comment\n0 1\r\n\n1\t2 8\n");
  const Graph g = pga::read_edge_list(text);
  EXPECT_EQ(g.num_vertices(), 3u);
  EXPECT_EQ(g.out().edge_weights(1)[0], 8u);
}

TEST(Io, EdgeListErrors) {
  for (const char* bad : {"0\n", "0 x\n", "-1 2\n", "0 1 0\n", "0 4294967295\n"}) {
    std::istringstream text(bad);
    EXPECT_THROW(pga::read_edge_list(text), std::runtime_error) << bad;
  }
}

TEST(Io, MatrixMarketSymmetricPattern) {
  std::istringstream text(
      "%%MatrixMarket matrix coordinate pattern symmetric\n% c\n3 3 2\n2 1\n3 2\n");
  const Graph g = pga::read_matrix_market(text);
  EXPECT_FALSE(g.directed());
  EXPECT_EQ(g.num_edges(), 4u);
}

TEST(Io, MatrixMarketIntegerGeneral) {
  std::istringstream text("%%MatrixMarket matrix coordinate integer general\n2 2 1\n1 2 6\n");
  const Graph g = pga::read_matrix_market(text);
  EXPECT_TRUE(g.directed());
  EXPECT_EQ(g.out().edge_weights(0)[0], 6u);
}

TEST(Io, MatrixMarketTruncated) {
  std::istringstream text("%%MatrixMarket matrix coordinate pattern general\n3 3 2\n1 2\n");
  EXPECT_THROW(pga::read_matrix_market(text), std::runtime_error);
}

TEST(Io, BinaryRoundTripAndCorruption) {
  const std::string path = testing::TempDir() + "pga_cache_test.bin";
  for (bool directed : {true, false}) {
    const Graph g = pga::gen::random(100, 400, 7, directed);
    pga::save_binary(g, path);
    const Graph h = pga::load_graph(path);
    EXPECT_EQ(g.directed(), h.directed());
    EXPECT_EQ(g.out(), h.out());
    EXPECT_EQ(g.in(), h.in());
  }
  std::ofstream(path, std::ios::binary | std::ios::app) << "x";
  EXPECT_THROW(pga::load_binary(path), std::runtime_error);
  std::remove(path.c_str());
}

TEST(Frontier, ConvertsBetweenForms) {
  const pga::SparseFrontier sparse({129, 0, 63, 64, 0});
  const pga::DenseFrontier dense = pga::to_dense(sparse, 130);
  EXPECT_EQ(dense.size(), 4u);
  EXPECT_TRUE(dense.contains(64));
  EXPECT_FALSE(dense.contains(65));
  EXPECT_EQ(pga::to_sparse(dense).vertices(), (std::vector<vertex_t>{0, 63, 64, 129}));
}

}  // namespace
