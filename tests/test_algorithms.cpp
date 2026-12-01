#include <gtest/gtest.h>

#include <vector>

#include "pga/baselines.hpp"
#include "pga/generators.hpp"
#include "pga/validate.hpp"

namespace {

using pga::dist_t;
using pga::Graph;

TEST(Baselines, Figure3Distances) {
  const Graph g = pga::gen::figure3();
  EXPECT_EQ(pga::baseline::sssp(g, 0), (std::vector<dist_t>{0, 2, 3, 5, 6, 11, 8, 11}));
}

TEST(Baselines, ComponentsIgnoreDirection) {
  const Graph g = Graph::from_edges(5, {{1, 0}, {1, 2}, {4, 3}});
  EXPECT_EQ(pga::baseline::connected_components(g), (std::vector<pga::vertex_t>{0, 0, 0, 3, 3}));
}

TEST(Baselines, PageRankWithDanglingVertex) {
  const Graph g = pga::gen::path(5, true);  // the last vertex has no outgoing edge
  const auto rank = pga::baseline::pagerank(g);
  EXPECT_EQ(pga::validate::pagerank(g, rank), std::nullopt);
  EXPECT_GT(rank[4], rank[0]);
}

TEST(Validators, CatchWrongDistances) {
  const Graph g = pga::gen::figure3();
  auto dist = pga::baseline::sssp(g, 0);
  dist[7] += 1;  // too large: an edge can be relaxed
  EXPECT_TRUE(pga::validate::sssp(g, 0, dist).has_value());
  dist[7] -= 2;  // too small: no edge explains it
  EXPECT_TRUE(pga::validate::sssp(g, 0, dist).has_value());
  const std::vector<dist_t> zeros(g.num_vertices(), 0);
  EXPECT_TRUE(pga::validate::sssp(g, 0, zeros).has_value());
  EXPECT_TRUE(pga::validate::bfs(g, 0, zeros).has_value());
}

TEST(Validators, BfsAllowsBackEdgesInDirectedGraphs) {
  // The edge 3 -> 0 joins depths 3 and 0, which is legal when directed.
  const Graph g = pga::gen::cycle(4, true);
  EXPECT_EQ(pga::validate::bfs(g, 0, {0, 1, 2, 3}), std::nullopt);
}

TEST(Validators, Components) {
  const Graph g = Graph::from_edges(4, {{0, 1}, {2, 3}});
  EXPECT_EQ(pga::validate::connected_components(g, {7, 7, 5, 5}), std::nullopt);
  EXPECT_TRUE(pga::validate::connected_components(g, {0, 0, 0, 0}).has_value());
  EXPECT_TRUE(pga::validate::connected_components(g, {0, 1, 2, 2}).has_value());
}

TEST(Validators, PageRank) {
  const Graph g = pga::gen::star(5);
  const std::vector<double> uniform(5, 0.2);
  EXPECT_TRUE(pga::validate::pagerank(g, uniform).has_value());
}

}  // namespace
